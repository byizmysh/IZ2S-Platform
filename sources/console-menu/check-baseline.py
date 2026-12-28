from pathlib import Path
import tempfile,shutil,hashlib,subprocess
original=Path('/home/k2/Antigravity/MyLoveSwitch/outputs/IZ2S-0.6.0-2')
with tempfile.TemporaryDirectory() as tmp:
 d=Path(tmp)
 for p in ['base','native-build','dualboot/kit/src']:
  shutil.copytree(original/p,d/p,symlinks=True)
 shutil.copy2(original/'build-native.py',d)
 for name in ['baseline-verified.nro','recovered']:(d/name).symlink_to(Path.cwd()/name)
 with open('build/prior.log','w') as log:subprocess.run(['python3','-B',d/'build-native.py'],stdout=log,stderr=log,check=True)
 a,b=[(p/'launcher-candidate.nro').read_bytes() for p in (d,original)]
 print('byte identical:',a==b,hashlib.sha256(a).hexdigest())
 if a!=b:print('diff',len(a),len(b),sum(x!=y for x,y in zip(a,b)))
