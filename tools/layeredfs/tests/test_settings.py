import importlib.util
import pathlib
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import settings
spec = importlib.util.spec_from_file_location('ftp_settings', ROOT/'ftp-settings.py')
ftp_settings = importlib.util.module_from_spec(spec); spec.loader.exec_module(ftp_settings)

class FakeFTP:
    def __init__(self): self.files={}; self.dirs={'/'}; self.fail=None; self.closed=False
    def connect(self,*args,**kwargs): pass
    def login(self,*args): pass
    def close(self): self.closed=True
    def nlst(self,path):
        if self.fail=='listing': raise OSError('denied')
        return [p for p in set(self.files)|self.dirs if p!='/' and str(pathlib.PurePosixPath(p).parent)==path]
    def mkd(self,path): self.dirs.add(path)
    def retrbinary(self,command,receive,**kwargs):
        if self.fail=='read': raise OSError('denied')
        receive(self.files[command[5:]])
    def storbinary(self,command,stream): self.files[command[5:]]=stream.read()
    def rename(self,src,dst):
        if self.fail=='rename': raise OSError('rename failed')
        if dst in self.files: raise FileExistsError('Console rename cannot replace')
        if self.fail=='publish' and src.endswith('.tmp'): raise OSError('publish failed')
        self.files[dst]=self.files.pop(src)
    def delete(self,path): del self.files[path]

class Settings(unittest.TestCase):
    def test_defaults_and_legacy_migration(self):
        self.assertEqual(settings.inspect()['overrideKey'],'R')
        data=settings.change(b'',True,override_key='ZL')
        self.assertFalse(settings.inspect(data)['enabled'])
        self.assertTrue(settings.inspect(settings.change(data,True,enabled=True))['enabled'])
    def test_comments_duplicates_and_unrelated_values_preserved(self):
        original=b'; note\r\n[layeredfs]\r\nenabled = 0 ; keep\r\n[x]\r\nvalue = zz\r\n[layeredfs]\r\nenabled=0'
        changed=settings.change(original,enabled=True)
        self.assertIn(b'enabled = 1 ; keep\r\n',changed)
        self.assertTrue(changed.endswith(b'enabled=1'))
        self.assertIn(b'[x]\r\nvalue = zz\r\n',changed)
        self.assertTrue(settings.inspect(changed)['enabled'])
    def test_invalid_values_do_not_override_last_valid_values(self):
        result=settings.inspect(b'[layeredfs]\nenabled=0\nenabled=TRUE\n[hbloader]\noverride_key=ZL\noverride_key=zr')
        self.assertFalse(result['enabled']);self.assertEqual(result['overrideKey'],'ZL')
        self.assertEqual(len(result['invalidValues']),2)
    def test_bounds_and_malformed_input(self):
        for data in [b'x'*16385,b'\0',b'\xff']:
            with self.assertRaises((ValueError,UnicodeError)):settings.change(data,enabled=True)
        for change in [{'enabled':1},{'override_key':'ANY'},{'program_id':'../bad','attach':True}]:
            with self.assertRaises(ValueError):settings.change(b'',**change)
    def test_per_game_limit_and_case(self):
        data=b''.join(('[game.%016x]\n'%i).encode() for i in range(64))
        self.assertEqual(settings.inspect(data+b'[game.0400000000000000]\nattach=1')['games'],{})
        with self.assertRaises(ValueError):settings.change(data,program_id='0400000000000000',attach=True)
        data=settings.change(b'[game.040000000000ABCD]\nattach=0',program_id='040000000000abcd',attach=True)
        self.assertTrue(settings.inspect(data)['games']['040000000000abcd'])
    def test_ftp_explicit_read_and_update(self):
        ftp=FakeFTP(); self.assertTrue(ftp_settings.exchange('10.42.0.20',factory=lambda:ftp)['enabled'])
        self.assertEqual(ftp.files,{})
        result=ftp_settings.exchange('10.42.0.20',{'enabled':False,'override_key':'ZL'},lambda:ftp)
        self.assertFalse(result['enabled']);self.assertEqual(ftp.files['/'+settings.LEGACY],b'')
        result=ftp_settings.exchange('10.42.0.20',{'enabled':True},lambda:ftp)
        self.assertTrue(result['enabled']);self.assertNotIn('/'+settings.LEGACY,ftp.files)
        self.assertEqual(set(ftp.files),{'/'+settings.PATH})
    def test_ftp_errors_never_report_success_or_erase_original(self):
        for failure in ['read','listing','rename','publish']:
            ftp=FakeFTP();ftp.dirs.update(['/kaihen','/kaihen/config']);ftp.files['/'+settings.PATH]=b'[layeredfs]\nenabled=0';ftp.fail=failure
            with self.assertRaises(OSError):ftp_settings.exchange('10.42.0.20',{'enabled':True},lambda:ftp)
            self.assertEqual(ftp.files,{'/'+settings.PATH:b'[layeredfs]\nenabled=0'})
            self.assertTrue(ftp.closed)

if __name__=='__main__':unittest.main()
