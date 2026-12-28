from pathlib import Path
import json,hashlib
root=Path(__file__).resolve().parents[2]
p=root/'distribution/files.json'
d=json.loads(p.read_bytes())
tile='addons/kaihen-menu/payload/switch/iz2s-startup/iz2s-startup.nro'
d['files'].setdefault(tile,{})
for n,v in d['files'].items():
 b=(root/n).read_bytes()
 row=dict(bytes=len(b),sha256=hashlib.sha256(b).hexdigest(),executable=v.get('executable',False))
 if v!=row:
  assert n in ['desktop/install.py', 'package.json', 'distribution/profile.json', 'engines/iz2sciv-core/tools/console-theme.cjs', 'engines/iz2sciv-core/src/core/console-view.cjs', 'engines/iz2sciv-core/src/core/console-frame.cjs'] or n.startswith(('panel/','language/','addons/kaihen-menu/','README','distribution/external-files.json','core/packages/bundled-sd.cjs')), n
  print(n);v.update(row)
p.write_text(json.dumps(d,indent=2,sort_keys=True)+'\n')
