#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
NAX_ROOT="${NAX_ROOT:-$ROOT/../nax-src}"
NAX_BIN="${NAX_BIN:-$NAX_ROOT/build/nax}"
SOURCE="${1:-$ROOT/examples/webview_demo/webview_demo.n}"
OUTPUT="${2:-$ROOT/webview_demo}"

mkdir -p "$ROOT/webview/lib"
gcc -O2 -fPIC -c "$ROOT/webview/shim.c" -o "$ROOT/webview/shim.o"
ar rcs "$ROOT/webview/lib/libnaxui_webview.a" "$ROOT/webview/shim.o"

cd "$ROOT"
NAX_ROOT="$NAX_ROOT" "$NAX_BIN" build "$SOURCE" -o "$OUTPUT" \
  --ld /usr/bin/ld \
  --ldflags "-lc -ldl $ROOT/webview/lib/libnaxui_webview.a -dynamic-linker /lib64/ld-linux-x86-64.so.2"
