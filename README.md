# NaxUI

NaxUI 是面向 [Nax](https://github.com/naxlang/nax) 的 GUI 框架。它不是一个把别的 UI 体系翻译成 Nax 的绑定层，而是从 Nax 的值语义、类型前置语法、`struct`/`union`/`interface`/泛型、`mod` 包结构和 C FFI 出发，重新设计一套写起来像 Nax 的界面 API。

当前版本 **0.2.0** 提供三种后端：

- `naxui.web`：把同一棵节点树序列化为 HTML，用 `std/http` 接收事件并重新渲染；适合快速原型、远程预览和以后接入 WebView。
- `naxui.native`：通过一个很小的 C shim 调用 X11 + Cairo，在 Linux 桌面打开原生窗口；也可以离屏渲染 PNG，便于 CI/无头环境。
- `naxui.headless`：不创建 DOM、不打开窗口，直接输出节点树和布局盒，供测试、截图流水线或代码代理检查界面。

框架本身是一个 Nax library package（`naxui/package.toml`），示例放在同一个 package 的 `examples/` 下。

0.2 参考 MyGo 的交互和布局能力，补上了四块：

- **flex 子集**：`grow`/`shrink`、`min_w`/`max_w`、`min_h`/`max_h`、`stretch`；Native 布局与 Web 内联 CSS 同步。
- **真实 Web 输入**：逐键 `input` 事件，服务端重渲染后恢复焦点与光标，不再只在 `change`/Enter 时提交。
- **Native 文本编辑**：输入框可点击/Tab 聚焦，支持 ASCII 输入、Backspace 与焦点框；仍是受控组件。
- **基础可访问性**：Web 输出 `aria-label`、`progressbar`/`separator` 角色和 `:focus-visible` 样式。

## 快速开始

### 依赖

- Nax `v0.7.4` 或更新版本（本仓库使用源码构建的 `nax-src/build/nax`）。
- Web 后端只依赖 Nax 标准库 `std/http`。
- Native 后端需要 Linux 上的 X11 与 Cairo 运行库：`libX11`、`libcairo`、`libxcb`。构建 shim 需要 `gcc` 和 `ar`。
- 中文字体建议安装 Noto Sans CJK SC（本仓库的快照使用它）。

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

脚本会做三件事：

1. 用 `gcc -fPIC` 编译 `naxui/native/shim.c`；
2. 用 `ar` 打包成 `naxui/native/lib/libnaxui_native.a`；
3. 用 `--ld /usr/bin/ld` 和显式 `--ldflags` 链接 X11/Cairo 动态库。

如果没有 `DISPLAY`，程序仍会先写出 `naxui-native.png`，然后打印无显示器的提示并退出。CI 可以直接把这一步当作截图任务。

### 测试

```bash
cd naxui
NAX_ROOT="$(cd .. && pwd)/nax-src" \
  ../nax-src/build/nax test tests/tests.n
```

当前 21 个测试覆盖 signal、颜色、节点树、事件分发、布局、命中测试、canvas 接口、HTML 序列化、输入/复选框、文本换行、flex 增长/收缩/上限/拉伸、受控输入、可访问性标记和焦点盒查询。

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
| `ui.card()` | 带内边距、圆角、边框和白色底的面板 |
| `ui.text(s)` / `ui.heading(s)` / `ui.muted_text(s)` | 文本、标题、弱化说明 |
| `ui.button(label)` / `ui.primary_button(label)` | 次要/主要按钮 |
| `ui.input(placeholder)` / `ui.input_value(placeholder, value)` | 文本输入框；带初值/受控值时用 `input_value`（Web 逐键，Native 支持 ASCII 编辑） |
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
| `.min_w(n)` / `.min_h(n)` / `.max_w(n)` / `.max_h(n)` | 尺寸约束 |
| `.stretch()` | 在交叉轴撑满父内容 |
| `.bg(color)` / `.fg(color)` | 背景/前景色 |
| `.font(n)` / `.bold()` | 字号/粗体 |
| `.radius(n)` / `.border(color, width)` | 圆角/边框 |
| `.align(ui.align_t.CENTER)` / `.center()` | 对齐 |
| `.with_children([...])` / `.add(node)` | 设置/追加子节点 |
| `.set_checked(bool)` / `.set_disabled(bool)` | 状态 |
| `.set_text(s)` | 设置输入框/文本节点的内容（配合受控输入） |
| `.named(s)` | 给节点一个可读 key，便于 headless 调试 |
| `.on_click(fn() { ... })` | 点击 |
| `.on_input(fn(string) { ... })` | 输入 |
| `.on_change(fn(bool) { ... })` | 复选框状态变化 |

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
native.run('Title', 480, 560, view)      // X11 窗口
native.snapshot(view(), 480, 560, 'x.png') // 无头 PNG
```

```nax
import naxui.headless as headless
println(headless.tree(root))
println(headless.boxes(root, 720))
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
}
```

`native` 里的 `surface_t:canvas_t` 把每个方法转发给 C shim；测试里的 `fake_canvas_t` 只统计调用次数。以后接 GPU、SVG、终端或图片后端，只需要实现这五个方法。

## 架构

```mermaid
flowchart TD
    View["视图函数 fn():node_t"] --> Tree["node_t 值树"]
    Tree --> Layout["layout: flex 子集 + 文本换行"]
    Layout --> Boxes["box_t 布局盒"]
    Boxes --> Paint["core.paint(canvas_t)"]
    Paint --> Native["native.surface_t -> C shim -> X11/Cairo"]
    Tree --> HTML["web.html -> HTML/CSS"]
    HTML --> HTTP["std/http: GET / + POST /event"]
    Boxes --> Headless["headless.tree / headless.boxes"]
    Event["click/input/change"] --> Dispatch["ui.dispatch / ui.tap"]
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
    shim.c                 # X11 + Cairo C shim
    lib/libnaxui_native.a  # 构建产物
  headless/
    headless.n             # 无 DOM 后端
  examples/
    web_counter/            # Web 计数器
    todo/                   # Web todo（动态列表、增删、勾选）
    native_counter/         # Native 计数器 + PNG
    showcase/               # 全组件展示 + PNG
  scripts/build-native.sh
  tests/tests.n
```

## 与 MyGo 的比较

| 维度 | MyGo | NaxUI 0.2 |
| --- | --- | --- |
| 视图模型 | 视图是应用状态的 Go 函数；原生 UI 通过 `ui.Column(c).Children(func(){...})` 命令式构造 | 视图是 `fn():node_t`；`node_t` 值链返回新树，子节点是真正的 `[node_t]` |
| 状态 | Go 闭包/字段 | `signal<T>` + 普通 Nax `struct` |
| 原生渲染 | Go 自绘 GPU，不依赖 WebView | Cairo + X11 C shim，Nax 负责布局和绘制指令 |
| Web 模式 | 系统 WebView 承载网页，Go 通过生成的 TS 客户端通信 | 同一棵节点树序列化为 HTML；事件 POST 回 Nax 进程，后续可接 nature-webview |
| 事件 | `Clicked()` 轮询式 API | `event_t` tagged union + `on_click`/`on_input`/`on_change` 闭包 |
| 交互/布局 | flexbox/grid、GPU 动画、原生 IME、无障碍 | flex 子集、Web 逐键输入、Native ASCII 编辑、Web `aria-*` 基础 |
| 交付 | 单文件 Go 二进制，带完整桌面 API | Nax library package + 示例；窗口/菜单/托盘/打包仍在路线图 |

NaxUI 借用了 MyGo 最重要的判断：**视图就是状态的函数**。区别在于 Nax 的值语义让“构造一棵新树”非常自然，不需要在 builder 和回调之间来回切换；同时 Nax 的泛型/union/interface 足以把 signal、事件和后端抽象直接写进语言，而不是生成 TypeScript 或依赖反射。

## 与 NSGo 的比较

| 维度 | NSGo | NaxUI 0.2 |
| --- | --- | --- |
| 组件 | `func Root(cx *core.Scope) core.Node`，组件只运行一次 | 组件就是返回 `node_t` 的 Nax 函数；默认每次事件重新执行 |
| 更新 | signal 只更新读取它的部分，保留节点树 | 先做事件驱动的整树重建；signal 订阅为未来细粒度更新留接口 |
| 样式/布局 | flexbox、grid、CSS/Tailwind、主题、动画 | column/row + grow/shrink/min/max/stretch、pad/gap/fill/align、文本换行；Web 端用内联 CSS |
| 平台 | 各平台原生控件，覆盖桌面/移动/手表/小程序 | 0.2 聚焦 Linux X11 + Web + headless；`canvas_t` 预留其他后端 |
| 测试 | `nsgotest` 模拟按键、输入、截图 | headless 树/布局检查 + `nax test` 单元测试 + Native PNG 快照 |
| 工具链 | `nsgo` CLI 创建、热更新、打包、DevTools | 0.2 提供 `scripts/build-native.sh` 和示例构建命令 |

NSGo 的“组件只运行一次 + 细粒度 signal”在超大型界面上更省，但对编译器/运行时要求更高。NaxUI 选择先实现可验证的 immediate-mode 路径：事件后重新执行视图函数，布局和绘制都是纯值操作，GC 回收旧树；这在 Nax 的 `.n` 模式（带 GC、协程调度）下实现成本低、行为可预测。后续可以在 `node_t.path` 和 signal 订阅的基础上做按路径的局部重绘。

## 与 nature-webview / WebView 路线

`nature-webview` 证明了 Nax 可以通过 C FFI 驱动系统 WebView。NaxUI 0.2 的 Web 后端暂时不嵌入 WebView，而是把 HTML 交给任意浏览器/HTTP 客户端：

- 好处：无头环境、远程开发、CI 截图和审查链接都不需要 GUI；
- 代价：事件需要经过 HTTP 往返，输入延迟和离线能力不如嵌入式 WebView；
- 路线：`web.html` 的序列化协议与事件路径已经稳定，接入 `nature-webview` 时只需要把同一份 HTML 注入 WebView，并把 `postMessage` 转成 `ui.dispatch`。

## 实现细节

### 布局

布局是两阶段递归：

1. `measure(node, avail)` 计算自然尺寸：文本按 UTF-8 字符估算宽度并换行，按钮按文本 + 内边距，容器累加子节点和 `gap`；
2. `arrange(node, path, x, y, w, h)` 生成 `box_t` 树：column 从上到下、row 从左到右；主轴按 `grow`/`shrink` 权重分配剩余空间，再用 `min_*`/`max_*` 夹紧；交叉轴按 `align_t` 定位，`fill()`/`stretch()` 撑满父内容。

文本宽度是近似值（ASCII 0.55em、CJK 1em）。这样做的好处是布局完全确定、跨后端一致、单元测试稳定；代价是字体差异会有几像素偏差。后续可以把 `text_width` 换成后端字体度量回调。0.2 的 flex 是子集：支持 grow/shrink、min/max 和 stretch，不支持 `flex-basis`、wrap、grid、滚动容器。

### Web 事件协议

- 初始 `GET /` 返回完整 HTML；
- 可交互节点带 `data-path`、`data-click`/`data-input`/`data-change`；
- 页面脚本用事件委托监听点击、逐键 `input`、复选框 `change`，`fetch POST /event` 发送 `path`、`event`、`value`；
- 服务端解析表单（`net.url.decode`）、重新执行视图函数、`ui.dispatch` 触发闭包，再返回 `#naxui-root` 片段；
- 前端用 `outerHTML` 替换根节点，事件监听器挂在 `document` 上，因此不需要重新绑定；重渲染后按 `data-path` 恢复输入焦点和光标位置。
- 可访问性输出包括 `aria-label`、`role="progressbar"`/`role="separator"`、`aria-valuenow` 和 `:focus-visible` 焦点环。

### Native shim

`native/shim.c` 只暴露 C ABI 原语：

- `nu_open`/`nu_poll`/`nu_present`/`nu_close`：X11 窗口和事件；
- `nu_rect`/`nu_stroke`/`nu_line`/`nu_text`/`nu_clear`：Cairo 绘制；
- `nu_snapshot_begin`/`nu_snapshot_end`：Cairo image surface + PNG。

Cairo 通过稳定 C ABI 调用，不依赖 cairo 头文件；这样在只装了运行库的容器里也能构建。Nax 自带链接器只接受静态 `.a`/`.o`，所以 native 示例使用：

```bash
--ld /usr/bin/ld \
--ldflags "-lc -lX11 -lxcb \
  /usr/lib/x86_64-linux-gnu/libX11-xcb.so.1 \
  /usr/lib/x86_64-linux-gnu/libcairo.so.2 \
  <abs>/naxui/native/lib/libnaxui_native.a \
  -dynamic-linker /lib64/ld-linux-x86-64.so.2"
```

`shim.c` 里的 `__dso_handle` 是静态链接 libc 时补齐 `crtbegin` 符号所需的。

## 已验证

- `nax test tests/tests.n`：21/21 通过；
- Web 计数器：`GET /health` 返回 `ok`；点击 `+1` 让计数从 0→1→2，Reset 回到 0；逐键输入 `张三` 后服务端重渲染，输入值、焦点路径和问候语都保持正确；
- Todo：初始 3 项、2 项未完成；添加后变为 4 项、3 项未完成；取消首项完成状态后为 4 项、4 项未完成；删除后回到 3 项、3 项未完成；
- Native：Xvfb 下窗口循环运行 3 秒无崩溃；XTest 发送 Tab+a+b+c+Backspace 后，像素变化只落在输入框/问候语区域；无头快照写出 480×560 PNG，内容边界 52..427，未溢出画布；
- Showcase：680×820 PNG，长中文文本换行后内容边界 55..624，纵向 55..791，未溢出画布。

## 限制与路线图

当前明确不做/未完成：

- Native 输入框已支持 ASCII 编辑、Tab 聚焦、Backspace/Delete、焦点框和受控输入，但暂不支持 IME、选区、鼠标光标定位、多行输入和剪贴板；
- 布局是 flex 子集：支持 grow/shrink、min/max、stretch，没有 `flex-basis`、wrap、grid、滚动容器和虚拟列表；
- 可访问性只有 Web 基础：`aria-label`、`role`、`:focus-visible` 和 reduced-motion；Native 尚未暴露无障碍树；
- 没有动画、主题系统、SVG/图标、图片、富文本和字体度量；
- 没有窗口菜单、托盘、对话框、多窗口、热重载、打包/签名/更新；
- Web 后端是整树重建，不支持并发用户隔离（状态在进程内全局）；
- 原生后端只验证 Linux X11；macOS/Windows 需要各自的 shim 或 GPU 后端。

路线图优先级：

1. `native` 输入法、选区、鼠标光标定位和剪贴板；
2. `node_t.path` + signal 订阅的局部重绘；
3. `nature-webview` 适配器，把 HTML/事件协议接进系统 WebView；
4. `flex-basis`/wrap/grid、图片/图标、滚动/虚拟列表；
5. 主题、动画、Native 无障碍与多窗口桌面 API；
6. macOS/Windows 后端和打包工具链。

## 许可

MIT。示例和文档中的第三方项目名称仅用于比较与致谢。
