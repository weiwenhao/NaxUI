# Layout depth guard evidence (2026-12-14)

Base: `main` / `30d9ae2` (including #101, #107), plus the deep-frame
reduction from `f9c47ee`.

Toolchain: pinned Nax `weekly.2026.50`,
commit `f19737caacc3a7aa270a74ae79ff0cd67fe79bce`,
`nax v0.7.4 - release build`; tarball SHA-256
`ace4a973c21c4da4aa7fb7936f172cc9c17a7dd61217d46ba24436683aa01568`.

Host: Ubuntu 24.04, Linux x86_64, kernel `6.8.0-147-generic`.

## What changed

`core/layout.n` now enforces `LAYOUT_MAX_DEPTH = 64` independently for the
measure and arrange recursion. The earlier guard calibration used
`docs/evidence/layout-measure-stack-safety-20261213/README.md`, which records a
pass at depth 22 and a real `SIGSEGV` at depth 23/24 with a worst path of about
102,032 bytes per level. That 20-level prototype was deliberately not shipped:
it would fail closed for ordinary deep layouts. This branch also applies the
deep-frame reduction in
`docs/evidence/linux-layout-frame-opt-20261214/README.md`, which lowers the
common nested-column recursive cost from about 100,960 B to 31,088 B per
level (69.2% lower). At 64 levels that is about 1.99 MiB of recursive frame
work, below the previously measured arm64 stack budget while leaving headroom
for the test harness and caller frames.

When the limit is reached, layout stops before another recursive frame is
entered, marks the failure, returns an empty box, and does not cache the
partial measurement or arrangement. Callers and tests can query
`layout_depth_exceeded()`; the limit is available as `layout_max_depth()`.
Normal trees within the limit are unchanged, and the next layout resets the
status.

## macOS CI regression and stack-safe fingerprint follow-up

The first macOS `tests and updater` run for head `e8e6f73` failed at
`Test [55/89] tracked layout rehashes ancestors in a deep tree` with
`Segmentation fault: 11` (job
[`151254512345`](https://github.com/wzzc-dev/naxui/actions/runs/49168775957/job/151254512345)).
The crash happened before the depth-guard test, so the measure/arrange guard
alone was not enough: `layout_fingerprint_full`, `layout_fingerprint_dirty`,
and `layout_subtree_hash` still recursed once per tree level and exhausted the
macOS worker stack at 48 levels.

The follow-up replaces those recursive walks with an explicit post-order stack
using parallel typed vectors (nodes, paths, child cursors, and hashes). The
structural-only path does not build path strings at all, which keeps the 20k
node root-cache benchmark in line with the previous recursive implementation.
The walk remains exact: full fingerprints still populate every path-table node,
dirty fingerprints still count incremental nodes, and the 48-deep tracked test
now completes before the 63/64-level guard assertions.

## Commands and results

```sh
export NAX_ROOT=/home/chuang/Code/NaxUI/.toolchain/nax-src
bash scripts/test-nax.sh tests/tests.n
bash scripts/test-nax.sh \
  tests/tests.n \
  tests/markdown/markdown.n \
  tests/controls_wave1/controls_wave1.n
bash scripts/test-nax.sh \
  tests/layout_primitives/layout_primitives.n \
  tests/overlays/overlays.n \
  tests/rtl_transform/rtl_transform.n \
  tests/tooltip/tooltip.n \
  tests/markdown/markdown.n
```

- `tests/tests.n` at the pre-#105 branch head: **All 89 tests passed**, including
  `layout depth guard fails closed before stack exhaustion` and the
  48-deep tracked-layout regression.
- `tests/layout_primitives/layout_primitives.n`: **All 21 tests passed**.
- `tests/overlays/overlays.n`: **All 20 tests passed**.
- `tests/rtl_transform/rtl_transform.n`: **All 13 tests passed**.
- `tests/tooltip/tooltip.n`: **All 10 tests passed**.
- `tests/markdown/markdown.n`: **All 14 tests passed**.
- Stack-safe fingerprint rerun after rebasing onto main with #105:
  `tests/tests.n` **All 90 tests passed** (including the 48-deep tracked
  test, the 63/64-level guard test, and the new widget descriptor contract),
  `tests/markdown/markdown.n` **All 14 tests passed**, and
  `tests/controls_wave1/controls_wave1.n` **All 13 tests passed**.
  The 20k-node layout benchmark measured `first_ms=741`, `repeat_ms=568`,
  `root_hits=20`, `root_misses=1`, `measure_calls=40001`,
  `arrange_calls=20001`.

Raw logs:

- [`tests-final-iterative.log`](tests-final-iterative.log)
- [`tests-final.log`](tests-final.log)
- [`targeted.log`](targeted.log)

## Scope and residual

These are Linux x86_64 shared-core tests. They are not Linux GUI runtime
evidence, and they do not claim a new macOS arm64 runtime run. The arm64 basis
is the existing recorded frame measurement and depth bisect plus the new
static arm64 object frame measurement. The remaining verification gap is to
rerun this combined regression on a real macOS arm64 host before declaring
the platform matrix closed.
