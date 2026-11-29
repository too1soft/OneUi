# OneUI 文档索引

维护者与 AI 的构建、打包、官网部署和回滚统一入口：[构建、部署与发布手册](internal/build-release.md)。

本目录同时包含三类资料：

1. **当前使用文档**：描述当前代码、构建、组件和公开契约；
2. **强制规范**：定义框架/产品边界、平台红线、输入和 ABI 规则；
3. **设计与演进记录**：保存某个阶段的方案、差距分析和复盘，不一定代表当前 API。

查找“现在支持什么”时，优先阅读 README、组件清单、组件参考和公开头文件，不要把早期
roadmap 或差距分析当成现状。

## 推荐阅读顺序

| 顺序 | 文档 | 用途 |
| --- | --- | --- |
| 1 | [项目 README](../README.md) | 项目定位、能力摘要、构建和限制 |
| 2 | [入门指南](12-getting-started.md) | 从源码构建、运行 Gallery、接入 SDK、运行测试 |
| 3 | [组件清单](07-component-inventory.md) | 当前组件、成熟度、C ABI/Rust 覆盖与限制 |
| 4 | [组件参考](14-component-reference.md) | 分组 API、交互契约和使用建议 |
| 5 | [架构](01-architecture.md) | 模块边界、线程、所有权、渲染与互操作层次 |
| 6 | [样式表](20-style-sheet.md) | CSS-like 选择器、属性、状态和 typed adapter |
| 7 | [C ABI 接入](c-abi-integration.md) | UTF-8 ABI、句柄、数组、回调、线程与版本检查 |
| 8 | [Rust 绑定](../bindings/rust/README.md) | `oneui-sys`、安全层、dispatcher、handle 和回调生命周期 |
| 9 | [从字段到完整连接管理页](48-connection-page-recipes.md) | C++ 最小程序、模板组合、列表／详情／编辑、样式热更新 |

阴影、渐变、展开与淡入见[效果与动效上手](51-effects-and-motion.md)：包含可复制代码、支持范围和实验台测量入口。

连接管理最新[验证记录与截图](49-connection-workflow-validation.md)；真实系统 DPI、跨屏和输入法候选窗口状态单独列出。

## 当前规范

### 架构、平台与质量

- [愿景](00-vision.md)
- [架构](01-architecture.md)
- [依赖策略](04-dependency-policy.md)
- [静态 Skia](05-static-skia.md)
- [GPU/软件渲染与验证边界](39-rendering-and-validation.md)
- [Windows 7 SP1 独立兼容构建与验收](24-windows7-compatibility.md)
- [设计语言](06-design-language.md)
- [组件开发指南](13-authoring-guide.md)
- [可访问性](15-accessibility.md)
- [平台后端契约](28-platform-backend-contract.md)
- [Linux/macOS 实现、构建和原生验收矩阵](37-native-desktop-backends.md)
- [文字引擎、命令、订阅与本轮发布阻塞](38-text-and-interaction-engine.md)
- [DPI 与 GDI 缩放契约](29-dpi-and-gdi-scaling-contract.md)

### 产品接入与红线

- [下游产品接入规范](21-downstream-product-integration-standard.md)
- [AppShell](18-app-shell.md)
- [ProductShell](19-product-shell.md)
- [OneUI-first 原则](23-oneui-first-pivot.md)
- [OneUI 契约红线](24-oneui-contract-red-lines.md)
- [UI 红线：禁止产品 magic special case](26-ui-red-lines-no-magic-special-cases.md)
- [运行时输入红线](31-runtime-input-red-lines.md)

### 组件专题

- [FormField](10-form-field.md)
- [Overlay / Popup](11-overlay-popup.md)
- [VirtualList](17-virtual-list.md)
- [重排契约](25-reorder-contract.md)
- [TerminalView](33-terminal-view.md)
- [TreeView](34-tree-view.md)
- [Rust 工作区停靠模型与原生组合](workspace-docking.md)
- [Win32 滚轮复盘](35-win32-wheel-scrolling-retrospective.md)

### C ABI 与远程/产品能力

- [C ABI 接入](c-abi-integration.md)
- [UTF-8 CSS/ABI 实现说明](36-remote-oneui-css-abi-implementation.md)
- [远程渲染性能案例](27-performance-case-remote-rendering.md)
- [Overlay fill/input E2E 案例](30-overlay-fill-and-input-e2e-case.md)
- [iShellPro 原生就绪性](32-ishellpro-native-readiness.md)

## 标题栏配置

- [通用标题栏 presentation、C++／C／Rust 接入与迁移边界](42-titlebar-presentation.md)

## 渲染选择与性能证据

- [启动选择、实际后端诊断、四场景 CPU/GPU 原始对比与产品边界检查](41-renderer-selection-and-product-boundaries.md)
- [10,000 粒子高压测试、Skia 缓存诊断与优化方向](43-heavy-renderer-diagnostics.md)
- [粒子预计算、保序批量绘制与 CPU/GPU A/B 实验](44-particle-drawing-optimization.md)
- [粒子网格实验第一版：历史性能与像素差异](45-particle-mesh-experiment.md)
- [粒子网格画质修正：严格像素回归与重新测量](46-particle-mesh-parity.md)
- [性能实验台默认 Mesh：30 分钟稳定性与回退验收](47-particle-mesh-default.md)
- [渲染状态展示的局部视觉复核](renderer-design-review.md)

## 设计与演进记录

以下文档用于解释历史决策、规划或当时的缺口。实现可能已经超过其中描述：

- [路线图](02-roadmap.md)
- [样式设计初稿](03-style.md)
- [Agent 迭代流程](08-agent-iteration-process.md)
- [网站文档计划](09-website-docs-plan.md)
- [远程客户端差距分析](16-remote-client-requirements-gap.md)
- [Material 3 控件标准](22-material3-control-standard.md)

## 权威来源优先级

出现冲突时按以下顺序判断：

1. `include/oneui/oneui_c_api.h`：C ABI 版本与函数签名；
2. `include/oneui/**/*.h`：公开 C++ API；
3. `bindings/rust/oneui-sys/src/` 与 `supported-symbols.txt`：Rust FFI 映射；
4. `bindings/rust/oneui/src/`：安全 Rust API、工作区组合与生命周期；
5. `tests/`：已被自动验证的行为契约；
6. 本目录中的当前使用文档；
7. 设计与演进记录。

## 文档维护规则

- 新增公开组件时同步更新 `07-component-inventory.md` 和 `14-component-reference.md`；
- 修改 C ABI 时同步更新 ABI 版本、`oneui-sys`、安全绑定、测试和 C ABI 文档；
- 修改构建/打包路径时同步更新中英文 README 与 `12-getting-started.md`；
- 已被实现反转的历史文档不要静默当成现状，应在当前文档中明确覆盖关系；
- 示例命令必须在仓库根目录可执行，Windows 路径优先使用 PowerShell；
- 对“完整支持”“生产级”等表述必须给出测试或限制依据。

## 页面组合与视觉预设

新增 `SidebarLayout`、`Sidebar`、`MasterDetail`、`Surface`，共用 C++／`.one` 适配和 Yoga；`VisualPreset::Standard/Soft` 独立于主题与密度。用法、约束及验证边界见[完整页面组合](52-layout-recipes-and-presets.md)。

- [展开／收起连续性与自动检测](53-motion-continuity-and-diagnostics.md)：修复布局跳变、软件阴影开销，以及可运行的原生回归门禁。

- [内置开发诊断](54-built-in-developer-tools.md)：窗口一行开启，面板、异常记录、控件归因和源码定位。

- [NativeHost 与终端工作台](55-native-host-and-terminal-workbench.md)：模板嵌入 Rust 原生控件、所有权、布局入口与最小运行验收。

- [声明式终端工作区](56-declarative-terminal-workspace.md)：连接侧栏、稳定 ID 标签、可拖动分隔区、原生主题、文件表格与图表的完整示例。


## 工作区布局组件

`Workspace`、`TitleBar`、`NavigationRail`、`SessionBar`、`WorkspaceBody`、`StatusBar`、`DockPanel`、`PanelHeader/Body/Footer`、`Spacer`、`ToolButton`、`Progress` 共用 C++／`.one` 适配层。`SplitView` 增加第二面板收起且保留比例，`Tabs` 支持 segmented 呈现。结构要求、默认尺寸、主题和限制见[工作区快速布局](57-workspace-layout-components.md)。

- [声明式模板与工作区阶段完成说明](58-declarative-workspace-stage.md)：提交基线、回归结果及尚未验收的范围。
