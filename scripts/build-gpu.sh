#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
NAX_ROOT="${NAX_ROOT:-$ROOT/../nax-src}"
NAX_BIN="${NAX_BIN:-$NAX_ROOT/build/nax}"
SOURCE="${1:-$ROOT/examples/gpu_snapshot/gpu_snapshot.n}"
OUTPUT="${2:-$ROOT/gpu_snapshot}"

mkdir -p "$ROOT/gpu/lib"
gcc -O2 -fPIC -c "$ROOT/gpu/shim.c" -o "$ROOT/gpu/shim.o"
gcc -O2 -fPIC -c "$ROOT/native/text.c" -o "$ROOT/gpu/text.o"
ar rcs "$ROOT/gpu/lib/libnaxui_gpu.a" "$ROOT/gpu/shim.o" "$ROOT/gpu/text.o"

cd "$ROOT"
NAX_ROOT="$NAX_ROOT" "$NAX_BIN" build "$SOURCE" -o "$OUTPUT" \
  --ld /usr/bin/ld \
  --ldflags "-lc -ldl -lm /usr/lib/x86_64-linux-gnu/libcairo.so.2 $ROOT/gpu/lib/libnaxui_gpu.a -dynamic-linker /lib64/ld-linux-x86-64.so.2"
