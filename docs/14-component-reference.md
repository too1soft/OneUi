# OneUI 组件参考

本文说明当前组件的用途、核心交互和采用边界。完整签名以公开头文件为准；语言覆盖见
[组件清单](07-component-inventory.md)。

## 共同约定

### 坐标与尺寸

- 所有控件 frame 和 preferred size 使用 OneUI 逻辑像素；
- 平台后端负责逻辑坐标到物理像素的转换；Linux/macOS 的实现与待验收边界见 [后端指南](37-native-desktop-backends.md)；
- `Widget::frame()` 是布局提交后的实际矩形；
- C ABI `oneui_widget_frame` 和 Rust `WidgetHandle::frame` 返回同一几何；
- 不要从截图反推布局，自动化诊断应使用 frame/布局 JSON，再用截图确认像素视觉。

### 可见、禁用与焦点

- invisible 控件不参与正常命中；
- disabled 控件不激活，tooltip 查询会回退到可用父级；
- `tabStop` 控制键盘遍历；
- `Window::requestFocus` / Rust `request_focus` 建立从根到后代的完整焦点链；
- focus-visible 与程序焦点分离，鼠标点击不应无条件显示键盘 focus ring。

### 样式

控件可通过 tag/class/pseudo state 使用 StyleSheet，也可使用 typed override。推荐顺序：

1. 应用 token；
2. 语义 class；
3. 控件 typed adapter；
4. 只有无法表达的动态值才使用直接 setter。

### 回调与受控数据

`onCloseRequested`、`onReorderRequested`、`onEditRequested`、`onDeleteRequested` 只报告用户
意图。产品数据是权威来源；持久化/业务更新成功后，再通过 `setItems` / `setRows` 提交新状态。

## Widget 与 View

`Widget` 是所有控件的基础，负责：

- frame / preferred size；
- visible / disabled / focused / tab stop；
- style node/classes；
- mouse/key/wheel/focus 事件；
- tooltip；
- accessible role/name/description/value/state；
- invalidation 与 animation scheduler。

`View` 是通用子树容器，增加：

- child ownership；
- 深层命中与焦点遍历；
- elevated child 绘制/输入；
- 深层 tooltip 查询；
- 后代 requestFocus。

普通页面应优先用语义容器（Stack/Panel/ScrollView/OverlayHost），只有自定义组合确实需要自由
frame 时才直接使用 View。

## Stack

一维行/列布局，适合绝大多数工具栏、表单和卡片内容。

```cpp
auto row = std::make_shared<oneui::Stack>(oneui::StackDirection::Row);
row->setPadding(oneui::Insets{8.0f, 12.0f});
row->setGap(8.0f);
row->setAlign(oneui::StackAlign::Center);
row->add(icon);
row->add(label);
row->add(action);
```

当前还可通过 `contentWidth()` / `contentHeight()` 查询 preferred children + gap + padding 的
内容范围，便于响应式判断。它不是完整 flexbox：没有 baseline、order、flex-shrink 或 wrapping。

## Panel

单内容 surface，提供背景、边框、圆角、阴影和 padding。Panel 适合卡片、侧栏、工具栏背景；
内部多项布局交给 Stack/Grid，不要在 Panel 内写产品专用坐标。

## ScrollView

单内容滚动 viewport：

- 显式内容宽高；
- 横/纵 offset 与最大 offset；
- 120 ms 滚轮 ease-out；
- 连续滚轮基于目标位置累加；
- 直接 setter、键盘和 thumb drag 保持即时；
- `scrollToBottom` 用于日志/终端附属视图；
- chrome 与 scrollbar style 可配置。

大数据列表不要把数千个 child 放入 ScrollView；请使用 VirtualList 或 Table。

## SplitView

双面板布局：

```cpp
auto split = std::make_shared<oneui::SplitView>(oneui::SplitOrientation::Horizontal);
split->setFirst(primary);
split->setSecond(inspector);
split->setRatio(0.74f);
split->setGap(1.0f);
split->setResizable(true);
split->setMinimumPaneExtent(560.0f, 320.0f);
split->setOnSplitRatioChanged([](float ratio) {
    // 高频拖拽预览；不要在这里同步写磁盘。
});
split->setOnSplitRatioCommitted([](float ratio) {
    // Pointer release / drag finish；适合持久化。
});
```

`changed` 可能连续触发；`committed` 表示本次拖拽结束。命中区会保证可操作宽度，不要求产品
通过扩大可见 gap 来改善拖拽。

分隔条支持键盘方向键、Home/End、双击平衡与 Escape 撤销拖动；捕获丢失保留提交当前比例的
既有行为。Rust `DockWorkspace` / `DockSurface` 在该原语上组合停靠树、浮动面板和焦点恢复，
不是对 `DockView` 的更名，详见[工作区组合](workspace-docking.md)。

## Grid / Wrap / ReorderableGrid

### Grid

固定列布局，适合已知列数的卡片。没有 CSS Grid span、`fr`、`minmax` 或 auto-fit。

### Wrap

自动换行排列，适合 tag/chip/小按钮。高级 line alignment 仍有限。

### ReorderableGrid

用于响应式卡片重排：

- 每个 item 提供稳定 ID；
- 列数可由 `grid-min-column-width` 随可用宽度减少；
- 拖拽阈值、插入位置和指示线由控件处理；
- internal reorder 只发 `(sourceId, targetIndex)`；
- external drag 发送 start/update/drop 与稳定 ID；
- 产品更新数据后调用 `moveItem` 或重新提交 items。

详细契约见 [重排契约](25-reorder-contract.md)。

## AppShell / ProductShell / WindowTitleBar

### AppShell

提供 sidebar/header/content/footer 四区、尺寸、padding/gap 和 sidebar visible。footer 可选择跨过
sidebar，适合承载全窗口状态与传输信息。

### ProductShell

提供 sidebar/topbar/content/status slots 和一组纯几何 helper。它不包含具体产品 route 或数据。

### WindowTitleBar

`variant` 只控制 CSS。自定义标题／按钮排列、线条图标和椭圆外观使用 C++／C／Rust 共用的 [TitleBarPresentation](42-titlebar-presentation.md)，绘制与命中使用同一份布局。

自绘标题栏支持 icon、caption、minimize/maximize/close、variant、leading 与 accessory：

```cpp
auto titleBar = std::make_shared<oneui::WindowTitleBar>(L"OneUI App");
titleBar->setLeading(workspaceSwitcher);
titleBar->setAccessory(sessionTabs);
titleBar->setOnMinimize([&] { window->minimize(); });
titleBar->setOnMaximize([&] { window->toggleMaximize(); });
titleBar->setOnClose([&] { window->close(); });
```

无边框窗口若把 Tabs/Search 放入标题栏，还要配置窗口 interactive insets，使附件区域优先按
client 处理，其余区域仍可拖动窗口。

常驻型客户端可调用 `window->setCloseToTray(true)`。Win32 后端会创建带“显示主界面 / 退出”
菜单的托盘入口，在 Explorer 重启后自动恢复，并在窗口销毁时清理。若托盘入口创建失败，关闭
窗口会正常退出，不会留下无法重新打开的隐藏进程。该自动入口与 C ABI 的手动 `oneui_tray_*`
生命周期是两种模式，不应在同一窗口重复启用。

## Label / Button / IconButton

### Label

只读文本，支持文本绑定、字体、字重、颜色和对齐。`setRichText` 可在同一段落内设置字号、字重、
斜体、等宽字体、下划线、删除线以及前景/背景色；样式范围必须有序、互不重叠并落在字符边界。
默认保持单行省略；产品说明等长文本可显式
启用 `setTextWrapping(true)`，再用 `setMaxLines(...)` 和 `setLineHeight(...)` 约束多行布局。达到
行数或高度上限时末行显示省略号。富文本 span 只负责呈现，不会自动获得链接点击语义。

从 preview.7 起，可调用 `label->setSelectable(true)` 让用户选择并复制只读文本。默认关闭。C 接口为 `oneui_label_set_selectable(label, 1)`，Rust 使用 `label.set_selectable(true)`。

### Button

`shortcut="Ctrl+S"`（声明式）：视图内任意位置按下组合键即点击该按钮；按钮或其祖先隐藏、禁用时
不触发。注册在视图根的命令作用域上，所以聚焦控件自己认领的组合键（编辑器的 Ctrl+F）优先。修饰键
`Ctrl`/`Shift`/`Alt`/`Meta`/`Primary`，按键名与 `KeyChord` 相同（`s`、`tab`、`f5`、`pagedown`）。
C++ 可用 `Button::activate()` 以键盘激活的语义点击（禁用或隐藏时返回 false）。

支持 primary/secondary/quiet/danger 等 variant、leading icon、trailing text、内容对齐、
hover/pressed/focus/disabled 状态、键盘 Enter/Space 激活和 callback。

### IconButton

紧凑图标操作。没有可见 label 时必须设置 tooltip 和 accessible name。

## InteractiveSurface

把任意内容变成语义化、可聚焦、可点击 surface：

- `setOnClick`；
- `setOnPointerActivated`（click count/modifier/坐标）；
- `setOnPointerMoved`；
- `setOnHoverChanged`；
- `setOnContextMenuRequested`；
- 可嵌套真正的 Button；键盘焦点会优先路由到深层交互 child，避免父子重复激活。

适合 metric card、时间线、可点击列表卡片，不要用它替代有专门语义的 Button/List/Table。

## TextField / TextArea

TextField 当前支持：

- 单行文本、选择、caret；
- undo/redo、剪贴板、Home/End、方向键；
- readonly、disabled、password mask；
- prefix/suffix icon；
- `onChanged` 与 `onSubmitted`；
- 样式和基本可访问性。

```cpp
auto path = std::make_shared<oneui::TextField>(L"/srv/releases");
path->setOnSubmitted([](const std::wstring& value) {
    openPath(value);
});
```

单行输入框按 Enter 提交。TextArea 默认按词换行，需要横向延伸时可通过 `setTextOptions` 设置 `TextWrapMode::NoWrap`。
声明式 TextArea 绑定 `@submit` 后按 Enter 提交，Shift+Enter 换行。C++ 使用 `setSubmitOnEnter(true)` 并设置 `setOnSubmitted` 回调。
新 `textPosition` / `setTextPosition` 使用 UTF-8 字节偏移和亲和方向；旧下标仍按宽字符单元。
控件共享 SkParagraph 布局，支持按字素删除、按视觉方向移动和按字素遮罩密码。详见[文字引擎](38-text-and-interaction-engine.md)。

## Checkbox / Switch / RadioGroup / Slider / Select

- **Checkbox**：二元勾选，适合独立布尔设置；
- **Switch**：即时生效开关，语义上不等于“表单提交时才生效”的 Checkbox；
- **RadioGroup**：少量互斥选项；
- **Slider**：连续/离散数值，支持步进、drag 和方向键；
- **Select**：单选下拉，支持键盘、light dismiss、Escape 和 viewport 内自动上下翻转。

Select 的 popup 能从嵌套 ScrollView/Dialog/OverlayHost 正确接收输入，并使用稳定 paint viewport，
不会因为 dirty clip 变小而错误放置。当前不支持多选、搜索或自定义 option widget。
popup 打开时 `paintBounds()` 覆盖整个选项列表（含阴影），悬停与滚动在宿主区域之外也会重绘；
普通态 `background` 只作用于输入框，选项行只在 hover／pressed／selected 状态绘制底色。
打开的 popup 拥有其指针区域，祖先控件的 tooltip 不会显示在它上面。

`Input` 与 `SearchInput` 都接受 `placeholder-when-focused`（`Input` 属性 ID 18），聚焦且为空时仍显示占位提示。
`Icon` 的 `size` 是显式字形尺寸：父容器给出更大的 frame（如拉伸的 DragHandle）时，图标按该尺寸居中绘制；
未设置 `size` 时字形随 frame 缩放。

Slider 已提供 C ABI 与安全 Rust `Slider` / `SliderHandle`。输入专用回调区分
Begin/Update/Commit/Cancel，程序设值不触发该回调；Escape、隐藏、禁用和捕获丢失取消并恢复
开始值。卸载前若需撤销产品副作用，应显式取消交互。旧 C++ `onChanged` 设值语义保持兼容。

## ImageView

`setRgbaPixels` 复制调用方的 RGBA 缓冲。Skia 绘制复用同一个不可变图片，窗口缩放和重绘可以继续使用已有的 GPU 纹理，直到替换或清除像素。
图片解码由调用方负责。`ImageContentMode` 支持 Contain、Cover、Stretch、ActualSize，水平和垂直对齐分别支持
Start、Center、End。背景与圆角由控件处理，C ABI 和安全 Rust 提供对应入口。
高频远程画面使用 RealtimeFrameView 的帧提交与合并更新接口。

## FormField / ValidationMessage

FormField 组合 label、required、helper/error 和 child：

```cpp
auto field = std::make_shared<oneui::FormField>();
field->setLabel(L"Host name");
field->setRequired(true);
field->setHelperText(L"Use a stable name visible to your team.");
field->setChild(hostNameInput);
```

它传播基础可访问性，但不管理整表提交、异步校验或数据收集。ValidationMessage 用于统一错误/
提示视觉。

## Tabs

Tabs 有两种 sizing：

- `Equal`：可用宽度等分；
- `Compact`：按文本/图标测量，受 min/max item width 限制，溢出时滚轮横向移动。

```cpp
auto tabs = std::make_shared<oneui::Tabs>();
tabs->setItems({L"SSH · production", L"Local shell", L"Logs"});
tabs->setItemIcons({oneui::IconSymbol::Terminal, std::nullopt, oneui::IconSymbol::Notebook});
tabs->setSizingMode(oneui::TabsSizingMode::Compact);
tabs->setItemWidthRange(96.0f, 220.0f);
tabs->setClosable(true);
tabs->setReorderEnabled(true);
tabs->setOnCloseRequested([](int index) { requestClose(index); });
tabs->setOnReorderRequested([](int source, int target) { requestMove(source, target); });
tabs->setOnContextMenuRequested([](int index, oneui::Point at) { openTabMenu(index, at); });
```

支持 pointer、Home/End、方向键、compact overflow wheel。close/reorder 不直接修改 items。

## List

小数据集列表，item 有 title/detail，支持 selected index 和 changed callback。可读取 `items()` 与
`itemFrame(index)`。它不虚拟化，不适合成百上千行。

## VirtualList

固定行高大列表：

- 只绘制可见行；
- scroll offset / max offset / row frame；
- 单选/多选与 Ctrl/Shift；
- changed/selection/activated/edit/delete/context callbacks；
- internal reorder 与 external stable-ID drag；
- `ListItem` 只表达 title/detail；`VirtualListItem` 独立表达 badge、trailing、状态指示与颜色；
- `setRichItems` / `updateRichItem` 更新数据时保持滚动和选择；
- `VirtualListRichMetrics` 统一富行几何，窄宽度会压缩/裁剪 badge 与 trailing 以避免文字覆盖；
- Rust `VirtualListHandle` 可在线程间投递普通/富整表 revision 与合并后的单行更新。

详细内容见 [VirtualList](17-virtual-list.md)。

## TreeView

结构化 item 使用稳定 `id` 与 `parentId`，支持 title/detail、展开、选择、重排请求和外部 drop
target。产品必须保证 ID 唯一且层级无环。TreeView 不自动写产品树。

可选能力：内部滚动（5 万可见节点只画可见行）、懒加载分支（`hasChildren` + `loading` 占位行）、
跨刷新保留用户展开状态、图标 / 徽标 / 样式类 / 标题高亮范围、`activate` 与 `context` 回调。
声明式组件 `TreeView` 用 `tree-items`（`@tree.node`，大树、内部滚动）或 `items`（`@tree.item`，放在 `Scroll` 里的小树），`v-model` 绑定选中 id，详见
[TreeView](34-tree-view.md#declarative-contract)。

## Table

Table 是多列、固定行高的数据视图，不再是静态占位表格。

```cpp
auto table = std::make_shared<oneui::Table>();
table->setColumns({
    {L"Name", 160.0f},
    {L"Address", 180.0f},
    {L"Status", 0.0f},
});
table->setRows({
    {L"Production", L"10.0.0.8", L"Online"},
    {L"Staging", L"10.0.1.8", L"Offline"},
});
table->setRowHeight(32.0f);
table->setSelectionMode(oneui::SelectionMode::Multiple);
table->setOnActivated([](int row) { openRow(row); });
table->setOnEditRequested([](int row) { openEditor(row); });
table->setOnDeleteRequested([](const std::vector<int>& rows) { confirmDelete(rows); });
```

已实现：

- 结构化列和 row；
- `updateRow`；
- 可见行绘制与平滑滚动；
- 单/多选、Ctrl/Shift、键盘可见性；
- Enter 激活、F2 编辑请求、Delete 删除请求、右键 target；
- internal reorder request；
- external drag start/update/drop + stable ID；
- CSS hover/pressed/selected/scrollbar；
- C ABI 结构化 UTF-8 rows；
- Rust `TableHandle` 后台整表/单行更新。

未实现内置排序、筛选、列 resize、可变行高和单元格 editor。

## DataGrid

虚拟化的可编辑单元格表格，面向任意行数的结果集：VM 只提供当前窗口行（`grid-rows` +
`window-start`），逻辑行数由 `row-count` 给出，可见范围超出窗口时发出 `viewport(first,count)`。
支持冻结列、列宽拖动与双击自适应、表头排序请求、单元格/整行/整列/全选选区、单元格内编辑
（F2、双击、直接键入或 IME 输入）、样式类，以及 `edit` / `context` / `copy` / `activate` 事件。
表格不写剪贴板、不修改自身数据，一切修改都由 VM 回写绑定。

详细内容见 [SQL workbench components](61-sql-workbench-components.md#datagrid)。

## CodeEditor

原生多行代码编辑器：按行存储、增量词法着色（JSON 语言描述）、行号、当前行、括号匹配、缩进参考线、
自动换行、只读、撤销合并、多光标、注释 / 缩进 / 复制行 / 移动行、查找替换栏（正则、大小写、全词）。
文本由组件持有，VM 通过 `text` + `text-revision` 整体替换，通过节流的 `changed` / `cursor` 事件感知变化，
需要时用 `oneui_view_code_editor_text` 等接口读取全文或范围。详见
[SQL workbench components](61-sql-workbench-components.md#codeeditor)。

## Menu / Popup / Dialog / OverlayHost

### Menu

header、item、separator、disabled、danger、activation，支持 `clearItems()` 重建动态菜单。

### Popup

保存 anchor/content/open/placement/interaction mode，通常由 OverlayHost 挂载。LightDismiss
允许外部点击关闭并继续产品输入；Modal 会阻断外部 pointer 并限制焦点。

### Dialog

提供标题、副标题、图标、内容、actions 与 close。对话框几何和 modal 行为由 OverlayHost 管理。

### OverlayHost

作为页面根层管理普通内容和 overlay。嵌套 overlay host 会将 elevated child 的命中/绘制正确
传播到祖先。不要通过产品级绝对 HWND popup 绕开该体系。

## Card / Badge / ProgressBar / Sparkline

- **Card**：标准 surface 容器；
- **Badge/IconBadge**：紧凑状态；
- **ProgressBar**：确定性 0..1 进度，可开启平滑追随或未知进度模式，并可统一关闭动画；
- **Sparkline**：非交互小型趋势线。

```cpp
auto trend = std::make_shared<oneui::Sparkline>();
trend->setValues({0.18, 0.22, 0.41, 0.35, 0.63, 0.58});
```

Sparkline clamp 非 finite/超界值，绘制中线、series 和末端点。复杂坐标轴、tooltip、多 series、
缩放和数据采样应由专门 chart 控件实现，而不是继续堆入 Sparkline。

## StateView / StatusStrip / Toast

- **StateView**：页面级空/错/加载/无结果，包含一个可选行动；
- **StatusStrip**：持续状态与主次操作；主操作可显示为 link 并追加受枚举约束的 trailing icon；
- **Toast**：短时消息 surface；当前 toast queue、自动超时和堆叠策略由产品层管理。

## TerminalView

TerminalView 是渲染/输入视图，不负责 SSH/PTTY 协议。当前支持：

- 行列网格与局部 cell 更新；
- 宽字符/continuation；
- foreground/background、bold/dim/inverse/conceal、underline variants、strike、overline；
- block/bar/underline cursor 与 blinking；
- selection、select-all、copy-on-select、clipboard paste；
- viewport、滚轮行数、line number gutter；
- pointer/raw-key/text-input/focus/scroll callbacks；
- hyperlink hit/hover；
- mouse reporting 与辅助鼠标按钮动作；
- named monospace font、字号、行高、letter spacing 和 palette。

双击可选中路径。若某行在下一行继续，请给该行最后一个单元格加上 `TerminalCellSoftWrap`（C 为 `OneUiTerminalCellSoftWrap`，Rust 为 `terminal_style::SOFT_WRAP`）。复制选区时会拼接这些行。真正的换行处不要设置该标志。

协议解析、scrollback、reflow 和会话生命周期由产品 terminal engine 管理。详见
[TerminalView](33-terminal-view.md)。

## LogView

结构化彩色行、append/replace/clear、字号/行高和 content height。适合中等规模日志；需要大规模
搜索、折叠和索引时应在产品数据层完成。

## RealtimeFrameView

保留最新一帧，不累计队列：

- 借用式 C/C++ 提交会复制 BGRA8888/RGBA8888，适合低频调用；
- owned submit 移交不可变像素所有权，替换、拒绝或销毁时恰好回调释放一次；
- C++ paint 共享最新不可变帧，不再为每次绘制深拷贝整张画面；
- Rust `RealtimeFrameViewHandle` 从 worker 提交完整帧或脏矩形批次，并合并为单一待处理 UI 批次；
- ActualSize/Fit/Fill/Stretch；
- `contentRect()` 供远程输入映射；
- frameId/timestamp/stride 元数据；
- submit 状态有 mutex 保护，所有权释放发生在锁外，允许安全重入。

NV12 仅有枚举，尚未转换；颜色空间和硬件纹理不在当前实现。owned submit 省去
OneUI 边界处的额外像素复制，但解码器是否直接产出目标像素格式仍由产品决定。

## RemoteInputRegion

把本地 pointer/raw-key/committed text 映射为远程协议容易消费的事件：

- window/content/normalized/remote position；
- Left/Right/Middle/X1/X2；
- virtual key/scan code/down-up/repeat/extended/modifier；
- UTF-8 committed text 和 IME 结果；安装 text callback 后，普通可打印键只走 committed text，避免 raw-key 与字符重复，Ctrl/Alt/Win 组合键和非文本键继续走 raw-key；
- IME 候选框锚定到最近一次远程指针位置，未产生指针事件时回退到远程内容区下沿；
- `releaseAllInputs()`；
- focus loss 自动释放，避免远端卡键。
- safe Rust wrapper 会在 Drop 前清理回调，并保留 X1/X2、滚轮和 modifier 数据。

产品仍负责把 Win32/raw input 与远端注入协议完整接线和安全策略。

## Tooltip

`Widget::setTooltip` 与 `tooltipAt` 独立于较长的 accessible description。View 会返回命中点下
最深层的 visible + enabled child tooltip；若 child hidden/disabled，则回退到祖先。

Icon-only action 必须同时设置 tooltip 和 accessible name。

## 布局树快照

C ABI `oneui_window_layout_snapshot_utf8` 与 Rust `Window::layout_snapshot_json` / dispatcher 同步
提交当前布局，然后序列化：

- node/parent ID；
- tag/class；
- actual/preferred frame；
- visible/disabled/focused 等状态；
- resolved CSS box；
- Label/List/Tabs 等安全语义摘要；
- overlay/modal 子树。

TextField 明文不会进入 JSON，只记录长度等脱敏信息。size query 与 read 是一致事务，调用方应：

1. 空 buffer 查询 `required_len`；
2. 分配包含 NUL 的 buffer；
3. 立即读取；
4. 若窗口已变化则重新查询。

布局快照验证结构和几何；像素对齐仍需同视口截图比较。

## Tabs 内联编辑

`Tabs::beginEdit(index)` / Rust `Tabs::begin_edit(index)` 在原标签文字区域启用原生单行编辑，自动选择全部原文字，不立即修改`items`。调用方需通过窗口/dispatcher将焦点给予Tabs。编辑复用TextField的IME、选区、剪贴板、撤销和原子Unicode提交；选择文字不触发标签排序。

`setOnEditFinished` / `set_on_edit_finished`返回索引、UTF-8名称及`Submitted`、`Cancelled`或`FocusLost`原因。业务层负责名称校验、稳定ID映射和最终更新items；在Rust回调中应延迟修改/销毁控件，避免FFI回调重入。Enter提交，Esc取消；IME组合中的Enter不提交标签，Esc先清除组合文字。失焦提交但不由控件抢回焦点。修改items会取消旧编辑，相同items刷新保留编辑。

C ABI增量入口为`oneui_tabs_begin_edit`、`oneui_tabs_cancel_edit`、`oneui_tabs_editing_index`及`oneui_tabs_set_on_edit_finished`，旧入口签名不变；使用新增入口需匹配含这些导出的SDK，不可混用旧DLL。布局快照每个item增加`editing`，活动编辑项增加实际`editorFrame`，不导出输入草稿。

移动鼠标离开控件不取消编辑；禁用、隐藏、替换列表取消。关闭后不继续编辑器光标动画，绘制自身不调度循环重绘。核心行为、C ABI空指针/UTF-8及Rust回调释放有自动测试；跨DPI实际像素和平台原生IME交互仍需应用端验收。

## Rust handle 模式

Rust UI wrapper 是窗口线程对象。后台服务使用 handle：

- `WidgetHandle`：visible、preferred size、frame、tooltip；
- `LabelHandle`：合并文本更新；
- `TextFieldHandle`：投递文本；
- `ProgressBarHandle` / `SparklineHandle`：投递数值/样本；
- `SliderHandle`：合并位置、时长与启用状态；拖动期间后台更新不移动滑块；
- `VirtualListHandle` / `TableHandle`：整表 revision 与单行 patch；
- `TerminalViewHandle`：grid/frame/viewport 等高频更新。
- `RealtimeFrameViewHandle`：完整远程画面所有权移交、批量脏矩形更新与单一待处理 UI 批次。

不要把 UI wrapper 当作任意线程可变对象；通过 dispatcher/handle 保持窗口线程约束。


### TimeSeriesChart：稠密监控图的绘制与时间域

- `setGridStyle(verticalLines, lineWidth)` / Rust `set_grid_style` 控制内部纵向网格数量和网格线宽；设置 0 可仅绘制横向网格，默认仍保留旧图表的 5 条纵线。
- `setAxisLabels` / `set_axis_labels` 按从上到下的网格线顺序设置纵轴标签；调用方负责单位与格式，空数组不绘制标签。需通过 `setPlotInsets` 为左侧文字留出空间。
- `setSamplePositions` / `set_sample_positions` 接收递增的归一化 `[0,1]` 位置，控制折线、最新点、十字线及鼠标最近样本命中。空数组或与某条序列长度不匹配时，该序列退回等距布局。NaN、越界和乱序被拒绝并保持旧映射；数据由控件复制。调用方负责将时间戳转换为可见时间窗中的位置。
- `setLatestPointVisible` / `set_latest_point_visible` 显示每条序列最后一个有效末尾值的小点；末尾缺失时不把旧值冒充最新值。
- CSS `border-color` 映射网格色，`placeholder-color`（无此值时使用 `color`）映射刻度色，`font-size` 映射刻度字号。经样式表刷新即可响应主题变化。
- 上述能力同时提供 C++、C ABI 与 Rust。数值范围、趋势数据、单位、时间窗和业务提示仍由应用维护。

Tabs / SegmentedControl 的 CSS `text-inset` 可调整标签文本的水平内边距（默认 8px），`padding` 仍表示每个标签块的外侧留白。普通、悬停、选中状态的 `content-background` 应分别指定，不能把选中色写在普通态并期望它只作用于选中标签或列表行。

Skia Canvas 的矩形描边对非正或非有限线宽不绘制；CSS `border-width: 0` 不再映射为 Skia 的设备细线。真实 raster 测试覆盖 100%/150%/200%，同时确认正线宽仍绘制。

### Table：双行单元格与行内动作

`TableRichCell` 的 `text/detail/badge` 在固定行高中绘制标题、第二行和紧凑状态；默认字体可通过 `font-size/detail-font-size/placeholder-color` 配置。文本按列裁剪和省略。Rust `TableRichRow`、`set_rich_rows/update_rich_row` 对应 C++ `TableCell/setRichRows/updateRichRow`，UTF-8 缓冲在 C ABI 内复制。普通字符串行接口保持不变。

`set_column_presentation(column, LabelAlign, action)` 分开配置列标题对齐和动作列；单元格通过自身 `alignment` 控制数值对齐。动作列里的纯图标居中，并裁剪在自己的单元格内。`set_on_cell_action` 仅在同一行、同一动作列按下并释放时调用；键盘 Space 激活选中行的第一个动作列。禁用表格不触发。业务必须按稳定 ID 解析行、校验权限、确认破坏性操作，不应把刷新后的索引直接当作业务身份。

`set_header_height`、`set_column_dividers_visible` 允许紧凑无竖线表头。CSS 普通 `content-background` 为表头底色，`:selected/:hover/:active` 的 `background` 为相应行底色。无障碍语义和应用快捷键说明不能替代尚未完成的 Win32 UIA 桥接。

C++ `projectRichRows(source, visible, oldToNew)` 可反复投影不可变富行快照，隐藏和恢复时移动已转换的单元格存储。`source` 的每项是非空 `shared_ptr<const vector<TableCell>>`，更新内容须提供新快照，不能通过其他可变别名修改旧快照；`visible` 为无重复的源索引。`oldToNew` 按旧可见行列出新索引或 `-1`，沿用选择、键盘锚点及滚动重映射。非法映射拒绝且不替换已发布行。

载荷只保留当前源快照的行，源裁剪释放隐藏内容；传统 `setRows/setRichRows/reconcileRichRows`、增删移动及单行更新使缓存失效。这一 C++ 接口不改变公开类布局，未新增 C ABI/Rust 方法。OneView 键筛选在源结构与单元格未变化时使用该路径，事件仍按原业务 key 派发。

### ProgressBar：分段容量

`set_segments(&[ProgressSegment { fraction, color, label }])` 表示总容量的非重叠占比；每段复制标签，负数、NaN 或无穷拒绝并保持旧状态。各段按剩余容量截断，绘制、总 `value`、可访问文字保持相同口径。空数组归零；`set_value/bind_value` 恢复原单色模式。公共控件保留横向、纵向、平滑更新及禁用态；业务负责提供真实口径和主题可辨识颜色，不得将有交集的统计值直接叠加。

Rust `Stack::set_direction` 对应 C++ `setDirection`，切换横纵排列且保留原子控件及状态；调用方需同时调整容器首选高度，保证正文滚动范围与折行后的内容一致。

### Canvas：保序圆角矩形批量绘制

`fillRoundedRects(const RoundedRectFill*, std::size_t)` 按输入顺序绘制 `{rect, color, radius}` 数组，等价于逐项 `fillRect`，保留重叠、透明度与裁剪。count 为零时可传 nullptr；否则须提供有效数组，数据只在本次调用中借用。

Skia 后端复用绘制状态，其他 Canvas 子类默认逐项回退。它不承诺单次 GPU draw call，也不为性能改变抗锯齿或排序。新增 C++ 虚函数后需一起重建应用与 DLL；详见[示例、A/B 数据与像素验证](44-particle-drawing-optimization.md)。

### Reveal：保留内容的展开与淡入

`Reveal(std::shared_ptr<Widget> content)` 接受一个子控件；通过 `setOpen`、`setPreset(RevealPreset::Fade/Expand)`、`setTransition`、`setReducedMotion` 配置。Compose 使用 `ui.reveal(child).open(state).preset(L"expand")`；模板使用 `<Reveal :open="open" preset="expand">...</Reveal>`。多个内容项放进一个 Column。

默认220ms、ease-out；退出时长为设置值的75%。Expand 将高度进度交给现有布局，Fade 淡出结束前保持占位。关闭时立即清除内部焦点并停止命中；完成后不占布局，重新展开保留同一子树和状态。不要用 v-if 移除正在过渡的 Reveal。CSS 只接收过渡时长／缓动，背景效果加在子容器。

### Canvas 与 CSS：渐变及内阴影

`fillGradient(Rect, const Gradient&, float radius)` 接受2至32个有序色标；`drawInsetShadow(Rect, const BoxShadow&, float radius)` 绘制真实内阴影；`saveOpacity(Rect, float)` 与 restore 配对，为整个内容建立透明度层。Skia 的软件和 GPU 路径均实现；其他 Canvas 子类默认分别退化为两色渐变、无内阴影及普通 save。新增虚函数需同时重建应用与 DLL。

严格声明式 CSS 在容器、Button、Input／SearchInput 上接收 `background` 渐变及 `box-shadow`；输入框和按钮的状态阴影支持过渡，渐变即时替换。`motion-lift` 和 `motion-press` 是共享主题的可选类。`setMotionEnabled(false)` 与 Windows 客户端区域动画偏好约束 FloatTransition／ColorTransition／Reveal，不改变 SmoothScrollMotion 或应用自定义动画。完整语法、可运行例子及边界见[效果与动效](51-effects-and-motion.md)。

## 页面组合与视觉预设

新增 `SidebarLayout`、`Sidebar`、`MasterDetail`、`Surface`，共用 C++／`.one` 适配和 Yoga；`VisualPreset::Standard/Soft` 独立于主题与密度。用法、约束及验证边界见[完整页面组合](52-layout-recipes-and-presets.md)。

## NativeHost（声明式适配）

先调用 `Mount::registerNative(name, widget, owner)`，模板写 `<NativeHost host="name"/>`，Compose 写 `ui.nativeHost("name")`。控件不得已挂在其他父容器；host 委托尺寸测量、保留内容身份和外部所有者，不自动应用内部控件 CSS。`Row`/`Column` 同步支持 `align`、`justify`、`wrap`。完整生命周期、Rust 接入和限制见 [接口说明](55-native-host-and-terminal-workbench.md)。


## 工作区布局组件

`Workspace`、`TitleBar`、`NavigationRail`、`SessionBar`、`WorkspaceBody`、`StatusBar`、`DockPanel`、`PanelHeader/Body/Footer`、`Spacer`、`ToolButton`、`Progress` 共用 C++／`.one` 适配层。`SplitView` 增加第二面板收起且保留比例，`Tabs` 支持 segmented 呈现。结构要求、默认尺寸、主题和限制见[工作区快速布局](57-workspace-layout-components.md)。
