"""Rebuild local menu files, retaining the panel's locked SD applications."""
from pathlib import Path
import struct,json,hashlib,subprocess,sys,zipfile
w=Path(__file__).resolve().parent
root=w.parents[1]
kit=root/'addons/kaihen-menu'
sys.path.insert(0,str(kit/'src'))
import addon
def save(p,obj):p.write_text(json.dumps(obj,ensure_ascii=False,indent=2)+'\n')
image=(w/'base/engines/iz2s-core/runtime/package/iz2s/izlauncher.iza').read_bytes()
raw=(w/'launcher-candidate.nro').read_bytes()
assert hashlib.sha256(image).digest() in raw
# The build recipe uses legacy resource names. Match the panel's asset directory.
ro,size=struct.unpack_from('<II',raw,40)
for ext in ('iza','romfs'):
    old=('sdmc:/iz2s/izlauncher.'+ext+'\0').encode()
    new=('sdmc:/iz2s/assets/app.'+ext+'\0').encode()
    assert len(old)==len(new) and raw.count(old)==1 and ro<=raw.index(old)<=ro+size-len(old)
    raw=raw.replace(old,new)
files={addon.SHORTCUT:(w/'build/entry/open-kaihen.nro').read_bytes(),'iz2s/assets/app.iza':image,addon.LAUNCHER:raw,addon.ROOT_MENU:(w/'build/entry/hbmenu.nro').read_bytes(),addon.STARTUP:(w/'build/entry/iz2s-startup.nro').read_bytes()}
manifest=json.loads((kit/'payload.json').read_text())
manifest.update(defaultMode='dual',modes=['dual'],startupChoices=list(addon.PREFERENCES))
for name,data in files.items():
    if name.endswith('.nro'):addon.nro(data)
    addon.atomic_write(kit/'payload',name,data)
    manifest['files'][name]=addon.identity(data)
save(kit/'payload.json',manifest)
sd=root/'iz2sciv-core-sd.zip'
upstream=root/'data/cache/stock-kaihen'/json.loads((kit/'upstream-lock.json').read_text())['archive']['name']
out=w/'build'/sd.name
subprocess.run([sys.executable,'-B',kit/'tools/sd-package.py','--upstream-archive',upstream,'--output',out,'--mode','dual'],check=True)
with zipfile.ZipFile(sd) as old,zipfile.ZipFile(out) as new:
    assert new.testzip() is None
    before,after=set(old.namelist()),set(new.namelist())
    assert before-after <= {addon.LEGACY_SHORTCUT}
    assert after-before <= {addon.STARTUP,addon.SHORTCUT}
    assert addon.SHORTCUT in after and addon.LEGACY_SHORTCUT not in after
    if addon.LEGACY_SHORTCUT in before:
        assert old.read(addon.LEGACY_SHORTCUT)==new.read(addon.SHORTCUT)
    changed={n for n in before & after if old.read(n)!=new.read(n)}
    assert changed<=set(files)|{addon.STATE,addon.MODE,'iz2s-setup-manifest.json'},changed
    assert new.read(addon.MODE)==b'dual\n'
    assert json.loads(new.read(addon.STATE))['selectedMenu']=='dual'
    print('Changed:',sorted(changed))
out.replace(sd)
save(root/'distribution/external-files.json',{sd.name:{**addon.identity(sd.read_bytes()),'executable':False}})
