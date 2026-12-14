# Web 混合 keyed/unkeyed 增量 DOM patch 验证（2026-12-13）

基线：`origin/main` / `cc6243c`。本轮只修改 `web/html/html.n`、
`tests/web/e2e/web.spec.js` 以及本证据目录，不触碰其他平台代码。

## 改动

- `patchKeyedChildren()` 不再要求 keyed/unkeyed 数量完全一致，也不再因单侧
  存在 key 就整树回退。带 `data-key` 的子节点按 key 复用、重排、插入和删除；
  无 key 子节点按位置消费同 `nodeType` 的旧节点。
- 旧节点使用集合按实际复用结果计算，未复用的 keyed 或 unkeyed 节点统一
  删除，避免只清理 keyed map 而留下孤儿 unkeyed 节点。
- 未 key 节点类型不匹配时跳过该候选并继续查找，不进入死循环，也不把整个
  子树退化为 `outerHTML`。
- 重复 key 仍然 fail-closed：`childReconcileInfo()` 返回 null，
  `patchCompatibleNode()` 在修改 DOM 前返回 false。
- keyed 增量路径保留节点身份、事件监听、focus 和真实滚动位置。

核心实现位于 `web/html/html.n` 的 `patchKeyedChildren()` /
`patchChildren()`。

## 新增断言

- 混合列表中插入新 keyed 子节点：alpha/beta/unkeyed middle 原节点身份保持，
  新节点按 key 插入正确位置。
- 混合列表中删除 unkeyed 子节点：alpha/beta 身份保持，middle 被移除，
  不发生整树替换。
- keyed 与 unkeyed 类型不匹配：跳过不兼容候选，保留 keyed 节点与可复用
  unkeyed span 的身份，文本节点正确替换，无挂起。
- 既有重复 key fail-closed、混合重排、keyed 列表 reorder/insert/delete、
  focus/scroll 保持断言继续通过。

## 验证命令

```bash
cd /tmp/naxui-web-mixed-keys
NAX_ROOT=/home/chuang/Code/NaxUI/.toolchain/nax-src \
  ./scripts/build-web.sh tests/web_e2e/web_e2e.n /tmp/naxui-web-bin/web_e2e

NAXUI_WEB_BIN_DIR=/tmp/naxui-web-bin \
  ./node_modules/.bin/playwright test tests/web/e2e/web.spec.js \
  --project=chromium --reporter=line

NAXUI_WEB_BIN_DIR=/tmp/naxui-web-bin \
  ./node_modules/.bin/playwright test tests/web/e2e/web.spec.js \
  --project=firefox --reporter=line

LD_LIBRARY_PATH=/tmp/libevent-local/root/usr/lib/x86_64-linux-gnu:/tmp/naxui-webkit-deps/root/usr/lib/x86_64-linux-gnu \
GST_PLUGIN_PATH=/tmp/naxui-webkit-deps/root/usr/lib/x86_64-linux-gnu/gstreamer-1.0 \
NAXUI_WEB_BIN_DIR=/tmp/naxui-web-bin \
  ./node_modules/.bin/playwright test tests/web/e2e/web.spec.js \
  --project=webkit --reporter=line
```

本机 WebKit 默认缺少 `libevent-2.1.so.7`；上面的 `LD_LIBRARY_PATH` 使用
仓库文档既有的本地依赖目录，CI 环境自带依赖。

## 结果

| 目标 | 结果 | 证据 |
|---|---|---|
| Chromium | **26/26 passed** | `chromium-web.log` |
| Firefox | **25 passed / 1 skipped / 0 failed** | `firefox-web.log` |
| WebKit | **25 passed / 1 skipped / 0 failed** | `webkit-web.log` |
| 定向 keyed reconciler 五例 | Chromium、Firefox、WebKit 全部通过 | 三个完整日志内 |

跳过项为 Chromium-only 的 safe-area inset override 断言，按既有项目配置
在 Firefox/WebKit 跳过。三个引擎均按顺序独立运行；并发运行会共享
Playwright `test-results/` 目录并互相删除 trace，不代表产品失败。

## 限制

- 无 key 节点仍按位置匹配，未 key 列表中间插入时后续未 key 节点的身份
  可能变化；需要稳定身份时应使用 `data-key`。
- 重复 key 仍回退整树替换；这是有意的 fail-closed 行为。
- Playwright WebKit 不等同真实 Safari。
