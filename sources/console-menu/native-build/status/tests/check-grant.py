"""Build the gate isolation fixture with the portable CPU profile and execute it under QEMU."""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('libraries', type=Path)
args = parser.parse_args()
root = Path.cwd()
sys.path.insert(0, str(root / 'tools'))
from local_env import qemu_environment

base = root / 'platform/horizon-arm64/native-portable-v1'
compiled = json.loads(args.libraries.read_text())['compiled']
cmd = compiled['extra/gpu-coherence-gate']['command']
if Path(compiled['extra/gpu-coherence-gate']['source']) != base / 'source/core/gpu_coherence_gate.cpp':
    raise SystemExit('Unexpected portable core profile')
source = Path(__file__).resolve().with_name('split-grant.cpp')
qemu = root / 'dependencies/hblauncher/root/usr/bin/qemu-aarch64'
with tempfile.TemporaryDirectory() as tmp:
    output = Path(tmp) / 'grant'
    subprocess.run(cmd[:cmd.index('-o')] + [
        '-UNDEBUG', '-Wno-subobject-linkage', '-I' + str(base), '-DNS1_SPLIT_DATA_GUARD=1',
        '-static', '-pthread', '-ffunction-sections', '-fdata-sections', '-Wl,--gc-sections',
        str(source), '-o', str(output)], check=True, timeout=90)
    subprocess.run([qemu, output], env=qemu_environment(qemu), check=True, timeout=60)
