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

- Core suite: exit 0, `All 72 tests passed.` The four new regressions cover
  aggregate pressure from twelve 3500-node roots, an oversized 33000-node
  root that still paints, exact collision replacement accounting, and reset.
- Full suite run: 24/24 suites, 334/334 tests passed.
- `git diff --check`: exit 0.

The budget is command-count based, not byte exact; text payload sizes are not
separately metered. This is retained-cache accounting, not a paint-performance
benchmark claim.
