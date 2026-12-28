from pathlib import Path
root=Path(__file__).resolve().parent
c=root/'base/engines/iz2s-core/source'
ftp=root/'native-build/native/ftp'
old=Path('/home/k2/Antigravity/MyLoveSwitch/outputs/IZ2S-0.6.0-2/recovered/baseline-experiment.json').read_text()
s=old.replace('/tmp/witchtube-r939-open-link.lU8QmB/source/',str(c)+'/').replace('/tmp/witchtube-r939-open-link.lU8QmB',str(root/'build')).replace('/tmp/run24-native-iza/work/engines/izhen/source/izlauncher/../deps/ftpsrv',str(ftp)).replace('/tmp/run24-native-iza/work/engines/izhen/source/izlauncher/ounce',str(c/'izlauncher/ounce')).replace('/tmp/run25-ftp-network.MmIhmK/ftpsrv',str(ftp)).replace('/tmp/iz2s-open-link-build/ftp',str(ftp)).replace('/tmp/iz2s-open-link-build',str(root/'build'))
s=s.replace(str(c/'izlauncher/ounce/main.c'),str(root/'base/sources/runtime-build/engines/iz2s-core/source/izlauncher/ounce/main.c'))
import shutil
mirror=root/'build/ounce'
shutil.copytree(c/'izlauncher/ounce',mirror,dirs_exist_ok=True)
shutil.copytree(root/'base/sources/runtime-build/engines/iz2s-core/source/izlauncher/ounce',mirror,dirs_exist_ok=True)
s=s.replace(str(root/'base/sources/runtime-build/engines/iz2s-core/source/izlauncher/ounce'),str(mirror)).replace(str(c/'izlauncher/ounce'),str(mirror))
support=Path('/home/k2/Antigravity/MyLoveSwitch/iz2s-panel/run25-audit/r799-sdk/source/menu-support')
for p in (support/'ounce').glob("*.h"):
 if not (mirror/p.name).exists():shutil.copy2(p,mirror/p.name)
legacy=root/'build/legacy'
if legacy.is_symlink(): legacy.unlink()
shutil.copytree(support/'legacy',legacy,dirs_exist_ok=True)
shutil.copytree(c/'izlauncher/legacy',legacy,dirs_exist_ok=True)
s=s.replace(str(c/'izlauncher/legacy'),str(legacy))
# Locally restored, checked compiler inputs may supplement a partial
# archive. Never replace an object which is still present in that archive.
local = root / 'recovered/local-sdk'
if (local / 'checksums.json').is_file():
    import hashlib, json
    pins = json.loads((local / 'checksums.json').read_text())
    commands = json.loads(s)
    link = next(step['argv'] for step in commands if step['name'] == 'application-link')
    for index, arg in enumerate(link):
        original = Path(arg)
        if not original.is_absolute() or original.name not in pins or original.exists():
            continue
        obj = local / 'objects' / original.name
        if hashlib.sha256(obj.read_bytes()).hexdigest() != pins[original.name]:
            raise ValueError(f'Unexpected compiler input {obj.name}')
        link[index] = str(obj)
    s = json.dumps(commands)
(root/'recovered/baseline-experiment.json').write_text(s)
import shutil
mirror=root/'build/ounce'
shutil.copytree(c/'izlauncher/ounce',mirror,dirs_exist_ok=True)
shutil.copytree(root/'base/sources/runtime-build/engines/iz2s-core/source/izlauncher/ounce',mirror,dirs_exist_ok=True)
s=s.replace(str(root/'base/sources/runtime-build/engines/iz2s-core/source/izlauncher/ounce'),str(mirror)).replace(str(c/'izlauncher/ounce'),str(mirror))
support=Path('/home/k2/Antigravity/MyLoveSwitch/iz2s-panel/run25-audit/r799-sdk/source/menu-support')
for p in (support/'ounce').glob("*.h"):
 if not (mirror/p.name).exists():shutil.copy2(p,mirror/p.name)
legacy=root/'build/legacy'
if legacy.is_symlink(): legacy.unlink()
shutil.copytree(support/'legacy',legacy,dirs_exist_ok=True)
shutil.copytree(c/'izlauncher/legacy',legacy,dirs_exist_ok=True)
s=s.replace(str(c/'izlauncher/legacy'),str(legacy))
(root/'recovered/baseline-experiment.json').write_text(s)
