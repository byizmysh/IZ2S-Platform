#!/usr/bin/env python3
"""Explicit, offline LayeredFS file management; never installs a system service."""
# SPDX-License-Identifier: GPL-2.0-or-later
import argparse
import contextlib
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import tempfile

RECEIPT = 'iz2s-layeredfs-receipt.json'
MAX_FILES = 65536
MAX_BYTES = 8 * 1024**3

import importlib.util
_spec = importlib.util.spec_from_file_location('iz2s_layeredfs_settings', Path(__file__).with_name('settings.py'))
settings = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(settings)


def configuration(root):
    p = safe_path(root, settings.PATH)
    value = bounded_text(p, settings.MAX_SIZE, 'strict')
    return settings.inspect((value or '').encode(), safe_path(root, settings.LEGACY).exists())



def folder_id(program_id):
    if not re.fullmatch(r'(01|04)[0-9a-fA-F]{14}', program_id):
        raise ValueError('Use the observed 16-digit 01/04 program ID; no generation conversion is inferred')
    return program_id.lower()[:-3] + '000'


def safe_path(root, relative=''):
    """Reject links/special parents, including links in the selected root."""
    root = Path(os.path.abspath(root))
    parts = Path(relative).parts
    if Path(relative).is_absolute() or any(p in ('.', '..') for p in parts):
        raise ValueError('Unsafe relative path')
    current = Path(root.anchor)
    for part in (*root.parts[1:], *parts):
        current /= part
        try:
            info = current.lstat()
        except FileNotFoundError:
            continue
        if stat.S_ISLNK(info.st_mode):
            raise ValueError('Symbolic links are not supported: ' + str(current))
        if current != root.joinpath(*parts) and not stat.S_ISDIR(info.st_mode):
            raise ValueError('Not a directory: ' + str(current))
    return current


def bounded_text(path, limit=32768, errors='replace'):
    try:
        with os.fdopen(os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK), 'rb') as stream:
            if not stat.S_ISREG(os.fstat(stream.fileno()).st_mode):
                raise ValueError('Not a regular file: ' + str(path))
            data = stream.read(limit + 1)
        if len(data) > limit:
            raise ValueError('Status/receipt exceeds size limit')
        return data.decode('utf-8', errors=errors)
    except FileNotFoundError:
        return None


def inspect(root, program_id=None):
    config = configuration(root)
    result = {
        'readiness': 'unknown-offline',
        'packagedSystemSupportsLayeredFS': True,
        'note': 'Files and saved reports cannot establish live readiness or game compatibility.',
        'disableRequestedForNextHenStart': not config['enabled'],
        'configuration': config,
        'upstreamStatusTextHistorical': bounded_text(safe_path(root, 'kaihen/layeredfs/status.txt')),
        'probeReportHistorical': bounded_text(safe_path(root, 'iz2s/layeredfs/probe-status.json')),
    }
    if program_id:
        title = folder_id(program_id)
        base = 'kaihen/contents/' + title
        result.update(folderId=title, supportedGame='not-established', path=base)
        result['entries'] = {}
        for name in ('romfs', 'romfs.bin', 'romfs.replace', 'exefs', 'exefs.nsp'):
            p = safe_path(root, base + '/' + name)
            result['entries'][name] = ('directory' if p.is_dir() else 'file' if p.is_file()
                                       else 'invalid' if p.exists() else 'absent')
        result['parked'] = safe_path(root, 'iz2s/layeredfs/disabled-titles/' + title).exists()
    return result


def digest(path):
    with os.fdopen(os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK), 'rb') as stream:
        before = os.fstat(stream.fileno())
        if not stat.S_ISREG(before.st_mode):
            raise ValueError('Not a regular file: ' + str(path))
        sha = hashlib.file_digest(stream, 'sha256').hexdigest()
        after = os.fstat(stream.fileno())
    if (before.st_size, before.st_mtime_ns, before.st_ctime_ns) != (after.st_size, after.st_mtime_ns, after.st_ctime_ns):
        raise ValueError('Source changed while reading: ' + str(path))
    return {'bytes': before.st_size, 'sha256': sha}


def inventory(root):
    root = safe_path(root)
    if not root.is_dir():
        raise ValueError('RomFS source is not a directory')
    files, folded, total, entries = {}, set(), 0, 0
    for current, dirs, names in os.walk(root, followlinks=False):
        dirs.sort(); names.sort()
        for name in dirs + names:
            entries += 1
            if entries > MAX_FILES:
                raise ValueError('Tool limit: too many entries (not a LayeredFS limit)')
            p = Path(current) / name
            rel = p.relative_to(root).as_posix()
            if len(p.relative_to(root).parts) > 64 or len(rel.encode()) > 512:
                raise ValueError('Tool path/depth limit: ' + rel)
            if any(ord(c) < 32 or ord(c) > 126 or c in '\\:*?"<>|' for c in rel):
                raise ValueError('Use portable ASCII SD filenames: ' + rel)
            if any(part.endswith((' ', '.')) for part in rel.split('/')):
                raise ValueError('Ambiguous SD filename: ' + rel)
            if rel.casefold() in folded:
                raise ValueError('Case collision: ' + rel)
            folded.add(rel.casefold())
            info = p.lstat()
            if not (stat.S_ISREG(info.st_mode) or stat.S_ISDIR(info.st_mode)):
                raise ValueError('Links/special files are not supported: ' + rel)
            if stat.S_ISREG(info.st_mode):
                total += info.st_size
                if total > MAX_BYTES:
                    raise ValueError('Tool size limit exceeded')
                files[rel] = digest(p)
    return files


@contextlib.contextmanager
def mutation(root, games_closed):
    if not games_closed:
        raise ValueError('Close all games first, then pass --games-closed; live views keep SD paths')
    lock = safe_path(root, 'iz2s/layeredfs/manage.lock')
    lock.parent.mkdir(parents=True, exist_ok=True)
    with os.fdopen(os.open(lock, os.O_CREAT | os.O_RDWR | os.O_NOFOLLOW | os.O_NONBLOCK, 0o600), 'a') as stream:
        if not stat.S_ISREG(os.fstat(stream.fileno()).st_mode):
            raise ValueError('Invalid lock file')
        fcntl.flock(stream, fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield


def configure(root, games_closed=False, **changes):
    with mutation(root, games_closed):
        target = safe_path(root, settings.PATH)
        legacy = safe_path(root, settings.LEGACY)
        if legacy.exists() and (not legacy.is_file() or legacy.stat().st_size != 0):
            raise ValueError('Existing disabled marker is not an empty regular file; left untouched')
        value = bounded_text(target, settings.MAX_SIZE, 'strict')
        original = (value or '').encode()
        updated = settings.change(original, legacy.exists(), **changes)
        target.parent.mkdir(parents=True, exist_ok=True)
        fd, tmp = tempfile.mkstemp(prefix='.iz2s-config-', dir=target.parent)
        try:
            with os.fdopen(fd, 'wb') as stream:
                stream.write(updated); stream.flush(); os.fsync(stream.fileno())
            if bounded_text(target, settings.MAX_SIZE, 'strict') != value:
                raise ValueError('Configuration changed during update')
            os.replace(tmp, target)
            if target.read_bytes() != updated:
                raise ValueError('Configuration readback mismatch')
            # Keep the legacy marker for disabled settings so older releases
            # also respect them. Only an explicit enable request removes it.
            if changes.get('enabled') is True and legacy.exists():
                legacy.unlink()
            if changes.get('enabled') is False and not legacy.exists():
                legacy.parent.mkdir(parents=True, exist_ok=True)
                legacy.touch(exist_ok=False)
        finally:
            if os.path.exists(tmp): os.unlink(tmp)
    return configuration(root)


def set_disabled(root, disabled, games_closed=False):
    result = configure(root, games_closed, enabled=not disabled)
    return {'disableRequestedForNextHenStart': not result['enabled'], 'liveStateChanged': False,
            'configuration': result, 'note': 'Requires a new HEN start; current games are unchanged.'}


def import_romfs(root, program_id, source, games_closed=False):
    title = folder_id(program_id)
    source = safe_path(source)
    destination = safe_path(root, 'kaihen/contents/' + title)
    if source == Path(root) or Path(root) in source.parents or source in Path(root).parents:
        raise ValueError('Choose an independent source directory outside this SD tree')
    with mutation(root, games_closed):
        if destination.exists() or safe_path(root, 'iz2s/layeredfs/disabled-titles/' + title).exists():
            raise ValueError('Title already exists; no files replaced')
        files = inventory(source)
        if not files:
            raise ValueError('Empty RomFS source')
        staging_parent = safe_path(root, 'iz2s/layeredfs/staging')
        staging_parent.mkdir(parents=True, exist_ok=True)
        staging = Path(tempfile.mkdtemp(prefix='romfs-', dir=staging_parent))
        try:
            for name, expected in files.items():
                src = safe_path(source, name)
                dst = staging / 'romfs' / name
                dst.parent.mkdir(parents=True, exist_ok=True)
                with os.fdopen(os.open(src, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK), 'rb') as reader, dst.open('xb') as writer:
                    if not stat.S_ISREG(os.fstat(reader.fileno()).st_mode):
                        raise ValueError('Source type changed')
                    # Bounded copying even if an external writer grows the source.
                    remaining = expected['bytes']
                    while remaining:
                        block = reader.read(min(1024 * 1024, remaining))
                        if not block:
                            raise ValueError('Source truncated during copy')
                        writer.write(block); remaining -= len(block)
                    if reader.read(1):
                        raise ValueError('Source grew during copy')
                    writer.flush(); os.fsync(writer.fileno())
                if digest(dst) != expected:
                    raise ValueError('Copy hash mismatch: ' + name)
            if inventory(source) != files:
                raise ValueError('Source changed before commit')
            receipt = {'format': 'iz2s.layeredfs.romfs.v1', 'folderId': title, 'files': files,
                       'gameCompatibilityVerified': False}
            with (staging / RECEIPT).open('x') as stream:
                json.dump(receipt, stream, indent=2); stream.write('\n')
                stream.flush(); os.fsync(stream.fileno())
            destination.parent.mkdir(parents=True, exist_ok=True)
            if destination.exists():
                raise ValueError('Destination appeared during import')
            staging.rename(destination)
        finally:
            if staging.exists():
                shutil.rmtree(staging)
    return {'folderId': title, 'files': len(files), 'installedFilesOnly': True,
            'gameCompatibilityVerified': False, 'readiness': 'unknown-offline'}


def park_title(root, program_id, parked, games_closed=False):
    title = folder_id(program_id)
    with mutation(root, games_closed):
        live = safe_path(root, 'kaihen/contents/' + title)
        saved = safe_path(root, 'iz2s/layeredfs/disabled-titles/' + title)
        source, destination = (live, saved) if parked else (saved, live)
        if not source.is_dir() or destination.exists():
            raise ValueError('Source missing or destination already exists; nothing moved')
        # Validate only the four known top-level targets, without scanning SD.
        for name in ('romfs', 'romfs.bin', 'romfs.replace', 'exefs', 'exefs.nsp'):
            safe_path(source, name)
        destination.parent.mkdir(parents=True, exist_ok=True)
        source.rename(destination)
    return {'folderId': title, 'parked': parked, 'applies': 'next game launch',
            'note': 'Global ExeFS/NRO patches are independent and remain untouched.'}


def verify_romfs(root, program_id):
    title = folder_id(program_id)
    home = safe_path(root, 'kaihen/contents/' + title)
    text = bounded_text(safe_path(home, RECEIPT), 32 * 1024**2)
    if text is None:
        raise ValueError('No tool receipt; compatibility cannot be inferred from existing files')
    receipt = json.loads(text)
    if receipt.get('format') != 'iz2s.layeredfs.romfs.v1' or receipt.get('folderId') != title or not isinstance(receipt.get('files'), dict):
        raise ValueError('Invalid receipt')
    expected, actual = receipt['files'], inventory(safe_path(home, 'romfs'))
    missing = sorted(expected.keys() - actual.keys())
    extra = sorted(actual.keys() - expected.keys())
    changed = sorted(n for n in expected.keys() & actual.keys() if expected[n] != actual[n])
    return {'integrityVerified': not (missing or extra or changed), 'missing': missing,
            'unexpected': extra, 'changed': changed, 'gameCompatibilityVerified': False}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['status', 'configure', 'import-romfs', 'verify-romfs', 'disable', 'enable-request', 'park-title', 'restore-title'])
    parser.add_argument('--sd-root', type=Path, required=True)
    parser.add_argument('--program-id')
    parser.add_argument('--from-dir', type=Path)
    parser.add_argument('--games-closed', action='store_true')
    parser.add_argument('--enabled', choices=['0', '1'])
    parser.add_argument('--override-key', choices=settings.BUTTONS)
    parser.add_argument('--attach', choices=['0', '1'])
    args = parser.parse_args(argv)
    try:
        root = safe_path(args.sd_root)
        if not root.is_dir() or not safe_path(root, 'iz2s').is_dir():
            raise ValueError('Select the mounted SD root (or test staging root) containing iz2s/')
        if args.action == 'status': result = inspect(root, args.program_id)
        elif args.action == 'configure':
            result = configure(root, args.games_closed, enabled=None if args.enabled is None else args.enabled == '1',
                override_key=args.override_key, attach=None if args.attach is None else args.attach == '1', program_id=args.program_id)
        elif args.action in ('disable', 'enable-request'):
            result = set_disabled(root, args.action == 'disable', args.games_closed)
        else:
            if not args.program_id: raise ValueError('--program-id is required')
            if args.action == 'verify-romfs': result = verify_romfs(root, args.program_id)
            elif args.action == 'import-romfs':
                if not args.from_dir: raise ValueError('--from-dir is required')
                result = import_romfs(root, args.program_id, args.from_dir, args.games_closed)
            else: result = park_title(root, args.program_id, args.action == 'park-title', args.games_closed)
        print(json.dumps(result, indent=2, ensure_ascii=False))
        return 1 if result.get('integrityVerified') is False else 0
    except (ValueError, OSError) as error:
        print(json.dumps({'error': str(error), 'readiness': 'unknown-offline'}))
        return 1


if __name__ == '__main__':
    raise SystemExit(main())
