# 当前发布记录

2026-11-29，生产入口 `https://oneui.too1.net`。本文件记录已完成的真实交付；下一次发布应重新读取生产 API 与当前 Git 状态。

## 版本与来源

| 交付 | 版本 / ABI | 明确来源提交 |
| --- | --- | --- |
| 核心 SDK：Windows modern x86_64、macOS native arm64，各动态/静态包，另有 Windows DLL | preview.5 / ABI 47 | `5e58293c6cfe3e108eb9d986331a7c776f095143` |
| 官网与 CLI：Windows x64、Linux x64、Mac arm64 | preview.7 | `811f6ef5b5fd74b9fcc711a6f7907221cf051569` |
| 独立 Status 组件：Windows x64、Mac arm64 | 0.1.1 / 核心 ABI 47 | `f79054a027f2b91060042679bf1ea837acdd8b09` |
| UUID 与无渲染 Plugin SDK | 保留已发布 0.1.1 / Plugin ABI 1 | `b62a54757dba37671121e434aa3d699dd4486cbe` |

核心、网站/CLI 和插件分别冻结来源。后续提交补充测试、发布器与维护文档，不把它们冒充已冻结二进制的来源。核心四个 ZIP 的 `sourceDirty=false`，共同 `sourceTreeSha256` 为 `0d69638252547d64b5568fa306189ab7f63411eb171b790ebb9265efe081b036`。官网公开文档与上述网站来源相同；后续 README 和内部手册更新不进入静态站点生成器。

主线包含 plugin-ecosystem、group-feedback-beta-4.0.4、release-preview5、最新视图/渲染开发及远程平台 SDK 工作。六个旧检出中的残留修改先提交保存，再合并；与后续实现重复的旧快照保留其原始父提交，采用当前实现，避免恢复重复定义和旧 ABI。验收时逐一核对 16 个实际工作区，要求其 HEAD 都是远端 main 的祖先，且 `git status --porcelain` 为空。

## 实际验证

- Windows：127 项 CTest 全部通过；模板编译测试使用匹配 MSVC 环境和足够超时。
- Mac：14 项原生回归（Cocoa、Metal、软件/GPU 绘制、视图、组件、ABI），独立 Bundle 组件、Rust ABI 布局/签名通过。
- Windows/Mac 的核心 SDK：动态/静态 C、C++ 和安全 Rust 消费者均编译运行；Mac 组件再次消费实际 preview.5 ZIP 的准确解压清单。
- Status 0.1.1：两端从正式 HTTPS 目录获取 SDK 和插件，核对正式 CLI SHA256，编译运行独立消费者并离线恢复。
- UUID 0.1.1：两端用正式 preview.7 CLI 从公网安装，C/C++ 各静态/动态配置运行；缓存隐藏、离线恢复、篡改拒绝及移除通过。每种配置生成 4096 个 UUID；Mac 另查 Mach-O 依赖与本机签名。
- 官网：Go 测试通过，生成 246 条静态路由。真实浏览器检查开发者中心、Windows/Mac 下载切换、插件目录、ABI 47 组件文档；390px 宽度下内容宽 380px，无横向溢出。未改变产品交互流程，保留已有原型版本。
- 发布脚本：SDK 12、portal 7、认证桥接 9、目录历史 2 项本地回归通过。

Mac 原生验证机为 macOS 15.5 / arm64，SDK 部署目标为 13.0。上述验收不等于 Intel Mac、正式 Developer ID/公证、最新 Win7 或最新 Linux 核心 SDK；历史目标及版本保留。

## 生产事务与证据

先发布核心 SDK，再以 `--site-only` 发布官网/CLI 和 Status，保留旧 SDK、插件与工具记录。生产自检返回 `OK: 5 releases, 57 verified downloads`，健康状态为 `ok`、程序 preview.7；新文件的公网完整 SHA256 与本地产物一致。

首次 SDK 事务在旧健康等待时间内失败并恢复旧目录。核对回执、目录哈希与实际服务后，将等待调整为 120 秒并补回归测试，再发布成功。失败记录不删除；没有改动容器拓扑、端口、授权方式或其他服务。

正式 Windows/Mac SDK ZIP 与 DLL 在 `D:/oneui-sdk/dist`；CLI 和合并插件包在 `D:/oneui-sdk/src/dist`。本机固定证据根 `D:/oneui-sdk/release-current` 保留：

- `sdk-publication.json`、`portal-publication.json`：实际切换回执及公网哈希。
- `ctest.log`、`ctest-summary.log`、`consumer-report.json`、`rust-consumer-report.json`、`native-macos-verification.json`。
- `status-public-windows.json`、`status-public-macos.json`、`uuid-public-windows.json`、`uuid-public-macos.json`。
- `website-downloads.jpg`、最终 Git 核对 JSON、`artifact-state.json` 和 Mac 清理记录。

Mac 已回收约 0.65 GiB 验证缓存，保留源码、正式包、共享 Skia/工具链和小型证据。Windows 冻结及消费者临时目录约 1.18 GiB 的清理被自动审批以 `blocked by policy` 拒绝，未提供更细原因；未换工具重试。具体保留路径见 `artifact-state.json`，它们在 Git 忽略目录内。固定共用编译缓存、正式交付与源代码不在本次删除范围。
