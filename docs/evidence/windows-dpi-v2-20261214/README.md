# Windows per-monitor DPI awareness V2 evidence

Date: 2026-12-14 (Asia/Shanghai)

## Scope and result

This directory records host-side compile, deterministic DPI-math, core-test,
PowerShell-parse, and Windows link evidence for the Win32 per-monitor DPI V2
change. It does **not** record an interactive Windows runtime run.

What passed:

- `native/win32.c` strict x86_64 Windows COFF compilation with
  `-Wall -Wextra -Werror`.
- Deterministic DPI conversion/scale smoke on the Linux host.
- The same DPI smoke compiled as a Windows x86_64 PE console executable.
- `tests/tests.n`: `All 88 tests passed.`
- `native/portable.c` syntax check with `-Wall -Wextra -Werror`.
- PowerShell 7.4.6 parser checks for `scripts/build-native.ps1` and
  `tests/smoke/desktop_windows_smoke.ps1`.
- The Windows monitor probe linked to a PE32+ executable with the new
  `nu_monitor_dpi` and `nu_window_dpi` ABI declarations.
- `git diff --cached --check` after staging the change.

## Repository and toolchain identity

- Worktree: `/tmp/naxui-windows-dpi-v2`
- Branch: `wzzc-dev/naxui-win32-dpi-v2`
- Base commit: `eafb1452aaf9dbf52e451f13da306efae4350e76`
  (`origin/main` when the branch was created)
- `origin/main` advanced to `15e64be5165017b3ab99dbf0b5dd05f9c65f2957`
  with unrelated web mixed-key and Linux CI changes while this branch was
  being validated. This branch was not rebased before the evidence run.
- Host: `Linux 6.8.0-147-generic x86_64`
- Zig: `0.14.1`
- Nax compiler: `nax v0.7.4 - release build 2026-12-14`
- Nax source used for the Windows probe link:
  `/tmp/nax-src-patched`, because the checked-out
  `.toolchain/nax-src` did not contain
  `lib/windows_amd64/libruntime.a`. This is a host-only staging path.

The temporary `/tmp/winobjs` objects, `/tmp/winlibs` import libraries, and
`/tmp/monitor_probe_windows.exe` are not repository files.

## Validation matrix

| Check | Command | Result | Raw log |
| --- | --- | --- | --- |
| Strict Win32 COFF compile | `zig cc -target x86_64-windows-gnu -std=c11 -O2 -Wall -Wextra -Werror -c native/win32.c -o /tmp/win32-strict.obj` | RC 0; Intel amd64 COFF; 642 symbols | `win32-strict-compile.log` |
| Host DPI math smoke | `gcc -std=c11 -O2 -Wall -Wextra -Werror tests/smoke/win_dpi_smoke.c -o /tmp/win_dpi_smoke && /tmp/win_dpi_smoke` | RC 0; `win_dpi_smoke: all DPI math checks passed` | `win_dpi_smoke.log` |
| Windows DPI math PE build | `zig cc -target x86_64-windows-gnu -std=c11 -O2 -Wall -Wextra -Werror tests/smoke/win_dpi_smoke.c -o /tmp/win_dpi_smoke.exe` | RC 0; PE32+ console x86-64 | `win_dpi_smoke.log` |
| Core tests | `NAX_ROOT=/home/chuang/Code/NaxUI/.toolchain/nax-src ./scripts/test-nax.sh tests/tests.n` | RC 0; `All 88 tests passed.` | `tests-tests-n.log` |
| Portable syntax | `cc -std=c11 -Wall -Wextra -Werror -fsyntax-only native/portable.c` | RC 0 | `portable-syntax.log` |
| PowerShell parse | `pwsh -Command '[Parser]::ParseFile(...)'` for both changed `.ps1` files | Both `parse OK`; PowerShell 7.4.6 | `powershell-parse.log` |
| Windows probe link | Nax `windows_amd64` build with strict native objects and `/tmp/winlibs` | RC 0; PE32+; SHA-256 `6b5dfd6b6de5eca89e59ba9299840a7009309c45b72d8dede9f9d958116f5476` | `win32-probe-link.log` |
| Whitespace check | `git diff --cached --check` after staging | RC 0 | `diff-check.log` |

The probe-link log retains Nax verbose compilation output. The probe was
cross-linked on Linux; it was not executed.

## What the change covers

The Win32 path now:

- chooses DPI awareness with
  `SetProcessDpiAwarenessContext(PER_MONITOR_AWARE_V2)`, then
  `SetProcessDpiAwareness(PROCESS_PER_MONITOR_DPI_AWARE)`, then
  `SetProcessDPIAware()`;
- resolves `GetDpiForWindow`, `GetDpiForMonitor`,
  `AdjustWindowRectExForDpi`, and `EnableNonClientDpiScaling` dynamically so
  Windows 7 still starts;
- uses logical 96-DPI window/client dimensions while keeping DIB and D3D
  backing stores at physical size;
- applies `WM_DPICHANGED` suggested rectangles, refreshes the DPI, resizes the
  backing buffers, and emits a logical resize;
- converts physical client input to logical coordinates and logical IME/UIA
  rectangles to physical coordinates;
- exposes `nu_monitor_dpi` and `nu_window_dpi`, and asserts
  `scale_milli == round(dpi * 1000 / 96)` in the Windows desktop smoke.

## Evidence limits

There is no real Session 1 Windows desktop or Windows VM run for this branch.
The existing `docs/evidence/windows-vm-20261213/` logs predate these DPI V2
changes and do not validate:

- `WM_DPICHANGED` or `WM_DPICHANGED_BEFOREPARENT/AFTERPARENT`;
- exact `GetDpiForWindow`/`GetDpiForMonitor` values beyond 96 DPI;
- moving a window across mixed-DPI monitors;
- logical coordinate behavior for mouse, wheel, IME, UIA, or D3D backing
  resize on a physical Windows desktop;
- Win7 runtime behavior with a non-96 system DPI.

The host DPI smoke is pure integer math. The linked probe proves ABI and PE
linkage only, not interactive behavior. The Windows CI workflow is the next
place these files are actually executed.

A fresh rebase recheck also compiled `native/win32.c` with MinGW GCC under
`-Wall -Wextra -Werror` and ran the DPI math smoke under Wine. That caught and
removed one unused `POINT` left in `acc_hitTest`; the recheck is recorded in
`mingw-strict-recheck.log` (`rc=0`, `win_dpi_smoke: all DPI math checks passed`).
