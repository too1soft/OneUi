# 当前发布记录

## 2026-12-12 · 核心 SDK 0.1.0-preview.10

[下载中心](https://oneui.too1.net/downloads) 已上线 Windows 10+ x64 和 macOS 13+ arm64 的动态、静态 SDK，以及 Windows x64 独立 DLL。ABI 47，源码提交 `fec15eeacdc5ca5b9b014e10e1cb34930b297602`，四包的 `sourceTreeSha256` 均为 `e4c5ae9d687d39f067195692b6734a9702f2d2ad63ecb45bcdb9c45a4b88a555`。未做正式发布签名或 Mac 公证。此次只发布核心 SDK，保留 Windows ARM64 preview.9 和其他历史目标。

### 滚动与刷新

- macOS 保留已排队的滚动输入顺序。连续重绘期间每轮最多处理 16 个连续滚动和唤醒事件，时间预算 3 毫秒，遇到键盘或点击事件即结束本轮合并处理。
- 表格、列表和滚动容器收到相同位置的绑定值时继续滚动。表格更新单元格或按键值重建行时保留有效的滚动目标。位置主动改变或内容缩短时仍处理跳转和边界。
- 下游使用相同 ABI 的旧动态库也可能缺失修复。可在 Mac 对实际打包的库运行 `oneui_macos_backend_tests --wheel-units`，连续重绘应收齐 24/24 个事件，表格刷新后应完成 20/20 的滚动距离。

### 验收与证据

- Windows 129 项测试和 Mac 19 项原生测试通过。两平台的动态、静态包分别通过 C、C++ 和 Rust 消费者测试。
- 在 Apple Silicon 上使用隔离的原生应用窗口，注入应用内 AppKit 滚动事件。设置、监控概览、2,000 行进程表和 400 行连接表均完成 60 Hz 与 120 Hz 往返。监控使用模拟数据刷新。两次软件渲染测试遇到系统休眠，保留原始结果并单独复测。
- 官网重启期间曾返回 502。恢复后健康检查通过，八个历史版本的记录保持不变。匿名回读五个文件的 SHA-256 与本地一致。Chrome 在 1440 和 390 像素宽度下核对了 Windows x64、Windows ARM64 及 Mac arm64 的动态和静态下载入口。
- 正式包在 `D:/oneui-sdk/dist/0.1.0-preview.10`。在 `D:/oneui-sdk/release-current` 查阅 `sdk-preview10-publication.json`、`public-preview10-verification.json`、`browser-preview10.json`、`mac-preview10.json`、`ctest-preview10.log` 和 `monitor-preview10.json`。Mac 临时构建及测试副本已清理。Windows 旧候选冻结目录 `D:/oneui-sdk/release-current/sdk-input-release` 的递归清理命令被自动审批策略阻止，保留原目录。

## 2026-12-07 · SDK preview.7 与官网/CLI preview.9

正式入口为 [下载中心](https://oneui.too1.net/downloads)。下一次发布前重新读取生产 API 和 Git 状态。

| 交付 | 范围 | 来源提交 |
| --- | --- | --- |
| 核心 SDK 0.1.0-preview.7，ABI 47 | Windows 10+ x64、macOS 13+ arm64 动态和静态包，另有 Windows DLL | `1bf7bdade923cab1ac3909c11046bb1b3dc3dd74` |
| 官网与 CLI 0.1.0-preview.9 | Windows x64、Linux x64、macOS arm64 | `3689345cf54c82e5b7316615c0ef276910bec97e` |

四个 SDK 包均为干净提交，`sourceTreeSha256` 为 `2763b49eecd6d967ace514615104a39a87e9167491e6834a792339ae3d58ad4c`。官网构建后仅修订符号清单、旧模板兼容与测试，公开文档和官网代码相同。插件和历史下载保持原版。核心包未做正式发布签名或 Mac 公证，Win7、Windows x86 与 Linux 核心 SDK 仍使用历史版本。

### 兼容性和验证

- 核对 DLL 实际导出后补录 `oneui_label_set_selectable`，去除重复的指针释放回调记录。旧 Text v5 描述按完整字段匹配，保留原始二进制样本，并对 Text v6 的 selectable 属性单独做字节比较。
- Windows Release 全量 CTest 128/128 通过。两项本地补丁测试在 CMake 子进程丢失空 Git 配置值时失败，隔离进程级 Git 覆盖后重跑通过。macOS 15.5 arm64 原生回归 14/14 通过。
- 两端的动态和静态 ZIP 都通过 C、C++ 和 Rust 消费者编译运行。两端使用正式 CLI 从公网获取 SDK 和 Status 0.1.1，独立组件编译运行及离线恢复通过。
- Nuxt 生成 248 条路由，Go 测试与 30 项发布脚本回归通过。Chrome 在 1440px 和 390px 下检查四组下载链接、命令和六份文档，未发现横向溢出。
- 先切换 SDK，再以 `--site-only` 发布官网/CLI。重启时曾短暂返回 502，恢复后健康状态为 ok。服务校验 7 个 SDK 版本、73 个下载项，公网复核四个 ZIP、独立 DLL 和工具目录全部 16 个文件的完整 SHA256。

### 交付和证据

正式 SDK 在 `D:/oneui-sdk/dist/0.1.0-preview.7`，官网/CLI 在 `D:/oneui-sdk/src/dist/oneui-tools/0.1.0-preview.9`。证据目录为 `D:/oneui-sdk/release-current`。

- `sdk-preview7-publication.json`、`portal-preview9-publication.json`、`public-preview7-verification.json`、`browser-preview9.json`。
- `ctest-final7-summary.log`、`native-macos-final7-verification.json`、`consumer-final7-report.json`、`rust-consumer-final7-report.json`、`status-public-preview9-{windows,macos}.json`。
- Mac 回收约 1 GiB 的验证缓存和未发布候选。Windows 自动审批返回 `blocked by policy`，保留 816,743,775 字节的本次冻结输入、未发布候选和公网测试副本，路径与占用见 `cleanup-windows-preview7.json`。下次打包先检查固定目录归属和占用。

## 历史发布 · 2026-11-29

2026-11-29，生产入口 `https://oneui.too1.net`。本文件记录已完成的真实交付；下一次发布应重新读取生产 API 与当前 Git 状态。

### 版本与来源

| 交付 | 版本 / ABI | 明确来源提交 |
| --- | --- | --- |
| 核心 SDK：Windows modern x86_64、macOS native arm64，各动态/静态包，另有 Windows DLL | preview.6 / ABI 47 | `9a308c3f3b5e6c1d1e3337203bf38c6e97701e1c` |
| 官网与 CLI：Windows x64、Linux x64、Mac arm64 | preview.8 | `9a308c3f3b5e6c1d1e3337203bf38c6e97701e1c` |
| 独立 Status 组件：Windows x64、Mac arm64 | 0.1.1 / 核心 ABI 47 | `f79054a027f2b91060042679bf1ea837acdd8b09` |
| UUID 与无渲染 Plugin SDK | 保留已发布 0.1.1 / Plugin ABI 1 | `b62a54757dba37671121e434aa3d699dd4486cbe` |

此前完成的 SDK preview.5 / CLI preview.7 保留为历史版本。20:18 出现的另一个会话的两处表格修改已保存并合并（`0c83774`）；补验复现了旧软件绘制等待过早到期的问题，修复为一次有上限的输入调度机会，并在 preview.6 中交付。

核心、网站/CLI 和插件分别冻结来源。后续提交补充测试、发布器与维护文档，不把它们冒充已冻结二进制的来源。核心四个 ZIP 的 `sourceDirty=false`，共同 `sourceTreeSha256` 为 `596cc7164814a9f5ad7df5ccea079f04dbcc2786b937bcb816f3854612ad6401`。官网公开文档与上述网站来源相同；后续 README 和内部手册更新不进入静态站点生成器。

主线包含 plugin-ecosystem、group-feedback-beta-4.0.4、release-preview5、最新视图/渲染开发及远程平台 SDK 工作。六个旧检出中的残留修改先提交保存，再合并；与后续实现重复的旧快照保留其原始父提交，采用当前实现，避免恢复重复定义和旧 ABI。验收时逐一核对 16 个链接工作区及额外独立检出，要求其 HEAD 都是远端 main 的祖先，且 `git status --porcelain` 为空。

### 实际验证

- Windows：127 项 CTest 全部通过；排队软件绘制的输入顺序用例连续 5 次通过；模板编译测试使用匹配 MSVC 环境和足够超时。
- Mac：14 项原生回归（Cocoa、Metal、软件/GPU 绘制、视图、组件、ABI），独立 Bundle 组件、Rust ABI 布局/签名通过。
- Windows/Mac 的核心 SDK：动态/静态 C、C++ 和安全 Rust 消费者均编译运行；Mac 组件再次消费实际 preview.6 ZIP 的准确解压清单。
- Status 0.1.1：两端从正式 HTTPS 目录获取 SDK 和插件，核对正式 CLI SHA256，编译运行独立消费者并离线恢复。
- UUID 0.1.1：两端用正式 preview.8 CLI 从公网安装，C/C++ 各静态/动态配置运行；缓存隐藏、离线恢复、篡改拒绝及移除通过。每种配置生成 4096 个 UUID；Mac 另查 Mach-O 依赖与本机签名。
- 官网：Go 测试通过，生成 246 条静态路由。真实浏览器检查开发者中心、Windows/Mac 下载切换、插件目录、ABI 47 组件文档；390px 宽度下内容宽 380px，无横向溢出。未改变产品交互流程，保留已有原型版本。
- 发布脚本：SDK 12、portal 7、认证桥接 9、目录历史 2 项本地回归通过。

Mac 原生验证机为 macOS 15.5 / arm64，SDK 部署目标为 13.0。上述验收不等于 Intel Mac、正式 Developer ID/公证、最新 Win7 或最新 Linux 核心 SDK；历史目标及版本保留。

### 生产事务与证据

先发布核心 SDK，再以 `--site-only` 发布官网/CLI 和 Status，保留旧 SDK、插件与工具记录。生产自检返回 `OK: 6 releases, 65 verified downloads`，健康状态为 `ok`、程序 preview.8；新文件的公网完整 SHA256 与本地产物一致。

首次 SDK 事务在旧健康等待时间内失败并恢复旧目录。核对回执、目录哈希与实际服务后，将等待调整为 120 秒并补回归测试，再发布成功。失败记录不删除；没有改动容器拓扑、端口、授权方式或其他服务。

正式 Windows/Mac SDK ZIP 与 DLL 在 `D:/oneui-sdk/dist`；CLI 和合并插件包在 `D:/oneui-sdk/src/dist`。本机固定证据根 `D:/oneui-sdk/release-current` 保留：

- `sdk-preview6-publication.json`、`portal-preview8-publication.json`：实际切换回执及公网哈希。
- `ctest-preview6.log`、`ctest-preview6-summary.log`、`consumer-preview6-report.json`、`rust-consumer-preview6-report.json`、`native-macos-preview6-verification.json`。
- `status-public-preview8-windows.json`、`status-public-preview8-macos.json`、`uuid-public-preview8-windows.json`、`uuid-public-preview8-macos.json`。
- `website-downloads.jpg`、最终 Git 核对 JSON、`artifact-state.json` 和 Mac 清理记录。

Mac 两轮已回收约 1.29 GiB 验证缓存，保留源码、正式包、共享 Skia/工具链和小型证据。Windows 冻结及消费者临时目录约 1.22 GiB 的清理被自动审批以 `blocked by policy` 拒绝，未提供更细原因；未换工具重试。具体保留路径见 `artifact-state.json`，它们在 Git 忽略目录内。固定共用编译缓存、正式交付与源代码不在本次删除范围。
