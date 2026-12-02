"""Read or explicitly update only LayeredFS INI/legacy marker over IZ2S FTP."""
from ftplib import FTP
from ipaddress import IPv4Address
from io import BytesIO
import json
import posixpath
import sys
from uuid import uuid4
import settings


def exchange(host, changes=None, factory=FTP):
    if not IPv4Address(host).is_private:
        raise ValueError('Use the console local IPv4 address')
    ftp = factory()
    temporary = None
    backup = None
    try:
        ftp.connect(host, 1425, timeout=5)
        ftp.login('anonymous', '')
        def names(directory):
            # A denied RETR is not treated as a missing file. Determine absence
            # from an actual parent listing; listing errors propagate.
            return {posixpath.basename(n.rstrip('/')) for n in ftp.nlst(directory)}

        def exists(path):
            current = '/'
            for part in path.strip('/').split('/'):
                if part not in names(current):
                    return False
                current = posixpath.join(current, part)
            return True

        def read(path, limit=settings.MAX_SIZE):
            if not exists(path):
                return None
            data = bytearray()
            def receive(chunk):
                if len(data) + len(chunk) > limit:
                    raise ValueError('Configuration exceeds size limit')
                data.extend(chunk)
            ftp.retrbinary('RETR ' + path, receive, blocksize=4096)
            return bytes(data)

        def directory(path):
            current = '/'
            for part in path.strip('/').split('/'):
                if part not in names(current):
                    ftp.mkd(posixpath.join(current, part))
                current = posixpath.join(current, part)

        config, marker = '/' + settings.PATH, '/' + settings.LEGACY
        original, legacy = read(config), read(marker, 1)
        if changes is None:
            return settings.inspect(original or b'', legacy is not None)
        if legacy not in (None, b''):
            raise ValueError('Existing disabled marker is not empty; left untouched')
        if set(changes) - {'enabled', 'attach', 'override_key', 'program_id'}:
            raise ValueError('Unknown configuration field')
        updated = settings.change(original or b'', legacy is not None, **changes)
        directory(posixpath.dirname(config))
        temporary = config + '.iz2s-' + uuid4().hex + '.tmp'
        ftp.storbinary('STOR ' + temporary, BytesIO(updated))
        if read(temporary) != updated:
            raise ValueError('Uploaded INI readback mismatch')
        if read(config) != original or read(marker, 1) != legacy:
            raise ValueError('Console settings changed during upload; original left untouched')
        # Horizon rename does not replace an existing destination. Park the
        # verified old INI until the new file has been published and read back.
        if original is not None:
            backup = config + '.iz2s-' + uuid4().hex + '.previous'
            ftp.rename(config, backup)
        ftp.rename(temporary, config)
        temporary = None
        if read(config) != updated:
            raise ValueError('Committed INI readback mismatch')
        if backup:
            if read(backup) != original:
                raise ValueError('Previous INI changed during update')
            ftp.delete(backup)
            backup = None
        if changes.get('enabled') is True and legacy is not None:
            ftp.delete(marker)
            legacy = None
        elif changes.get('enabled') is False and legacy is None:
            directory(posixpath.dirname(marker))
            ftp.storbinary('STOR ' + marker, BytesIO(b''))
            if read(marker, 1) != b'':
                raise ValueError('Disabled marker readback mismatch')
            legacy = b''
        return settings.inspect(updated, legacy is not None)
    except Exception as error:
        if backup:
            try:
                if read(config) is None and read(backup) == original:
                    ftp.rename(backup, config)
                    backup = None
                elif read(config) == original and read(backup) is None:
                    backup = None
            except Exception:
                pass
            if backup:
                raise ValueError('Settings update failed; original INI may be retained at ' + backup) from error
        raise
    finally:
        if temporary:
            try:
                ftp.delete(temporary)
            except Exception:
                pass
        ftp.close()


if __name__ == '__main__':
    try:
        if len(sys.argv) not in (2, 3):
            raise ValueError('Usage: ftp-settings.py HOST [CHANGES_JSON]')
        changes = json.loads(sys.argv[2]) if len(sys.argv) == 3 else None
        print(json.dumps(exchange(sys.argv[1], changes)))
    except Exception as error:
        print(json.dumps({'error': str(error), 'liveReadiness': 'unknown'}))
        sys.exit(1)
