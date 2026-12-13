# Layout leaf-cache evidence (2026-12-13)

## What changed

`core/layout.n` now has a bounded 32,768-entry, four-way set-associative
cache for arranged leaf boxes in addition to the existing root, measurement
and 512-slot arranged-subtree caches. A leaf lookup keys the current path,
subtree fingerprint, arrange constraints, viewport, clip and layout revision.
The full-tree fingerprint remains the correctness gate, so an edited leaf or
changed context cannot reuse a stale box.

The cache is deliberately leaf-only: internal arranged boxes embed their whole
descendant tree, so caching every internal subtree would duplicate most of the
layout result. This keeps the bounded cache compact while covering the common
list-heavy single-item edit path.

## Verification

- Source commit tested: `e96961749da39e4cc20488e6061873f240d4d2fb`
- Tested tree: `5df4f1c7d3e5bf4756cc26ffa91bef161e614490`
- Toolchain: pinned Nax `weekly.2026.50`, commit
  `f19737caacc3a7aa270a74ae79ff0cd67fe79bce`; `nax v0.7.4 - release build
  2026-12-12`; Linux x86_64
- `NAX_ROOT=/home/chuang/Code/NaxUI/.toolchain/nax-src`

```sh
NAX_ROOT=/home/chuang/Code/NaxUI/.toolchain/nax-src \
  bash scripts/test-nax.sh tests/tests.n
NAX_ROOT=/home/chuang/Code/NaxUI/.toolchain/nax-src \
  bash scripts/test-nax.sh tests/overlays/overlays.n
NAX_ROOT=/home/chuang/Code/NaxUI/.toolchain/nax-src \
  bash scripts/test-nax.sh tests/rtl_transform/rtl_transform.n
```

Results:

- `tests/tests.n`: `All 76 tests passed.` (76/76), exit 0; raw log
  [`nax-tests.log`](nax-tests.log).
- `tests/overlays/overlays.n`: `All 20 tests passed.` (20/20), exit 0; raw log
  [`overlays.log`](overlays.log).
- `tests/rtl_transform/rtl_transform.n`: `All 13 tests passed.` (13/13), exit 0;
  raw log [`rtl-transform.log`](rtl-transform.log).

Nax exits 0 even when an assertion fails, so the pass decision above is based
on the assertion output, not only the process status.

## Benchmarks

The 5,000-leaf single-edit regression first lays out 5,001 nodes, then edits
one leaf and lays out the new tree again:

```text
[layout-leaf-cache-benchmark] leaves=5000 first_arrange_calls=5001
single_edit_arrange_calls=5007 leaf_hits=4995 leaf_misses=5005
```

Only the root, the edited leaf and five bounded-cache collisions re-arrange;
4,995 unchanged leaves reuse their arranged boxes. The residual misses are
expected from the four-way set-associative capacity and are asserted with a
small bound rather than pretending the cache is collision-free.

The repeated-root and paint benchmarks in this run were:

```text
[layout-cache-benchmark] nodes=20000 first_ms=671 repeat_layouts=20
repeat_ms=501 root_hits=20 root_misses=1 measure_calls=40001
arrange_calls=20001
[paint-cache-benchmark] nodes=20000 first_ms=529 repeat_paints=20
repeat_ms=359 hits=20 misses=1 hash_hits=20 hash_misses=1
commands_recorded=20000 commands_replayed=420000
```

## Boundary

This is path-level reuse for unchanged leaves, not signal-level dependency
tracking. Every layout still builds the full-tree fingerprint, and
`signal.notify()` still invalidates the whole view. Signal-to-path dirty
tracking remains the next cache item; this change must not be cited as
selective signal invalidation.

The regression allows up to 11 extra arrange calls so it verifies the design
property without depending on a single hash layout. The raw run above is the
reproducible record for this host.
