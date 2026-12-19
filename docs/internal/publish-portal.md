# 官网、CLI 和目录发布手册

先读 [维护入口](build-release.md)。本手册对应既有生产事务；[独立部署示例](../portal-deployment.md)中的 systemd `/opt/oneui` 不是当前项目生产拓扑。

## 现场、配置与凭据

- 正式入口 `https://oneui.too1.net`；容器 `oneui`，宿主 `/apps/oneui` 绑定容器 `/app`，运行程序 `/apps/oneui/oneui`，端口 23187。
- 主机和当前认证方式以用户维护的 `E:/project/document/pwd/统一环境清单.md` 为准，OneUI 在其中的**主机 B**。该文件含实际凭据，不要输出全文/表格行，也不要复制进仓库、日志或普通知识文档。
- 本机忽略配置 `website/deploy/oneui-production.json`，不能提交。新检出参考 [配置模板](../../website/deploy/oneui-production.example.json)；本机现有真实配置在 `E:/project/byname/oneui/website/deploy/oneui-production.json`。复用其绝对路径即可。
- 2026-11-29 已按清单第 2.3 节核对：生产 SSH 仅接受公钥，使用清单登记的既有运维私钥。本机文件引用为 `C:/Users/Administrator/.ssh/wyc_incident_ops_ed25519`。配置必须使用 `authentication: key` 和绝对 `identityFile`；私钥内容不进入仓库。换机或轮换后重新查统一清单，不恢复旧密码登录、不擅自复用别的产品部署账号。
- 建立手册时通过 [portal-ops.py](../../scripts/portal-ops.py) 的 `inspect` 核对了 key 认证、known_hosts、Docker 挂载与三个目录。当前正式发布为 SDK preview.7 和官网/CLI preview.9，见[当前发布记录](release-current.md)。旧配置的密码方式会被服务器拒绝，本机忽略配置已修正。
- 历史密码环境的桥接仍保留：MyStudio `https://hkoosstudio.too1.net`，项目引用 `-l9ttZtpJcpAUs6fUrkp`，旧 SSH 密码记录 `DfNnXQYOQ5wyc7UaiRRC`。这些 ID 不是密码，**旧记录不适用于当前公钥端点**。`--vault` 只在已确认支持密码认证的授权环境使用。
- 私有头部助手默认在 `~/.mystudio/clients/mystudio_hkoosstudio_too1_net/codex/headers.py`。桥接只向上述固定 HTTPS origin 请求凭据，拒绝重定向，把密码放在内存/stdin；不保存密码、不修改客户端权限。文档核对、`--help` 和本地回归无需读取生产密码。

以下 PowerShell 从仓库根目录执行，共用变量：

```powershell
$repo = (git rev-parse --show-toplevel).Trim()
$config = 'E:/project/byname/oneui/website/deploy/oneui-production.json'
$auth = @()  # 当前生产使用配置中的既有公钥认证，不取旧密码。
$target = Get-Content -LiteralPath $config -Raw | ConvertFrom-Json
if ($target.authentication -ne 'key' -or -not (Test-Path -LiteralPath $target.identityFile)) {
  throw '先按统一环境清单核对当前 OneUI 公钥配置；不要沿用历史密码。'
}
python -X utf8 -B scripts/portal-ops.py --config $config @auth inspect
```

`inspect` 只读，检查真实 Docker 挂载，返回三个目录、程序哈希和磁盘余量。输出包含非机密目录元数据；不要把密码箱原始响应当作发布日志。

仅在另有已授权且确实接受密码的环境中，认证数组可写为 `@('--vault', '--vault-project=项目ID', '--vault-id', '记录ID')`；项目 ID 可能以短横线开头，必须用 `--vault-project=...` 的等号形式。没有 MyStudio 客户端时，原发布器仍支持既有环境注入 `ONEUI_SSH_PASSWORD` 或 `--password-stdin`；不要把密码拼入命令参数。

## 1. 构建与页面嵌入

要求 PowerShell 7、Node/npm（使用仓库 lockfile）、Go（版本要求见 `website/server/go.mod`）、Python 3.11+/Paramiko。先选择并提交干净来源。`npm run generate` 会读取仓库公开文档，所以不能从有他人未提交文档的共享目录构建正式官网。

```powershell
$siteVersion = '填写本次新CLI版本'  # 例如下一次 preview 号；不要覆盖已上线的版本
$tools = Join-Path $repo "dist/oneui-tools/$siteVersion"
$work = Join-Path $repo 'out/portal-release-current'
New-Item -ItemType Directory -Force -Path $tools,$work | Out-Null

Push-Location website
try {
  # 首次安装/lockfile 改变时执行 npm.cmd ci；已有匹配依赖则复用。
  npm.cmd run generate
  if ($LASTEXITCODE -ne 0) { throw 'Nuxt generation failed' }
} finally { Pop-Location }
```

输出：`website/app/data/docs.generated.json` 与 `website/server/web`。Go 使用 embed 打包后者；**仅修改 Markdown 或上传静态文件不会更新正在运行的站点**。生成器只扫描 `docs/*.md`，内部操作手册不进入客户文档。

在同一 PowerShell 会话继续。生产目标必须全部成功再准备清单，检查既有同名文件是否已发布，禁止覆盖正式产物：

```powershell
$saved = @{}
foreach ($name in @('GOOS','GOARCH','CGO_ENABLED')) { $saved[$name] = [Environment]::GetEnvironmentVariable($name,'Process') }
try {
  # 不覆盖 GOCACHE/GOTMPDIR；本机 go env 应指向 D:/dev-cache。
  $env:CGO_ENABLED='0'; $env:GOOS='windows'; $env:GOARCH='amd64'
  Push-Location website/server
  try {
    go test ./...
    if ($LASTEXITCODE -ne 0) { throw 'Go tests failed' }
    foreach ($target in @(
      @('windows','amd64','windows-amd64.exe'),
      @('linux','amd64','linux-amd64'),
      @('darwin','arm64','darwin-arm64')
    )) {
      $env:GOOS=$target[0]; $env:GOARCH=$target[1]
      $binary = Join-Path $tools "oneui-site-$siteVersion-$($target[2])"
      if (Test-Path -LiteralPath $binary) { throw "Existing binary requires inspection: $binary" }
      go build -trimpath -ldflags "-s -w -X main.buildVersion=$siteVersion" -o $binary .
      if ($LASTEXITCODE -ne 0) { throw "CLI build failed: $($target[2])" }
    }
  } finally { Pop-Location }
} finally {
  foreach ($name in $saved.Keys) { [Environment]::SetEnvironmentVariable($name,$saved[$name],'Process') }
}
```

原生库与 Go CLI 区分：Go 可交叉编译 Darwin arm64 CLI；Mac SDK/UUID 仍需要原生 Mac 编译运行。Mac CLI 要在 Mac 执行 `--version`，并在发布后用原生消费者验证。构建失败留下的**未发布**同名文件，先核对来源再处理；不能直接覆盖已发布版本。

## 2. 准备工具清单及输入目录

`tools.json` 保存当前和历史工具；新版排在前面，Linux 新程序排在历史 Linux 程序之前，发布器选择第一个 Linux 项作为服务程序。字段为 platform、architecture、version、file、size、sha256。platform 使用 `macos`，其文件后缀使用 `darwin-arm64`。

下面代码生成三个新目标、保留历史工具，并补齐本地缺少的历史 CLI（只下载工具，不复制整套历史 SDK）。先在同一会话设置环境变量；它们不含凭据。

```powershell
$env:ONEUI_SITE_VERSION=$siteVersion
$env:ONEUI_TOOLS_DIR=$tools
@'
import hashlib, json, os, re, subprocess, urllib.request
from pathlib import Path
version, folder = os.environ['ONEUI_SITE_VERSION'], Path(os.environ['ONEUI_TOOLS_DIR'])
if not re.fullmatch(r'\d+\.\d+\.\d+(?:-[A-Za-z0-9.]+)?', version): raise ValueError('Set a new semantic CLI version')
with urllib.request.urlopen('https://oneui.too1.net/api/tools', timeout=30) as response:
    previous = json.load(response)['tools']
if any(t['version'] == version for t in previous): raise ValueError('CLI version is already published')
items = []
for system, arch, suffix in [('windows','x86_64','windows-amd64.exe'),('linux','x86_64','linux-amd64'),('macos','arm64','darwin-arm64')]:
    path = folder / f'oneui-site-{version}-{suffix}'
    items.append(dict(platform=system, architecture=arch, version=version, file=path.name,
        size=path.stat().st_size, sha256=hashlib.sha256(path.read_bytes()).hexdigest()))
for tool in previous:
    if Path(tool['file']).name != tool['file'] or not re.fullmatch(r'\d+\.\d+\.\d+(?:-[A-Za-z0-9.]+)?',tool['version']):
        raise ValueError('Unexpected historical tool path')
    path = folder.parent / tool['version'] / tool['file']
    if path.exists(): data = path.read_bytes()
    else:
        with urllib.request.urlopen('https://oneui.too1.net/files/'+tool['file'],timeout=60) as response: data=response.read()
    if len(data)!=tool['size'] or hashlib.sha256(data).hexdigest()!=tool['sha256']: raise ValueError('Historical CLI integrity failure')
    if not path.exists():
        path.parent.mkdir(parents=True,exist_ok=True); path.write_bytes(data)
(folder/'tools.json').write_text(json.dumps(dict(schemaVersion=1,tools=items+previous),indent=2)+'\n',encoding='utf-8')
(folder/'build.json').write_text(json.dumps(dict(sourceCommit=subprocess.check_output(['git','rev-parse','HEAD'],text=True).strip(),
    toolVersion=version,go=subprocess.check_output(['go','version'],text=True).strip()),indent=2)+'\n',encoding='utf-8')
'@ | python -X utf8 -B -
if ($LASTEXITCODE -ne 0) { throw 'Tool metadata preparation failed' }
```

`build.json.sourceCommit` 必须是实际官网/CLI 来源。插件的 sourceCommit 可以不同，但要对应其自己的不可变包。`publish-portal.py` 会从本工具目录或相邻 `<旧版本>/` 目录读取历史文件，不会替你重新生成它们。

本次增加插件时，输入目录中应有合并后的 `plugins.json` 与其引用的全部 ZIP，见 [插件打包](build-native-sdk.md#独立-plugin-sdk-与-uuid)。**只发官网/文档**时创建空的 incoming 插件目录，发布器会保留服务器的既有插件：

```powershell
$plugins = Join-Path $work 'empty-plugins'
New-Item -ItemType Directory -Force -Path $plugins | Out-Null
'{"schemaVersion":1,"packages":[]}' | Set-Content -LiteralPath (Join-Path $plugins 'plugins.json') -Encoding utf8NoBOM
# 追加插件时，改成 $plugins = '<已验证的插件发布目录>'。
```

## 3. 计划 → 发布 → 公网实跑

```powershell
$publishArgs = @(
  '--site-only', '--sdk', 'dist/oneui-sdk/0.1.0-preview.4',
  '--plugins', $plugins, '--tools', $tools, '--version', $siteVersion,
  '--published-at', (Get-Date -Format yyyy-MM-dd),
  '--report', (Join-Path $work 'portal-publication.json')
)
python -X utf8 -B scripts/portal-ops.py --config $config @auth publish -- @publishArgs
if ($LASTEXITCODE -ne 0) { throw 'Publication plan failed' }

# 已在用户授权范围内且计划/包/验证通过后执行：
python -X utf8 -B scripts/portal-ops.py --config $config @auth --apply publish -- @publishArgs
if ($LASTEXITCODE -ne 0) { throw 'Publication failed; inspect receipt and rollback state' }
```

`--site-only` 保留**整个核心 SDK 目录**；此时 `--sdk`、`--published-at` 仍是必填参数，但不用于准备核心 SDK，因此无需为了发布文档重新构建或下载 SDK。若要同时发布新核心 SDK，去掉该标记；当前 portal 构造器固定核心目标 `windows-modern-x86_64`，不要据此发布其他目标。

核心 SDK 与 CLI 版本不相同时分两步发布。例如 SDK preview.7（Windows x64 + Mac arm64）、CLI preview.9：先在同一正式包目录收齐四个 ZIP 和两个 `artifacts-<target>.json`，验证共同来源及所有消费者，再执行：

```powershell
python -X utf8 -B scripts/portal-ops.py --config $config @auth publish-sdk -- `
  --packages D:/oneui-sdk/dist/0.1.0-preview.7 --version 0.1.0-preview.7 `
  --targets windows-modern-x86_64 macos-native-arm64 `
  --report D:/oneui-sdk/release-current/sdk-publication.json
# 计划与消费者通过后，在 portal-ops 公共参数处加 --apply 执行。
# 再按上文 --site-only 发布 CLI preview.9 和官网，保留完整 SDK 目录。
```

两次事务分别留回执。若第二步失败，先检查它的自动回滚结果；第一步成功发布的 SDK 仍然有效。不要用 CLI 版本去选择不同版本的 SDK ZIP，也不要把 UI ABI 47 的组件包覆盖到历史 ABI 46 的包版本。

服务启动会校验全部下载。SDK 与 portal 的启动健康检查最多等待 120 秒；SDK 的 commit/rollback SSH 请求允许 420 秒。旧 SDK 发布器约 10 秒的等待会误判尚在校验的进程。重启失败先检查目录哈希、回执、实际公网版本和容器状态，不能盲目重试或仅凭上传完成判断发布成功。


实际发布器：只读核对现场与 stamp → 持发布锁 → 上传缺少的文件 → 全量哈希、历史和目录预检 → 用候选程序 `--check` → 保存前次程序/三清单/校验清单 → 原子切换 → 仅重启 `oneui` → 核对实际加载清单 → 公网核对三个 API、页面、每个输入文件完整 SHA256。失败会尝试恢复；必须检查返回结果，不能把“已上传”当成成功。

发布后独立检查：

```powershell
Invoke-RestMethod https://oneui.too1.net/healthz
Invoke-RestMethod https://oneui.too1.net/api/tools
Invoke-RestMethod https://oneui.too1.net/api/plugins
Invoke-RestMethod https://oneui.too1.net/api/releases
```

核对公开文档正文、桌面/移动页面、安装命令与下载 SHA。对新增插件再次运行原生 `--public` 消费者；UUID 的 Windows/Mac 命令见 [原生手册](build-native-sdk.md#独立-plugin-sdk-与-uuid)。保留所有报告中的真实失败和覆盖范围。正式签名、公证、其他架构需另有证据。

## 4. 回滚与中断恢复

| 最后一次动作 | 正确回滚入口 | 状态目录 |
| --- | --- | --- |
| portal 事务：程序、插件、工具/SDK 目录 | `portal-ops.py ... --apply rollback` | `/apps/oneui/.oneui-portal` |
| SDK-only：只更新核心发行目录 | `portal-ops.py ... --apply publish-sdk -- --rollback` | `/apps/oneui/.oneui-publish` |

```powershell
# 恢复最后一次 portal 发布；会检查当前完整 stamp 等于该回执，拒绝撤销其他人后续发布。
python -X utf8 -B scripts/portal-ops.py --config $config @auth --apply rollback

# 仅当最后一次确实为 SDK-only 事务时使用；它不恢复网站程序/插件/tools。
python -X utf8 -B scripts/portal-ops.py --config $config @auth --apply publish-sdk -- --rollback
```

`publish-sdk` 子命令使用相同认证桥接原有 SDK-only 发布器。仅发核心包时也可使用 `portal-ops.py --config $config @auth publish-sdk -- --packages <包目录> --version <版本> --targets windows-modern-x86_64`，再按已授权范围加公共选项 `--apply`。直接调用 `publish-sdk.py --rollback --apply` 的旧入口仍保留。不要先试一种回滚再试另一种。两种事务共用 `.oneui-publish/lock`，保持串行；不要手工编辑线上 JSON 后绕过回执保护。

SSH 中断、进程退出或机器重启时，先 `inspect` 并核对公网与对应 `receipt.json`、`transaction.json`、stage 归属和活动发布进程；不要盲目重试/删锁/清整个目录。只有确认没有其他发布者并理解事务归属后才处理残留暂存；这不是清理正式包的理由。保留历史包；回滚恢复程序与清单，不删除新上传的不可变文件。

## 5. 只做本地回归，不触碰生产

```powershell
python -X utf8 -B scripts/test-portal-ops.py
python -X utf8 -B scripts/test-portal-publish.py
python -X utf8 -B scripts/test-sdk-publish.py
python -X utf8 -B scripts/test-release-catalog.py
```

这些是本地 fixtures/mocks；不是上线或公网验证。完成任务后，按 [目录规则](build-release.md#本机目录与空间)保留正式版本文件和有界证据，清理确认无人使用的临时构建/预览/冻结目录。不要依赖 `out/.../publish-with-vault.py` 等历史临时封装。
