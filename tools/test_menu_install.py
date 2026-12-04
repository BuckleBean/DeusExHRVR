import pathlib
import tempfile
import unittest
from unittest.mock import patch
import menu_install as install


class InstallChecks(unittest.TestCase):
    def test_settings_preserve_bytes_and_other_sections(self):
        before = (b'[VR]\r\n; note \xe9\r\nDeveloperMenu = 0 ; keep\r\n'
                  b'Other=7\r\n[Buttons]\r\nDeveloperMenu=9\r\n')
        expected = (b'[VR]\r\n; note \xe9\r\nDeveloperMenu = 1 ; keep\r\n'
                    b'Other=7\r\nNativeMenuCursor=1\r\nMenuTranslucency=0\r\n'
                    b'MenuCursorSuppression=1\r\n[Buttons]\r\nDeveloperMenu=9\r\n')
        self.assertEqual(install.test_settings(before), expected)
        self.assertEqual(install.test_settings(expected), expected)
        with self.assertRaises(ValueError):
            install.test_settings(b'\xef\xbb\xbf[VR]\n')
        with self.assertRaises(ValueError):
            install.test_settings(b'[VR]\nDeveloperMenu=1\ndevelopermenu=0\n')

    def test_transaction_and_rollback(self):
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)/'game'
            (root/'DeusExHRVR').mkdir(parents=True)
            paths = install.targets(root)
            before = {n: (None if n.endswith('.cursor') else ('old '+n).encode()) for n in install.FILES}
            after = {n: ('new '+n).encode() for n in install.FILES}
            for n, data in before.items():
                if data is not None:
                    paths[n].write_bytes(data)
            untouched = root/'DeusExHRVR-hands.cal'
            untouched.write_bytes(b'calibration')
            state = pathlib.Path(temp)/'installed.json'
            state.write_bytes(b'old state')
            receipt = pathlib.Path(temp)/'receipt'
            install.transact(root, after, state, b'new state', receipt, before, b'old state', b'receipt')
            self.assertEqual((receipt/'receipt.json').read_bytes(), b'receipt')
            self.assertEqual({n: install.read_optional(p) for n, p in paths.items()}, after)
            install.transact(root, before, state, b'old state', pathlib.Path(temp)/'rollback', after, b'new state')
            self.assertEqual({n: install.read_optional(p) for n, p in paths.items()}, before)
            self.assertEqual(untouched.read_bytes(), b'calibration')
            self.assertEqual(state.read_bytes(), b'old state')

    def test_write_failure_restores_pair_cursor_ini_and_state(self):
        for fail_at in range(1, 6):
            with self.subTest(fail_at=fail_at), tempfile.TemporaryDirectory() as temp:
                root = pathlib.Path(temp)
                (root/'DeusExHRVR').mkdir()
                paths = install.targets(root)
                before = {n: (None if n.endswith('.cursor') else b'old') for n in install.FILES}
                after = {n: b'new' for n in install.FILES}
                for n, data in before.items():
                    if data is not None:
                        paths[n].write_bytes(data)
                state = root/'state.json'
                state.write_bytes(b'old state')
                real = install.atomic
                calls = 0
                def failing(path, data):
                    nonlocal calls
                    calls += 1
                    if calls == fail_at:
                        raise OSError('simulated write failure')
                    real(path, data)
                with patch.object(install, 'atomic', failing), self.assertRaises(OSError):
                    install.transact(root, after, state, b'new state', root/'backup-test', before, b'old state')
                self.assertEqual({n: install.read_optional(p) for n, p in paths.items()}, before)
                self.assertEqual(state.read_bytes(), b'old state')

    def test_changed_baseline_refused(self):
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            (root/'DeusExHRVR').mkdir()
            paths = install.targets(root)
            before = {n: b'old' for n in install.FILES}
            for p in paths.values():
                p.write_bytes(b'old')
            paths[install.FILES[0]].write_bytes(b'changed')
            state = root/'state.json'
            state.write_bytes(b'state')
            with self.assertRaises(ValueError):
                install.transact(root, before, state, b'new', root/'backup-test', before, b'state')
            self.assertEqual(paths[install.FILES[0]].read_bytes(), b'changed')
            self.assertEqual(state.read_bytes(), b'state')


if __name__ == '__main__':
    unittest.main()
