#!/usr/bin/env python3
"""Prepare a fresh SD package from an unchanged official ZIP plus the menu add-on.

Only a temporary staging card is written. Existing-card changes use addon.py.
"""
import argparse, importlib.util, json, os, struct, tempfile, zipfile
from pathlib import Path

BASE=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('iz2s_addon',BASE/'src/addon.py')
addon=importlib.util.module_from_spec(spec);spec.loader.exec_module(addon)

def application_files(base, source=None):
    """Use the one embedded SD archive as the app store for all menu variants.

    Release assembly can supply a staging directory. Never copy app settings,
    caches or game data, and never rely on a filename to establish a version.
    """
    manifest=addon.read_json(base/'bundled-apps.json')
    if manifest.get('format')!='iz2s.bundled-apps.v1':
        raise addon.AddonError('Unsupported bundled applications manifest')
    applications=manifest.get('applications',{})
    expected=manifest.get('files',{})
    if not applications or not expected:raise addon.AddonError('Empty bundled applications')
    entries={}
    for app in applications.values():
        entry=app['entry'];addon.relative(entry)
        parts=entry.split('/')
        if len(parts)!=3 or parts[0]!='switch' or not entry.endswith('.nro') or entry in entries:
            raise addon.AddonError('Invalid bundled application entry')
        entries[entry]=app
    prefixes=[entry.rsplit('/',1)[0]+'/licenses/' for entry in entries]
    folded=set()
    for name in expected:
        addon.relative(name)
        if name.casefold() in folded or not (name in entries or any(name.startswith(p) for p in prefixes)):
            raise addon.AddonError('Unexpected bundled application file: '+name)
        folded.add(name.casefold())
    if not entries.keys()<=expected.keys():raise addon.AddonError('Missing bundled application entry')
    if source is not None:
        rows={name:addon.read_file(Path(source),name) for name in expected}
    else:
        # Application executables are stored once, inside the embedded SD ZIP.
        with zipfile.ZipFile(base.parents[1]/'iz2sciv-core-sd.zip') as z:
            names=z.namelist()
            if len(names)!=len(set(names)):raise addon.AddonError('Duplicate SD archive member')
            rows={name:z.read(name) for name in expected}
    for name,data in rows.items():
        if addon.identity(data)!=expected[name]:
            raise addon.AddonError('Bundled application integrity failed: '+name)
    for name,app in entries.items():
        data=rows[name];addon.nro(data)
        end=struct.unpack_from('<I',data,0x18)[0]
        if data[end:end+4]!=b'ASET' or end+0x28>len(data):
            raise addon.AddonError('Bundled NRO metadata missing: '+name)
        offset,size=struct.unpack_from('<QQ',data,end+0x18)
        if size<0x3070 or end+offset+size>len(data):
            raise addon.AddonError('Bundled NRO metadata truncated: '+name)
        version=data[end+offset+0x3060:end+offset+0x3070].split(b'\0')[0].decode('ascii')
        if version!=app['version']:raise addon.AddonError('Bundled NRO version differs: '+name)
    return manifest,rows

def build(archive, output, mode, apps_source=None):
    if mode not in ('dual',):raise addon.AddonError('Unknown menu mode')
    lock=addon.inspect_upstream(archive)
    apps,app_files=application_files(BASE,apps_source)
    with tempfile.TemporaryDirectory(prefix='iz2s-stock-sd-') as tmp:
        card=Path(tmp)
        with zipfile.ZipFile(archive) as z:
            for item in z.infolist():
                if item.is_dir():continue
                if item.filename.startswith('sdcard/'):
                    name=item.filename[7:]
                elif item.filename.startswith('licenses/'):
                    name=item.filename
                else:continue
                addon.relative(name)
                addon.atomic_write(card,name,z.read(item))
        addon.install(BASE,card,archive,mode=mode)
        for name,data in app_files.items():
            if (card/name).exists():raise addon.AddonError('Bundled application conflicts with upstream: '+name)
            addon.atomic_write(card,name,data)
        # A system binary must never come from the old IZ2S embedded runtime.
        addon.check_environment(card,lock)
        if addon.identity((card/addon.STOCK).read_bytes())!=lock['files']['hbmenu.nro']:
            raise addon.AddonError('Preserved menu changed')
        rows={}
        for p in sorted(card.rglob('*')):
            if not p.is_file():continue
            name=p.relative_to(card).as_posix()
            if name.startswith('iz2s/addon/transactions/') or name.endswith('.lock'):continue
            if name.startswith(('iz2s/core/','iz2s/modules/','dualboot/','switch/iz2s/')):
                raise addon.AddonError('Legacy runtime leaked into the stock package')
            rows[name]=p.read_bytes()
        manifest={'format':'iz2s.stock-sd.v1','mode':mode,'kaihenVersion':lock['version'],
                  'upstreamArchive':lock['archive'],'systemFilesUnmodified':True,
                  'files':{n:addon.identity(b) for n,b in rows.items()},'consoleVerified':False}
        if apps:
            manifest['bundledApplications']={key:{k:app[k] for k in ('name','version','entry')}
                                             for key,app in apps['applications'].items()}
        rows['iz2s-setup-manifest.json']=addon.json_bytes(manifest)
        output=Path(output);output.parent.mkdir(parents=True,exist_ok=True)
        staged=output.with_name(output.name+'.tmp-'+str(os.getpid()))
        try:
            with zipfile.ZipFile(staged,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=6) as z:
                for n,b in sorted(rows.items()):
                    item=zipfile.ZipInfo(n,date_time=(2026,12,8,13,6,0));item.compress_type=zipfile.ZIP_DEFLATED;item.external_attr=0o100644<<16
                    z.writestr(item,b)
            with zipfile.ZipFile(staged) as z:
                if z.testzip() is not None:raise addon.AddonError('SD archive CRC failed')
                for n,b in rows.items():
                    if z.read(n)!=b:raise addon.AddonError('SD archive read-back failed: '+n)
            os.replace(staged,output)
        finally:
            if staged.exists():staged.unlink()
    return {'mode':mode,'kaihenVersion':lock['version'],'files':len(rows),**addon.identity(output.read_bytes())}

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--upstream-archive',required=True,type=Path);p.add_argument('--output',required=True,type=Path);p.add_argument('--mode',choices=('dual',),required=True)
    p.add_argument('--apps-source',type=Path,help='Release assembly only: verified application staging directory')
    a=p.parse_args()
    try:print(json.dumps(build(a.upstream_archive,a.output,a.mode,a.apps_source)))
    except (addon.AddonError,OSError,ValueError,KeyError,zipfile.BadZipFile) as e:raise SystemExit(str(e))
