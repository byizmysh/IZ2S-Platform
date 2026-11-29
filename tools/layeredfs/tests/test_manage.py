# SPDX-License-Identifier: GPL-2.0-or-later
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location('manage', Path(__file__).resolve().parents[1]/'manage.py')
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)


class FileManagement(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.home = Path(self.tmp.name)
        self.sd = self.home/'sd'; (self.sd/'iz2s').mkdir(parents=True)
        self.source = self.home/'mod'; self.source.mkdir()
        (self.source/'data').mkdir(); (self.source/'data/test.bin').write_bytes(b'mod\x00data')
        self.id = '0400f2c0115b6000'
        self.title = self.sd/'kaihen/contents'/self.id

    def tearDown(self):
        self.tmp.cleanup()

    def install(self):
        return m.import_romfs(self.sd, self.id, self.source, True)

    def test_ids_do_not_infer_switch2_edition(self):
        self.assertEqual(m.folder_id('0100F2C0115B6800'), '0100f2c0115b6000')
        self.assertEqual(m.folder_id('0400f2c0115b6001'), self.id)
        for value in ('../04000000000000', '0500000000000000', '04000000000000000', '0400f2c0115b6000/x'):
            with self.assertRaises(ValueError): m.folder_id(value)

    def test_missing_and_stale_status_never_prove_readiness(self):
        self.assertEqual(m.inspect(self.sd)['readiness'], 'unknown-offline')
        p = self.sd/'kaihen/layeredfs'; p.mkdir(parents=True)
        (p/'status.txt').write_text('LayeredFS ready\n')
        with patch.object(m.os, 'walk', side_effect=AssertionError('No scan in status')):
            status = m.inspect(self.sd, self.id)
        self.assertEqual(status['readiness'], 'unknown-offline')
        self.assertFalse(status['packagedSystemSupportsLayeredFS'])
        self.assertEqual(status['entries']['romfs'], 'absent')

    def test_status_size_is_bounded(self):
        p = self.sd/'kaihen/layeredfs'; p.mkdir(parents=True)
        (p/'status.txt').write_bytes(b'x'*32769)
        with self.assertRaises(ValueError): m.inspect(self.sd)

    def test_import_readback_and_integrity(self):
        self.assertEqual(self.install()['files'], 1)
        self.assertTrue(m.verify_romfs(self.sd, self.id)['integrityVerified'])
        self.assertEqual((self.title/'romfs/data/test.bin').read_bytes(), b'mod\x00data')
        self.assertFalse(json.loads((self.title/m.RECEIPT).read_text())['gameCompatibilityVerified'])

    def test_no_overwrite(self):
        self.install()
        (self.title/'exefs.nsp').write_bytes(b'user-owned')
        with self.assertRaises(ValueError): self.install()
        self.assertEqual((self.title/'exefs.nsp').read_bytes(), b'user-owned')

    def test_corrupt_missing_extra_files_fail_verification(self):
        self.install()
        p = self.title/'romfs/data/test.bin'; p.write_bytes(b'bad')
        self.assertEqual(m.verify_romfs(self.sd, self.id)['changed'], ['data/test.bin'])
        p.unlink()
        (self.title/'romfs/unexpected').write_text('extra')
        result = m.verify_romfs(self.sd, self.id)
        self.assertFalse(result['integrityVerified'])
        self.assertEqual(result['missing'], ['data/test.bin'])
        self.assertEqual(result['unexpected'], ['unexpected'])

    def test_park_restore_preserves_all_title_files(self):
        self.install(); (self.title/'exefs.nsp').write_bytes(b'untouched')
        m.park_title(self.sd, self.id, True, True)
        self.assertFalse(self.title.exists())
        self.assertTrue(m.inspect(self.sd, self.id)['parked'])
        with self.assertRaises(ValueError): self.install()
        m.park_title(self.sd, self.id, False, True)
        self.assertEqual((self.title/'exefs.nsp').read_bytes(), b'untouched')
        self.assertTrue(m.verify_romfs(self.sd, self.id)['integrityVerified'])

    def test_restore_refuses_new_title_folder(self):
        self.install(); m.park_title(self.sd, self.id, True, True)
        self.title.mkdir()
        with self.assertRaises(ValueError): m.park_title(self.sd, self.id, False, True)

    def test_global_switch_is_only_a_next_boot_request(self):
        result = m.set_disabled(self.sd, True, True)
        self.assertFalse(result['liveStateChanged'])
        marker = self.sd/'kaihen/layeredfs/disabled'
        self.assertEqual(marker.read_bytes(), b'')
        m.set_disabled(self.sd, False, True); self.assertFalse(marker.exists())
        marker.write_text('keep me')
        with self.assertRaises(ValueError): m.set_disabled(self.sd, False, True)
        self.assertEqual(marker.read_text(), 'keep me')

    def test_writes_require_closed_games(self):
        with self.assertRaises(ValueError): m.set_disabled(self.sd, True)
        with self.assertRaises(ValueError): m.import_romfs(self.sd, self.id, self.source)
        with self.assertRaises(ValueError): m.park_title(self.sd, self.id, True)
        self.assertFalse((self.sd/'kaihen').exists())

    def test_symlink_sources_and_destinations_rejected(self):
        (self.source/'link').symlink_to(self.source/'data/test.bin')
        with self.assertRaises(ValueError): self.install()
        (self.source/'link').unlink()
        (self.sd/'kaihen').symlink_to(self.home, target_is_directory=True)
        with self.assertRaises(ValueError): self.install()
        with self.assertRaises(ValueError): m.inspect(self.sd)

    def test_case_collisions_special_files_and_depth(self):
        (self.source/'DATA').mkdir()
        with self.assertRaises(ValueError): self.install()
        (self.source/'DATA').rmdir()
        m.os.mkfifo(self.source/'pipe')
        with self.assertRaises(ValueError): self.install()

    def test_failed_copy_cleans_staging_and_preserves_source(self):
        original = m.digest
        def fail_readback(path):
            if 'staging' in path.parts: raise ValueError('simulated SD read error')
            return original(path)
        with patch.object(m, 'digest', side_effect=fail_readback):
            with self.assertRaises(ValueError): self.install()
        self.assertFalse(self.title.exists())
        self.assertEqual(list((self.sd/'iz2s/layeredfs/staging').iterdir()), [])
        self.assertEqual((self.source/'data/test.bin').read_bytes(), b'mod\x00data')

    def test_receipt_tampering_not_used_as_a_path(self):
        self.install()
        p = self.title/m.RECEIPT
        receipt = json.loads(p.read_text())
        receipt['files']['../../outside'] = {'bytes':0,'sha256':'0'*64}
        p.write_text(json.dumps(receipt))
        self.assertFalse(m.verify_romfs(self.sd, self.id)['integrityVerified'])


if __name__ == '__main__': unittest.main()
