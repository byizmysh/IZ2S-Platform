import importlib.util
from pathlib import Path
import unittest
from ftplib import error_perm

spec = importlib.util.spec_from_file_location('reports', Path(__file__).parents[1] / 'read-reports.py')
reports = importlib.util.module_from_spec(spec)
spec.loader.exec_module(reports)


class ReportsTest(unittest.TestCase):
    def exercise(self, values):
        calls = []

        class FakeFTP:
            def connect(self, host, port, timeout):
                calls.append(('connect', host, port))

            def login(self, user, password):
                self.assert_login = (user, password)

            def retrbinary(self, command, callback, blocksize):
                calls.append(('read', command))
                value = values.pop(0)
                if isinstance(value, Exception):
                    raise value
                for start in range(0, len(value), blocksize):
                    callback(value[start:start + blocksize])

            def close(self):
                calls.append(('close',))

        result = reports.read_reports('10.42.0.20', FakeFTP)
        self.assertEqual(result['liveReadiness'], 'unknown')
        self.assertEqual([c[1] for c in calls if c[0] == 'read'], ['RETR ' + p for p in reports.PATHS])
        self.assertEqual(sum(c[0] == 'close' for c in calls), 2)
        return result['reports']

    def test_saved_ready_is_not_live_ready_and_non_json_is_preserved(self):
        rows = self.exercise([b'LayeredFS: on\n', b'{broken json'])
        self.assertEqual(rows[0]['text'], 'LayeredFS: on\n')
        self.assertEqual(rows[1]['text'], '{broken json')

    def test_denial_does_not_prove_missing_or_disabled(self):
        rows = self.exercise([error_perm('550 inaccessible'), b'{}'])
        self.assertEqual(rows[0]['state'], 'unavailable')
        self.assertEqual(rows[1]['state'], 'read')

    def test_oversize_and_connection_failure_are_bounded_errors(self):
        rows = self.exercise([b'x' * (reports.LIMIT + 1), ConnectionRefusedError('offline')])
        self.assertTrue(all(r['state'] == 'error' and 'text' not in r for r in rows))

    def test_rejects_nonlocal_host_before_connect(self):
        with self.assertRaises(ValueError):
            reports.read_reports('8.8.8.8', lambda: self.fail('must not connect'))


if __name__ == '__main__':
    unittest.main()
