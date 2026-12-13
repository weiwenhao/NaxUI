# Windows Private DACL for Web Auth Data

Status: P0-7 implemented. The Windows path is backed by a real NTFS CI test
that verifies the directory/file DACLs, inherited-ACE replacement, temporary
file cleanup, and denial for a second standard local user.

## Contract

`web/web.n` persists the authenticated Web store in `users.tsv` and
`sessions.tsv`. The data directory and both files must grant access only to:

- the account running the NaxUI process;
- `LOCAL SYSTEM` (`S-1-5-18`);
- `BUILTIN\Administrators` (`S-1-5-32-544`) for maintenance.

No inherited `Users`, `Everyone`, or `Authenticated Users` ACE may re-grant
access. The DACL is protected from the parent directory, and a temporary file
receives the restrictive DACL before any bytes are written.

## Implementation

The POSIX variant is `web/secure_private.n`; it keeps the existing
`0700` directory, `0600` temporary/destination files, `fsync`, and atomic
rename behavior.

The Windows variant is `web/secure_private.windows_amd64.n` plus
`web/win32_secure.c`:

1. `naxui_secure_private_dir` creates a missing directory with
   `CreateDirectoryW` and a `SECURITY_ATTRIBUTES` containing a protected DACL,
   then applies the same DACL with `SetNamedSecurityInfoW(...,
   DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, ...)`.
   Existing directories receive the same replacement, so an earlier
   permissive or inherited ACE is removed. A non-directory or reparse point is
   rejected.
2. `naxui_write_private_file` creates a randomized `.tmp-*` file in the same
   directory with `CreateFileW(..., CREATE_NEW, &security_attributes, ...)`.
   The file therefore has the protected DACL at creation, before
   `WriteFile` writes the user/session data.
3. The helper flushes the file, closes it, rechecks the temporary DACL,
   replaces the destination with `MoveFileExW(MOVEFILE_REPLACE_EXISTING |
   MOVEFILE_WRITE_THROUGH)`, reapplies the DACL to the destination, and
   verifies that all ACEs are non-inherited allow ACEs for the three allowed
   SIDs. Any failure is returned to Nax, which fails the auth startup/write
   closed; a failed pre-rename path deletes the temporary file.

The DACL is built from the process token's user SID plus well-known
`LOCAL SYSTEM` and `BUILTIN\Administrators` SIDs. `LOCAL SERVICE` is not
granted implicitly; a service host that needs it must change the deployment
ACL explicitly and re-run the test contract.

## Evidence

`tests/smoke/web_auth_acl_windows.ps1` runs on the Windows CI NTFS runner and:

- starts the real `web_auth.exe` with a temporary data directory;
- pre-creates the directory with an inherited `Users` ACE and verifies the
  server replaces it with a protected DACL;
- rewrites an existing empty `users.tsv` and `sessions.tsv` after granting
  them permissive `Users` ACEs, then verifies the rewrite removes those ACEs;
- dumps `icacls` output and checks every allow ACE is the process user,
  `LOCAL SYSTEM`, or `BUILTIN\Administrators` with no inherited ACE;
- asserts no `.tmp-*` file remains;
- creates a second standard local user and runs a read probe; the probe must
  read a control file but receive access denied for both private files.

The workflow step is `Web auth private DACL smoke` in
`.github/workflows/windows.yml`; raw `icacls` dumps, server stdout/stderr, and
the probe result are uploaded with the Windows Web evidence artifact.

## Boundary

This is real Windows NTFS runtime evidence, not a GUI smoke. It does not
exercise an installer-managed service account, a domain-joined ACL model, or
NTFS encryption. The Web store remains single-process: there is no
cross-process file lock or distributed session coordination.
