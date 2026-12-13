# Linux overlay AT-SPI + Orca evidence（2026-12-13，main）

本目录记录 NaxUI overlay 语义在真实 Linux X11 桌面栈上的运行证据：
modal 关闭后从 AT-SPI 树移除、popover 以 `dialog` 角色暴露且关闭后移除、
toast 以 `status` live region 暴露、真实 AT-SPI `click` action 关闭 toast，
以及 Orca 对 toast 只朗读一次。所有数据来自 Xvfb + Openbox + AT-SPI
registry + Orca + speech-dispatcher 的实际进程，不是 shared-core 单测、
静态断言或编译检查。

## 基线与身份

- 基线：`c120799edf4a2b27c3fa268d10ad160efb165e38`（`origin/main`，
  PR #80 合并后）。
- 验证树：`65175c82f6c6a038df0a4a2de903028f6237025c`
  （`c120799` + 本目录同一 PR 的 audit 脚本/AT-SPI probe 改动）。
- 分支：`wzzc-dev/naxui-linux-overlay-recheck`。
- 宿主：Ubuntu 24.04.3 LTS，x86_64；Xvfb 820x900，Openbox 窗口管理器。
- 工具链：仓库 pinned Nax `weekly.2026.50`，commit
  `f19737caacc3a7aa270a74ae79ff0cd67fe79bce`，
  `nax v0.7.4 - release build 2026-12-12`。
- accessibility：`org.a11y.Bus` 与 `org.a11y.atspi.Registry` 由 Orca 启动，
  应用日志为 `native: GTK3 + GtkGLArea window backend`。

## 精确命令

```sh
cd /tmp/naxui-linux-overlay-recheck
NAX_ROOT=/home/chuang/Code/NaxUI/.toolchain/nax-src \
NAX_BIN=/home/chuang/Code/NaxUI/.toolchain/nax-src/build/nax \
NAXUI_LINUX_NATIVE_DIR=/tmp/naxui-orca-native.z5EH6M \
NAXUI_ORCA_PREFIX=/tmp/naxui-orca-prefix.6EvQRj \
NAXUI_ORCA_SYSROOT=/tmp/naxui-orca-rt/root \
NAXUI_ORCA_SCENARIOS=overlay \
NAXUI_ORCA_ARTIFACT_DIR="$PWD/docs/evidence/linux-overlay-ax-main-20261213" \
  bash scripts/audit-linux-orca-a11y.sh
```

脚本自行启动 Xvfb/Openbox、AT-SPI registry、Orca、speech-dispatcher，
构建 `examples/overlays/overlays.n`，用 `xdotool` 发送真实 X11 按键，并以
pyatspi 读取桌面树。整个命令退出码 `0`；`results.txt` 为 50 行 `PASS`、
0 行 `FAIL`，`failures.txt` 为空，`outer.log` 记录
`orca-a11y: status=pass scenario=overlay`。

## 断言矩阵

| 断言 | 结果 |
|---|---|
| 初始焦点在 frame，未打开 overlay 不在树中 | PASS |
| `Open dialog` 打开后 `modal=open`，焦点进入 dialog 的 `Save dialog` | PASS |
| Escape 关闭 dialog，焦点回到 `Open dialog`，`dialog 'Overlay lab dialog'` 计数为 0 | PASS |
| `Open menu` 打开 popover，暴露 `dialog 'Popover'` 与 `button 'Duplicate item'` | PASS |
| Escape 关闭 popover，模型 `popover=closed`，`dialog 'Popover'` 计数为 0 | PASS |
| toast 打开后暴露 `status 'Draft saved'`，且 `liveRegion=true` | PASS |
| 对 `push button 'Dismiss'` 调用真实 AT-SPI `click`：`invoked=1`、`removed=1` | PASS |
| toast 模型 `toast=closed`，`status 'Draft saved'` 计数为 0 | PASS |
| Orca 朗读 `Open dialog push button.`、`Overlay lab dialog dialog`、`Cancel dialog push button.`、`Draft saved` | PASS |
| `Draft saved` 在 Orca 日志中恰好出现 1 次 | PASS |
| 截图 820x900，`distinct=4762`、`bytes=64554` | PASS |

## 与首轮失败运行的关系

首轮运行有 2 个失败，均为验证脚本缺陷，不是产品行为缺陷；失败快照未提交，
这里保留修复记录以便复查：

1. `overlay-toast-dismiss`：pyatspi 把 GTK 按钮报告为 `push button`，
   旧 probe 按 `button` 查找，因此没有真正点击到 `Dismiss`；toast 只是
   因超时消失。修复为按 `push button` 查找并断言 action 后节点被移除。
2. `orca-speech-dialog-save`：Orca 会先朗读 dialog 容器
   （`Overlay lab dialog dialog`）再朗读聚焦子节点，单独的
   `Save dialog push button.` 会被合并；而 `Save dialog` 的焦点已由
   AT-SPI focus 断言覆盖，因此把 speech 期望改为 dialog 播报。

## 原始文件

- `overlay/results.txt`、`overlay/failures.txt`：断言汇总。
- `overlay/a11y-*.json`：pyatspi 快照（dialog/popover/toast 开与关）。
- `overlay/focus-*.log`、`overlay/atspi-toast-dismiss.log`：
  真实 AT-SPI 焦点与 action 记录。
- `overlay/orca-speech.log`、`overlay/expected-speech.tsv`、
  `overlay/audio-stats.txt`：Orca 朗读与音频统计。
- `overlay/orca-events.log`、`overlay/speechd-audio.log`、
  `overlay/logs/*.gz`：原始 Orca 事件、speech-dispatcher 投递日志和压缩
  后的完整 debug 日志。
- `overlay/screenshot.png`：运行中的 overlay 截图。
- `overlay/app.log`、`overlay/openbox.log`、`overlay/outer.log`：
  应用、窗口管理器与总控日志。
- `SHA256SUMS`：本目录已提交证据文件的校验和。

## 范围与限制

- 这是 Xvfb 模拟的 X11 seat，不是物理显示器/物理键盘；Wayland seat 与
  物理 seat 的 overlay AX 仍需单独验证。
- 只验证 Orca 一个读屏器；其他读屏器（例如 Narrator/ NVDA 之外的
  Linux 读屏器）未覆盖。
- 只覆盖 overlay scenario，不代表 widget/form/counter 场景。
- speech-dispatcher 音频统计证明 Orca 实际合成语音，但不替代人工听测。
- 原始 `speech.wav`/`speech.raw` 因体积未提交；`audio-stats.txt` 明确记录
  191.632 秒、3,238,047 个非零采样，且 Orca 语音日志保留完整朗读序列。
