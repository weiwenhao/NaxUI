# Native scoped-layout evidence (2026-12-13)

## What changed

`native/native.n` now drives every native window through the tracked layout
entry points. Each window owns a stable scope (`native:<id>`), so the first
layout fills the persistent subtree-hash table and later `signal_scoped()`
updates can replace only the dirty path and its ancestors. Unscoped state
changes still call `mark_view_changed()` and force a full fingerprint, so a
scoped snapshot cannot silently reuse stale data after a direct tree edit.

The implementation deliberately keeps `layout()` and the other public
non-tracked entry points unchanged. Only native window roots use tracked
layout; the opt-in core API remains available to embedders.

## Verification

- Source commit tested: `66386fc47705ea4729b784a8b3c3a8fdf37f5caf`
- Toolchain: pinned Nax `weekly.2026.50` at
  `f19737caacc3a7aa270a74ae79ff0cd67fe79bce`; the local compiler reports
  `Nax Programming Language Compiler v0.7.4`; Linux x86_64
- `NAX_ROOT=/home/chuang/Code/NaxUI/.toolchain/nax-src`
- UI runtime: Linux GTK3 + GtkGLArea under Xvfb (real native window and input)

```sh
NAX_ROOT=/home/chuang/Code/NaxUI/.toolchain/nax-src \
  ./scripts/test-nax.sh tests/tests.n
NAX_ROOT=/home/chuang/Code/NaxUI/.toolchain/nax-src \
  NAXUI_BUILD_SUPPORT_BINARIES=0 \
  ./scripts/build-native.sh examples/layout_scope_probe/layout_scope_probe.n \
    build-linux/layout-scope-probe
NAXUI_SCOPE_SMOKE_BIN=$PWD/build-linux/layout-scope-probe \
  ./tests/smoke/layout_scope_linux_smoke.sh
NAX_ROOT=/home/chuang/Code/NaxUI/.toolchain/nax-src \
  NAXUI_BUILD_SUPPORT_BINARIES=0 \
  ./scripts/build-native.sh examples/native_counter/native_counter.n \
    /tmp/naxui-native-counter-scoped
NAXUI_SMOKE_BIN=/tmp/naxui-native-counter-scoped \
  ./tests/smoke/native_smoke.sh
```

Results:

- `tests/tests.n`: `All 88 tests passed.` (88/88), exit 0; raw log
  [`core-tests.log`](core-tests.log).
- Layout-scope smoke: exit 0, final assertion:

  ```text
  [layout-scope-probe] full_walks=3 incremental_walks=1 full_nodes=3009 incremental_nodes=2 fallbacks=0 dirty_paths=1
  layout-scope-linux-smoke PASS
  ```

  Raw log [`layout-scope-smoke.log`](layout-scope-smoke.log).
- Native counter resize/expose smoke: exit 0; initial 480x620, resized
  560x360, non-empty framebuffer after expose; raw log
  [`native-smoke.log`](native-smoke.log).
- Builds: layout-scope probe and native counter both linked successfully; raw
  logs [`layout-scope-build.log`](layout-scope-build.log) and
  [`native-counter-build.log`](native-counter-build.log).

Nax can exit 0 after an assertion failure, so the pass decisions above use
the exact final assertion/summary lines, not only process status.

## Scope and limits

This is Linux Xvfb evidence for the native GTK3 backend. It proves the
real native window path takes the incremental layout branch after one scoped
signal mutation, not merely that the shared core unit test passes. It does not
claim macOS Aqua or Windows runtime coverage for this change; those remain
separate platform evidence items. The CI workflow runs the same Linux probe
and smoke on every pull request.
