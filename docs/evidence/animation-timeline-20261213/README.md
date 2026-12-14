# Animation timeline verification (2026-12-13)

Baseline: `f3eb4d38bdbff57bc9cedff0977dfa8d2d98e994`.

Toolchain: pinned Nax `weekly.2026.50`,
`f19737caacc3a7aa270a74ae79ff0cd67fe79bce`, `nax v0.7.4 - release build
2026-12-12`.

This is shared-core verification plus HTML serialization. It does not claim a
real-window animation recording; the native 16 ms present loop and platform
motion preference integration were already covered by existing GUI smoke
suites.

## Commands

```sh
export NAX_ROOT=/home/chuang/Code/NaxUI/.toolchain/nax-src
bash scripts/test-nax.sh tests/visuals/visuals.n
bash scripts/test-nax.sh tests/tests.n
```

## Results

- `tests/visuals/visuals.n`: `All 15 tests passed.` (15/15), exit 0.
- `tests/tests.n`: `All 88 tests passed.` (88/88), exit 0.
- New timeline test covers delay, finite repeat, alternate/reverse direction,
  pause freezing and no frame activity, resume start-time shift, cancel to
  target, color pause/cancel, and reduced-motion final values.
- New HTML test asserts CSS delay/count/direction and paused play state.
- Raw stdout is in `visuals.log` and `tests.log`.
