# Layout depth guard evidence (2026-12-14)

Base: `main` / `7e6384c` (including #101, #105, #107), plus the deep-frame
reduction from `f9c47ee`.

Toolchain: pinned Nax `weekly.2026.50`,
commit `f19737caacc3a7aa270a74ae79ff0cd67fe79bce`,
`nax v0.7.4 - release build`; tarball SHA-256
`ace4a973c21c4da4aa7fb7936f172cc9c17a7dd61217d46ba24436683aa01568`.

Host: Ubuntu 24.04, Linux x86_64, kernel `6.8.0-147-generic`.

## What changed

`core/layout.n` now enforces `LAYOUT_MAX_DEPTH = 48` independently for the
measure and arrange recursion. The earlier guard calibration used
`docs/evidence/layout-measure-stack-safety-20261213/README.md`, which records a
pass at depth 22 and a real `SIGSEGV` at depth 23/24 with a worst path of about
102,032 bytes per level. That 20-level prototype was deliberately not shipped:
it would fail closed for ordinary deep layouts. This branch also applies the
deep-frame reduction in
`docs/evidence/linux-layout-frame-opt-20261214/README.md`, which lowers the
common nested-column measure cost from about 100,960 B to 31,088 B per level
(69.2% lower), and converts the recursive arrange chain to pointer receivers.
Measure and arrange are separate passes, so their stack usage does not add
within one traversal.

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
dirty fingerprints still count incremental nodes, and the deep tracked fixture
now completes on the same macOS worker.

## macOS 64-level result

The same macOS CI run that validated the iterative fingerprint walk then
failed while constructing the 64-level guard fixture:

- `Test [56/90] tracked layout rehashes ancestors in a deep tree ... OK`
- `Test [57/90] layout depth guard fails closed before stack exhaustion ...`
- `Segmentation fault: 11` / `nax test exited 139`

The 48-deep tracked layout passed on the same worker, so 48 is a measured-safe
boundary and 64 is not. That fixture had 48 wrappers plus a base column and a
leaf (50 nodes along the deepest path); the current test derives its depth from
`layout_max_depth() - 2` so it lands at the 48-node guard boundary with 46
wrappers plus the base column and leaf. The earlier static frame arithmetic
assumed the 8,176 KiB macOS main-thread budget, but the CI test process is not
guaranteed to run with that budget. The guard is therefore fixed at 48 layers;
a caller that exceeds it now gets an empty box plus
`layout_depth_exceeded()` instead of a process crash.

## Arrange fast path and arm64 frame budget

The same macOS failure exposed a second stack cost. Although measure was
reduced, every nested column still paid the generic `arrange_dispatch` frame
(70,064 B before this follow-up) before entering `arrange_column`. This branch
adds a small column/card fast path in `arrange_dispatch` and moves the remaining
kind branches to `arrange_dispatch_other`. The fast path is entered before any
layout work, so deep column, row, and grid chains no longer reserve the generic
dispatch frame.

Generated arm64 object frames at the final branch change (pinned Nax
`weekly.2026.50`, `--target darwin_arm64`) are:

| Function | arm64 frame |
|---|---:|
| `node_t.arrange` | 880 B |
| `node_t.arrange_body` | 3,760 B |
| `node_t.arrange_impl` | 8,672 B |
| `node_t.arrange_dispatch` | 8,704 B |
| `node_t.arrange_dispatch_other` | 4,256 B |
| `node_t.arrange_column` | 53,728 B |
| `node_t.arrange_row` | 61,488 B |
| `node_t.arrange_row_wrap` | 47,408 B |
| `node_t.arrange_grid` | 61,376 B |
| `node_t.arrange_table` | 25,904 B |
| `node_t.arrange_modal` | 4,912 B |
| `node_t.arrange_popover` | 9,920 B |
| `node_t.arrange_overlay` | 21,792 B |

The common nested-column path is
`880 + 3,760 + 8,672 + 8,704 + 53,728 = 75,744 B/level`. The heaviest measured
recursive row/grid path is about `87,648 B/level`. At the 48-level guard this
is about 3.47 MiB for columns and 4.01 MiB for rows/grids. These numbers are
static arm64 object measurements, not a runtime claim; the real macOS worker
result above is why the limit is 48 rather than 64.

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
  test, the 48-level guard test, and the new widget descriptor contract),
  `tests/markdown/markdown.n` **All 14 tests passed**, and
  `tests/controls_wave1/controls_wave1.n` **All 13 tests passed**.
  The 20k-node layout benchmark measured `first_ms=741`, `repeat_ms=568`,
  `root_hits=20`, `root_misses=1`, `measure_calls=40001`,
  `arrange_calls=20001`.
- Arrange fast-path rerun after the final change:
  `tests/tests.n` **All 90 tests passed**; `layout_primitives` **All 21 tests
  passed**; `overlays` **All 20 tests passed**; `rtl_transform` **All 13 tests
  passed**; `tooltip` **All 10 tests passed**; `markdown` **All 14 tests
  passed**; `controls_wave1` **All 13 tests passed**. Every run exited 0 with
  empty stderr.
- Final 48-node guard rerun (this branch):
  `tests/tests.n` **90/90 passed**, including
  `Test [56/90] tracked layout rehashes ancestors in a deep tree` and
  `Test [57/90] layout depth guard fails closed before stack exhaustion`;
  `markdown` **14/14**, `controls_wave1` **13/13**, `layout_primitives`
  **21/21**, `overlays` **20/20**, `rtl_transform` **13/13**, and `tooltip`
  **10/10**. Every suite printed `All N tests passed.` and exited 0 with
  empty stderr. The deep-tree fixture now uses
  `ui.layout_max_depth() - 2` wrappers, putting the leaf exactly at the
  48-node guard boundary instead of constructing a 49-column tree that the
  guard intentionally rejects.

Raw logs:

- [`tests-final-iterative.log`](tests-final-iterative.log)
- [`tests-final.log`](tests-final.log)
- [`tests-final-arrange-fastpath.log`](tests-final-arrange-fastpath.log)
- [`tests-depth48-tests.n.log`](tests-depth48-tests.n.log)
- [`tests-depth48-other-suites.log`](tests-depth48-other-suites.log)
- [`macos-ci-64-depth-failure.txt`](macos-ci-64-depth-failure.txt)
- [`targeted.log`](targeted.log)

## Scope and residual

These are Linux x86_64 shared-core tests. They are not Linux GUI runtime
evidence, and they do not claim a new macOS arm64 runtime run. The arm64 basis
is the existing recorded frame measurement and depth bisect plus the new
static arm64 object frame measurement. The remaining verification gap is to
rerun this combined regression on a real macOS arm64 host before declaring
the platform matrix closed.
