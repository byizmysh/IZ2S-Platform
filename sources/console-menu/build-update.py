"""Build a local MTP-enabled launcher update for an existing 0.7.0 installation."""
import argparse
import hashlib
import json
import os
import re
from pathlib import Path
import struct
import subprocess
import tempfile
import zipfile


def compile_launcher(root):
    links = []
    try:
        for name, target in json.loads((root / 'local-links.json').read_text()).items():
            link = root / name
            link.parent.mkdir(parents=True, exist_ok=True)
            if not Path(target).exists():
                raise FileNotFoundError(target)
            link.symlink_to(target)
            links.append(link)
        subprocess.run(['sh', 'build-launcher.sh'], cwd=root, check=True,
                       env={**os.environ, 'PYTHONDONTWRITEBYTECODE': '1'})
    finally:
        for link in links:
            if link.is_symlink():
                link.unlink()


def resources(root):
    image = (root / 'base/engines/iz2s-core/runtime/package/iz2s/izlauncher.iza').read_bytes()
    raw = (root / 'launcher-candidate.nro').read_bytes()
    if raw[16:20] != b'NRO0' or hashlib.sha256(image).digest() not in raw:
        raise ValueError('The launcher and menu image do not match')
    for i, extension in enumerate(('frag', 'comp'), start=3):
        start, length = struct.unpack_from('<II', image, 176 + 16 * i)
        if image[start:start+length] != (root / f'build/app.{extension}.spv').read_bytes():
            raise ValueError('Shader does not match the menu image')
    # Use the same fixed-size public resource paths as package-menu.py.
    ro, size = struct.unpack_from('<II', raw, 40)
    for ext in ('iza', 'romfs'):
        old = ('sdmc:/iz2s/izlauncher.' + ext + '\0').encode()
        new = ('sdmc:/iz2s/assets/app.' + ext + '\0').encode()
        if len(old) != len(new) or raw.count(old) != 1 or not ro <= raw.index(old) <= ro+size-len(old):
            raise ValueError('Unexpected launcher resource layout')
        raw = raw.replace(old, new)
    return {"iz2s/iz2s.nro": raw, "iz2s/assets/app.iza": image}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('--split-runtime', type=Path,
                        help='Include the verified optional offscreen renderer in this update')
    args = parser.parse_args()
    root = Path(__file__).resolve().parent
    dest = args.output.resolve()
    if dest.exists():
        raise FileExistsError(dest)
    dest.parent.mkdir(parents=True, exist_ok=True)
    if args.split_runtime:
        module = args.split_runtime.read_bytes()
        manifest = (root / 'native-build/native/split-engine-manifest.h').read_text()
        digest = manifest.split('iz_split_display_sha256[32] = {', 1)[1].split('}', 1)[0]
        expected = bytes(int(byte, 16) for byte in re.findall(r'0x[0-9a-f]{2}', digest))
        size = int(re.search(r'IZ_SPLIT_DISPLAY_BYTES (\d+)u', manifest)[1])
        if len(module) != size or hashlib.sha256(module).digest() != expected:
            raise ValueError("Unexpected Split runtime build")
    compile_launcher(root)
    files = resources(root)
    if args.split_runtime:
        files["iz2s/assets/split-runtime.izdata"] = module
    files["iz2s/tools/tools.ui"]=(root/'build/tools/tools.ui').read_bytes()
    for path in sorted((root/'tools/licenses').iterdir()):
        if path.is_file():files['iz2s/tools/licenses/'+path.name]=path.read_bytes()
    with tempfile.TemporaryDirectory(dir=dest.parent) as tmp:
        stage = Path(tmp) / 'update.zip'
        with zipfile.ZipFile(stage, 'x', compression=zipfile.ZIP_DEFLATED) as z:
            for name, data in files.items():
                z.writestr(name, data)
        with zipfile.ZipFile(stage) as z:
            if z.namelist() != list(files) or any(z.read(k) != v for k, v in files.items()):
                raise ValueError('Update archive failed readback')
        stage.rename(dest)
    print(hashlib.sha256(dest.read_bytes()).hexdigest(), dest)


if __name__ == '__main__':
    main()
