# Paint hash epoch reuse — Linux x86_64

Date: 2026-12-13

Branch: `wzzc-dev/naxui-paint-hash-epoch`

Baseline: `main` at `04db92dc669d7995cbc47caf490445943405c66c`

## Toolchain

- Pinned Nax: `weekly.2026.50`
- Commit: `f19737caacc3a7aa270a74ae79ff0cd67fe79bce`
- Tarball SHA-256: `ace4a973c21c4da4aa7fb7936f172cc9c17a7dd61217d46ba24436683aa01568`
- `nax --version`: `nax v0.7.4 - release build 2026-12-12`
- Host: Linux x86_64

## Commands

Full shared-core suite:

```sh
bash scripts/test-nax.sh
```

Final core-suite rerun after removing redundant epoch increments:

```sh
bash scripts/test-nax.sh tests/tests.n
```

Native Linux build smoke:

```sh
NAXUI_BUILD_SUPPORT_BINARIES=0 ./scripts/build-native.sh \
  examples/native_counter/native_counter.n build-linux/native_counter
```

## Results

- Full 24-suite run: **330/330 passed**, exit 0.
- Final `tests/tests.n` rerun: **68/68 passed**, exit 0.
- New cache test: `paint hash cache reuses one layout epoch across repaints`
  asserts one hash miss, one same-epoch hit, then a new tree/epoch miss.
- 20k-node paint benchmark, final core rerun:
  `first_ms=478 repeat_ms=533 hits=20 misses=1 hash_hits=20 hash_misses=1
  commands_recorded=20000 commands_replayed=420000`.
- Native build completed; Xvfb run of `native_counter` exited only via the
  8-second timeout (`rc=124`) after printing the GTK3/GtkGLArea backend and
  writing `naxui-native.png`.

Raw logs:

- [`full-24-suite.log`](full-24-suite.log)
- [`tests-final.log`](tests-final.log)
- [`native-build.log`](native-build.log)
- [`native-xvfb-run.log`](native-xvfb-run.log)
- [`native-counter.png`](native-counter.png)

## Scope and limits

The hashed paint entry points are internal/test APIs. Callers must pass the
`layout_epoch()` value produced by the layout pass that owns the arranged tree.
The ordinary public paint entry points pass epoch `0` and retain the previous
full-tree hash behavior. Layout itself still computes a whole-tree fingerprint
once per layout; signal/path-level dirty invalidation remains future work.
