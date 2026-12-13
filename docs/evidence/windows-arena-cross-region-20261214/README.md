# Windows arena cross-region runtime evidence

Date: 2026-12-14. Runtime: Windows PE under Wine 9.0 on Linux x86_64.
This is Windows-runtime allocator evidence, not native-Windows GUI evidence.

## Toolchain

- Nax pin: `weekly.2026.50`
- Nax commit: `f19737caacc3a7aa270a74ae79ff0cd67fe79bce`
- Tarball SHA-256: `ace4a973c21c4da4aa7fb7936f172cc9c17a7dd61217d46ba24436683aa01568`
- Compiler: `nax v0.7.4 - release build 2026-12-13`
- Compiler SHA-256: `a449b35841f68a79640e2101f3bc12d67f98eaf01269cbf69792f0fd9fe7c5cb`
- Patched runtime archive SHA-256: `ef6075efaf8d87327f8274a84298872c74b9e0859033d52ade0e72d9c93b9be0`
- Wine: `/usr/lib/wine/wine64`, `WINEPREFIX=/tmp/wine64`

The runtime patch is `scripts/patches/nax-windows-arena-cross-region.patch`; the
PowerShell bootstrap applies the equivalent source edit so native Windows CI
does not depend on `patch.exe`.

## Root cause

`mheap_alloc_span()` can return a page run that crosses two adjacent 64 MB
arena reservations. A 11,010,048-byte span beginning at `0x000000C003E52000`
crossed the `0x000000C004000000` boundary. The committed prefix was only
1,761,280 bytes; the rest was still reserved.

Windows does not accept one `VirtualAlloc(..., MEM_COMMIT, ...)` or
`VirtualFree(..., MEM_DECOMMIT)` call across separate allocation regions. The
first commit returned `0x0000000000000000` with `ERROR_INVALID_ADDRESS (487)`.
The later GC path wrote into the uncommitted tail and faulted in
`memmove`/`memset` with `c0000005`.

The fix walks the requested range in `VirtualQuery` regions and commits or
decommits each region separately. This preserves the existing Linux/macOS
runtime behavior. Failure is explicit through `fprintf` plus `abort()` instead
of relying on release-build assertions.

`failure-before-fix.txt` preserves the failing `used`/`commit-fail` lines from
the diagnostic build. `pr95-*` and `pr93-*` are the complete post-fix Nax
stdout logs with CRLF line endings preserved.

## Commands

PR93 (`/work/naxui-pr93`, detached `cc0f0b4`):

```sh
WINEPREFIX=/tmp/wine64 WINEDEBUG=-all \
  /usr/lib/wine/wine64 /work/nax-src-win2/build-win-zig/nax.exe \
  test tests/tests.n > /work/pr93-fixed1.out 2>&1
```

PR95 exact head (`/work/naxui-pr95-exact`, detached `41de839`):

```sh
WINEPREFIX=/tmp/wine64 WINEDEBUG=-all \
  /usr/lib/wine/wine64 /work/nax-src-win2/build-win-zig/nax.exe \
  test tests/tests.n > /work/pr95-exact-fixed.out 2>&1
```

PR95 scoped worktree (`/work/naxui-pr95-perf`, `d609150`):

```sh
WINEPREFIX=/tmp/wine64 WINEDEBUG=-all \
  /usr/lib/wine/wine64 /work/nax-src-win2/build-win-zig/nax.exe \
  test tests/tests.n > /work/pr95-fixed1.out 2>&1
```

## Results

- PR93 `cc0f0b4`: `All 88 tests passed.`, shell exit `0`.
- PR95 exact `41de839`: `All 99 tests passed.`, shell exit `0`.
- PR95 `d609150`: `All 99 tests passed.`, shell exit `0`.

Nax exits `0` even when an assertion fails, so the acceptance signal used here
is the final `All N tests passed.` line, not the shell status alone.

Log hashes:

- `pr93-tests-cc0f0b4.out`: `c9506cb28d7046e51e618d94bbc11bba79a2fa75021b95fab5ec6907b4249e23`
- `pr95-tests-41de839.out`: `f24dc60c6eeb8ef7d63067a8b5c9e6b2f6b205b19003a4c4f330806b1af01b23`
- `pr95-tests-d609150.out`: `0b67df849efccc7c60f7faf9c0972fdb44d434210e3a25b2df52375ac3a33eb9`
- `failure-before-fix.txt`: `f3e855c6b7ec128134c08801fe6fceebd281c7ed5cc9ba1426f0d2991cbd03a7`
