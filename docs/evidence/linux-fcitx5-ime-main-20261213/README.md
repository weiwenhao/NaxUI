# Linux Fcitx5 中文 IME 主支复验（2026-12-13，main）

在 `main` / `8e7d29e`（PR #82 合并后）上，用真实 Fcitx5 5.1.7 +
libpinyin 通过 GTK3 `textbox` 重跑 IME smoke：真实 preedit、候选选择、
commit 和 AT-SPI 读回全部通过，退出码 `0`，stderr 为空。

## 基线与身份

- 基线：`8e7d29e`（`origin/main`，PR #82 合并后）。
- 分支：`wzzc-dev/naxui-fcitx5-main-recheck`（只增加本证据目录，
  不改产品代码）。
- 宿主：Ubuntu 24.04.3 LTS，x86_64；Xvfb 1024x800。
- 工具链：仓库 pinned Nax `weekly.2026.50`，commit
  `f19737caacc3a7aa270a74ae79ff0cd67fe79bce`，`nax v0.7.4`。
- IME：Fcitx5 `5.1.7-1build3` + `fcitx5-frontend-gtk3` + libpinyin。
  本机没有系统安装，使用 `/tmp/fcitx5-local/root` 解包前缀和对 libime
  字典绝对路径的本地修正；这不是系统级安装，也不是物理 Wayland seat。

## 精确命令

```sh
cd /tmp/naxui-fcitx5-main
NAX_ROOT=/home/chuang/Code/NaxUI/.toolchain/nax-src \
NAXUI_FCITX5_PREFIX=/tmp/fcitx5-local/root \
NAXUI_FCITX5_PATCHED_LIB_DIR=/tmp/fcitx5-local/patched-libime:/tmp/fcitx5-local/patched \
NAXUI_FCITX5_ARTIFACT_DIR="$PWD/docs/evidence/linux-fcitx5-ime-main-20261213" \
  ./tests/smoke/fcitx5_ime_smoke.sh \
  >docs/evidence/linux-fcitx5-ime-main-20261213/run.stdout.log \
  2>docs/evidence/linux-fcitx5-ime-main-20261213/run.stderr.log
echo $? >docs/evidence/linux-fcitx5-ime-main-20261213/exit-status.txt
```

`run.stderr.log` 为 0 字节，`exit-status.txt` 为 `0`。

## 结果

真实 GTK3 窗口中的 preedit 依次为：

```text
naxui-ime: preedit active=1 text=n caret=0
naxui-ime: preedit active=1 text=ni caret=0
naxui-ime: preedit active=1 text=ni h caret=0
naxui-ime: preedit active=1 text=ni ha caret=0
naxui-ime: preedit active=1 text=ni hao caret=0
naxui-ime: commit text=你好 bytes=6
fcitx5-ime: engine=pinyin ... value=你好
```

AT-SPI 快照中 `textbox '你的名字'` 的 value 为 `你好` 且 `focused=True`；
`fcitx5-selected-im.txt` 为 `pinyin`。preedit 与 commit 截图均非空
（`capture=480x620 distinct=4135` / `distinct=4246`）。

`run.stdout.log` 末尾的 `A connection to the bus can't be made` 出现在所有
断言之后，是 `dbus-run-session` 结束时 AT-SPI bridge teardown，不是失败；
portal/fusermount 噪声来自 Xvfb 会话，与本测试无关。

## 文件

- `run.stdout.log`、`run.stderr.log`、`exit-status.txt`：完整分离输出与退出码。
- `fcitx5-native.log`：preedit/commit 的 native 路径日志。
- `fcitx5-daemon.log`、`fcitx5-selected-im.txt`：Fcitx5 daemon 与 engine。
- `fcitx5-a11y.json`：commit 后 AT-SPI textbox 值。
- `fcitx5-preedit.png`、`fcitx5-preedit-screen.png`、`fcitx5-commit.png`：
  真实窗口/屏幕截图。

## 范围与限制

- 覆盖 GTK3 + Xvfb 下的真实 Fcitx5 preedit/commit 和 AT-SPI 读回。
- 不覆盖物理 Wayland seat、物理键盘注入、Fcitx5 系统级安装或其他输入法
  engine；CI 的 `linux-runtime-b` 仍使用系统包安装路径。
