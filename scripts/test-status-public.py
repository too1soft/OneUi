"""Consume the published Status plugin and shared UI SDK on the native host."""
import argparse
import hashlib
import json
from pathlib import Path
import platform
import subprocess
import sys
import urllib.request


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--work', type=Path, required=True)
    parser.add_argument('--sdk-version', default='0.1.0-preview.6')
    parser.add_argument('--plugin-version', default='0.1.1')
    args = parser.parse_args()
    root, work, cli = Path(__file__).resolve().parents[1], args.work.resolve(), args.cli.resolve()
    system, machine = platform.system(), platform.machine().lower()
    if system == 'Windows' and machine in ('amd64', 'x86_64'):
        target, tool_platform = 'windows-modern-x86_64', 'windows'
    elif system == 'Darwin' and machine == 'arm64':
        target, tool_platform = 'macos-native-arm64', 'macos'
    else:
        raise RuntimeError('Use the native Windows x64 or Mac arm64 host')
    marker = work / '.oneui-status-public-fixture'
    if args.work.is_symlink() or work.name != 'status-public-current':
        raise RuntimeError('Use a fixed, unlinked status-public-current fixture')
    if work.exists() and any(work.iterdir()) and (not marker.is_file() or marker.is_symlink()):
        raise RuntimeError('Refusing an unowned fixture')
    work.mkdir(parents=True, exist_ok=True)
    marker.write_text('OneUI public Status verification\n', encoding='utf-8')
    project, cache = work / 'project', work / 'cache'
    project.mkdir(exist_ok=True)
    report = dict(passed=False, target=target, sdkVersion=args.sdk_version,
                  pluginVersion=args.plugin_version, checks=[])
    try:
        with urllib.request.urlopen('https://oneui.too1.net/api/tools', timeout=30) as response:
            tools = json.load(response)['tools']
        cli_hash = hashlib.sha256(cli.read_bytes()).hexdigest()
        tool = next(t for t in tools if t['platform'] == tool_platform and t['sha256'] == cli_hash)
        report.update(cliVersion=tool['version'], cliSha256=cli_hash)
        with (work / 'verification.log').open('w', encoding='utf-8') as log:
            def run(name, *command):
                print(name, flush=True)
                result = subprocess.run(list(map(str, command)), cwd=project, capture_output=True,
                                        text=True, errors='replace', timeout=240)
                log.write(json.dumps(list(map(str, command))) + '\n' + result.stdout + result.stderr)
                log.flush()
                report['checks'].append(dict(name=name, exit=result.returncode))
                if result.returncode:
                    raise RuntimeError(name + ': ' + (result.stdout + result.stderr)[-3000:])
                return result.stdout.strip()

            sdk = Path(run('Fetch public UI SDK', cli, 'sdk', 'fetch', '--url', 'https://oneui.too1.net',
                           '--version', args.sdk_version, '--update', '--target', target, '--linkage', 'shared',
                           '--cache', cache, '--lock', project / 'oneui.lock.json'))
            if not sdk.resolve().is_relative_to(cache.resolve()):
                raise RuntimeError('CLI returned an unexpected SDK cache path')
            common = ['--project', project, '--target', target, '--linkage', 'shared',
                      '--cache', cache, '--url', 'https://oneui.too1.net']
            run('Install public Status package', cli, 'plugin', 'add', '--id', 'oneui.status',
                '--version', args.plugin_version, *common)
            lock = json.loads((project / 'oneui.lock.json').read_text(encoding='utf-8'))
            package = lock['plugins'][target + '-shared']['packages']['oneui.status']
            if package['manifest']['version'] != args.plugin_version:
                raise RuntimeError('Unexpected locked plugin version')
            plugin = cache / package['artifact']['sha256']
            run('Compile and run independent prebuilt component consumer', sys.executable, '-B',
                root / 'scripts/test-component-sdk.py', '--sdk', sdk, '--plugin', plugin)
            run('Restore Status offline', cli, 'plugin', 'restore', *common, '--offline')
            report.update(passed=True, sdkSource=json.loads((sdk / 'sdk-manifest.json').read_text())['sourceCommit'],
                          pluginSha256=package['artifact']['sha256'],
                          component=json.loads((root / 'out/plugins-current/component-verification.json').read_text()))
    except Exception as error:
        report['error'] = str(error)
        raise
    finally:
        (work / 'verification.json').write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(dict(passed=report['passed'], target=target, checks=len(report['checks']))))


if __name__ == '__main__':
    main()
