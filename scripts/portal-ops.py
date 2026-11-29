"""Operate the existing OneUI portal publisher with key, prompt, or vault auth."""
import argparse
import io
import json
from pathlib import Path
import subprocess
import sys
import urllib.request

from release_ssh import connect, python as remote_python

ORIGIN = 'https://hkoosstudio.too1.net'


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        raise RuntimeError('MyStudio credential requests must not redirect')


def vault_password(args):
    headers = json.loads(subprocess.check_output(
        [sys.executable, '-B', str(args.headers_helper)], stderr=subprocess.PIPE))
    headers.update({'Content-Type': 'application/json', 'Accept': 'application/json, text/event-stream'})
    body = dict(jsonrpc='2.0', id=1, method='tools/call', params=dict(name='read_secret',
        arguments=dict(project=args.vault_project, id=args.vault_id)))
    request = urllib.request.Request(ORIGIN + '/mcp', data=json.dumps(body).encode(), headers=headers)
    with urllib.request.build_opener(NoRedirect).open(request, timeout=30) as response:
        raw = response.read().decode('utf-8')
    if raw.startswith(('event:', 'data:')):
        raw = ''.join(line[5:].strip() for line in raw.splitlines() if line.startswith('data:'))
    response = json.loads(raw)
    result = response.get('result', {})
    if response.get('error') or result.get('isError'):
        raise RuntimeError('MyStudio did not return the requested credential')
    value = json.loads(next(block['text'] for block in result['content'] if block['type'] == 'text'))['value']
    if not isinstance(value, str) or not value or any(c in value for c in '\r\n'):
        raise RuntimeError('Expected a single-line SSH password')
    return value


def execute(args, password=None):
    root = Path(__file__).resolve().parents[1]
    if args.action in ('publish', 'publish-sdk'):
        forwarded = args.publisher_args
        if forwarded[:1] == ['--']:
            forwarded = forwarded[1:]
        publisher = 'publish-sdk.py' if args.action == 'publish-sdk' else 'publish-portal.py'
        command = [sys.executable, '-B', str(root / 'scripts' / publisher), '--config', str(args.config)]
        if args.apply and '--apply' not in forwarded:
            command.append('--apply')
        if password is not None:
            command.append('--password-stdin')
        return subprocess.run(command + forwarded, input=None if password is None else password + '\n',
                              text=True).returncode
    config = json.loads(args.config.read_text(encoding='utf-8'))
    original_stdin = sys.stdin
    try:
        if password is not None:
            sys.stdin = io.StringIO(password + '\n')
        with connect(config, password_stdin=password is not None) as client:
            source = (root / 'scripts/portal_remote.py').read_text(encoding='utf-8')
            result = remote_python(client, source, dict(config=config, action=args.action), timeout=420)
    finally:
        sys.stdin = original_stdin
    print(result)
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument('--config', type=Path, required=True)
    parser.add_argument('--apply', action='store_true', help='Activate publication or perform rollback')
    parser.add_argument('--vault', action='store_true', help='Read SSH password in memory from the existing MyStudio client')
    parser.add_argument('--vault-project')
    parser.add_argument('--vault-id')
    parser.add_argument('--headers-helper', type=Path, default=Path.home() /
        '.mystudio/clients/mystudio_hkoosstudio_too1_net/codex/headers.py')
    parser.add_argument('action', choices=['inspect', 'publish', 'publish-sdk', 'rollback'])
    parser.add_argument('publisher_args', nargs=argparse.REMAINDER, help='publish-portal.py arguments after --')
    args = parser.parse_args()
    if args.action not in ('publish', 'publish-sdk') and args.publisher_args:
        parser.error('Only publish and publish-sdk accept forwarded arguments')
    if args.action == 'rollback' and not args.apply:
        parser.error('Rollback requires --apply')
    if args.action == 'inspect' and args.apply:
        parser.error('Inspect is read-only')
    if any(value.startswith('--') and value != '--' and
           any(owned.startswith(value.split('=', 1)[0]) for owned in ('--config', '--password-stdin'))
           for value in args.publisher_args):
        parser.error('The wrapper owns --config and --password-stdin; use direct publish-portal.py for another stdin source')
    if args.vault and (not args.vault_project or not args.vault_id):
        parser.error('--vault requires --vault-project and --vault-id')
    if not args.config.is_file():
        parser.error('Missing local deployment config; see docs/internal/publish-portal.md')
    password = None
    if args.vault:
        try:
            password = vault_password(args)
        except Exception:
            # Neither helper output nor an MCP error body belongs in a log.
            raise SystemExit('Unable to read the portal credential from the configured MyStudio client') from None
    raise SystemExit(execute(args, password))


if __name__ == '__main__':
    main()
