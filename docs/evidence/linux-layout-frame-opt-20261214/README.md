# Deep layout frame reduction (Linux verification)

Date: 2026-12-14
Base: `main` / `7e6384c` (including #101, #105, #107)

## Change

Recursive measure calls now pass `node_t` by pointer. The `measure` hot path
reads padding through a pointer receiver and computes aspect geometry directly
from `self.style`, so the compiler no longer materialises a full `node_t`
temporary in every recursive frame. `padding`/`margins` keep value-receiver
wrappers for source compatibility.

The tracked-layout deep-tree test depth increased from 16 to 38 wrappers, a
40-node deepest path including the base column and leaf. The separate depth
guard in `core/layout.n` is set to 40, so the fixture lands exactly at the
measured-safe boundary while still exercising a substantially deeper tree
than the previous 16-level limit. A separate regression covers column, row,
and grid boundaries at `layout_max_depth()`.

## Toolchain

- Nax `weekly.2026.50`
- commit `f19737caacc3a7aa270a74ae79ff0cd67fe79bce`
- tarball SHA-256 `ace4a973c21c4da4aa7fb7936f172cc9c17a7dd61217d46ba24436683aa01568`
- Linux x86_64 host

## Commands

```sh
export NAX_ROOT=/home/chuang/Code/NaxUI/.toolchain/nax-src
./scripts/test-nax.sh \
  tests/tests.n \
  tests/layout_primitives/layout_primitives.n \
  tests/overlays/overlays.n \
  tests/rtl_transform/rtl_transform.n \
  tests/tooltip/tooltip.n \
  tests/markdown/markdown.n \
  tests/controls_wave1/controls_wave1.n
```

The suites were run serially. The pinned runner exits 0 even when an assertion
fails, so the `All N tests passed.` summary and every `OK` line were inspected.

## Linux results

| Suite | Result |
|---|---:|
| `tests/tests.n` | 91/91 passed |
| `tests/layout_primitives/layout_primitives.n` | 21/21 passed |
| `tests/overlays/overlays.n` | 20/20 passed |
| `tests/rtl_transform/rtl_transform.n` | 13/13 passed |
| `tests/tooltip/tooltip.n` | 10/10 passed |
| `tests/markdown/markdown.n` | 14/14 passed |
| `tests/controls_wave1/controls_wave1.n` | 13/13 passed |

The deep-tree test is
`Test [56/91] tracked layout rehashes ancestors in a deep tree ... OK`.
The row/grid boundary test is
`Test [58/91] layout depth guard covers row and grid recursion ... OK`.
All runs had empty stderr and shell exit status 0.

Raw local logs:
`/tmp/pr108-depth40-tests.log` and `/tmp/pr108-depth40-suites.log`.

## arm64 frame measurement

```sh
$NAX_ROOT/build/nax build --archive --target darwin_arm64 \
  -o /tmp/naxui-frame-opt-obj tests/tests.n
ar x /tmp/libmain.a <core object>
```

Frames were decoded from the Mach-O arm64 object prologue (`movz x16` followed
by `sub sp, sp, x16`, or a direct `sub sp, sp, #imm`).

| Function | Before | After |
|---|---:|---:|
| `node_t.measure` | 38,832 B | 0 B |
| `node_t.measure_text_content` | 28,368 B | 28,368 B |
| `node_t.measure_flow_column_content` | 62,128 B | 31,088 B |
| `node_t.measure_flow_row_content` | 42,672 B | 42,672 B |
| `node_t.measure_flow_stack_content` | 42,864 B | 42,864 B |
| `node_t.measure_table_content` | 62,368 B | 62,368 B |

For the common nested-column path, recursive frame cost drops from
`38,832 + 62,128 = 100,960 B` to `0 + 31,088 = 31,088 B` per level
(69.2% lower).

This is static arm64 object evidence, not a macOS GUI runtime claim. Real
macOS/Aqua runtime validation is requested separately from the macOS runner.
The macOS worker already showed a 48-deep pass and a 64-level SIGSEGV, and the
final guard is fixed at 40 with row/grid coverage; Linux shared-core evidence
alone does not close the runtime gate.
