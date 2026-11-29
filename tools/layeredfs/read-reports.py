"""Read two historical LayeredFS reports over IZ2S FTP, only on request."""
from datetime import datetime, timezone
from ftplib import FTP, error_perm
from hashlib import sha256
from ipaddress import IPv4Address
import json
import sys
import time

PATHS = ('/kaihen/layeredfs/status.txt', '/iz2s/layeredfs/probe-status.json')
LIMIT = 32768


def read_reports(host, factory=FTP):
    if not IPv4Address(host).is_private:
        raise ValueError('Use the console local IPv4 address')
    reports = []
    for path in PATHS:
        data = bytearray()
        deadline = time.monotonic() + 15

        def receive(chunk):
            if len(data) + len(chunk) > LIMIT:
                raise ValueError('Report exceeds 32 KiB')
            if time.monotonic() > deadline:
                raise TimeoutError('Report read timed out')
            data.extend(chunk)

        # A failed/oversized RETR leaves FTP replies pending. Use a separate
        # connection per fixed path and close it instead of reusing that stream.
        ftp = factory()
        try:
            ftp.connect(host, 1425, timeout=5)
            ftp.login('anonymous', '')
            ftp.retrbinary('RETR ' + path, receive, blocksize=4096)
            reports.append({'path': path, 'state': 'read', 'bytes': len(data),
                            'sha256': sha256(data).hexdigest(),
                            'text': data.decode('utf-8', errors='replace')})
        except error_perm as error:
            # 550 may mean absent OR inaccessible; never claim it proves off.
            reports.append({'path': path, 'state': 'unavailable', 'error': str(error)[:256]})
        except (OSError, ValueError, EOFError) as error:
            reports.append({'path': path, 'state': 'error', 'error': str(error)[:256]})
        finally:
            ftp.close()
    return {'format': 'iz2s.layeredfs.saved-reports.v1', 'host': host,
            'readAt': datetime.now(timezone.utc).isoformat(),
            'liveReadiness': 'unknown', 'reports': reports}


if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit('Usage: read-reports.py CONSOLE_IPV4')
    print(json.dumps(read_reports(sys.argv[1]), ensure_ascii=True))
