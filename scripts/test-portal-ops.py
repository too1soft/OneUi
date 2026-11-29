"""Check credential routing and argument isolation without contacting production."""
import contextlib
import importlib.util
import io
import json
from pathlib import Path
import sys
import types
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location('portal_ops', Path(__file__).with_name('portal-ops.py'))
ops = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ops)


class PortalOperations(unittest.TestCase):
    def args(self, **fields):
        return types.SimpleNamespace(action='publish', config=Path('local-config.json'), apply=False,
            publisher_args=['--', '--site-only'], **fields)

    def test_publish_secret_uses_only_stdin_and_propagates_failure(self):
        with patch.object(ops.subprocess, 'run', return_value=types.SimpleNamespace(returncode=9)) as run:
            self.assertEqual(ops.execute(self.args(), 'unit-password'), 9)
        command = run.call_args.args[0]
        self.assertNotIn('unit-password', command)
        self.assertIn('--password-stdin', command)
        self.assertNotIn('--apply', command)
        self.assertEqual(run.call_args.kwargs['input'], 'unit-password\n')

    def test_key_auth_inherits_stdin_without_inventing_a_password(self):
        with patch.object(ops.subprocess, 'run', return_value=types.SimpleNamespace(returncode=0)) as run:
            ops.execute(self.args())
        self.assertNotIn('--password-stdin', run.call_args.args[0])
        self.assertIsNone(run.call_args.kwargs['input'])

    def test_sdk_only_routes_to_its_own_publisher_and_rollback(self):
        args = self.args()
        args.action, args.apply, args.publisher_args = 'publish-sdk', True, ['--', '--rollback']
        with patch.object(ops.subprocess, 'run', return_value=types.SimpleNamespace(returncode=0)) as run:
            ops.execute(args, 'unit-password')
        command = run.call_args.args[0]
        self.assertEqual(Path(command[2]).name, 'publish-sdk.py')
        self.assertIn('--apply', command)
        self.assertIn('--rollback', command)

    def test_remote_operations_restore_stdin_even_on_failure(self):
        args = self.args()
        args.action = 'rollback'
        original = sys.stdin
        def connect(*_, **kw):
            self.assertTrue(kw['password_stdin'])
            self.assertEqual(sys.stdin.readline(), 'unit-password\n')
            return contextlib.nullcontext(object())
        with patch.object(Path, 'read_text', return_value='{}'), patch.object(ops, 'connect', side_effect=connect), \
             patch.object(ops, 'remote_python', side_effect=RuntimeError('remote failed')):
            with self.assertRaisesRegex(RuntimeError, 'remote failed'):
                ops.execute(args, 'unit-password')
        self.assertIs(sys.stdin, original)

    def test_vault_http_and_sse_responses_use_only_fixed_origin(self):
        result = json.dumps(dict(result=dict(content=[dict(type='text', text=json.dumps(dict(value='unit-password')))])))
        args = types.SimpleNamespace(headers_helper=Path('headers.py'), vault_project='project', vault_id='record')
        for payload in (result, 'event: message\ndata: ' + result + '\n\n'):
            with patch.object(ops.subprocess, 'check_output', return_value=b'{"Authorization":"Bearer unit-token"}'), \
                 patch.object(ops.urllib.request, 'build_opener') as opener:
                opener.return_value.open.return_value = io.BytesIO(payload.encode())
                self.assertEqual(ops.vault_password(args), 'unit-password')
                request = opener.return_value.open.call_args.args[0]
                self.assertEqual(request.full_url, ops.ORIGIN + '/mcp')

    def test_credential_redirect_is_rejected(self):
        with self.assertRaisesRegex(RuntimeError, 'must not redirect'):
            ops.NoRedirect().redirect_request(None, None, 302, '', {}, 'https://example.com')

    def test_rollback_requires_apply_before_reading_credentials(self):
        argv = ['portal-ops.py', '--config', 'not-read.json', '--vault', 'rollback']
        with patch.object(sys, 'argv', argv), patch.object(ops, 'vault_password') as password, \
             contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as failure:
            ops.main()
        self.assertEqual(failure.exception.code, 2)
        password.assert_not_called()

    def test_leading_dash_project_id_uses_equals_syntax(self):
        argv = ['portal-ops.py', '--config', 'local.json', '--vault', '--vault-project=-project',
                '--vault-id', 'record', 'inspect']
        with patch.object(sys, 'argv', argv), patch.object(Path, 'is_file', return_value=True), \
             patch.object(ops, 'vault_password', return_value='unit-password') as password, \
             patch.object(ops, 'execute', return_value=0), self.assertRaises(SystemExit) as result:
            ops.main()
        self.assertEqual(result.exception.code, 0)
        self.assertEqual(password.call_args.args[0].vault_project, '-project')

    def test_forwarded_config_and_password_abbreviations_cannot_override_routing(self):
        for flag in ('--config=other.json', '--conf', '--password-stdin', '--password-s'):
            argv = ['portal-ops.py', '--config', 'not-read.json', '--vault', 'publish', '--', flag]
            with patch.object(sys, 'argv', argv), patch.object(ops, 'vault_password') as password, \
                 contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as failure:
                ops.main()
            self.assertEqual(failure.exception.code, 2)
            password.assert_not_called()


if __name__ == '__main__':
    unittest.main()
