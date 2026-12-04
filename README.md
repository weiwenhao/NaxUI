# NaxUI

NaxUI 是面向 [Nax](https://github.com/naxlang/nax) 的 GUI 框架。它不是一个把别的 UI 体系翻译成 Nax 的绑定层，而是从 Nax 的值语义、类型前置语法、`struct`/`union`/`interface`/泛型、`mod` 包结构和 C FFI 出发，重新设计一套写起来像 Nax 的界面 API。

当前版本 **0.2.6** 提供五种后端/适配器，另带一个不依赖 X11/Cairo 的 portable ABI 脚手架：

- `naxui.web`：把同一棵节点树序列化为 HTML，用 `std/http` 接收事件并重新渲染；适合快速原型、远程预览和浏览器审查。
- `naxui.native`：默认通过 GTK3 + `GtkGLArea` 打开窗口，X11 和 Wayland 共用同一套 GL 渲染；GTK3 不可用时回退 X11 + EGL/GLES2，再回退 X11 + Cairo。也可以离屏渲染 PNG，便于 CI/无头环境。
- `naxui.headless`：不创建 DOM、不打开窗口，直接输出节点树和布局盒，供测试、截图流水线或代码代理检查界面。
- `naxui.gpu`：EGL/GLES2 离屏渲染后端，矩形/线段走 GPU，文字用 Cairo 合成；没有 EGL 时自动回退 Cairo。
- `naxui.webview`：仓库内的 WebKitGTK 4.1 适配器，把 `web.html` 的页面装进原生窗口；不是另一个仓库。

框架本身是一个 Nax library package（`naxui/package.toml`），示例放在同一个 package 的 `examples/` 下。

版本线保持在 **0.2.x**；原计划的 0.3.0 已按维护者要求拆入 0.2.5 / 0.2.6，日常迭代只递增 patch 版本。

0.2 参考 MyGo 的交互和布局能力，补上了四块：

- **flex 子集**：`grow`/`shrink`、`min_w`/`max_w`、`min_h`/`max_h`、`stretch`；Native 布局与 Web 内联 CSS 同步。
- **真实 Web 输入**：逐键 `input` 事件，服务端重渲染后恢复焦点与光标，不再只在 `change`/Enter 时提交。
- **Native 文本编辑**：输入框可点击/Tab 聚焦，支持 ASCII 输入、Backspace 与焦点框；仍是受控组件。
- **基础可访问性**：Web 输出 `aria-label`、`progressbar`/`separator` 角色和 `:focus-visible` 样式。

0.2.1 继续把差距补齐：

- **Native 文本编辑**：XIM/Xutf8LookupString 接收 IME 提交的 UTF-8 文本，支持选区（Shift+方向键、Ctrl+A、Shift+点击）、Home/End、Delete、鼠标点击定位光标和滚轮滚动。
- **高级布局**：`flex-basis`、row wrap、grid、滚动容器、裁剪与滚动命中测试；Native/Web 同步。
- **Native 无障碍语义树**：`node_t` 的 role/label/hint 生成 JSON，通过 X11 `_NAXUI_A11Y` 属性发布。
- **GPU 后端**：EGL + GLES2 离屏渲染，批量矩形/线段、scissor 裁剪、Cairo 文字合成与自动回退。
- **WebView 后端**：仓库内 `webview/shim.c` + `webview/webview.n`，Linux 使用 GTK3/WebKitGTK 4.1。

0.2.2 完成上一轮列出的剩余限制中的五项：

- **Native 剪贴板**：Ctrl+C/X/V 接入 X11 `CLIPBOARD` 选择，服务 `TARGETS`/`UTF8_STRING` 请求，跨进程复制粘贴保持 UTF-8。
- **Native IME preedit**：XIM 使用 `XIMPreeditCallbacks` 在光标位置绘制预编辑文本、下划线和候选项定位点；XIM 不支持时自动回退 `XIMPreeditNothing`。
- **多行输入**：`ui.input_multiline` 与 `.rows(n)`，Native 支持 Enter 换行、上下方向键跨行移动和逐行选区，Web 输出 `<textarea>`。
- **WebView 双向消息**：页面用 `window.naxui.post()` 发给 native，native 用 `webview.post()` 触发页面 `naxui-message`；新增 `pump`/`poll`。
- **GPU 圆角**：矩形填充改为圆角三角扇，描边圆角用折线弧段，不再退回方角。

0.2.3 把 Native 主路径从 Cairo 切到 GPU：

- **Native GPU 窗口**：`native/gl.c` 复用 `gpu/shim.c` 的矩形/线段批处理，通过 `eglCreateWindowSurface` 直接画到 X11 窗口；EGL/GLES2 用 `dlopen` 加载，仍不需要开发头文件。
- **自动回退**：`NAXUI_NATIVE=cairo` 可强制走旧的 X11 + Cairo 路径；没有 `libEGL.so.1` / `libGLESv2.so.2` 时也会自动回退。
- **输入链路不变**：XIM/IME、剪贴板、选区、a11y 语义树仍由原 `native/shim.c` 处理，GPU 只替换绘制与 present。
- **文本合成**：第一版窗口 GPU 路径把 Cairo 文字渲染到透明 RGBA 纹理，再叠加到 GPU 图形上；真实字体度量与 glyph atlas 放到后续版本。

0.2.4 把 Native 窗口层切到 GTK3，并同时覆盖 Wayland：

- **GTK3 + `GtkGLArea` 默认后端**：`native/shim.c` 用 `dlopen` 加载 GTK3/GDK，`native/gl.c` 以外部 GL context 模式接入 `GtkGLArea` 的 render 信号；桌面 GL 与 GLES2 分别加载 `libGL.so.1` / `libGLESv2.so.2`。
- **Wayland 与 X11 共用窗口路径**：同一份 GTK3 代码在 X11 和 Wayland 上运行，`GtkIMContext` 负责输入法提交；文本 preedit 仍由 Nax 在光标位置绘制。
- **后端选择**：默认 `gtk`；`NAXUI_NATIVE=gtk` 强制 GTK，`gl`/`x11` 强制旧的 X11 + EGL 路径，`cairo` 强制 X11 + Cairo，GTK 初始化失败会自动回退 X11。
- **桌面 GL 兼容**：为 core profile 补齐 VAO、桌面着色器变体和延迟初始化，避免 `GtkGLArea` 下几何不可见。

0.2.5 把文本从“估算宽度”升级为真实字体度量：

- **Pango 度量注入**：`core` 增加可替换的 `text_measure_fn_t`；Native/GPU 在布局前通过 `nu_measure_text` 注入 Pango advance，Web/headless 继续使用确定性的估算值。
- **Pango 渲染**：`native/text.c` 通过 `dlopen` 加载 Pango/PangoCairo，Cairo 回退、GPU 文字合成和 IME preedit 都用同一套字体描述；缺少 Pango 时退回 Cairo toy API。
- **GL 字符串纹理缓存**：`native/gl.c` 不再每帧清空并上传整屏 RGBA 叠层，而是按文本/字号/颜色缓存小纹理，逐条带裁剪地绘制；重复文本只上传一次。
- **布局一致性**：`wrap_text`、`caret_for_x`、`x_for_caret` 与文本绘制共享同一度量，输入框光标和换行位置不再依赖 ASCII/CJK 经验系数。

0.2.6 接上原计划 0.3.0 的跨平台与打包范围，并把结论收在可验证的边界内：

- **后端描述符**：新增 `native/platform.c`，`native.backend_name()`/`native.backend_verified()` 让宿主在运行时报告编译目标和验证状态；Linux 返回 `linux-gtk3`/已验证，portable 返回 `portable-stub`/未验证。
- **portable ABI 脚手架**：新增 `native/portable.c`，在非 Linux 或无 X11/Cairo 环境保留全部 `nu_*` 符号，`nu_open`/`nu_snapshot_begin` 干净返回 `0`，不会因缺符号而链接失败；`scripts/build-portable.sh` 可用同一份示例构建出无窗口依赖的二进制。
- **macOS/Windows 脚手架边界**：`native/platform.c` 中的 `macos-metal-scaffold` 与 `windows-d3d11-scaffold` 只是编译期描述符，真正的 Cocoa/Metal、Win32/D3D11 窗口与 GPU 实现仍需在目标机器上完成并验证，本仓库没有把它们声称为可用后端。
- **Native 打包**：`scripts/package-native.sh` 生成 `dist/naxui-native-0.2.6-linux-x86_64.tar.gz`（内含 `naxui-native`、README、DESIGN、`package.toml` 和构建信息），并在旁边写出 SHA-256 校验文件。

## 快速开始

### 依赖

- Nax `v0.7.4` 或更新版本（本仓库使用源码构建的 `nax-src/build/nax`）。
- Web 后端只依赖 Nax 标准库 `std/http`。
- Native 默认后端需要 GTK3 运行库：`libgtk-3.so.0`、`libgdk-3.so.0` 和 `libGL.so.1`；Wayland 需要可用的 GDK Wayland backend；推荐安装 `libpango-1.0.so.0` 与 `libpangocairo-1.0.so.0` 以启用真实字体度量。
- X11/Cairo 回退仍需要 `libX11`、`libcairo`、`libxcb`，推荐安装 `libEGL.so.1` 与 `libGLESv2.so.2`（Mesa）。构建 shim 需要 `gcc` 和 `ar`。
- Native 的 GTK3、Pango、EGL/GLES2 与 GPU 后端都用 `dlopen` 加载，不需要开发头文件；GTK3 不可用时自动回退 X11，Pango 不可用时回退 Cairo 字体度量。
- WebView 后端在 Linux 需要 GTK3 与 WebKitGTK 4.1 运行库：`libgtk-3.so.0`、`libwebkit2gtk-4.1.so.0`。
- 中文字体建议安装 Noto Sans CJK SC（本仓库的快照使用它）。
- portable 目标只依赖 libc/libm；打包脚本额外需要 `tar` 和 `sha256sum`，只在 Linux 主机上产出 Linux 二进制。

### 构建 Nax

如果还没有 `nax` 可执行文件，可在 Nax 源码目录构建：

```bash
cd nax-src
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release \
  -DNAX_BUILD_NLS=OFF -DNAX_BUILD_NPKG=OFF \
  -DCMAKE_C_FLAGS="-U_FORTIFY_SOURCE"
cmake --build build --target nax -j8
```

> `-U_FORTIFY_SOURCE` 是当前容器里让 Nax 自带链接器正常解析 `__fprintf_chk` 的必要参数；在普通发行版上通常不需要。

### 运行 Web 计数器

```bash
cd naxui
NAX_ROOT="$(cd .. && pwd)/nax-src" \
  ../nax-src/build/nax build examples/web_counter/web_counter.n -o web_counter
./web_counter
# 打开 http://127.0.0.1:8080
```

Todo 示例使用 8081 端口：

```bash
cd naxui
NAX_ROOT="$(cd .. && pwd)/nax-src" \
  ../nax-src/build/nax build examples/todo/todo.n -o todo
./todo
# 打开 http://127.0.0.1:8081
```

### 运行 Native 计数器

```bash
bash naxui/scripts/build-native.sh
cd naxui
./native_counter
```

脚本会做四件事：

1. 用 `gcc -fPIC` 编译 `naxui/native/shim.c` 和 `naxui/native/gl.c`；
2. 用 `ar` 打包成 `naxui/native/lib/libnaxui_native.a`；
3. 用 `--ld /usr/bin/ld` 和显式 `--ldflags` 链接 X11/Cairo 动态库与 `-ldl -lm`；
4. 启动时打印 `native: GTK3 + GtkGLArea window backend`；回退时打印 `native: EGL/GLES2 window backend` 或 `native: Cairo window backend`。

强制后端：

```bash
NAXUI_NATIVE=gtk ./native_counter
NAXUI_NATIVE=gl ./native_counter
NAXUI_NATIVE=cairo ./native_counter
```

Wayland 下不需要额外代码，GTK 会使用当前 `WAYLAND_DISPLAY`；没有 Wayland 时使用 `DISPLAY`。

如果没有 `DISPLAY`，程序仍会先写出 `naxui-native.png`，然后打印无显示器的提示并退出。CI 可以直接把这一步当作截图任务。

### 运行 portable 目标

```bash
cd naxui
bash scripts/build-portable.sh
./native_counter_portable
# native: portable is a compile-time scaffold; no window backend on this host
```

portable 归档只包含 `native/portable.c` 与 `native/platform.c`，不链接 X11、Cairo、GTK 或 EGL。它用于确认 Nax 侧的 `nu_*` ABI 在没有桌面运行库的平台上仍可链接；它不是可用的窗口后端，`native.snapshot()` 也会返回 `false`。

### 打包 Native

```bash
cd naxui
bash scripts/package-native.sh
ls dist/
# naxui-native-0.2.6-linux-x86_64.tar.gz
# naxui-native-0.2.6-linux-x86_64.tar.gz.sha256
cd dist && sha256sum -c naxui-native-0.2.6-linux-x86_64.tar.gz.sha256
```

归档内的 `naxui-native` 就是 `native_counter`，可直接在带 GTK3/X11/Cairo 运行库的 Linux 上启动；`BUILD_INFO.txt` 记录版本、平台和后端。签名、安装器和自动更新仍未实现。

### 运行 GPU 快照

```bash
cd naxui
bash scripts/build-gpu.sh
./gpu_snapshot
# 写出 naxui-gpu.png；日志会说明走 EGL 还是 Cairo fallback
```

### 运行 WebView 示例

```bash
cd naxui
bash scripts/build-webview.sh
./webview_demo
# 需要图形会话；CI 可用 xvfb-run
```

双向消息桥示例：

```bash
cd naxui
bash scripts/build-webview.sh examples/webview_bridge/webview_bridge.n ./webview_bridge
xvfb-run -a ./webview_bridge
# [bridge] page -> native: hello from page
# [bridge] page ack: ack:native -> page
```

### 测试

```bash
cd naxui
NAX_ROOT="$(cd .. && pwd)/nax-src" \
  ../nax-src/build/nax test tests/tests.n
```

当前 40 个测试覆盖 signal、颜色、节点树、事件分发、布局、命中测试、canvas 接口、HTML 序列化、输入/复选框、文本换行、注入文本度量、flex 增长/收缩/上限/拉伸、`flex-basis`、wrap、grid、行内文本固有高度、滚动偏移与滚动命中、UTF-8 编辑辅助、光标吸附、可访问性树、可访问性 HTML 标记、多行输入布局/换行辅助/textarea 输出和焦点盒查询。

## 一分钟看懂 API

```nax
mod counter

import fmt
import naxui.core as ui
import naxui.web

fn make_view(ref<ui.signal_t<int>> count):fn():ui.node_t {
    return fn():ui.node_t {
        return ui.column().pad(28).gap(16).fill().with_children([
            ui.heading('NaxUI · Counter'),
            ui.text(fmt.sprintf('%d', count.get())).font(56).bold().center(),
            ui.row().gap(10).center().with_children([
                ui.button('−1').on_click(fn() {
                    count.set(count.get() - 1)
                }),
                ui.primary_button('+1').on_click(fn() {
                    count.set(count.get() + 1)
                }),
                ui.button('Reset').on_click(fn() {
                    count.set(0)
                }),
            ]),
            ui.progress(count.get() % 100),
        ])
    }
}

fn main() {
    var count = ui.signal<int>(0)
    var view = make_view(count)
    web.serve(view, 8080, 'NaxUI Counter')
}
```

几个刻意贴合 Nax 的点：

- `ui.column().pad(28).gap(16).fill()` 是值链：每个修饰符返回新的 `node_t`，没有 builder 对象，也没有 `this`/`self` 生命周期。
- `with_children([...])` 接收真正的 `[node_t]` 数组，类型前置的数组语法直接参与 UI 描述。
- 事件处理器是 `fn() { ... }`、`fn(string) { ... }`、`fn(bool) { ... }` 闭包，直接捕获 Nax 的 `ref<signal_t<T>>`。
- `signal<T>` 是泛型 struct，创建方式是 `signal<int>(0)`，`get`/`set`/`update` 都是泛型方法。
- 没有宏、没有 JSX、没有隐藏的运行时反射；所有 UI 都是普通 Nax 声明。

## API

### 节点工厂

| 工厂 | 说明 |
| --- | --- |
| `ui.column()` | 纵向容器 |
| `ui.row()` | 横向容器 |
| `ui.grid(n)` | 固定 `n` 列的网格容器 |
| `ui.card()` | 带内边距、圆角、边框和白色底的面板 |
| `ui.text(s)` / `ui.heading(s)` / `ui.muted_text(s)` | 文本、标题、弱化说明 |
| `ui.button(label)` / `ui.primary_button(label)` | 次要/主要按钮 |
| `ui.input(placeholder)` / `ui.input_value(placeholder, value)` | 文本输入框；带初值/受控值时用 `input_value`（Web 逐键，Native 支持 IME、选区和光标定位） |
| `ui.input_multiline(placeholder, value, rows)` | 多行输入框；Native 支持 Enter、上下方向键和逐行选区，Web 渲染为 `<textarea>` |
| `ui.checkbox(label, checked)` | 复选框 |
| `ui.divider()` | 水平分隔线 |
| `ui.spacer(h)` | 固定高度占位 |
| `ui.progress(percent)` | 进度条 |

### 链式修饰符

| 修饰符 | 作用 |
| --- | --- |
| `.pad(n)` | 内边距 |
| `.gap(n)` | 子节点间距 |
| `.w(n)` / `.h(n)` / `.size(w, h)` | 固定尺寸 |
| `.fill()` | 在父容器内容宽度内撑满 |
| `.grow(n)` / `.shrink(n)` | flex 主轴增长/收缩权重 |
| `.basis(n)` | flex 主轴初始尺寸（`flex-basis`） |
| `.min_w(n)` / `.min_h(n)` / `.max_w(n)` / `.max_h(n)` | 尺寸约束 |
| `.stretch()` | 在交叉轴撑满父内容 |
| `.wrap()` | row 子节点超出时换行 |
| `.cols(n)` | 设置 grid 列数 |
| `.scroll()` | 把容器变成纵向滚动视口 |
| `.scroll_to(n)` | 设置滚动偏移，便于受控滚动 |
| `.bg(color)` / `.fg(color)` | 背景/前景色 |
| `.font(n)` / `.bold()` | 字号/粗体 |
| `.radius(n)` / `.border(color, width)` | 圆角/边框 |
| `.rows(n)` | 多行输入的行数（最小 2） |
| `.align(ui.align_t.CENTER)` / `.center()` | 对齐 |
| `.with_children([...])` / `.add(node)` | 设置/追加子节点 |
| `.set_checked(bool)` / `.set_disabled(bool)` | 状态 |
| `.set_text(s)` | 设置输入框/文本节点的内容（配合受控输入） |
| `.named(s)` | 给节点一个可读 key，便于 headless 调试 |
| `.role(s)` / `.label(s)` / `.hint(s)` | 设置无障碍角色、标签和提示 |
| `.on_click(fn() { ... })` | 点击 |
| `.on_input(fn(string) { ... })` | 输入 |
| `.on_change(fn(bool) { ... })` | 复选框状态变化 |
| `.on_scroll(fn(int) { ... })` | 容器滚动，参数为像素增量 |

颜色使用 `ui.rgb(r, g, b)`、`ui.rgba(r, g, b, a)`、`ui.gray(v)`，也可以 `ui.primary_color()`、`ui.ink()`、`ui.muted()` 等语义色。

### Signal

```nax
var name = ui.signal<string>('')
name.set('Nax')
name.update(fn(string s):string {
    return s + '!'
})
name.subscribe(fn() {
    println('changed:', name.get())
})
```

`signal_t<T>` 只有 `value` 和 `subscribers` 两个字段。订阅回调是普通闭包；NaxUI 的默认渲染模型是“事件后重新执行视图函数”，signal 负责状态和自定义通知，不强制依赖细粒度 diff。

### 事件

```nax
type event_t = union {
    click_ev_t click
    input_ev_t input
    change_ev_t change
    scroll_ev_t scroll
}
```

Web 的 `data-path="0.2.1"` 与 Native 的布局盒路径使用同一种以 `0` 为根的下标路径。`ui.dispatch(root, event)` 按路径递归找到节点并触发对应闭包；`ui.tap(root, path)` 是 Native 的语义化点击：复选框翻转，其余节点触发 click。

### 受控输入

`input_value` 让输入框的显示值来自 signal，这样 Native 逐键编辑和 Web 重渲染都不会丢字：

```nax
var name = ui.signal<string>('')
var field = ui.input_value('你的名字', name.get()).on_input(fn(string value) {
    name.set(value)
})
```

### 后端

```nax
import naxui.web
web.serve(view, 8080, 'Title')
```

```nax
import naxui.native as native
native.run('Title', 480, 560, view)      // GTK3 + GtkGLArea（X11/Wayland）+ Pango 度量
native.snapshot(view(), 480, 560, 'x.png') // 无头 PNG
println(native.backend_name())            // linux-gtk3
println(native.backend_verified())        // true
```

```nax
import naxui.headless as headless
println(headless.tree(root))
println(headless.boxes(root, 720))
```

```nax
import naxui.gpu as gpu
gpu.snapshot(view(), 520, 380, 'gpu.png')   // EGL/GLES2，失败时回退 Cairo
```

```nax
import naxui.web.html as html
import naxui.webview as webview
var page = html.page('Title', view())
webview.run_html('Title', page, 560, 480)   // GTK3 + WebKitGTK 4.1
```

需要双向消息时不要让 `run` 独占循环，改用 `pump` 推进 GTK 事件：

```nax
var w = webview.create('Bridge', 480, 360)
webview.set_html(w, '<script>window.naxui.post("hello")</script>')
var msg = ''
for msg.len() == 0 {
    webview.pump(w)
    msg = webview.poll(w)
}
webview.post(w, 'native -> page')   // 页面收到 naxui-message 事件
```

### Canvas 接口

核心绘制只依赖接口：

```nax
type canvas_t = interface {
    fn clear(int w, int h, color_t bg)
    fn rect(int x, int y, int w, int h, int radius, color_t c)
    fn stroke(int x, int y, int w, int h, int radius, int width, color_t c)
    fn line(int x1, int y1, int x2, int y2, int width, color_t c)
    fn text(int x, int y, string s, int size, bool bold, color_t c)
    fn push_clip(int x, int y, int w, int h)
    fn pop_clip()
}
```

`native`、`gpu` 里的 `surface_t:canvas_t` 把每个方法转发给 C shim；测试里的 `fake_canvas_t` 只统计调用次数。以后接 SVG、终端或图片后端，只需要实现这七个方法。

## 架构

```mermaid
flowchart TD
    View["视图函数 fn():node_t"] --> Tree["node_t 值树"]
    Tree --> Layout["layout: flex/grid/scroll + 文本换行"]
    Layout --> Boxes["box_t 布局盒（Pango/估算度量）"]
    Boxes --> Paint["core.paint(canvas_t)"]
    Paint --> Native["native.surface_t -> GTK3 + GtkGLArea（X11/Wayland）"]
    Paint --> GPU["gpu.surface_t -> EGL/GLES2 + Pango 文字"]
    Tree --> HTML["web.html -> HTML/CSS"]
    HTML --> HTTP["std/http: GET / + POST /event"]
    HTML --> WebView["webview -> GTK3/WebKitGTK"]
    Boxes --> Headless["headless.tree / headless.boxes"]
    Event["click/input/change/scroll"] --> Dispatch["ui.dispatch / ui.tap"]
    Dispatch --> View
```

目录结构：

```text
naxui/
  package.toml
  naxui.n                  # 包根模块，版本信息
  core/
    core.n                 # 颜色、样式、节点、signal、事件
    layout.n               # measure/arrange、命中测试、布局盒
    paint.n                # canvas_t 接口 + 与后端无关的绘制
  web/
    web.n                  # std/http 服务与事件 POST
    html/
      html.n               # HTML/CSS 序列化、内联事件脚本
  native/
    native.n               # C FFI、canvas_t 实现、窗口循环、PNG 快照
    shim.c                 # GTK3 窗口/输入/IME/剪贴板/a11y + X11/Cairo 回退
    gl.c                   # GtkGLArea/EGL 的 GL 渲染与呈现
    text.c                 # Pango 度量/渲染 + GL 字符串纹理
    platform.c             # 编译期后端描述符（Linux 已验证，其他目标为 scaffold）
    platform.h             # nu_backend_name / nu_backend_runtime_verified
    portable.c             # 无窗口 portable ABI 脚手架
  gpu/
    gpu.n                  # EGL/GLES2 canvas_t 实现、PNG 快照
    shim.c                 # EGL/GLES2 + Cairo 文字合成 C shim
  webview/
    webview.n              # WebView 句柄 API
    shim.c                 # GTK3 + WebKitGTK 4.1 C shim
  headless/
    headless.n             # 无 DOM 后端
  examples/
    web_counter/            # Web 计数器
    todo/                   # Web todo（动态列表、增删、勾选）
    native_counter/         # Native 计数器 + PNG
    showcase/               # 全组件展示 + PNG
    gpu_snapshot/           # GPU PNG 快照
    webview_demo/           # WebKitGTK 窗口示例
    webview_bridge/         # JS ↔ native 双向消息
  scripts/
    build-native.sh
    build-gpu.sh
    build-webview.sh
    build-portable.sh
    package-native.sh
  tests/tests.n
```

## 与 MyGo 的比较

| 维度 | MyGo | NaxUI 0.2.6 |
| --- | --- | --- |
| 视图模型 | 视图是应用状态的 Go 函数；原生 UI 通过 `ui.Column(c).Children(func(){...})` 命令式构造 | 视图是 `fn():node_t`；`node_t` 值链返回新树，子节点是真正的 `[node_t]` |
| 状态 | Go 闭包/字段 | `signal<T>` + 普通 Nax `struct` |
| 原生渲染 | Go 自绘 GPU，不依赖 WebView | GTK3 + `GtkGLArea` GPU 主路径（X11/Wayland），X11 EGL 与 Cairo 回退；Nax 负责布局和绘制指令 |
| Web 模式 | 系统 WebView 承载网页，Go 通过生成的 TS 客户端通信 | 同一棵节点树序列化为 HTML；HTTP Web 和仓库内 WebKitGTK WebView 两种承载方式 |
| 事件 | `Clicked()` 轮询式 API | `event_t` tagged union + `on_click`/`on_input`/`on_change` 闭包 |
| 交互/布局 | flexbox/grid、GPU 动画、原生 IME、无障碍 | flex 子集 + basis/wrap/grid/滚动、Native IME/preedit/剪贴板/多行、Native 无障碍语义树、Web `aria-*` |
| 交付 | 单文件 Go 二进制，带完整桌面 API | Nax library package + 示例；`naxui-native-<version>-linux-x86_64.tar.gz` 打包脚本可用，窗口/菜单/托盘和签名安装器仍在路线图 |

NaxUI 借用了 MyGo 最重要的判断：**视图就是状态的函数**。区别在于 Nax 的值语义让“构造一棵新树”非常自然，不需要在 builder 和回调之间来回切换；同时 Nax 的泛型/union/interface 足以把 signal、事件和后端抽象直接写进语言，而不是生成 TypeScript 或依赖反射。

## 与 NSGo 的比较

| 维度 | NSGo | NaxUI 0.2.6 |
| --- | --- | --- |
| 组件 | `func Root(cx *core.Scope) core.Node`，组件只运行一次 | 组件就是返回 `node_t` 的 Nax 函数；默认每次事件重新执行 |
| 更新 | signal 只更新读取它的部分，保留节点树 | 先做事件驱动的整树重建；signal 订阅为未来细粒度更新留接口 |
| 样式/布局 | flexbox、grid、CSS/Tailwind、主题、动画 | column/row/grid + grow/shrink/basis/wrap/min/max/stretch、滚动容器、文本换行；Web 端用内联 CSS |
| 平台 | 各平台原生控件，覆盖桌面/移动/手表/小程序 | 0.2.6 覆盖 Linux GTK3（X11/Wayland）+ GPU + Web + WebView + headless；macOS/Windows 只有 ABI/构建脚手架，尚未在目标机验证 |
| 测试 | `nsgotest` 模拟按键、输入、截图 | headless 树/布局检查 + `nax test` 单元测试 + Native PNG 快照 |
| 工具链 | `nsgo` CLI 创建、热更新、打包、DevTools | 0.2.6 提供 native/gpu/webview/portable 构建脚本、示例构建命令和 Linux native tar.gz 打包 |

NSGo 的“组件只运行一次 + 细粒度 signal”在超大型界面上更省，但对编译器/运行时要求更高。NaxUI 选择先实现可验证的 immediate-mode 路径：事件后重新执行视图函数，布局和绘制都是纯值操作，GC 回收旧树；这在 Nax 的 `.n` 模式（带 GC、协程调度）下实现成本低、行为可预测。后续可以在 `node_t.path` 和 signal 订阅的基础上做按路径的局部重绘。

## 与 nature-webview / WebView 路线

`nature-webview` 证明了 Nax 可以通过 C FFI 驱动系统 WebView。参照 MyGo 的“WebView 属于框架本体”路线，NaxUI 从 0.2.2 起把适配器直接放在本仓库，而不是拆成另一个库：

- `webview/shim.c` 用 `dlopen` 加载 GTK3 与 WebKitGTK 4.1，`webview/webview.n` 暴露 `create`/`set_html`/`navigate`/`eval`/`run`/`pump`/`poll`/`post`/`destroy`；
- `run_html` 把 `web.html` 的同一份序列化结果装进原生窗口，不需要 HTTP 往返；
- HTTP Web 后端继续保留，服务无头环境、远程预览和 CI；
- 页面 `window.naxui.post()` 经 `script-message-received` 进入 native 队列，native `webview.post()` 反向触发页面 `naxui-message`；`pump`/`poll` 让宿主循环非阻塞取消息；

## 实现细节

### 布局

布局是两阶段递归：

1. `measure(node, avail)` 计算自然尺寸：Native/GPU 使用注入的 Pango advance 换行，Web/headless 使用确定性估算；按钮按文本 + 内边距，容器累加子节点和 `gap`；
2. `arrange(node, path, x, y, w, h)` 生成 `box_t` 树：column 从上到下、row 从左到右；主轴按 `grow`/`shrink` 权重分配剩余空间，再用 `min_*`/`max_*` 夹紧；交叉轴按 `align_t` 定位，`fill()`/`stretch()` 撑满父内容。

0.2.1 在这套两阶段布局上补了 `basis`、row wrap、grid 和滚动容器：`basis` 作为主轴初始尺寸，wrap 按父内容宽度分行，grid 按固定列数计算单元尺寸，滚动容器用 `scroll_y` 偏移子节点并在 paint/hit-test 时裁剪。0.2.5 把 Native/GPU 的文本宽度切换为 Pango 真实 advance；0.2.6 保持 Web/headless 的 ASCII 0.55em、CJK 1em 估算值，因此纯逻辑测试保持确定，桌面端则按实际字体换行。虚拟列表和嵌套滚动仍未实现。

### Web 事件协议

- 初始 `GET /` 返回完整 HTML；
- 可交互节点带 `data-path`、`data-click`/`data-input`/`data-change`；
- 页面脚本用事件委托监听点击、逐键 `input`、复选框 `change`，`fetch POST /event` 发送 `path`、`event`、`value`；
- 滚动容器输出 `data-scroll`，滚轮增量通过同一 `POST /event` 发送 `scroll` 事件；
- 服务端解析表单（`net.url.decode`）、重新执行视图函数、`ui.dispatch` 触发闭包，再返回 `#naxui-root` 片段；
- 前端用 `outerHTML` 替换根节点，事件监听器挂在 `document` 上，因此不需要重新绑定；重渲染后按 `data-path` 恢复输入焦点、光标和选区。
- 可访问性输出包括 `aria-label`、`aria-description`/`role`、`aria-valuenow` 和 `:focus-visible` 焦点环；Native 侧生成同源的语义树。

### Native shim

`native/shim.c` 负责 GTK3 窗口、输入与平台服务，并保留 X11 回退；`native/gl.c` 负责 GtkGLArea/EGL 的 GPU 渲染；`native/text.c` 负责 Pango 度量/绘制和 GL 字符串纹理。C ABI 新增 `nu_measure_text` 和后端描述函数，其余原语没有变化：

- `nu_open`/`nu_poll`/`nu_present`/`nu_close`：GTK3 窗口和事件，GTK 不可用时回退 X11；
- `nu_rect`/`nu_stroke`/`nu_line`/`nu_text`/`nu_clear`：默认转发给 `gl.c` 的 `GtkGLArea` 渲染；`NAXUI_NATIVE=gl` 使用 X11 + EGL，`NAXUI_NATIVE=cairo` 使用 Cairo xlib surface；
- `ng_open`/`ng_present`/`ng_close`：创建 EGL window surface、批量提交矩形/线段、把 Cairo 文字叠加为 RGBA 纹理并 `eglSwapBuffers`；
- XIM/Xutf8LookupString：接收输入法提交的 UTF-8 文本；preedit 回调在光标处叠加预编辑文本，Shift/Ctrl+A/方向键/Home/End/Delete 和鼠标位置进入同一套编辑循环；
- `nu_set_clipboard`/`nu_request_paste`：拥有 X11 `CLIPBOARD` 选择，处理 `SelectionRequest`/`SelectionNotify`，Ctrl+C/X/V 走同一套 UTF-8 文本路径；
- `nu_preedit_active`/`nu_preedit_text`/`nu_preedit_caret`/`nu_set_spot`：把输入法预编辑状态和候选框定位暴露给 Nax 绘制层；
- `nu_event_scroll`：把滚轮转换成 `scroll_ev_t`；
- `_NAXUI_A11Y`：把 role/label/hint 语义树 JSON 发布到窗口属性；
- `nu_snapshot_begin`/`nu_snapshot_end`：Cairo image surface + PNG。

`native/platform.c` 另外提供 `nu_backend_name`/`nu_backend_runtime_verified`，供宿主区分“编译目标”和“已在目标机验证”的后端；`native/portable.c` 在同一套 `nu_*` ABI 下提供无窗口脚手架，二者都不改变 `canvas_t`。

Cairo 和 EGL/GLES2 都通过稳定 C ABI、`dlopen` 或显式函数指针调用，不依赖开发头文件；这样在只装了运行库的容器里也能构建。Nax 自带链接器只接受静态 `.a`/`.o`，所以 native 示例使用：

```bash
--ld /usr/bin/ld \
--ldflags "-lc -ldl -lm -lX11 -lxcb \
  /usr/lib/x86_64-linux-gnu/libX11-xcb.so.1 \
  /usr/lib/x86_64-linux-gnu/libcairo.so.2 \
  <abs>/naxui/native/lib/libnaxui_native.a \
  -dynamic-linker /lib64/ld-linux-x86-64.so.2"
```

`shim.c` 里的 `__dso_handle` 是静态链接 libc 时补齐 `crtbegin` 符号所需的。WebView shim 另外用 `webkit_user_content_manager_register_script_message_handler` 注册 `naxui` 通道，并注入 `window.naxui.post`/`receive` 辅助函数。

## 已验证

- `nax test tests/tests.n`：40/40 通过；
- Web 计数器：`GET /health` 返回 `ok`；点击 `+1` 让计数从 0→1→2，Reset 回到 0；逐键输入 `张三` 后服务端重渲染，输入值、焦点路径、光标和选区都保持正确；
- Todo：初始 3 项、2 项未完成；添加后变为 4 项、3 项未完成；切换首项完成状态后为 4 项、4 项未完成；删除后回到 3 项、3 项未完成；
- Native：Xvfb 下窗口循环运行无崩溃；受控输入支持 IME UTF-8、preedit 状态、Tab 聚焦、方向键/Home/End、Shift 选区、Ctrl+A、Backspace/Delete、多行 Enter/上下行和鼠标定位；C 测试程序验证同进程及跨进程 UTF-8 剪贴板复制/粘贴；无头快照写出 480×620 PNG；
- Native GTK3 窗口：Xvfb + Mesa llvmpipe 下 `native: GTK3 + GtkGLArea window backend (:91)` 正常启动并持续渲染；480×620 截图与 Cairo 路径逐像素比较平均误差约 0.401/255，白卡片、主色按钮、文本和进度条均存在；
- Native 文本度量：Pango 实测 `Hello`/`你好`/`A` 在 16px 下分别为 41/32/10px；Native 无头 PNG 与 GL 字符串纹理缓存路径均正常出图，GTK 窗口截图仍包含完整文本；
- 后端描述符：Linux 二进制 `native.backend_name()` 返回 `linux-gtk3`、`native.backend_verified()` 为 `true`；portable 二进制返回 `portable-stub`、验证状态为 `false`，与文档一致；
- portable 构建：`scripts/build-portable.sh` 不链接 X11/Cairo/GTK/EGL，示例二进制启动后打印 scaffold 提示并以 `0` 退出，确认全部 `nu_*` 符号可链接；
- Native 打包：`scripts/package-native.sh` 产出 `dist/naxui-native-0.2.6-linux-x86_64.tar.gz` 与 SHA-256，归档内二进制、README、DESIGN、`package.toml`、`BUILD_INFO.txt` 齐全，解包后的 `naxui-native` 可启动；
- Native 回退：`NAXUI_NATIVE=gl` 打印 `native: EGL/GLES2 window backend`，`NAXUI_NATIVE=cairo` 打印 `native: Cairo window backend`，两者都在 Xvfb 下持续运行；
- Wayland：Weston headless backend 下设置 `GDK_BACKEND=wayland`，打印 `native: GTK3 + GtkGLArea window backend (wayland-naxui)` 并持续运行；
- Showcase：680×1040 PNG，包含 grid、wrap、滚动和语义树示例，内容未溢出画布；
- GPU：EGL/GLES2 可用时写出 520×380 `naxui-gpu.png`；圆角矩形/描边走 GPU 几何，缺角像素与圆角边界已抽样验证；缺少 EGL 时自动回退 Cairo；
- WebView：Xvfb 下 GTK3/WebKitGTK 4.1 窗口循环运行，静态 HTML、`eval`、页面→native→页面双向消息桥均已验证。

## 限制与路线图

当前明确不做/未完成：

- Native 输入框已支持 IME 提交文本、preedit 叠加层、剪贴板、多行输入、选区、鼠标光标、Home/End、Delete 和滚轮；
- 布局已支持 `flex-basis`、wrap、grid 和滚动容器，但还没有虚拟列表、嵌套滚动和完整 CSS flex/grid 语义；
- Native 无障碍已发布 role/label/hint 语义树 JSON 到 `_NAXUI_A11Y`，但 AT-SPI/D-Bus 屏幕阅读器桥接尚未完成；
- Native 窗口 GPU 路径是矩形/线段批处理 + Cairo 文字纹理合成，圆角用三角扇/折线弧段近似，还没有 glyph atlas、动画和图片管线；
- WebView 只覆盖 Linux GTK3 + WebKitGTK 4.1，已打通 `postMessage` 双向消息，但仍没有 macOS/Windows 后端；
- 没有动画、主题系统、SVG/图标、图片、富文本和 glyph atlas；
- macOS/Metal 与 Windows/D3D11 目前只有编译期描述符和 ABI 脚手架，没有真实窗口/GPU 实现，也没有在目标机验证；
- 没有窗口菜单、托盘、对话框、多窗口、热重载、安装器、签名和自动更新；Linux native tar.gz 打包已可用；
- Web 后端是整树重建，不支持并发用户隔离（状态在进程内全局）；
- 原生后端只验证 Linux GTK3（X11/Wayland）及其 EGL/Cairo 回退；macOS/Windows 需要各自的窗口和 GPU shim。

路线图优先级：

1. AT-SPI/D-Bus 屏幕阅读器桥接；
2. HarfBuzz shaping + glyph atlas，替换逐字符串纹理；
3. `node_t.path` + signal 订阅的局部重绘；
4. macOS/Windows 的真实窗口/GPU/WebView 后端、图片/图标、虚拟列表、富文本、动画/主题；
5. 多窗口、菜单/托盘/对话框桌面 API、安装器/签名/自动更新。

## 许可

MIT。示例和文档中的第三方项目名称仅用于比较与致谢。
