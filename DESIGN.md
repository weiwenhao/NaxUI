# NaxUI 设计札记

这份文档记录 0.2 版本为什么这样切分，以及哪些地方是刻意留下的扩展点。

## 1. 先让节点树成为 Nax 的值

Nax 的 `struct` 默认是值语义，`new` 才显式分配堆对象。GUI 框架如果强迫用户维护一棵长期存活的引用树，就会很快遇到别名、生命周期和“谁负责销毁”的问题。NaxUI 的选择是：

- `node_t` 是普通 `struct`，字段包含 `[node_t] children`；
- 所有修饰符都是 `fn node_t.xxx(self, ...):node_t`，返回新值；
- 视图函数每次返回一棵完整的新树，旧树交给 GC；
- 只有 signal/state 这类需要跨渲染共享的对象使用 `ref<T>`。

这与 Nax 的语法气质一致：类型前置、没有隐藏的 builder、没有 `this` 生命周期。`with_children([...])` 就是数组字面量，事件就是闭包，读起来像在写数据而不是配置框架。

## 2. 为什么是 immediate mode，而不是保留树 + diff

NSGo 的“组件只运行一次、signal 只更新读取它的部分”适合超大界面，但需要更复杂的依赖追踪和节点身份管理。NaxUI 0.2 优先验证一条更短的路：

1. 事件到达；
2. 执行事件闭包，更新 signal/普通 struct；
3. 重新执行视图函数，得到新树；
4. 重新布局、重绘。

优点：

- 行为可预测，测试只需比较树/布局；
- 没有 diff 算法，也没有“组件是否应该重跑”的心智负担；
- Nax `.n` 有 GC，重建小树的成本可以接受。

缺点：

- 大树会重复布局/绘制；
- 输入焦点、光标、动画需要额外的身份保持（例如 `node_t.key` 和路径）。

NaxUI 0.2 已经用稳定下标路径保持交互身份：Web 在根片段替换后按 `data-path` 恢复输入焦点和 `selectionStart`，Native 用焦点路径在 `box_t` 树中画焦点框，并把按键转换成同一套 `input_event`。还没有做的是局部 diff、动画状态保持和按路径的增量更新；`signal_t<T>` 的 subscriber 列表留作这些工作的插入点。

## 3. 事件是 union，不是字符串 switch

Nax 支持 tagged union 与 `match ... is T v ->` 绑定。NaxUI 把点击、输入、状态变化建模为：

```nax
type event_t = union {
    click_ev_t click
    input_ev_t input
    change_ev_t change
}
```

这比 `{type: string, payload: any}` 更贴近 Nax：编译器能检查分支，新增事件类型时 `match` 会强制更新。Web 把表单字符串解析成 `event_t`，Native 把 X11 事件转换成同一套 `event_t`，headless 直接构造它。

## 4. canvas_t 是后端的唯一契约

核心绘制不直接调用 Cairo，而是面向：

```nax
type canvas_t = interface {
    fn clear(...)
    fn rect(...)
    fn stroke(...)
    fn line(...)
    fn text(...)
}
```

五个原语足够画出 0.2 的所有组件。`native.surface_t` 把它们转发给 C shim，测试里的 `fake_canvas_t` 只计数。未来加 GPU/SVG/终端后端，不需要改 `core.paint`。

## 5. 布局为什么先实现 flex 子集

0.1 的 column/row 只解决“能验证”的场景：卡片、按钮行、表单、列表。0.2 参考 MyGo 的布局能力，补上了最常用的 flex 子集：主轴 `grow`/`shrink`、尺寸 `min_*`/`max_*`、交叉轴 `fill`/`stretch`。

实现仍然是确定性的两阶段布局：

1. `measure` 计算自然尺寸，并按 min/max 夹紧；
2. `arrange` 先累加主轴基础尺寸和 `gap`；有剩余空间时按 `grow` 权重分配并尊重 `max`，空间不足时按 `shrink` 权重收缩但不低于 `min`；
3. 交叉轴按 `align_t` 定位，`fill`/`stretch` 撑满父内容。

Web 端把同一组约束翻译成内联 `flex-grow`/`flex-shrink`/`min-*`/`max-*`/`align-self`，让两个后端的意图保持一致。文本换行按 UTF-8 字符做贪心切分，CJK 不会因为按字节切而出现乱码。

仍未实现 `flex-basis`、wrap、grid、滚动容器和虚拟列表；这些需要更完整的约束传播和滚动状态，但不要求推翻节点 API。

## 6. Native 为什么用 X11 + Cairo，而不是 WebView/GPU

- 目标环境已有 X11/Cairo，依赖最小；
- Cairo 能直接输出 PNG，方便无头验证；
- X11 事件循环简单，足以证明点击、复选框、重绘链路；
- C shim 保持了 Nax 的 C FFI 能力边界，不把平台细节泄进 `core`。

这不是最终形态。真正的跨平台桌面后端需要 macOS/Windows 窗口层、字体度量、输入法、无障碍和 GPU；`canvas_t` 和 `surface_t` 是这些工作的插入点。

## 7. Web 为什么先做服务端 HTML

服务端渲染让框架在没有浏览器、没有 Node、没有打包器的环境里也能验证：

- `GET /` 返回完整页面；
- `POST /event` 接收路径和值，返回根片段；
- 事件委托让替换根节点后仍然可用，输入使用逐键 `input` 事件而不是只在 `change`/Enter 时提交；
- 替换后按 `data-path` 恢复焦点，并把 `selectionStart` 写回新输入框；
- `std/http` 和 `std/net.url` 都是 Nax 标准库，没有额外依赖。

这同时为 `nature-webview` 准备了协议：HTML 序列化和事件路径已经确定，接入 WebView 时只需替换传输层（HTTP POST → `postMessage`）。

## 8. 0.2 对 MyGo 的参照

MyGo 在 Linux 上的原生后端使用 GTK 3、`GtkGLArea`、OpenGL 和 Pango，能力完整但也把窗口、GPU、字体和输入法的平台细节带进框架。NaxUI 0.2 不复制这条栈，而是用 X11 + Cairo 保留一条依赖最少、可在无头 CI 中输出 PNG 的验证路径。

从 MyGo 借来的方向是“视图是状态的函数”、flex 布局、受控输入和可访问性语义；0.2 先实现其中能在 Nax 值语义和三种后端上保持一致的部分。Native 仍缺 IME/选区/鼠标光标，Web 仍缺完整的浏览器级键盘行为，这些差距会在后续版本补齐。

## 9. 已知取舍

- 文本宽度是估算值，不是字体真实 advance；不同字体会有几像素差异；
- Native 输入已支持 ASCII 编辑、Tab 聚焦、Backspace/Delete 和焦点框，但还没有 IME、选区、鼠标光标和剪贴板；Web 输入逐键提交并在重渲染后恢复焦点与光标；
- 布局是 flex 子集，没有 `flex-basis`、wrap、grid 和滚动容器；
- Web 有无障碍基础标记和焦点样式，Native 还没有无障碍树；
- 状态在进程内，多用户 Web 会共享；生产需要 session/状态隔离；
- 没有并发渲染锁；Native 单窗口单线程，Web 由 `std/http` 协程调度；
- `signal_t<T>` 的订阅是同步调用，没有批处理/去重。

这些取舍在 0.2 是刻意选择：先把“Nax 写 UI 是什么样”跑通，再逐项替换成更复杂的实现。
