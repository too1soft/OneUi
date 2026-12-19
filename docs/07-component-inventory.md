# OneUI 组件清单

跨平台更新：组件表的主线成熟度以 Windows 为基线。Linux X11/Wayland 已在 WSLg 构建运行，
Cocoa 已接入源码但未构建；运行时服务和原生验收状态见 [后端矩阵](37-native-desktop-backends.md)。
不要把下面的 C++/C/Rust API 覆盖列解读为每个操作系统都已验收。

本文是当前工作区的组件与语言覆盖总表。它回答三个问题：

1. 组件现在是否真正实现；
2. C++、C ABI 和安全 Rust 是否都能使用；
3. 已知边界是什么。

权威签名仍以 `include/oneui`、`oneui_c_api.h` 和 Rust crate 为准。

## 标记说明

| 标记 | 含义 |
| --- | --- |
| 主线 | 有当前产品/示例和行为测试支撑，可用于 Win32 主线；不等同于稳定版 API 承诺 |
| 可用 | 核心行为可用，有明确高级能力缺口 |
| 实验 | API/测试已存在，但仍需要更多真实产品或平台验收 |
| ✓ | 该语言层有公开入口 |
| raw | 可从 `oneui-sys` 直接调用 C ABI，但安全 Rust 尚无同名包装 |
| — | 当前没有公开入口 |

## 基础运行时

| 能力 | 公开头文件 | 成熟度 | C++ | C ABI | safe Rust | 当前说明 |
| --- | --- | --- | --- | --- | --- | --- |
| Geometry / Color | `geometry.h`, `color.h` | 主线 | ✓ | POD | ✓ | Point/Rect/Size/Insets/Color 与逻辑像素基础 |
| Canvas | `canvas.h` | 主线 | ✓ | — | — | 图元、文字、渐变、阴影、clip、viewport、像素帧；支持保序圆角矩形批量入口，主要由控件实现使用 |
| Widget | `widget.h` | 主线 | ✓ | ✓ | ✓ | frame、preferred size、disabled、visible、focus、class/style node、tooltip、语义 |
| View | `view.h` | 主线 | ✓ | 间接 | 间接 | 子树、深层命中、焦点链、tooltip 查询、elevated paint routing |
| Animation | `animation.h`, `style_transition.h` | 可用 | ✓ | 间接 | 间接 | easing、数值/颜色/StyleBox 过渡与 animation frame |
| State / Binding | `reactive.h` | 主线 | ✓ | — | Rust 自有状态 | 轻量订阅与绑定；C ABI 通过 setter/callback 表达 |
| SelectionModel | `selection_model.h` | 主线 | ✓ | 通过控件 | `SelectionMode` | 单/多选、Ctrl/Shift range、active/anchor |
| Icon | `icon.h` | 主线 | ✓ | ✓ | ✓ | 统一 IconSymbol 与 primitive；新增左右 Chevron |
| Clipboard | `clipboard.h` | 主线 | ✓ | ✓ | ✓ | Win32 系统文本剪贴板，UTF-8 与 UTF-16 兼容入口 |

## 布局与容器

| 组件 | 头文件 | 成熟度 | C++ | C ABI | safe Rust | 关键能力/限制 |
| --- | --- | --- | --- | --- | --- | --- |
| `Stack` | `layout/stack.h` | 主线 | ✓ | ✓ | ✓ | 行/列、gap、padding、align、flex child；可查询内容宽高；无完整 flexbox |
| `Grid` | `layout/grid.h` | 可用 | ✓ | — | — | 固定列网格；无 span/fr/minmax |
| `ReorderableGrid` | `layout/reorderable_grid.h` | 主线 | ✓ | ✓ | ✓ | 响应式列、稳定 ID、内部重排请求、外部拖拽；产品提交数据顺序 |
| `Wrap` | `layout/wrap.h` | 可用 | ✓ | — | — | 自动换行排列；高级对齐策略有限 |
| `Panel` | `layout/panel.h` | 主线 | ✓ | ✓ | ✓ | 单内容 surface、padding、背景、边框、圆角、阴影 |
| `ScrollView` | `layout/scroll_view.h` | 主线 | ✓ | ✓ | ✓ | 横纵偏移、滚轮平滑过渡、thumb、键盘滚动、内容尺寸 |
| `SplitView` | `layout/split_view.h` | 主线 | ✓ | ✓ | ✓ | 横/纵双栏、ratio、gap、最小范围、拖拽、changed/committed 回调 |
| `OverlayHost` | `layout/overlay_host.h` | 主线 | ✓ | ✓ | ✓ | 普通/anchored/modal overlay、层级、焦点、外部 pointer、嵌套越界命中 |
| `DockView` | `layout/dock_view.h` | 可用 | ✓ | — | — | 固定桌面区域组合；不是通用 docking system |
| `DockWorkspace` / `DockSurface` / `FloatingFrame` | Rust `layout/workspace*.rs`、`layout/floating_frame.rs` | 可用 | — | 通过基础控件 | ✓ | 递归分栏、浮动、隐藏恢复、快照、焦点保留、拖拽命中测试与缩放辅助；通用拖放控制器尚待在 OneUI 内整合，见[专题](workspace-docking.md) |
| `TopBar` | `layout/top_bar.h` | 可用 | ✓ | ✓ | raw | leading/actions/padding/gap；safe Rust 无专用包装 |
| `AppShell` | `layout/app_shell.h` | 主线 | ✓ | ✓ | raw | sidebar/header/content/footer、footer 跨 sidebar 与响应式显示 |
| `ProductShell` | `layout/product_shell.h` | 可用 | ✓ | ✓ | raw | 产品工作台几何 helper 与 sidebar/topbar/status slots |
| `WindowTitleBar` | `controls/window_title_bar.h` | 主线 | ✓ | ✓ | ✓ | 自绘 caption 按钮、leading/accessory、CSS variant、显式 presentation、最大化状态 |

## 文本、按钮与表单

| 组件 | 头文件 | 成熟度 | C++ | C ABI | safe Rust | 关键能力/限制 |
| --- | --- | --- | --- | --- | --- | --- |
| `Label` | `controls/label.h` | 主线 | ✓ | ✓ | ✓ | UTF-8/UTF-16 文本、共享段落布局、字体、对齐、绑定、行内富文本 span、可选中文本并复制 |
| `ImageView` | `controls/image_view.h` | 可用 | ✓ | ✓ | ✓ | 复制 RGBA 图片；contain/cover/stretch/原始尺寸、双轴对齐、圆角和背景 |
| `Button` | `controls/button.h` | 主线 | ✓ | ✓ | ✓ | variant、图标、trailing text、状态样式、鼠标/键盘激活 |
| `IconButton` | `controls/icon_button.h` | 主线 | ✓ | ✓ | ✓ | 图标按钮、tooltip、focus、callback |
| `InteractiveSurface` | `controls/interactive_surface.h` | 主线 | ✓ | ✓ | ✓ | 自定义内容 surface、click、pointer activated/moved、hover、context menu |
| `TextField` | `controls/text_field.h` | 主线 | ✓ | ✓ | ✓ | 单行编辑、选择、撤销/重做、粘贴、只读、密码、前后图标、submit |
| `TextArea` | `controls/text_field.h` | 可用 | C++ multiline | ✓ | ✓ | 多行、默认按词换行、字素编辑、绑定 `@submit` 后按 Enter 提交 |
| SearchBox | C ABI 组合入口 | 可用 | 用 TextField 组合 | ✓ | 用 TextField 组合 | 搜索语义便捷构造，不是独立 C++ 类 |
| `Checkbox` | `controls/checkbox.h` | 主线 | ✓ | ✓ | ✓ | checked 状态、绑定/回调、键盘与默认语义 |
| `Switch` | `controls/switch.h` | 主线 | ✓ | ✓ | ✓ | 二元状态、绑定/回调 |
| `RadioGroup` | `controls/radio_group.h` | 可用 | ✓ | ✓ | raw | 横/纵布局、selected index、callback |
| `Slider` | `controls/slider.h` | 可用 | ✓ | ✓ | ✓ | min/max/step、键盘/拖动、Begin/Update/Commit/Cancel；Rust SliderHandle 合并后台进度 |
| `Select` | `controls/select.h` | 主线 | ✓ | ✓ | ✓ | 单选、键盘、light dismiss、稳定 viewport 内翻转；非多选 combobox |
| `FormField` | `controls/form_field.h` | 可用 | ✓ | — | — | label、required、helper/error 与子控件语义传播 |
| `ValidationMessage` | `controls/validation_message.h` | 可用 | ✓ | — | — | 表单错误/提示文本 surface |
| `ButtonBridge` | `controls/button_bridge.h` | 可用 | ✓ | — | — | 产品自绘按钮几何/状态 helper，不是额外控件 |
| `TextInputBridge` | `controls/text_input_bridge.h` | 可用 | ✓ | — | — | 产品输入框布局 helper，不替代 TextField |

## 导航与数据组件

| 组件 | 头文件 | 成熟度 | C++ | C ABI | safe Rust | 关键能力/限制 |
| --- | --- | --- | --- | --- | --- | --- |
| `Tabs` | `controls/tabs.h` | 主线 | ✓ | ✓ | ✓ | equal/compact、内容测量、图标、overflow wheel、Home/End、close/context/reorder 请求、原位标题编辑 |
| SegmentedControl | C ABI 组合控件 | 可用 | 产品 helper | ✓ | ✓ | 少量互斥模式；不要代替工作区 Tabs |
| `NavItem` | `controls/nav_item.h` | 主线 | ✓ | ✓ | ✓ | sidebar 图标/文本/selected/click |
| `List` | `controls/list.h` | 主线 | ✓ | ✓ | ✓ | 小数据集、title/detail、单选与 frame 查询；非虚拟化 |
| `VirtualList` | `controls/virtual_list.h` | 主线 | ✓ | ✓ | ✓ | 普通 title/detail 与富 badge/trailing/indicator 行、原位/worker 更新、固定行高虚拟化、选择与重排 |
| `TreeView` | `controls/tree_view.h` | 主线 | ✓ | ✓ | ✓ | stable id/parent id、展开、选择、重排请求、外部 drop target |
| `Table` | `controls/table.h` | 主线 | ✓ | ✓ | ✓ | 结构化行列、可见行绘制、滚动、选择、激活、F2/Delete、context、reorder、外部 drag |
| `Menu` | `controls/menu.h` | 主线 | ✓ | ✓ | ✓ | header/item/separator/disabled/danger、动态 clear、activation |
| `Popup` | `controls/popup.h` | 主线 | ✓ | ✓ | ✓ | anchor/rect、placement、modeless/light-dismiss/modal、Escape、viewport clamp |
| `Dialog` | `controls/dialog.h` | 主线 | ✓ | ✓ | ✓ | 标题/副标题/图标/内容/操作/关闭，通常挂到 OverlayHost |
| `Tile` | `controls/tile.h` | 可用 | ✓ | ✓ | raw | title/subtitle/leading/trailing symbol/click |

### Table 当前没有内置的能力

- 排序和筛选模型；
- 列宽拖拽与列重排；
- 单元格 editor 或 data-binding adapter；
- 可变行高；
- 产品数据自动重排。

`onEditRequested` / `onDeleteRequested` / `onReorderRequested` 是命令请求，产品仍是数据源。

## 反馈、状态与视觉组件

| 组件 | 头文件 | 成熟度 | C++ | C ABI | safe Rust | 关键能力/限制 |
| --- | --- | --- | --- | --- | --- | --- |
| `Card` | `controls/card.h` | 主线 | ✓ | ✓ | raw | 内容 surface 与标准阴影 |
| `Badge` | `controls/badge.h` | 主线 | ✓ | ✓ | raw | neutral/success/warning/danger/accent |
| `IconBadge` | `controls/icon_badge.h` | 可用 | ✓ | ✓ | raw | 图标、accent、stroke width |
| `ProgressBar` | `controls/progress_bar.h` | 主线 | ✓ | ✓ | ✓ | 0..1 确定进度、180ms 平滑追随与低干扰未知进度模式 |
| `Sparkline` | `controls/sparkline.h` | 主线 | ✓ | ✓ | ✓ | 0..1 sample、clamp、网格、折线、末端点；非交互图表 |
| `TimeSeriesChart` | `controls/time_series_chart.h` | 可用 | ✓ | ✓ | ✓ | 多序列、显式数值范围、阈值、折线/面积、指针与键盘检查；数据采集和时间标签由产品负责 |
| `Separator` | `controls/separator.h` | 主线 | ✓ | — | — | 横/纵分隔和样式 |
| `StateView` | `controls/state_view.h` | 主线 | ✓ | ✓ | ✓ | 空/错/加载等状态的图标、标题、说明、操作 |
| `StatusStrip` | `controls/status_strip.h` | 可用 | ✓ | ✓ | raw | title/message/主次操作、主操作 link 展示与 trailing icon |
| `Toast` | `controls/toast.h` | 可用 | ✓ | ✓ | raw | title/message/icon/actions/close；队列与自动超时由产品管理 |

## 专用视图

| 组件 | 头文件 | 成熟度 | C++ | C ABI | safe Rust | 关键能力/限制 |
| --- | --- | --- | --- | --- | --- | --- |
| `TerminalView` | `controls/terminal_view.h` | 主线 | ✓ | ✓ | ✓ | 网格/cell diff、宽字符、样式、路径选择、软换行复制、粘贴、光标、viewport、鼠标协议、超链接、raw key、行号 |
| `LogView` | `controls/log_view.h` | 主线 | ✓ | ✓ | ✓ | 结构化彩色行、append/replace/clear、等宽绘制、内容高度 |
| `RealtimeFrameView` | `controls/realtime_frame_view.h` | 可用 | ✓ | ✓ | ✓ | 最新帧覆盖、所有权移交完整帧、最多 64 个批量脏矩形、Rust worker 合并、BGRA/RGBA blit、Fit/Fill/Stretch/Actual；NV12 未实现 |
| `RemoteInputRegion` | `controls/remote_input_region.h` | 可用 | ✓ | ✓ | ✓ | pointer/raw-key、IME/Unicode committed text、可打印键去重、坐标归一化、远端坐标、release-all；远程协议注入与安全策略由产品负责 |

## 平台与系统能力

| 能力 | C++ | C ABI | safe Rust | 当前状态 |
| --- | --- | --- | --- | --- |
| Window create/show/run/close | ✓ | ✓ | ✓ | Win32 主线 |
| Window activation callback | ✓ | ✓ | ✓ | 顶层窗口激活变化，可用于暂停/恢复产品动态内容 |
| Weak focus bookmark | — | ✓ | ✓ | UI 线程弱引用，恢复已挂载可见控件，不主动激活 OS 窗口 |
| Borderless/fullscreen/topmost/resizable | ✓ | ✓ | ✓ | Win32 主线 |
| Placement round trip | ✓ | ✓ | ✓ | 恢复时验证可见 work area |
| Logical/pixel size + DPI | ✓ | ✓ | ✓ | 可查询，后端负责缩放 |
| Raw key | ✓ | ✓ | ✓ | 窗口级优先 callback，焦点丢失重置 modifier |
| Title-bar drag/interactive insets | ✓ | ✓ | ✓ | 用于标题栏中的 Tabs/Search 等可点击附件 |
| Clipboard | ✓ | ✓ | ✓ | 文本 |
| File/folder dialog | 平台方法 | ✓ | ✓ | Win32 owner-bound native dialog，含多文件选择 |
| Confirm / prompt | 平台方法 | ✓ | ✓ | UI-thread 与 blocking worker 形式 |
| Tray / notification | 平台实现 | ✓ | raw | show/hide/menu/notification |
| Monitor enumeration | ✓ | 平台内部/产品使用 | — | bounds/work area/scale/primary/name |
| Layout snapshot JSON | 平台诊断 | ✓ | ✓ | 同步 commit，脱敏，包含 overlays 和真实 frame |
| Tooltip presentation | ✓ | setter | setter | 深层 visible/enabled child 优先 |

## 样式覆盖

公开 StyleSheet 支持：

- tag、`.class`、组合 class 与伪状态；
- `:hover`、`:active`、`:focus`、`:disabled`、`:selected`、`:read-only`；
- custom property 和 `var(--token)`；
- background/color/border/radius/padding/gap/width/height/font/outline/opacity/shadow；
- scrollbar color/width、grid minimum column width、transition duration/easing；
- Button、TextField、Select、ProgressBar、Popup、List、Table、TreeView、InteractiveSurface、Card 等 typed adapter。

不支持浏览器 DOM、cascade inheritance、flex/grid CSS 语法、媒体查询或任意 CSS 属性。

## 可访问性状态

已实现：

- Widget role/name/description/value/state；
- Button、TextField、Checkbox、Select、Slider、RadioGroup、Tabs、List、Table 等默认语义；
- FormField 的 label/helper/error 传播；
- 布局 JSON 中的脱敏语义摘要。

未完成：

- Win32 UI Automation provider/语义树桥；
- 完整读屏、自动化客户端和平台 action pattern；
- 所有复合控件的 child-level 平台节点。

因此当前文档只声明“有可访问性语义元数据”，不声明“完整系统无障碍支持”。

## 测试覆盖

当前按领域拆分的 CTest 目标覆盖：

- 通用控件、Tabs、Table、Sparkline、TextField、tooltip；
- SelectionModel；
- OverlayHost、Popup、嵌套 overlay 与 Select；
- ScrollView、Stack、Panel；
- RealtimeFrameView、RemoteInputRegion；
- TerminalView、TreeView；
- C ABI（含独立工作区原语场景）、ABI 同步、布局树快照、显示器与 Win32 backend contract。

共享 `RecordingCanvas` 与 fixture 位于 `tests/support/`；实际目标清单以 `ctest -N` 为准。

Rust workspace 另外覆盖 safe wrapper、结构化数组、handle 合并更新、回调 Drop、panic 捕获与
窗口线程 dispatcher。

## 采用建议

- 新产品页面优先使用“主线”组件；
- “可用”组件在采用前写清产品所需缺口并补行为测试；
- “实验”组件需要真实运行环境压力/输入验证；
- 大数据列表使用 VirtualList；多列数据使用 Table；层级数据使用 TreeView；
- 任何重排 callback 都视为请求，数据层成功后再更新 UI；
- 需要跨线程更新时使用 dispatcher/handle，不直接跨线程调用控件；
- 需要像素级布局审计时使用布局 JSON + 同视口截图，两者不能互相替代。

## 新增效果与内容过渡（C++／声明式）

| 能力 | 当前入口 | 范围 |
|---|---|---|
| 多色标渐变 | `Canvas::fillGradient`、严格 CSS `background` | 2至32色标；Stack／Scroll、Button、Input／SearchInput；Skia 软件与 GPU |
| 真实内阴影／外阴影 | `drawInsetShadow`／已有外阴影、CSS `box-shadow` | 同上；圆角裁剪、外阴影重绘范围、显式 `none` |
| `Reveal` | C++ 控件、Compose `reveal`、`.one` | 一个保留的子树；open、fade／expand、reduced-motion；本轮没有 C ABI／Rust 对等入口 |
| 按钮反馈预设 | `motion-lift`／`motion-press` 类 | 共享主题中的可选阴影过渡；默认控件保持原外观 |

渐变色标不做动画；Select／Switch／DataTable 的严格声明式样式未扩展上述效果。自定义 Canvas 的默认兼容实现不提供完整内阴影／淡出，需实现新虚函数。详见[语法、代码和验证边界](51-effects-and-motion.md)。

## 页面组合与视觉预设

新增 `SidebarLayout`、`Sidebar`、`MasterDetail`、`Surface`，共用 C++／`.one` 适配和 Yoga；`VisualPreset::Standard/Soft` 独立于主题与密度。用法、约束及验证边界见[完整页面组合](52-layout-recipes-and-presets.md)。

## 声明式原生接入补充（2026-09-28）

`NativeHost` 已加入 C++ Compose / `.one`，通过 Mount 注册现有原生控件及可选外部所有者；不提供终端协议。Row/Column 新增 align、justify、wrap 入口。详见 [NativeHost 与终端工作台](55-native-host-and-terminal-workbench.md)。


## 工作区布局组件

`Workspace`、`TitleBar`、`NavigationRail`、`SessionBar`、`WorkspaceBody`、`StatusBar`、`DockPanel`、`PanelHeader/Body/Footer`、`Spacer`、`ToolButton`、`Progress` 共用 C++／`.one` 适配层。`SplitView` 增加第二面板收起且保留比例，`Tabs` 支持 segmented 呈现。结构要求、默认尺寸、主题和限制见[工作区快速布局](57-workspace-layout-components.md)。
