# Image Cache Reference-Count Evidence (2026-12-13)

## Identity

- Repository: `wzzc-dev/naxui`
- Branch: `wzzc-dev/naxui-resource-lifecycle`
- Base commit: `f3eb4d38bdbff57bc9cedff0977dfa8d2d98e994` (`main`)
- Toolchain: pinned Nax `weekly.2026.50`, commit
  `f19737caacc3a7aa270a74ae79ff0cd67fe79bce`, platform `linux-amd64`,
  tarball SHA-256 `ace4a973c21c4da4aa7fb7936f172cc9c17a7dd61217d46ba24436683aa01568`,
  `nax v0.7.4 - release build 2026-12-12`
- Host: Linux x86_64, real shell; no GUI session was used for these checks.

## Implementation Under Test

- `native/image.c` / `native/image.h`: path-image cache entries are now stable
  heap handles with a reference count. The bounded LRU (8 entries, 64 MiB RGBA
  default) skips pinned entries when trimming, so a retained image cannot be
  freed by a later decode.
- `naxui_image_retain()` pins a cache-owned image. `naxui_image_release()`
  releases transient pixels or balances the retention; plain borrowed images
  remain a no-op release.
- `naxui_image_cache_clear()` and lowered limits detach pinned entries as
  retired-but-live. Their pixels stay valid until the final release, when the
  entry is freed.
- If every cache slot is pinned, a new decode exceeds the cache policy and is
  returned as caller-owned transient pixels instead of evicting live data.
- `naxui_image_cache_stats()` now reports `pinned_entries`,
  `retired_entries`, and `retired_bytes` in addition to the existing counters.

## Commands and Results

### ASan/UBSan lifecycle and fuzz

```sh
NAXUI_SANITIZER_BUILD_DIR=/tmp/naxui-resource-build-full \
  ./scripts/test-sanitizers.sh 20000
```

Exit status: `0`.

- Fuzz: `iterations=20000 decoded=245`
- `image-cache-smoke: all checks passed`, including first decode/miss, cache
  hit, LRU ordering, entry/byte eviction, over-budget transient decode,
  disabled cache, failed decode without mutation, limit clamping, retain,
  pinned-LRU skip, clear-to-retired, final release, and pinned-saturation
  transient fallback.
- Diagnostics, crash-report, and transform smokes passed.
- Raw log: [`sanitizers.log`](sanitizers.log)

### Pinned Nax shared-core suites

```sh
export NAX_ROOT=/home/chuang/Code/NaxUI/.toolchain/nax-src
bash scripts/test-nax.sh tests/tests.n tests/visuals/visuals.n
```

Exit status: `0`.

- `tests/tests.n`: **88/88 passed**
- `tests/visuals/visuals.n`: **12/12 passed**
- Raw log: [`nax-tests.log`](nax-tests.log)

### Native Cairo image snapshot

```sh
export NAX_ROOT=/home/chuang/Code/NaxUI/.toolchain/nax-src
NAXUI_BUILD_SUPPORT_BINARIES=0 \
  bash scripts/build-native.sh examples/visuals/visuals.n \
  /tmp/naxui-visuals-refcount
/tmp/naxui-visuals-refcount --snapshot /tmp/naxui-visuals-refcount.png \
  --theme dark --time 1350
```

Exit status: `0` for build and run.

- Build log: [`native-build.log`](native-build.log)
- Run log: [`native-cairo-visuals.log`](native-cairo-visuals.log)
- Snapshot: [`native-cairo-visuals.png`](native-cairo-visuals.png),
  `PNG image data, 720 x 840, 8-bit/color RGB, non-interlaced`, 55,616 bytes.
- This exercises the native Cairo consumer for `examples/visuals`, including
  the PNG image fixture, after the cache refactor.

## Boundary

These are Linux x86_64 native-C/shared-core and sanitizer checks. They do not
claim real Linux GUI, AT-SPI, Orca, macOS Aqua, or Windows interactive
evidence. The path cache remains single-threaded and process-wide;
asynchronous loading, cross-window ownership, and prefetch policy remain
future work. macOS ImageIO and per-window GL texture caches are still
separate.
