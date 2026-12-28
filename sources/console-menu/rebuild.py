"""Recreate local console artifacts with the archived 0.6.0-2 toolchain."""
from pathlib import Path
import json,subprocess,os
root=Path(__file__).resolve().parent
os.chdir(root)
sdk=os.environ.get('DEVKITPRO','/home/k2/Antigravity/MyLoveSwitch/iz2s-panel/iz2s-platform-run23/engines/izhen/sdk/devkitpro')
created=[]
def run(*args):
 subprocess.run(args,check=True,env={**os.environ,'PYTHONDONTWRITEBYTECODE':'1'})
try:
 for name,target in json.loads(Path('local-links.json').read_text()).items():
  p=Path(name)
  p.parent.mkdir(parents=True,exist_ok=True)
  p.symlink_to(target)
  created.append(p)
 run('python3','dualboot/kit/src/build-entry.py','--sdk',sdk,'--output','build/entry')
 run('sh','build-launcher.sh')
 run('sh','check-native.sh')
 run('python3','package-menu.py')
 run('python3','verify-panel.py')
finally:
 for p in created:
  if p.is_symlink():p.unlink()
