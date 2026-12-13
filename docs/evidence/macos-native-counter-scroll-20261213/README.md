# macOS native counter wheel-scroll fix (2026-12-13)

## Result

`tests/smoke/macos_smoke.sh` passes end to end in a real Aqua session on
Apple M4 / macOS 26.3 (25D125), arm64, with the Metal renderer:

```text
SUMMARY PASS
```

Exit code 0. Before the fix the same smoke exited 1 at
`wheel scroll did not move the tall window content`.

## Host / toolchain / revision

- Host: Apple M4, macOS 26.3 build 25D125, arm64, Aqua.
- Nax: `nax v0.7.4 - release build 2026-12-10`, pinned tree at
  `/Volumes/Data/Code/NaxUI/.toolchain/nax-src`.
- Branch: `wzzc-dev/naxui-macos-counter-scroll`, based on `origin/main`
  `afc22ad` (`Merge pull request #74 ...`).

## Root cause

This was not event loss, scroll-chain routing, or a missing repaint. The
native-counter fixture had become shorter than its viewport after the theme
metric change:

- root accessibility box before: `y=24 h=550`, last child bottom `554`;
- viewport height for a 620 px window: `620 - 48 = 572`;
- so `scroll_limit(root) = max(0, 550 - 572) = 0`.

The injected wheel event arrived (`SMOKE action=scroll ...`) and
`apply_scroll_chain` ran, but `apply_root_scroll_delta` applied `0` because
there was no overflow. The framebuffer hash stayed
`a12fe9ff2ddb259c`, exactly what the before log shows.

The same theme change also made two later smoke assertions stale:

- the click driver still searched for a blue primary button, but Astryx
  renders the primary button as a light surface;
- the native AX check required `child0 role=AXStaticText`, but headings are
  now exposed as `AXHeading`.

## Fix

1. `examples/native_counter/native_counter.n`: add a 320 px tall scrolling
   region so the fixture again has content taller than the viewport
   (`root h=882`, limit `310`).
2. `tests/smoke/macos_smoke.sh`: derive the `+1` and name-input click points
   from the live accessibility bounds instead of a hard-coded blue/white
   pixel classifier.
3. `tests/smoke/macos_smoke.sh`: accept `AXHeading` or `AXStaticText` for the
   first native accessibility child.

No scroll/event code changed, so wheel, trackpad and scrollbar paths keep
their existing behavior. Keyboard scrolling remains the same shared
`scroll_key_steps` path.

## Commands

Build:

```sh
NAX_ROOT=/Volumes/Data/Code/NaxUI/.toolchain/nax-src \
  NAXUI_BUILD_SHARED_BINARIES=0 \
  ./scripts/build-native-macos.sh \
  examples/native_counter/native_counter.n build-macos/native_counter
```

Run:

```sh
NAX_ROOT=/Volumes/Data/Code/NaxUI/.toolchain/nax-src \
  NAXUI_MACOS_ALLOW_SYNTHETIC_KEYS=1 \
  ./tests/smoke/macos_smoke.sh
```

## Observed pass points

- `initial` framebuffer `b213bef3905c51b9`, 480x620, Metal;
- wheel `-480`: framebuffer `eb67ea23b2af9161`;
- wheel `+480`: framebuffer back to `b213bef3905c51b9`;
- down arrow, End, PageUp, PageDown and Home all moved/restored content;
- click `+1` moved the model 12 -> 13;
- IME mark, caret move, cancel and commit all repainted and updated the model;
- System Events keyboard input passed;
- resize 480x620 -> 620x420 passed;
- close exited 0 and removed the Cocoa window;
- forced CoreGraphics fallback rendered and closed.

## Artifacts

- `run.stdout`, `run.stderr`: full passing run.
- `app.log`, `controls.txt`, `fallback.log`: raw driver evidence.
- `before-app.log`, `before-run.stdout`, `before-run.stderr`: failing run
  (unchanged framebuffer hash).
- `before-a11y-probe.log`: before-fix accessibility dump showing root
  `h=550`.
- `initial.png`, `after-scroll.png`, `after-click.png`,
  `after-ime-mark.png`, `after-ime-commit.png`, `after-keyboard.png`,
  `resized.png`, `fallback.png`: real window screenshots.
- `*.stats.txt`: screenshot dimensions, sampled colors and hashes.
- `host.txt`: host identity and revision.

## Not exercised here

Trackpad precise-delta input and the custom scrollbar are covered by their
own smokes, not by `macos_smoke.sh`. This fix does not touch that code.
