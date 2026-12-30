import hashlib
import importlib.util
import io
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import zipfile
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import reclaw_start as launcher
import release_metadata as metadata

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('updater', ROOT / 'tools/reclaw_update.py')
u = importlib.util.module_from_spec(spec)
spec.loader.exec_module(u)


def release(tag, epoch, prerelease=True, draft=False, name='reclaw-switch.nro'):
    data = b'new binary'
    return dict(tag_name=tag, prerelease=prerelease, draft=draft, body='', published_at='2026-12-29', assets=[dict(name=name, label=f'reclaw-build:{epoch}', browser_download_url=f'https://github.com/{u.REPO}/releases/download/{tag}/{name}', digest='sha256:'+hashlib.sha256(data).hexdigest(), size=len(data))])


class Response(io.BytesIO):
    status = 200
    headers = {}


class UpdateMechanisms(unittest.TestCase):
    def test_disabled_startup_launches_game_without_network_or_dialogs(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'startup-updates.txt').write_text('0', encoding='ascii')
            with patch.object(launcher.sys, 'frozen', True, create=True), \
                 patch.object(launcher, '__file__', str(root / 'reclaw_start.py')), \
                 patch.object(launcher.sys, 'argv', ['launcher', '--root', tmp, '--', '--test']), \
                 patch.object(launcher, 'dialogs') as dialogs, \
                 patch.object(launcher, 'check') as check, \
                 patch.object(launcher.subprocess, 'Popen') as launch:
                launcher.main()
                dialogs.assert_not_called()
                check.assert_not_called()
                launch.assert_called_once()
                self.assertEqual(launch.call_args.args[0][-1], '--test')
                (root / 'startup-updates.txt').write_text('1', encoding='ascii')
                self.assertTrue(launcher.startup_updates_enabled())

    def test_only_public_prereleases_and_newer_build(self):
        releases = [release('v9', 90, False), release('v8', 80, draft=True), release('test-switch', 75), release('v2', 20), release('v3', 30), release('v1', 10)]
        with patch.object(u, 'request', return_value=Response(json.dumps(releases).encode())):
            self.assertEqual(u.latest('Switch', False, 15)[0], 'v3')

    def test_normal_names_and_hash_bound_metadata(self):
        r = release('v5', 50)
        asset = r['assets'][0]
        asset['label'] = None
        record = f"<!-- reclaw-build:50 {asset['name']} {asset['digest']} -->"
        r['body'] = 'Release notes\r\n' + record + '\r\n'
        with patch.object(u, 'request', return_value=Response(json.dumps([r]).encode())):
            self.assertEqual(u.latest('Switch', False, 20)[0], 'v5')
        for invalid in [record.replace(asset['digest'], 'sha256:' + '0'*64),
                        record.replace(asset['name'], 'reclaw-vita.vpk'),
                        record + '\n' + record.replace(':50 ', ':60 '),
                        record.replace(':50 ', ':abc '), '']:
            r['body'] = invalid
            with patch.object(u, 'request', return_value=Response(json.dumps([r]).encode())):
                with self.assertRaises(ValueError):
                    u.latest('Switch', False, 20)

    def test_metadata_refresh_preserves_other_asset(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            a, b = root/'reclaw-switch.nro', root/'reclaw-vita.vpk'
            a.write_bytes(b'old')
            b.write_bytes(b'other')
            notes = metadata.update_notes('Notes', 100, [a, b])
            a.write_bytes(b'new')
            result = metadata.update_notes(notes, 101, [a])
            self.assertNotIn('reclaw-build:100 reclaw-switch.nro', result)
            self.assertIn('reclaw-build:100 reclaw-vita.vpk', result)
            self.assertEqual(u.asset_epoch(result, a.name, 'sha256:'+u.digest(a), None), 101)

    def test_no_downgrade_or_same_version(self):
        with patch.object(u, 'request', return_value=Response(json.dumps([release('v2', 20)]).encode())):
            with self.assertRaises(ValueError):
                u.latest('Switch', True, 20)

    def test_wrong_platform_ignored(self):
        with patch.object(u, 'request', return_value=Response(json.dumps([release('v3', 30, name='reclaw-vita.vpk')]).encode())):
            with self.assertRaises(ValueError):
                u.latest('Switch', True, 10)

    def test_download_size_and_hash(self):
        data = b'correct data'
        sha = hashlib.sha256(data).hexdigest()
        with tempfile.TemporaryDirectory() as tmp, patch.object(u.Path, 'home', return_value=Path(tmp)), patch.object(u, 'request', return_value=Response(data)):
            self.assertEqual(u.download('https://example.test/a', sha, len(data), lambda _: None).read_bytes(), data)

    def test_corrupt_hash_rejected(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(u.Path, 'home', return_value=Path(tmp)), patch.object(u, 'request', return_value=Response(b'bad')):
            with self.assertRaises(ValueError):
                u.download('https://example.test/a', '0'*64, 3, lambda _: None)
            self.assertFalse((Path(tmp)/'.reclaw-downloads'/('0'*64)).exists())

    def test_truncated_download_rejected(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(u.Path, 'home', return_value=Path(tmp)), patch.object(u, 'request', return_value=Response(b'a')):
            with self.assertRaises(ValueError):
                u.download('https://example.test/a', '0'*64, 3, lambda _: None)

    def test_switch_install_and_rollback(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            dest = root/'switch/reclaw/reclaw.nro'
            dest.parent.mkdir(parents=True)
            dest.write_bytes(b'old')
            package = root/'download.nro'
            package.write_bytes(b'new')
            u.install(root, 'Switch', package, False, 'v2')
            self.assertEqual(dest.read_bytes(), b'new')
            backup = next(u.history(root, 'Switch').iterdir())
            u.restore(root, backup)
            self.assertEqual(dest.read_bytes(), b'old')

    def test_wii_only_accepts_matching_new_prerelease(self):
        releases = [release('v4', 40, name='reclaw-switch.nro'),
                    release('v5', 50, prerelease=False, name='reclaw-wii.dol'),
                    release('v3', 30, name='reclaw-wii.dol')]
        with patch.object(u, 'request', return_value=Response(json.dumps(releases).encode())):
            self.assertEqual(u.latest('Wii', False, 20)[0], 'v3')

    def test_wii_boot_dol_install_and_rollback(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            dest = root/'apps/reclaw/boot.dol'
            dest.parent.mkdir(parents=True)
            dest.write_bytes(b'old')
            config = dest.parent/'config.xml'
            config.write_bytes(b'user config')
            package = root/'download.dol'
            package.write_bytes(b'new')
            u.install(root, 'Wii', package, False, 'v2')
            self.assertEqual(dest.read_bytes(), b'new')
            self.assertEqual(config.read_bytes(), b'user config')
            u.restore(root, next(u.history(root, 'Wii').iterdir()))
            self.assertEqual(dest.read_bytes(), b'old')
            self.assertEqual(config.read_bytes(), b'user config')

    def test_windows_archive_preserves_game_data_and_config(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            (root/'ReClaw.exe').write_bytes(b'old')
            (root/'config.xml').write_bytes(b'user config')
            (root/'save').mkdir()
            (root/'save/game.sav').write_bytes(b'user save')
            package = root/'package.zip'
            with zipfile.ZipFile(package, 'w') as z:
                z.writestr('ReClaw.exe', b'new')
                z.writestr('config.xml', b'default')
                z.writestr('save/game.sav', b'overwritten')
            u.install(root, 'Windows x64', package, False, 'v2')
            self.assertEqual((root/'ReClaw.exe').read_bytes(), b'new')
            self.assertEqual((root/'config.xml').read_bytes(), b'user config')
            self.assertEqual((root/'save/game.sav').read_bytes(), b'user save')

    def test_install_failure_restores_old_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            (root/'ReClaw.exe').write_bytes(b'old')
            (root/'dependency.dll').write_bytes(b'old dll')
            package = root/'package.zip'
            with zipfile.ZipFile(package, 'w') as z:
                z.writestr('ReClaw.exe', b'new')
                z.writestr('dependency.dll', b'new dll')
            real_replace = u.replace
            def fail_once(src, dest):
                if dest == root/'dependency.dll' and src.read_bytes() == b'new dll':
                    raise OSError('simulated file lock')
                return real_replace(src, dest)
            with patch.object(u, 'replace', side_effect=fail_once):
                with self.assertRaises(OSError):
                    u.install(root, 'Windows x64', package, False, 'v2')
            self.assertEqual((root/'ReClaw.exe').read_bytes(), b'old')
            self.assertEqual((root/'dependency.dll').read_bytes(), b'old dll')

    def test_archive_path_traversal_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            package = root/'bad.zip'
            with zipfile.ZipFile(package, 'w') as z:
                z.writestr('../escape.txt', b'bad')
            with self.assertRaises(ValueError):
                u.install(root, 'Windows x64', package, False, 'v2')


class StartupFlow(unittest.TestCase):
    def run_flow(self, ask, releases=True, handoff=None, fail=False):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            (root/'reclaw-build-epoch.txt').write_text('10')
            rel = ('v2', '', 'https://example.test/a', 'a'*64, 3)
            with patch.object(launcher.updater, 'latest', return_value=rel, side_effect=None if releases else OSError('offline')), \
                 patch.object(launcher.updater, 'download', return_value=root/'package', side_effect=ValueError('bad hash') if fail else None) as download, \
                 patch.object(launcher.updater, 'install') as install:
                errors=[]
                result=launcher.check(root, 'Windows x64', ask, lambda _: None, errors.append, handoff)
                return result, download.call_count, install.call_count, errors

    def test_skip(self):
        self.assertEqual(self.run_flow(lambda *_: False)[1:3], (0,0))

    def test_offline(self):
        self.assertEqual(self.run_flow(lambda *_: self.fail('unexpected prompt'), releases=False)[1:3], (0,0))

    def test_install_confirmed(self):
        self.assertEqual(self.run_flow(lambda *_: True)[1:3], (1,1))

    def test_failed_download_does_not_install(self):
        result=self.run_flow(lambda *_: True, fail=True)
        self.assertEqual(result[1:3], (1,0))
        self.assertEqual(result[3], ['bad hash'])

    def test_handoff_only_after_confirmation(self):
        calls=[]
        self.assertTrue(self.run_flow(lambda *_: True, handoff=lambda *args: calls.append(args))[0])
        self.assertEqual(calls, [('v2','a'*64)])


if __name__ == '__main__':
    unittest.main()
