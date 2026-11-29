#!/usr/bin/env python3
"""Build the optional status NRO. Does not rebuild or replace IZ2S system components."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--sdk', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
a = p.parse_args()
src = Path(__file__).resolve().parent
sdk, out = a.sdk.resolve(), a.output.resolve()
out.mkdir(parents=True, exist_ok=True)
lib = sdk / 'libounce'
env = dict(os.environ, DEVKITPRO=str(sdk))
spec = out / 'switch.specs'
spec.write_text((lib/'switch.specs').read_text().replace('%:getenv(DEVKITPRO /libnx/switch.ld)', str(lib/'switch.ld')))
commands = [
    [sdk/'devkitA64/bin/aarch64-none-elf-gcc', '-mcpu=cortex-a78c+crypto', '-mtp=soft', '-fPIE',
     '-std=gnu11', '-O2', '-Wall', '-Wextra', '-Werror', '-ffunction-sections', '-fdata-sections',
     '-D__SWITCH__', '-D__SWITCH2__', '-I'+str(lib/'include'), '-I'+str(src/'include'),
     src/'main.c', '-specs='+str(spec), '-Wl,--gc-sections,-Map,'+str(out/'probe.map'),
     '-L'+str(lib/'lib'), '-lounce', '-lm', '-o', out/'probe.elf'],
    [sdk/'tools/bin/nacptool', '--create', 'IZ2S LayeredFS status', 'IZ2S', '0.1.1', out/'probe.nacp'],
    [sdk/'tools/bin/elf2nro', out/'probe.elf', out/'layeredfs-status.nro', '--nacp='+str(out/'probe.nacp')],
]
for command in commands:
    subprocess.run(list(map(str, command)), env=env, check=True)
def identity(path):
    return {'bytes':path.stat().st_size, 'sha256':hashlib.sha256(path.read_bytes()).hexdigest()}
sources = sorted(f for f in src.rglob('*') if f.is_file() and '__pycache__' not in f.parts)
toolchain = [lib/'lib/libounce.a', lib/'switch.specs', lib/'switch.ld', lib/'switch2_cpu.mk',
             sdk/'devkitA64/bin/aarch64-none-elf-gcc', sdk/'tools/bin/elf2nro', sdk/'tools/bin/nacptool']
data = (out/'layeredfs-status.nro').read_bytes()
assert data[16:20] == b'NRO0' and data[int.from_bytes(data[24:28], 'little'):][:4] == b'ASET'
record = {'format':'iz2s.layeredfs.probe-build.v1', 'consoleVerified':False,
          'upstreamCommit':'455b5ac3810d0eae2316472a84b724f68d19a90b',
          'sourceFiles':{str(f.relative_to(src)):identity(f) for f in sources},
          'toolchain':{str(f):identity(f) for f in toolchain},
          'commands':[list(map(str,c)) for c in commands], 'output':identity(out/'layeredfs-status.nro')}
(out/'build-record.json').write_text(json.dumps(record,indent=2)+'\n')
print(json.dumps(record['output']))
