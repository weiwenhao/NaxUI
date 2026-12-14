# Native tracked relayout evidence (2026-12-14)

Base: `main` / `df9b28d801f850733146e0a4037ba57ead542b12`.
The code under test is commit `612268d`; the final PR head adds only this
evidence directory and the resize/scroll steps in the Linux smoke script, so
the native source is identical.

Toolchain: pinned Nax `weekly.2026.50`,
commit `f19737caacc3a7aa270a74ae79ff0cd67fe79bce`,
`nax v0.7.4 - release build`; tarball SHA-256
`ace4a973c21c4da4aa7fb7936f172cc9c17a7dd61217d46ba24436683aa01568`.

Host: Ubuntu 24.04, Linux x86_64, kernel `6.8.0-147-generic`.

## Why

PR #98 introduced tracked, scoped native layout but left three paths calling
the untracked layout entry point:

- `relayout_window`;
- root-scroll deltas from `apply_root_scroll_delta`;
- the `WM_SIZE` resize probe.

Those paths discarded the scoped fingerprint or bypassed tracked layout
entirely. This change routes all three through `layout_window_root` and keeps
scroll-only relayouts from bumping the unscoped view revision.

## Commands and results

```sh
export NAX_ROOT=/home/chuang/Code/NaxUI/.toolchain/nax-src
bash tests/smoke/layout_scope_linux_smoke.sh
bash scripts/test-nax.sh tests/tests.n
```

The Linux smoke builds `examples/layout_scope_probe/layout_scope_probe.n`,
launches it in `xvfb-run` with a real GTK/GtkGLArea window, and uses `xdotool`
to press Tab/Return, PageDown, resize the window from its initial size to
`560x680`, then press PageDown again. It closes the window through
`tests/smoke/x11_ctl.c` and requires the probe's final stats to satisfy:

```text
[layout-scope-probe] full_walks=3 incremental_walks=1 full_nodes=3009 incremental_nodes=2 fallbacks=0 dirty_paths=1
layout-scope-linux-smoke PASS
```

`tests/tests.n` passed 88/88:

```text
All 88 tests passed.
```

Raw logs:

- [`layout-scope-smoke.log`](layout-scope-smoke.log)
- [`tests.log`](tests.log)

## Scope

This is real Linux GUI runtime evidence for the GTK/X11 backend under Xvfb,
not a shared-core-only or static result. It does not claim macOS, Windows,
physical Wayland, or hardware multi-monitor coverage.
