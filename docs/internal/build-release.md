# 构建、部署与发布维护入口

适用于维护 OneUI 的开发者和 AI。先确定要交付哪一层，再执行对应流程；业务应用接入见 [SDK 接入指南](../sdk-quick-start.md)。

## 先选入口

| 本次改动 | 操作 | 不需要做的事 |
| --- | --- | --- |
| 框架、ABI、CMake 导出或第三方闭包 | [原生 SDK 构建、打包与消费者验证](build-native-sdk.md)；仅目录发布可用 `publish-sdk.py` | 业务项目不自行重编整套框架 |
| renderer-free 服务、UUID、Plugin SDK | [独立插件流程](build-native-sdk.md#独立-plugin-sdk-与-uuid)；使用 `publish-portal.py --site-only` 追加包 | 不需要编译 Skia 或 UI SDK |
| 官网、公开文档、CLI | [官网构建与发布](publish-portal.md)；重新生成 Nuxt，再编译嵌入页面的 Go 程序 | 不需要生成新核心 SDK |
| 只发已有核心 SDK，程序和页面不变 | `publish-sdk.py` | 不更新官网程序版本 |
| 撤销最后一次官网/CLI/插件发布 | `portal-ops.py rollback` | 不能用 SDK 清单回滚代替 |

构建产物、消费者验证、远端事务、公网下载以及原生运行是分别验证的步骤。网页能打开不能替代下载哈希或原生消费者。

## 源码与版本

```powershell
git remote -v
git status --short
git rev-parse HEAD
git worktree list
```

发布输入必须来自已识别的干净提交。共享工作区存在其他会话修改时，复用合适的干净检出；不要 stash/reset 他人的工作，也不要把未提交文档混入官网。另一个 worktree 的已有 CMake 缓存不能直接当成本检出的构建目录。

以下版本互不推导：

- 核心 SDK SemVer、`ONEUI_UTF8_ABI_VERSION`、目标和工具链，由包内清单与头文件确定。
- Plugin SDK/插件版本来自各自 `oneui-plugin.json`；服务 ABI 来自公开 C 函数表。ABI 不变也可发布补丁版。
- 官网/CLI 版本由 Go `main.buildVersion` 指定；`/healthz.version` 是程序版本，不是 SDK 版本。

2026-11-29 的发布核对：官网/CLI preview.8，核心 SDK preview.6 / ABI 47（Windows modern x64 与 Mac arm64），Status 0.1.1 / ABI 47，UUID/独立 Plugin SDK 0.1.1 / Plugin ABI 1，共 65 个下载。来源与验收见[当前发布记录](release-current.md)。**这只是核对快照，执行时重新查询：**

```powershell
Invoke-RestMethod https://oneui.too1.net/healthz
Invoke-RestMethod https://oneui.too1.net/api/releases
Invoke-RestMethod https://oneui.too1.net/api/plugins
Invoke-RestMethod https://oneui.too1.net/api/tools
```

## 本机目录与空间

| 用途 | 既有位置/规则 |
| --- | --- |
| 当前共享检出 | `E:/project/byname/oneui`；不能假定没有其他会话修改 |
| 本机环境事实 | `E:/project/document/pwd/统一环境清单.md`；只按需提取，不能输出/提交其中的凭据 |
| Windows 核心 SDK 源码/缓存 | `D:/oneui-sdk/src`、`D:/oneui-sdk/build`；先核对 CMake 缓存，不自动换源码 |
| 该 SDK 正式包与短期冻结输入 | `D:/oneui-sdk/dist`、`D:/oneui-sdk/release-current` |
| 仓库普通构建/验证 | 复用 `build/`、`out/` 下已有固定目录；新编译缓存遵循本机 skill，使用 `D:/dev-cache/<tool>` |
| Go 缓存 | `GOCACHE=D:/dev-cache/go-build`、`GOTMPDIR=D:/dev-cache/go-tmp` |
| 官网临时输出 | `out/portal-release-current`，复用，不加日期或候选序号 |
| 正式发布包 | `dist/oneui-sdk/<version>`、`dist/oneui-plugins/<version>`、`dist/oneui-tools/<version>`；已有交付保持原位置 |
| Mac UUID 验证 | SSH alias `oneui-mac`；远端 `~/.cache/oneui-release-review/uuid-current` |

```powershell
Get-PSDrive -PSProvider FileSystem | Where-Object { $_.Name -match '^[CDE]$' } |
  Select-Object Name,@{n='FreeGiB';e={[math]::Round($_.Free/1GB,1)}}
go env GOCACHE GOTMPDIR
```

开始大型构建前，目标盘至少保留本机 skill 要求的 20 GiB 余量；`build-publish-sdk.ps1` 另有 22 GiB 和产物审计门禁。不要通过少报根目录或另建带日期的大目录绕过门禁。旧 `build-website.ps1` 使用旧交付布局、仅构建 Windows/Linux，并把 Go 缓存临时设到 `out/portal-build`；当前本机使用 [新手册流程](publish-portal.md)，保持共享 Go 缓存在 D 盘。

## 完成条件与维护

保留：源码提交、目标/工具链/ABI、正式清单和 ZIP、消费者报告、发布回执、公网哈希。清理前核对所有权、真实路径、链接和活动进程；保留正式包、共享 Skia/工具链、凭据、其他会话文件。自动清理被拒绝时报告路径与原因，不换一种删除方式重试。

修改脚本参数、路径、发布格式或平台时，同步更新本目录；README 和根 `AGENTS.md` 必须仍能找到入口。长期手册同步 MyStudio 知识草稿，历史验收保留为证据；草稿不冒充已发布的有效约束。
