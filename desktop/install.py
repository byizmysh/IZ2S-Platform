#!/usr/bin/env python3
"""Install the desktop package without modifying system packages or console files."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from datetime import datetime, timezone

ROOT = Path(__file__).resolve().parent.parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--check', action='store_true')
parser.add_argument('--prefix', type=Path)
parser.add_argument('--no-desktop', action='store_true')
parser.add_argument('--no-system-packages', action='store_true', help='Accepted for compatibility; system packages are never modified.')
parser.add_argument('--launch', action='store_true')
args = parser.parse_args()

def run(*command):
    subprocess.run(command, check=True, cwd=ROOT, env={**os.environ, 'PYTHONDONTWRITEBYTECODE': '1'})

def quote(value):
    return '"' + str(value).replace('\\', '\\\\').replace('"', '\\"').replace('`', '\\`').replace('$', '\\$').replace('%', '%%') + '"'

def main():
    if sys.version_info[:2] != (3, 14):
        raise RuntimeError('This package requires system Python 3.14, libpython3.14 and Pillow. See README.md.')
    run('node', str(ROOT / 'distribution/runtime-files.cjs'))
    runtime = ROOT / 'dependencies/runtime/civswitchldn/bin'
    check = 'import ldn, trio; from Crypto.Cipher import AES; from PIL import Image,ImageDraw,ImageFont,ImageOps; assert hasattr(ImageDraw.ImageDraw,"textbbox"); assert hasattr(ImageFont.FreeTypeFont,"getlength"); assert hasattr(ImageOps,"contain")'
    run(str(runtime / 'python'), '-B', '-c', check)
    run(str(runtime / 'python-ldn'), '-B', '-c', 'import ldn, trio; from Crypto.Cipher import AES')
    run('node', '-e', 'require("./core/packages/bundled-sd.cjs").read(process.cwd()).then(r=>console.log(r?"Separate SD archive: verified":"Separate SD archive: not supplied (optional for panel startup)")).catch(e=>{console.error(e.message);process.exit(1)})')
    if args.check:
        print('Linux x64 desktop package: ready.')
        return
    data_home = Path(os.environ.get('XDG_DATA_HOME', str(Path.home() / '.local/share')))
    target = args.prefix or data_home / 'iz2s-platform/releases' / ('0.7.0-' + datetime.now(timezone.utc).strftime('%Y%m%d%H%M%S'))
    if not target.is_absolute() or target.exists() or target.is_symlink():
        raise RuntimeError('Choose a new absolute installation path with --prefix.')
    if target.resolve().is_relative_to(ROOT):
        raise RuntimeError('Choose an installation path outside the extracted package.')
    target.parent.mkdir(parents=True, exist_ok=True)
    temporary = Path(tempfile.mkdtemp(prefix='.iz2s-install-', dir=target.parent))
    try:
        # Inventory includes all regular runtime files; links are checked independently below.
        manifest = json.loads((ROOT / 'distribution/files.json').read_text())
        for name, row in manifest['files'].items():
            output = temporary / name
            output.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(ROOT / name, output)
            output.chmod(0o755 if row['executable'] else 0o644)
        shutil.copyfile(ROOT / 'distribution/files.json', temporary / 'distribution/files.json')
        links = json.loads((ROOT / 'distribution/symlinks.json').read_text())
        for name, destination in links.items():
            original = ROOT / name
            if not original.is_symlink() or os.readlink(original) != destination:
                raise RuntimeError('Package link differs: ' + name)
            output = temporary / name
            output.parent.mkdir(parents=True, exist_ok=True)
            output.symlink_to(destination)
        sd = ROOT / 'iz2sciv-core-sd.zip'
        if sd.is_file():
            shutil.copyfile(sd, temporary / sd.name)
        temporary.rename(target)
    finally:
        if temporary.exists():
            shutil.rmtree(temporary)
    if not args.no_desktop:
        applications = data_home / 'applications'
        applications.mkdir(parents=True, exist_ok=True)
        entry = applications / 'iz2s-0.7.0.desktop'
        entry.write_text('[Desktop Entry]\nType=Application\nName=IZ2S 0.7.0\nComment=IZ2S PC panel\nExec=' + quote(target / 'start.sh') + '\nIcon=' + str(target / 'addons/kaihen-menu/assets/iz2s.svg') + '\nTerminal=false\nCategories=Game;\n')
        entry.chmod(0o755)
    print('Installed:', target)
    print('Launch:', target / 'start.sh')
    if args.launch:
        run(str(target / 'start.sh'))

try:
    main()
except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
    print('IZ2S installation:', error, file=sys.stderr)
    sys.exit(1)
