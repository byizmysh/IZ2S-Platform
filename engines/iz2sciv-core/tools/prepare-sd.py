"""Read-only verification of the stock system through the existing IZ2S FTP service."""
from ftplib import FTP
from hashlib import sha256
from pathlib import Path
from ipaddress import IPv4Address
import json
import sys

def prepare(host, verify_only=False):
    if not verify_only:
        raise ValueError('Prepare the SD archive in step 1; this command only verifies files.')
    IPv4Address(host)
    root=Path(__file__).resolve().parents[3]
    lock=json.loads((root/'addons/kaihen-menu/upstream-lock.json').read_text())
    with FTP() as ftp:
        ftp.connect(host,1425,timeout=15)
        ftp.login('anonymous','')
        ftp.voidcmd('TYPE I')
        for name,row in lock['files'].items():
            if not name.startswith('kaihen/'):continue
            remote='/'+name
            if ftp.size(remote)!=row['bytes']:raise ValueError('Stock file missing or wrong size: '+remote)
            digest=sha256();size=0
            def receive(chunk):
                nonlocal size
                size+=len(chunk)
                if size>row['bytes']:raise ValueError('Remote file grew during verification: '+remote)
                digest.update(chunk)
            ftp.retrbinary('RETR '+remote,receive)
            if size!=row['bytes'] or digest.hexdigest()!=row['sha256']:raise ValueError('Stock file SHA-256 differs: '+remote)
            print('Verified: '+remote)
        print('IZ2SCIV_SD_VERIFIED')

if __name__=='__main__':prepare(sys.argv[1],verify_only='--verify-only' in sys.argv[2:])
