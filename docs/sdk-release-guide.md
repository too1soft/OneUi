# 版本、渠道与 SDK 契约

官网与自动下载命令读取同一份 releases.json，文件内容校验后才开始服务。下载文件与清单放在 Go 程序旁。

## 当前版本

核心 SDK `0.1.0-preview.7`（ABI 47）提供 Windows 10+ x64 和 macOS 13+ arm64 的动态、静态 SDK。Windows 另提供单独的 DLL。其他目标可在下载中心选择已有版本。头文件、语言绑定和库须按版本一起更新；各目标的版本、工具链与系统要求见[平台矩阵](sdk-platforms.md)。

独立 Plugin SDK 使用自己的包版本和 Plugin ABI。`oneui.native-sdk` 为无渲染依赖的服务运行时；[UUID](plugin-uuid.md)等服务插件可以只消费它。UI 组件插件则需要匹配核心 SDK ABI 和 C++ 工具链。

当前发行包通过预览渠道提供。项目应锁定具体版本和目标，按照下载项的系统、架构及签名信息选择产物。

## 从 preview.6 升级

- 需要复制订单号、路径等只读文本时，可为 [Label 开启文本选择](https://oneui.too1.net/docs/14-component-reference#label)。TextArea 默认按词换行，声明式视图绑定 `@submit` 后按 Enter 提交，Shift+Enter 换行。
- TerminalView 支持双击选择路径。终端引擎在软换行的行尾单元格标记 `OneUiTerminalCellSoftWrap` 后，复制跨行命令时会保留完整命令，显式换行仍然保留。
- Windows 和 macOS 支持原生窗口背景效果。macOS 可通过系统 WebKit 嵌入网页。Windows 的 [WebView2 宿主](https://oneui.too1.net/docs/webview2) 以独立可选库提供，核心 SDK 不含该 DLL。

ABI 仍为 47，旧运行库可能缺少新增符号。请用[接入指南](sdk-quick-start.md)中的 `--update` 更新锁文件，重新编译应用，并随应用分发同版运行库。直接使用 C++ 控件的项目还应重新编译依赖这些头文件的模块。

## 发布渠道

| 渠道 | 用途 |
|---|---|
| stable / 稳定版 | 完成版本规定的发布门槛，适合经业务验证后采用 |
| preview / 预览版 | 供项目试用和集成，升级前请核对目标平台与兼容性 |
| experimental / 实验版 | 尝试新能力，兼容性和保留周期由版本说明给出 |

渠道用于发现版本，项目锁定具体版本。不会在每次业务构建时自动追踪 latest。

## 内容不可覆盖

同一个版本和目标的文件发布后不能替换。代码或依赖改变时发布新版本，并保留旧版本及对应文档。每个包列出系统、架构、工具链、ABI、链接方式、来源与文件 SHA256。

新增版本时，先验证所有包和消费者，再更新清单并重启服务。程序会拒绝缺失、大小不匹配或哈希错误的下载文件。已有文件被替换时，下载会失败而不是返回未经启动校验的新内容。

## SDK 目录契约

| 路径 | 内容 |
|---|---|
| sdk-manifest.json | 完整文件清单、哈希、ABI、来源、系统和静态链接信息 |
| include/oneui | 与库匹配的公开头文件 |
| bin / lib | 原生运行库、导入库或静态库 |
| cmake | 可移动的 OneUIConfig 与目标定义 |
| bindings/rust | 配套 oneui / oneui-sys 源码包装，不重新编译 C++ SDK |
| examples | 可编译 C/C++ 最小消费者 |
| licenses | 实际依赖许可和版权说明 |

静态 SDK 的第三方库不应自行删减；使用 CMake 入口让依赖关系由 SDK 维护。

## 兼容与升级

ABI 版本与产品版本分开。跨语言调用优先通过 UTF-8 C ABI；C++ 调用还必须满足架构、工具链和运行库兼容要求。Rust 包与 SDK 头文件、库一起升级，不混用不同版本包装。

升级流程：修改锁定版本、下载校验、编译业务程序、执行自身功能与安装更新回归、再发布业务软件。框架的集中测试不能替代业务应用验收。

## 文档快照

官网提供 SDK、插件及语言接入指南。发行包内的文档与该包一起保存；当前下载项以[下载中心](https://oneui.too1.net/downloads)和平台矩阵为准。使用历史版本时，请同时检查包内的版本及 ABI 清单。
