# Layout depth guard evidence (2026-12-14)

Base: `main` / `7e6384c` (including #101, #105, #107), plus the deep-frame
reduction from `f9c47ee` and the macOS arm64 stack calibration below.

Toolchain: pinned Nax `weekly.2026.50`,
commit `f19737caacc3a7aa270a74ae79ff0cd67fe79bce`,
`nax v0.7.4 - release build`; tarball SHA-256
`ace4a973c21c4da4aa7fb7936f172cc9c17a7dd61217d46ba24436683aa01568`.

Linux host: Ubuntu 24.04, Linux x86_64, kernel `6.8.0-147-generic`.
macOS host: Apple M4 Mac mini, macOS 26.3 build `25D125`, arm64 Aqua,
`ulimit -s` 8176 KiB.

## What changed

`core/layout.n` enforces `LAYOUT_MAX_DEPTH = 40` independently for the measure
and arrange recursion. The limit is exposed through `layout_max_depth()`, and
failure through `layout_depth_exceeded()`. When the limit is reached, layout
stops before entering another recursive frame, marks the failure, returns an
empty box, and does not cache the partial measurement or arrangement. Normal
trees within the limit are unchanged, and the next layout resets the status.

The earlier recursive measure and arrange paths were reduced substantially:
measure uses pointer receivers and reads padding without a full `node_t`
temporary, and arrange uses pointer receivers with a small column/card fast
path. The `tests/tests.n` regression covers column, row, and grid guard
boundaries at `layout_max_depth()`.

An intermediate 48-level candidate was superseded by this 40-level limit after
the runtime calibration below.

## macOS runtime calibration

The initial 64-level guard was based on static frame arithmetic and did not
hold on a real macOS arm64 test binary. At exact head `5e365a7`, the unmodified
macOS test run passed the 48-deep tracked-layout test, then crashed while
constructing the 64-level guard fixture:

- `Test [56/90] tracked layout rehashes ancestors in a deep tree ... OK`
- `Test [57/90] layout depth guard fails closed before stack exhaustion ...`
- `Segmentation fault: 11` / `nax test exited 139`

Changing only `LAYOUT_MAX_DEPTH` in a disposable macOS copy produced this
runtime bisect:

| guard depth | result |
|---:|---|
| 32 | exit 0, tracked deep-tree test rejected by the guard; no SIGSEGV |
| 40 | same logical rejection; no SIGSEGV |
| 48 | same logical rejection; no SIGSEGV |
| 55 | exit 0, **All 90 tests passed**, no SIGSEGV |
| 56 | exit 139, SIGSEGV in `arrange_column`; guard fixture did not complete |
| 60 | exit 139, SIGSEGV in measure recursion |
| 64 | exit 139, SIGSEGV in measure recursion; faulting `sp` 12,384 B below the stack base |

The highest fully passing tested guard was 55; the first crashing tested guard
was 56. The final branch adds a heavier row/grid dispatch path, so the shared
limit is set to 40 rather than the column-only 55/56 boundary. This leaves a
conservative stack margin for row, grid, and the test harness while still
allowing very deep UI trees. The 64-level claim is withdrawn.

Mac Bot's raw evidence is under
`/Users/zc/.orca/bots/mac-bot/evidence/pr108-depth-bisect-5e365a7-20261214/`
(`SUMMARY.txt`, `SHA256SUMS`, `unmodified/`, `ladder/`, `bisect/`) and the
crash reports are in that directory. This is a real native macOS arm64 test
binary run on an Aqua host, not a static-only or Linux shared-core result.

The macOS CI failures are retained in
[`macos-ci-64-depth-failure.txt`](macos-ci-64-depth-failure.txt) for the
`5e365a7` run and
[`macos-ci-68897af-64-depth-failure.txt`](macos-ci-68897af-64-depth-failure.txt)
for the later `68897af` run. Both failed at the old 64-level fixture; neither
is a failure of the final 40-level guard.

## Arrange frame budget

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
`880 + 3,760 + 8,672 + 8,704 + 53,728 = 75,744 B/level`. The row/grid path
adds the dispatch-other frame and the row/grid body; its static prologue sum
is 87,760 B/level. The guard calibration budget used the more conservative
93,504 B/level from the depth-budget measurement.

At 40 levels those budgets are about 2.89 MiB for columns and 3.57 MiB for
row/grid, below the measured macOS 55-column pass budget of about 3.96 MiB.
The numbers are static frame measurements plus a real macOS runtime limit;
the final macOS CI run remains the gate.

## Commands and results

```sh
export NAX_ROOT=/home/chuang/Code/NaxUI/.toolchain/nax-src
./scripts/test-nax.sh tests/tests.n
./scripts/test-nax.sh \
  tests/layout_primitives/layout_primitives.n \
  tests/overlays/overlays.n \
  tests/rtl_transform/rtl_transform.n \
  tests/tooltip/tooltip.n \
  tests/markdown/markdown.n \
  tests/controls_wave1/controls_wave1.n
```

Final Linux rerun for this branch:

- `tests/tests.n`: **All 91 tests passed**, including
  `Test [56/91] tracked layout rehashes ancestors in a deep tree`,
  `Test [57/91] layout depth guard fails closed before stack exhaustion`, and
  `Test [58/91] layout depth guard covers row and grid recursion`.
- `layout_primitives`: **All 21 tests passed**.
- `overlays`: **All 20 tests passed**.
- `rtl_transform`: **All 13 tests passed**.
- `tooltip`: **All 10 tests passed**.
- `markdown`: **All 14 tests passed**.
- `controls_wave1`: **All 13 tests passed**.

Every suite printed `All N tests passed.` and exited 0 with empty stderr.

Raw logs:

- [`tests-final-iterative.log`](tests-final-iterative.log)
- [`tests-final.log`](tests-final.log)
- [`tests-final-arrange-fastpath.log`](tests-final-arrange-fastpath.log)
- [`tests-depth48-tests.n.log`](tests-depth48-tests.n.log)
- [`tests-depth48-other-suites.log`](tests-depth48-other-suites.log)
- [`targeted.log`](targeted.log)
- `/tmp/pr108-depth40-tests.log` and `/tmp/pr108-depth40-suites.log` on this
  Linux host

The `tests-depth48-*` logs are the earlier candidate run and are retained only
as historical evidence; the final limit and regression are the 40-level ones
documented above.

## Scope and residual

The Linux results are shared-core execution evidence. The macOS section is the
native runtime calibration for the fail-closed boundary; it does not claim a
new macOS GUI smoke. The remaining verification is the final macOS CI and
real Aqua pass on the exact branch head.
