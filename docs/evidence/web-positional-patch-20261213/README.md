# Web positional shape patch (2026-12-13)

## What changed

`web/html/html.n` now reconciles unkeyed child lists by position when their
shape changes. Overlapping children are patched in place; missing children are
inserted and trailing children are removed. A single incompatible child is
replaced instead of abandoning the whole patch, so `#naxui-root` and the
dynamic style element keep their identity.

This complements the existing keyed reconciler:

- both sides keyed: reuse/move/insert/delete by `data-key`;
- both sides unkeyed: positional patch, including count changes;
- duplicate keys or keyed/unkeyed mixed shapes: still fall back to
  `outerHTML`;
- missing root: still falls back.

`window.__naxuiPatchStats` additionally exposes `replaced` and `removed`
counts. `patched`/`fallback`/`lastMode` retain their previous meaning.

## Verification

Tested implementation commit: `b960e7e3c46bb60edf201ee3b987a49bf9d4dc55`
(tree `bda5d9b84f97c3933efaf4a2c269ebfb56064c2e`). Parent tree before this
change: `parent-tree.txt`.

Build command (five fixtures, pinned Nax `weekly.2026.50`):

```sh
NAX_ROOT=/home/chuang/Code/NaxUI/.toolchain/nax-src \
  bash scripts/build-web.sh <source> /tmp/naxui-web-pos-bins/<name>
```

Test command:

```sh
NAXUI_WEB_BIN_DIR=/tmp/naxui-web-pos-bins \
  ./node_modules/.bin/playwright test tests/web/e2e/web.spec.js \
    --project=chromium --reporter=list
```

- Chromium: **23 passed**, exit 0. Raw log: `web-chromium.txt`.
- Firefox: **22 passed, 1 skipped**, exit 0. Raw log: `web-firefox.txt`.
- WebKit: not counted. The local MiniBrowser fails at launch because
  `libevent-2.1.so.7` is missing before any assertion runs; raw log:
  `web-webkit-blocker.txt`. CI's WebKit container remains the authoritative
  engine result.

The two new assertions are:

- unkeyed insertion (`todo` add): root identity kept, `patched > 0`,
  `fallback == 0`, `lastMode == "patched"`;
- unkeyed removal (`todo` delete): root identity kept, content count updated,
  `removed > 0`, no fallback.

## Boundary

This is positional reconciliation, not stable identity for unkeyed lists. A
middle insert/remove can still move focus to a neighboring logical item. Use
`data-key` for lists that need stable node identity, focus and scroll
preservation. Mixed keyed/unkeyed child shapes remain on the conservative
whole-root fallback until a unified reconciler replaces both paths.
