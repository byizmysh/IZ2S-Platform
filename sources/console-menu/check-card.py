from pathlib import Path
import tempfile,sys,zipfile,json,hashlib
root=Path(__file__).resolve().parents[2]
base=root/'addons/kaihen-menu'
sys.path.insert(0,str(base/'src'))
import addon
with tempfile.TemporaryDirectory() as d:
 card=Path(d)
 with zipfile.ZipFile(root/'iz2sciv-core-sd.zip') as z:
  for name in z.namelist():
   if name.startswith(('kaihen/','licenses/','switch/ounceshell/')):
    z.extract(name,card)
  stock=z.read(addon.STOCK)
  (card/'hbmenu.nro').write_bytes(stock)
  assert addon.LEGACY_SHORTCUT not in z.namelist()
  shortcut=z.read(addon.SHORTCUT)
  assert b'Open KaiHEN Menu' in shortcut
  data=z.read(addon.STARTUP)
  assert b'DualBoot Settings' in data
  for n,a in json.loads((base/'upstream-lock.json').read_text())['files'].items():
   assert addon.identity(z.read(addon.STOCK if n=='hbmenu.nro' else n))==a
  for n,a in json.loads((base/'bundled-apps.json').read_text())['files'].items():
   assert addon.identity(z.read(n))==a
  print('Upstream and app hashes OK',flush=True)
 t=card/addon.STARTUP
 t.parent.mkdir(exist_ok=True,parents=True);t.write_bytes(b'Not ours')
 try: addon.install(base,card)
 except addon.AddonError as e: assert 'unrelated file' in str(e),e
 else: raise AssertionError('overwrote data')
 assert t.read_bytes()==b'Not ours'
 t.unlink()
 shared=card/addon.LEGACY_SHORTCUT
 shared.parent.mkdir(exist_ok=True,parents=True)
 shared.write_bytes(shortcut)
 assert addon.install(base,card)['selectedMenu']=='dual'
 assert not shared.parent.exists()
 assert (card/addon.SHORTCUT).read_bytes()==shortcut
 shared.parent.mkdir()
 shared.write_bytes(b'Not ours')
 assert t.read_bytes()==data
 m=card/addon.MODE
 for name in ['kaihen','iz2s','dual']:
  m.write_text(name+'\n')
  assert addon.status(card,base)['selectedMenu']==name
  assert addon.install(base,card)['selectedMenu']==name
  assert m.read_text()==name+'\n'
  assert (card/addon.STOCK).read_bytes()==stock
  assert shared.read_bytes()==b'Not ours'
  assert (card/addon.SHORTCUT).read_bytes()==shortcut
  print('Preserved',name,flush=True)
 m.write_text('broken')
 assert addon.status(card,base)['selectedMenu']=='invalid'
 assert addon.install(base,card,mode='dual')['selectedMenu']=='dual'
 print('Recovered',flush=True)
