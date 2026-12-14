#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BIN="${NAXUI_SCOPE_SMOKE_BIN:-$ROOT/build-linux/layout-scope-probe}"
TITLE="${NAXUI_SCOPE_SMOKE_TITLE:-NaxUI Layout Scope Probe}"

if ! command -v xvfb-run >/dev/null 2>&1; then
    echo "error: xvfb-run is required for the layout scope smoke" >&2
    exit 2
fi
if ! command -v xdotool >/dev/null 2>&1; then
    echo "error: xdotool is required for the layout scope smoke" >&2
    exit 2
fi

if [[ -z "${DISPLAY:-}" ]]; then
    exec xvfb-run -a -s "-screen 0 900x700x24" "$0" "$@"
fi

if [[ ! -x "$BIN" ]]; then
    NAXUI_BUILD_SUPPORT_BINARIES=0 "$ROOT/scripts/build-native.sh" \
        "$ROOT/examples/layout_scope_probe/layout_scope_probe.n" "$BIN"
fi

TMPDIR_SMOKE="$(mktemp -d "${TMPDIR:-/tmp}/naxui-layout-scope.XXXXXX")"
APP_PID=""

cleanup() {
    if [[ -n "$APP_PID" ]]; then
        kill "$APP_PID" 2>/dev/null || true
        wait "$APP_PID" 2>/dev/null || true
    fi
    rm -rf "$TMPDIR_SMOKE"
}
trap cleanup EXIT

gcc -O2 -Wall -Wextra -o "$TMPDIR_SMOKE/x11_ctl" \
    "$ROOT/tests/smoke/x11_ctl.c" -lX11

"$BIN" >"$TMPDIR_SMOKE/app.log" 2>"$TMPDIR_SMOKE/app.err" &
APP_PID=$!

WINDOW=""
deadline=$((SECONDS + 30))
while (( SECONDS < deadline )); do
    WINDOW="$(xdotool search --onlyvisible --name "$TITLE" 2>/dev/null | tail -1 || true)"
    if [[ -n "$WINDOW" ]]; then
        break
    fi
    sleep 0.1
done
if [[ -z "$WINDOW" ]]; then
    echo "error: native layout scope window did not appear" >&2
    cat "$TMPDIR_SMOKE/app.log" >&2
    cat "$TMPDIR_SMOKE/app.err" >&2
    exit 1
fi

xdotool windowfocus --sync "$WINDOW"
sleep 0.3
xdotool key Tab
sleep 0.3
xdotool key Return
sleep 0.8
xdotool key Page_Down
sleep 0.4
xdotool windowsize "$WINDOW" 560 680
sleep 0.6
xdotool key Page_Down
sleep 0.4

"$TMPDIR_SMOKE/x11_ctl" close "$TITLE"
wait "$APP_PID"
APP_PID=""

line="$(grep -F '[layout-scope-probe]' "$TMPDIR_SMOKE/app.log" | tail -1 || true)"
if [[ -z "$line" ]]; then
    echo "error: layout scope probe did not print final stats" >&2
    cat "$TMPDIR_SMOKE/app.log" >&2
    cat "$TMPDIR_SMOKE/app.err" >&2
    exit 1
fi

field() {
    local name="$1"
    sed -n "s/.*${name}=\\([0-9][0-9]*\\).*/\\1/p" <<<"$line"
}

full_walks="$(field full_walks)"
incremental_walks="$(field incremental_walks)"
full_nodes="$(field full_nodes)"
incremental_nodes="$(field incremental_nodes)"
fallbacks="$(field fallbacks)"
dirty_paths="$(field dirty_paths)"

if [[ -z "$full_walks" || "$full_walks" -lt 1 ]]; then
    echo "error: expected at least one full fingerprint walk: $line" >&2
    exit 1
fi
if [[ -z "$incremental_walks" || "$incremental_walks" -lt 1 ]]; then
    echo "error: scoped signal did not take the incremental path: $line" >&2
    exit 1
fi
if [[ -z "$incremental_nodes" || -z "$full_nodes" || "$incremental_nodes" -ge "$full_nodes" ]]; then
    echo "error: incremental rehash did not stay smaller than the full tree: $line" >&2
    exit 1
fi
if [[ -z "$fallbacks" || "$fallbacks" -ne 0 ]]; then
    echo "error: scoped layout unexpectedly fell back: $line" >&2
    exit 1
fi
if [[ -z "$dirty_paths" || "$dirty_paths" -ne 1 ]]; then
    echo "error: expected exactly one dirty path: $line" >&2
    exit 1
fi

printf '%s\n' "$line"
echo "layout-scope-linux-smoke PASS"
