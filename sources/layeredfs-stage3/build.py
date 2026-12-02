#!/usr/bin/env python3
"""Rebuild IZ2S system LayeredFS offline; never writes to a console or SD card."""
import argparse
import hashlib
import json
import re
from pathlib import Path
import shutil
import subprocess

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
OUTPUTS = {'bootstrap.bin': 'bootstrap/build/bootstrap.bin',
           'core/main': 'hen/build/main', 'ro/main': 'ro/build/main',
           'attach/subsdk': 'attach/build/subsdk'}


def identity(data):
    return {'bytes': len(data), 'sha256': hashlib.sha256(data).hexdigest()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sdk', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    sdk, output = args.sdk.resolve(), args.output.resolve()
    if output.exists() or ROOT == output or ROOT in output.parents:
        parser.error('--output must be a new directory outside the source checkout')
    upstream = json.loads((HERE / 'upstream-files.json').read_text())
    overrides = json.loads((HERE / 'iz2s-path-overrides.json').read_text())
    local = json.loads((HERE / 'iz2s-local-overrides.json').read_text())
    assert local['format'] == 'iz2s.upstream-overrides.v1'
    upstream_names = {entry['path'] for entry in upstream['files']}
    assert set(local['edits']) <= upstream_names
    assert not set(local['addedFiles']) & upstream_names
    for name in local['addedFiles']:
        assert not Path(name).is_absolute() and '..' not in Path(name).parts
    inputs = {}
    for entry in upstream['files']:
        name = entry['path']
        data = (HERE / name).read_bytes()
        original = data
        for edit in reversed(local['edits'].get(name, [])):
            before, after = edit['before'].encode(), edit['after'].encode()
            assert before != after and original.count(after) == 1, (name, 'local override')
            original = original.replace(after, before, 1)
        for old, new in overrides.get(name, {}).items():
            assert new.encode() in original, (name, new)
            original = original.replace(new.encode(), old.encode())
        assert identity(original) == {k: entry[k] for k in ('bytes', 'sha256')}, name
        inputs[(HERE / name).relative_to(ROOT).as_posix()] = identity(data)
    for name in ['build.py', 'upstream-files.json', 'iz2s-path-overrides.json',
                 'iz2s-local-overrides.json', *local['addedFiles']]:
        inputs[(HERE / name).relative_to(ROOT).as_posix()] = identity((HERE / name).read_bytes())
    revision_path = 'engines/iz2sciv-core/boot-revision.json'
    revision_bytes = (ROOT / revision_path).read_bytes()
    revision = json.loads(revision_bytes)['revision']
    assert re.fullmatch(r'[a-z0-9][a-z0-9.-]{0,63}', revision), revision
    inputs[revision_path] = identity(revision_bytes)
    output.mkdir(parents=True)
    source = output / 'source'
    for name in [entry['path'] for entry in upstream['files']] + local['addedFiles']:
        target = source / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(HERE / name, target)
    command = ['make', '-C', str(source), '-j4', 'DEVKITPRO=' + str(sdk)]
    with (output / 'build.log').open('w') as log:
        subprocess.run(command, stdout=log, stderr=subprocess.STDOUT, check=True)
    compiler = sdk / 'devkitA64/bin/aarch64-none-elf-g++'
    dependencies = {}
    for component in ['libounce/include', 'libounce/lib', 'tools/bin', 'devkitA64/bin']:
        for file in sorted((sdk / component).rglob('*')):
            if file.is_file():
                dependencies[file.relative_to(sdk).as_posix()] = identity(file.read_bytes())
    for name in ['libounce/switch.ld', 'libounce/switch.specs', 'libounce/switch2_cpu.mk']:
        dependencies[name] = identity((sdk / name).read_bytes())
    record = {
        'format': 'iz2s.system-build.v1', 'upstreamCommit': upstream['commit'],
        'upstreamTag': upstream['tag'], 'baseCommit': '66e686c807e8364299db7ee28f5da4a9939fa04c',
        'bootRevision': revision, 'consoleVerified': False,
        'compiler': subprocess.check_output([str(compiler), '--version'], text=True).splitlines()[0],
        'sdkFiles': dependencies, 'inputs': inputs, 'outputs': {}, 'residentImages': {},
    }
    for name, built in OUTPUTS.items():
        data = (source / built).read_bytes()
        target = output / 'package' / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
        record['outputs']['engines/iz2s-core/runtime/package/' + name] = identity(data)
    for name in ['builtin-tail.bin', 'builtin-resident.bin']:
        record['residentImages'][name] = identity((source / 'layeredfs/build' / name).read_bytes())
    (output / 'system-build.json').write_text(json.dumps(record, indent=2) + '\n')
    print(json.dumps({'output': str(output), 'files': record['outputs'], 'consoleVerified': False}))


if __name__ == '__main__':
    main()
