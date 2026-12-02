#!/usr/bin/env python3
"""Package the PC panel without PC modules; retain the complete SD ZIP."""
from pathlib import Path
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED, ZIP_STORED
import argparse
import hashlib
import json
import os
import re


def sha(data):
    return hashlib.sha256(data).hexdigest()


def excluded(name):
    return (name.startswith(('modules/', 'sources/izps2/', 'tests/')) or
            name == 'start-0.3.0.sh')


def build(source, sd_file, output):
    source, sd_file, output = map(Path, (source, sd_file, output))
    original = json.loads((source / 'distribution/files.json').read_text())
    inventory = json.loads(json.dumps(original))
    inventory['files'] = {name: row for name, row in original['files'].items() if not excluded(name)}
    generated = {}
    profile = json.loads((source / 'distribution/profile.json').read_text())
    bundled_sd_source = not profile['moduleDirectories']
    profile.update(releaseTarget='linux', moduleDirectories=[], modules=[], applicationStorage='bundled-sd')
    generated['distribution/profile.json'] = (json.dumps(profile, ensure_ascii=False, indent=2) + '\n').encode()
    build_record = json.loads((source / 'engines/iz2s-core/runtime/menu-build.json').read_text())
    relocated = {}
    for name, expected in build_record['inputs'].items():
        if name.startswith('modules/'):
            target = 'sources/menu-inputs/' + name[len('modules/'):]
            # Compact repository snapshots already keep these build inputs here.
            # Preserve the recorded digest; never recreate or replace the source.
            data = (source / (target if bundled_sd_source else name)).read_bytes()
            if sha(data) != expected:
                raise ValueError('Menu input changed: ' + name)
            generated[target] = data
            relocated[name] = target
    sd = sd_file.read_bytes()
    with ZipFile(sd_file) as archive:
        entries = archive.infolist()
        if len({entry.filename for entry in entries}) != len(entries):
            raise ValueError('Duplicate SD ZIP member')
        manifest = json.loads(archive.read('iz2s/iz2sciv-sd-manifest.json'))
        if manifest.get('buildId') != profile.get('buildId'):
            raise ValueError('SD archive and panel have different build IDs')
        if len(manifest['files']) + 1 != len(entries):
            raise ValueError('Incomplete SD inventory')
        for row in manifest['files']:
            data = archive.read(row['path'])
            if len(data) != row['bytes'] or sha(data) != row['sha256']:
                raise ValueError('SD checksum mismatch: ' + row['path'])
    generated['iz2sciv-core-sd.zip'] = sd
    # Keep original provenance/licenses as plain notices, never as installed modules.
    for name, row in original['files'].items():
        parts = name.split('/')
        if len(parts) >= 3 and parts[0] == 'modules' and (
                parts[2] == 'licenses' or
                parts[-1].startswith(('LICENSE', 'COPYING', 'NOTICE', 'COPYRIGHT', 'THIRD_PARTY')) or
                parts[-1] == 'PROVENANCE.json'):
            data = (source / name).read_bytes()
            if sha(data) != row['sha256'] or len(data) != row['bytes']:
                raise ValueError('Module notice differs: ' + name)
            generated['LICENSES/applications/' + '/'.join(parts[1:])] = data
    notices = (source / 'LICENSES/INDEX.md').read_text()
    for name in original['files']:
        if name.startswith('modules/') and 'LICENSES/applications/' + name[len('modules/'):] in generated:
            notices = notices.replace('(' + '../' + name + ')', '(applications/' + name[len('modules/'):] + ')')
    generated['LICENSES/INDEX.md'] = notices.encode()
    origins = json.loads((source / 'distribution/application-origins.json').read_text())
    for row in origins:
        if row.get('provenance', '').startswith('modules/'):
            row['provenance'] = 'LICENSES/applications/' + row['provenance'][len('modules/'):]
    generated['distribution/application-origins.json'] = (json.dumps(origins, ensure_ascii=False, indent=2) + '\n').encode()
    for name, data in generated.items():
        inventory['files'][name] = {'bytes': len(data), 'sha256': sha(data), 'executable': False}
    generated['distribution/files.json'] = (json.dumps(inventory, ensure_ascii=False, indent=2) + '\n').encode()
    directory = profile.get('archiveDirectory', 'IZ2S-' + profile['version'] + '-linux')
    if not isinstance(directory, str) or not re.fullmatch(r'IZ2S-[A-Za-z0-9._+-]+-linux', directory):
        raise ValueError('Invalid archive directory')
    prefix = directory + '/'
    temporary = output.with_suffix('.zip.compact-tmp')
    expected = {}
    with ZipFile(temporary, 'x', compresslevel=6) as archive:
        for name in sorted(set(inventory['files']) | {'distribution/files.json'}):
            if name in generated:
                data = generated[name]
            else:
                file = source / name
                if file.is_symlink() or not file.is_file():
                    raise ValueError('Invalid source file: ' + name)
                data = file.read_bytes()
            row = inventory['files'].get(name)
            if row and (len(data) != row['bytes'] or sha(data) != row['sha256']):
                raise ValueError('Runtime integrity failure: ' + name)
            info = ZipInfo(prefix + name, (2026, 11, 30, 0, 0, 0))
            info.create_system = 3
            info.external_attr = (0o100755 if row and row['executable'] else 0o100644) << 16
            info.compress_type = ZIP_STORED if name == 'iz2sciv-core-sd.zip' else ZIP_DEFLATED
            archive.writestr(info, data)
            expected[info.filename] = (sha(data), info.external_attr)
    with ZipFile(temporary) as archive:
        if set(archive.namelist()) != set(expected):
            raise ValueError('Archive member set differs')
        for info in archive.infolist():
            actual = sha(archive.read(info))
            if (actual, info.external_attr) != expected[info.filename]:
                raise ValueError('Archive readback failed: ' + info.filename)
    previous_bytes = output.stat().st_size if output.exists() else None
    os.replace(temporary, output)
    return {'archive': output.name, 'bytes': output.stat().st_size, 'sha256': sha(output.read_bytes()),
            'previousBytes': previous_bytes, 'files': len(expected), 'archiveReadbackVerified': True,
            'moduleFiles': 0, 'izps2SourceFiles': 0, 'nx2NroCopies': 1,
            'removedSourcePaths': [name for name in original['files'] if excluded(name)],
            'relocatedMenuInputs': relocated,
            'sd': {'path': prefix + 'iz2sciv-core-sd.zip', 'bytes': len(sd), 'sha256': sha(sd)},
            'target': 'linux', 'unixPermissionsPreserved': True, 'privateDataIncluded': False}


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--source', type=Path, required=True)
    parser.add_argument('--sd', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    result = build(args.source, args.sd, args.output)
    args.report.write_text(json.dumps(result, ensure_ascii=False, indent=2) + '\n')
    print(json.dumps({key: value for key, value in result.items() if key != 'removedSourcePaths'}))
