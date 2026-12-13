# Layout depth guard evidence (2026-12-14)

Base: `main` / `df9b28d801f850733146e0a4037ba57ead542b12`.

Toolchain: pinned Nax `weekly.2026.50`,
commit `f19737caacc3a7aa270a74ae79ff0cd67fe79bce`,
`nax v0.7.4 - release build`; tarball SHA-256
`ace4a973c21c4da4aa7fb7936f172cc9c17a7dd61217d46ba24436683aa01568`.

Host: Ubuntu 24.04, Linux x86_64, kernel `6.8.0-147-generic`.

## What changed

`core/layout.n` now enforces `LAYOUT_MAX_DEPTH = 20` independently for the
measure and arrange recursion. The limit is calibrated from the existing real
arm64 measurements in
`docs/evidence/layout-measure-stack-safety-20261213/README.md`, which record a
pass at depth 22 and a real `SIGSEGV` at depth 23/24 with a worst path of about
102,032 bytes per level. Depth 20 leaves runtime headroom instead of relying on
the measured boundary.

When the limit is reached, layout stops before another recursive frame is
entered, marks the failure, returns an empty box, and does not cache the
partial measurement or arrangement. Callers and tests can query
`layout_depth_exceeded()`; the limit is available as `layout_max_depth()`.
Normal trees within the limit are unchanged, and the next layout resets the
status.

## Commands and results

```sh
export NAX_ROOT=/home/chuang/Code/NaxUI/.toolchain/nax-src
bash scripts/test-nax.sh tests/tests.n
bash scripts/test-nax.sh \
  tests/layout_primitives/layout_primitives.n \
  tests/overlays/overlays.n \
  tests/markdown/markdown.n
```

- `tests/tests.n`: **All 89 tests passed**, including
  `layout depth guard fails closed before stack exhaustion`.
- `tests/layout_primitives/layout_primitives.n`: **All 21 tests passed**.
- `tests/overlays/overlays.n`: **All 20 tests passed**.
- `tests/markdown/markdown.n`: **All 14 tests passed**.

Raw logs:

- [`tests-final.log`](tests-final.log)
- [`targeted.log`](targeted.log)

## Scope and residual

These are Linux x86_64 shared-core tests. They are not Linux GUI runtime
evidence, and they do not claim a new macOS arm64 runtime run. The arm64 basis
is the existing recorded frame measurement and depth bisect; the remaining
verification gap is to rerun this regression on a real macOS arm64 host before
declaring the platform matrix closed.
