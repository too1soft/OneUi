# 原生构建、SDK 与插件打包

执行前读 [维护入口](build-release.md)，核对空间、干净提交和现有构建目录。这里只列维护者入口，组件/API 用法仍以公开头文件与专项文档为准。

## Windows：复用现有构建

要求 VS/Build Tools C++ 桌面组件、匹配 Windows SDK、CMake、Ninja、Python 3.11+。先读现有 `CMakeCache.txt` 的 `CMAKE_HOME_DIRECTORY`、编译器、`CMAKE_BUILD_TYPE`、`ONEUI_WINDOWS_BASELINE`、Skia 路径和 `sdk-inputs-Release.json`。不要在已有缓存上静默换 VS 工具集、源码或 x86/x64。

已有配置时，在**该缓存对应的编译器环境**中增量编译所需目标：

```powershell
cmake --build D:/oneui-sdk/build --config Release --target oneui oneui_static oneui-viewc --parallel 4
ctest --test-dir D:/oneui-sdk/build -N
# 按变更选择已有测试名；不要把没有测试运行当成通过。
ctest --test-dir D:/oneui-sdk/build --output-on-failure --no-tests=error -R 'oneui_abi_sync'
```

`oneui-viewc` 仅在构建模板/发行带模板编译器的包时显式构建；普通业务消费者不需要重建它。

没有缓存时先准备固定 Skia（见 [依赖说明](../05-static-skia.md)），再使用现有入口，显式传入已选定的固定目录：

```powershell
./scripts/build-oneui-msvc-bundled.ps1 -Arch x64 -Configuration Release `
  -MinimumWindows win10 -BuildDir build/msvc-bundled-static `
  -SkiaOut third_party/skia/out/oneui-win-x64-release
```

这是开发构建入口，不是自动生产发布。正式配置要求 `ONEUI_ENABLE_DEVELOPER_TOOLS=OFF`、`ONEUI_ENABLE_TEST_FRAME_CAPTURE=OFF`，并保持匹配静态 CRT、Skia 和 Yoga 闭包。Win7 使用 `-MinimumWindows win7` 对应的独立工具集/SDK/Skia，不混用 modern 产物，见 [Win7 兼容指南](../24-windows7-compatibility.md)。

## 核心 SDK 冻结与版本化

稳定入口 `scripts/build-publish-sdk.ps1` 复用已有 Release 缓存、按缓存导入 MSVC、构建、冻结、打包、运行 C/C++ 消费者，再调用 SDK 发布器。

```powershell
# 变量值由本次发布确定，不照抄历史版本号；审计 roots 必须覆盖真实受管输出。
$sdkVersion = '<新的 preview 版本>'
./scripts/build-publish-sdk.ps1 -Version $sdkVersion `
  -Source D:/oneui-sdk/src -Build D:/oneui-sdk/build -Packages D:/oneui-sdk/dist `
  -ArtifactAudit out/native-release-review/publish-artifact-audit.json
```

此命令会构建和打包，最后只做远端发布计划；加 `-Publish` 才实际上传并切换。它支持 `-Python`、`-CMake`、`-Licenses`、`-Config` 指定现有工具与配置。审计或空间门禁失败先处理实际占用；不要自动抬高 `-ApprovedBudgetGiB`。

已有不可变包时不重打同版本：

```powershell
./scripts/build-publish-sdk.ps1 -Version $sdkVersion -ExistingPackages `
  -Source D:/oneui-sdk/src -Build D:/oneui-sdk/build -Packages D:/oneui-sdk/dist
# 若本次确实要发布，在同一命令加 -Publish。
```

手工分阶段入口为 `package-windows-sdk.py` → `package-versioned-sdk.py` → `test-versioned-sdk.py`；具体参数用各脚本 `--help`。必须保留 licenses、静态第三方闭包、匹配头文件/绑定和 `sdk-manifest.json`，不能仅把 DLL 改名压缩。

仅发布核心 SDK：

```powershell
python -X utf8 -B scripts/publish-sdk.py --config website/deploy/oneui-production.json `
  --packages D:/oneui-sdk/dist --version $sdkVersion --targets windows-modern-x86_64
# 已授权实际发布时加 --apply；密码源与回滚区别见官网手册。
```

`publish-sdk.py` 不替换官网程序或内嵌文档。其 `--targets` 可选已有真实目标；Windows 构建流水线只构建 modern x64，不能据此宣称其他平台已验证。

## macOS / Linux 原生核心 SDK

macOS 使用 Xcode Command Line Tools、Apple Clang、CMake/Ninja；Linux 的桌面依赖见 [平台矩阵](../sdk-platforms.md)。复用各原生机器的固定 Skia，`scripts/build-skia-posix.sh` 校验固定提交，不自行换新版系统 Skia。

以下在原生 Mac 的干净源码根目录执行；已有配置优先复用。本机 Mac 既有工具可在 `~/.cache/oneui-release-review/tools/bin`，先加入 PATH。

```sh
cmake -S . -B build/macos-native -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DONEUI_BUILD_STATIC=ON -DONEUI_SKIA_MODE=bundled-static \
  -DONEUI_BUNDLED_SKIA_ROOT="$HOME/projects/oneui/third_party/skia" \
  -DONEUI_BUNDLED_SKIA_OUT="$HOME/.cache/oneui-release-review/skia" \
  -DONEUI_ENABLE_DEVELOPER_TOOLS=OFF -DONEUI_ENABLE_TEST_FRAME_CAPTURE=OFF \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0
cmake --build build/macos-native --target oneui oneui_static oneui-viewc --parallel 4
ctest --test-dir build/macos-native --output-on-failure --no-tests=error -R 'oneui_(macos|metal|abi_sync)'
```

Linux 同样原生构建，改用对应固定依赖路径并去掉 macOS 部署参数；还需桌面/渲染器验收，不能把 WSLg 当成所有 Linux 桌面。不要为照抄示例再复制已有完整 Skia。

完整 Mac 回归入口（会拉取**已推送**的指定提交并编译，不是连接检查）：

```powershell
ssh -o BatchMode=yes -o StrictHostKeyChecking=yes -o ConnectTimeout=10 oneui-mac 'sw_vers; uname -m'
$sourceCommit = (git rev-parse HEAD).Trim()  # 先推送指定提交
# 先完成原生回归，再冻结新版本；--native-only 不生成正式包。
python -X utf8 -B scripts/verify-plugins-macos.py --source-commit $sourceCommit --version $sdkVersion --native-only --jobs 4
python -X utf8 -B scripts/verify-plugins-macos.py --source-commit $sourceCommit --version $sdkVersion --jobs 4
```

该脚本复用远端 `~/.cache/oneui-release-review/plugins-current`，包含原生 SDK/组件/消费者；报告不能替代 Developer ID、公证或 Intel 验证。Windows/Mac 同一版本的 sourceCommit、sourceDirty、sourceTreeSha256 与 ABI 必须一致。sourceTreeSha256 由共用的 `sdk_provenance.py` 对 include/src/cmake 和固定构建脚本计算；仓库强制 LF。冻结后只有测试/手册变化时，可继续验证冻结的明确提交，不能把它标成后续提交的二进制。

POSIX 核心包用 `package-versioned-sdk.py --platform macos|linux --build ... --source-commit ...`，须在原生宿主执行；`--licenses`、目标、工具链、最低系统和版本均为必填项。随后跑 `test-versioned-sdk.py`，需要 Rust 接入时增加 `test-versioned-rust-sdk.py`。

## 独立 Plugin SDK 与 UUID

这条链不依赖 UI/Skia。发行版本分别来自 `plugins/native-sdk/oneui-plugin.json` 与 `plugins/uuid/oneui-plugin.json`，修改功能/依赖或产物内容时先更新相应版本并提交，再打包。

当前 UUID 0.1.1 的 Windows 本地完整验证：

```powershell
$source = (git rev-parse --show-toplevel).Trim()  # 必须是本次已选定的干净检出
python -X utf8 -B scripts/test-uuid-release.py --source $source `
  --cli dist/oneui-tools/0.1.0-preview.6/oneui-site-0.1.0-preview.6-windows-amd64.exe `
  --work out/plugins-current/uuid-macos/windows --output dist/oneui-plugins/0.1.1
```

它构建两种 SDK、运行生命周期测试、在框架源树外构建 UUID、打包，再通过本地真实 HTTP 目录安装和编译 C/C++。报告必须显示 `passed`，并覆盖整体缓存移走后运行、离线恢复、篡改拒绝和移除。`--public` 跳过本地打包，改为实际消费生产目录；发布后必须再跑。

```powershell
$sourceCommit = (git rev-parse HEAD).Trim()  # 先将该提交推送到远端
python -X utf8 -B scripts/verify-uuid-macos.py --source-commit $sourceCommit `
  --cli dist/oneui-tools/0.1.0-preview.6/oneui-site-0.1.0-preview.6-darwin-arm64
# 发布后的公网实跑：在同一命令加 --public。
# 两条匹配提交的报告通过后：在同一命令加 --cleanup-only。
```

Mac 控制器使用既有 SSH alias/known_hosts，固定远端 `uuid-current`；公网模式在 Mac 下载正式 CLI 并校验 SHA256。本地结果复制到 `out/plugins-current/uuid-macos/mac`，Mac ZIP 复制到 `dist/oneui-plugins/macos/0.1.1`。UUID 两个验证脚本目前固定验证 **0.1.1**（包含依赖断言与输出目录），升级版本必须先同步验证器，不能只改 CLI 参数。

手工 SDK-only 构建可使用 `-DONEUI_PLUGIN_ONLY=ON -DONEUI_BUILD_VPN_PLUGIN=ON`，`ONEUI_PLUGIN_SHARED` 和 `ONEUI_VPN_SHARED` 必须同为 ON/OFF；Mac 显式传 `CMAKE_OSX_DEPLOYMENT_TARGET=13.0`。安装后：

```sh
python3 -B scripts/package-plugins.py --build <SDK构建目录> --prefix <安装目录> \
  --target macos-native-arm64 --linkage shared --package oneui.native-sdk --output <正式包目录>
python3 -B plugins/uuid/package.py --build <独立UUID构建目录> --prefix <UUID安装目录> \
  --linkage shared --output <同一正式包目录>
```

`package-plugins.py` 不加 `--package` 会同时打 SDK 和 VPN；不要无意把未改版 VPN 的新内容覆盖到旧版本。合并不同平台的 `plugins.json` 时，按包 ID+版本合并 artifacts，manifest、description 和 sourceCommit 必须完全相同，保留全部 ZIP；不能混合来源提交。整体输入交给 [官网事务发布](publish-portal.md)。

## UI Status 组件独立发布

Status 0.1.1 要求 UI SDK ABI 47（SDK preview.5 至 preview.7）；历史 Status 0.1.0 的 ABI 46 产物保持不可变。使用已校验、解压的**动态 SDK**，而不是源码构建树。以下从本次选定的干净 Git 来源执行，Windows 在匹配 MSVC 开发者环境中运行：

```powershell
cmake -S plugins/status -B out/plugins-current/status-release/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded "-DOneUI_DIR=<动态SDK绝对目录>/cmake" "-DCMAKE_INSTALL_PREFIX=<当前仓库绝对目录>/out/plugins-current/status-release/prefix"
cmake --build out/plugins-current/status-release/build --parallel 4
cmake --install out/plugins-current/status-release/build
python -B scripts/package-plugins.py --build out/plugins-current/status-release/build --prefix out/plugins-current/status-release/prefix --target windows-modern-x86_64 --linkage shared --package oneui.status --output dist/oneui-plugins/0.1.1
python -B scripts/test-component-sdk.py --sdk "<动态SDK绝对目录>" --plugin out/plugins-current/status-release/prefix
```

Mac 使用目标 `macos-native-arm64`，配置时增加 `-DCMAKE_OSX_DEPLOYMENT_TARGET=13.0`，去掉 MSVC 参数。这个工程只编译组件包。`test-component-sdk.py` 默认会清理临时消费者，因此不能把它清理掉的 plugin-build 当成正式打包输入；上面的 status-release 是单独、固定的组件发行目录。

不同平台的 Status 包必须来自相同干净源码提交，合并 artifacts 前核对 manifest、description、sourceCommit 和每个 ZIP 的 SHA256。官网发布使用 `--site-only` 追加该新版本，同时保留旧版本。上线后用正式 CLI 安装插件、从公网获取匹配核心 SDK，再编译独立消费者。

公网实跑入口（两端在各自原生主机执行；不会重编框架）：

```text
python -B scripts/test-status-public.py --cli <正式CLI绝对路径> \\
  --work out/plugins-current/status-public-current --sdk-version 0.1.0-preview.7 --plugin-version 0.1.1
```

上述命令核对 CLI 的公开 SHA256，下载 SDK preview.7，安装 Status 0.1.1，编译并运行独立消费者，再离线恢复。记录保存在固定 work 下的 verification.json/log；覆盖其他版本时显式传 `--sdk-version`、`--plugin-version`，并先核对 ABI。

## 移动端与证据

Android/iOS/HarmonyOS 分别使用 `build-android-application-sdk.py`、`build-ios-application-sdk.py`、`build-harmony-application-sdk.py`，先读 `--help`、[移动宿主](../mobile-support.md)及对应平台文档。它们不是官网/桌面发布命令。真实目标、设备运行和签名需要独立证据；本手册不把脚本存在当作平台验收成功。
