# Paint command-budget cache evidence (2026-12-13)

Base: `main` at `d31d13a`. Branch:
`wzzc-dev/naxui-paint-command-budget`.

The paint display-list cache keeps its 128 direct-mapped slots but now also
enforces a fixed `PAINT_CACHE_COMMAND_BUDGET` of 32768 retained commands,
including nested deferred fallback lists. Insertion subtracts the replaced
slot's command count before testing the new list; oversized or
projected-over-budget lists are rejected without removing a resident hit, and
the rejected list is still replayed to the backend. `paint_cache_stats()`
exposes `cached_commands`, `command_budget`, `evicted_commands`,
`rejected_lists` and `rejected_commands`; reset clears all of them.

## Verification

```bash
NAX_ROOT=/home/chuang/Code/NaxUI/.toolchain/nax-src \
  bash scripts/test-nax.sh tests/tests.n
NAX_ROOT=/home/chuang/Code/NaxUI/.toolchain/nax-src \
  bash scripts/test-nax.sh
git diff --check
```

- Raw logs: [tests-72.log](tests-72.log) and
  [full-24-suite-334.log](full-24-suite-334.log).
- Core suite: exit 0, `All 72 tests passed.` in 2:17.67 wall clock, with a
  13,327,076 KB process peak RSS. The four new regressions cover aggregate
  pressure from twelve 3500-node roots, an oversized 33000-node root that is
  rejected from the cache but still paints, exact collision replacement
  accounting, and reset.
- Full suite: exit 0, 24/24 suites and 334/334 tests passed in 33:51.74 wall
  clock, with a 13,705,568 KB process peak RSS.
- `git diff --check`: exit 0.

## Oversized-root cost

The 33000-node regression was timed in isolation with a temporary test, then
removed from the suite. Its test runtime was 5,387 ms: 3,910 ms for tree
build/layout and 1,477 ms for the oversized paint that was rejected and
replayed. The process peak RSS was 8,623,232 KB; a same-import trivial control
peaked at 8,573,476 KB, leaving roughly 49 MB and 5.4 s attributable to the
test. The multi-GB process peak is dominated by the pinned Nax compiler
baseline, not by this test.

That overhead is a CI cost of exercising the rejection path at this scale, not
a production paint benchmark. Rejection still costs one full backend replay, so
the 33000-node case is intentionally a regression test rather than a
performance target.

The budget is command-count based, not byte exact; text payload sizes are not
separately metered. This is retained-cache accounting, not a paint-performance
benchmark claim.
