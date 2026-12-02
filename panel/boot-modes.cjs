'use strict';
const assert=require('node:assert/strict');
const fs=require('node:fs/promises');
const path=require('node:path');
const {randomUUID,createHash}=require('node:crypto');
const {privateIP}=require('../core/session/network-discovery.cjs');
const official=require('../engines/iz2s-core/runtime/official-kaihen-release.json');
const kaihenRelease=require('./kaihen-release.cjs');
const kaihenVersion=require('./kaihen-version.cjs');

const BUILD_ID='iz2s-0.5.0-dualboot-rc4';
const MANIFEST='/iz2s/iz2sciv-sd-manifest.json';
const MODE_FILE='/dualboot/boot-mode.txt';
const PIN_FILE='/dualboot/kaihen-loader.sha256';
const COMPAT_FILE='/dualboot/kaihen-loader-compat.txt';
const DEFAULT_MODE_FILE='/dualboot/defaults/boot-mode.txt';
const DEFAULT_PIN_FILE='/dualboot/defaults/kaihen-loader.sha256';
const DEFAULT_COMPAT_FILE='/dualboot/defaults/kaihen-loader-compat.txt';
const KAIHEN=Object.freeze({path:'/hbmenu.nro',bytes:11852414,
 sha256:'bf6268b580dae72cbe21c5a6d9920db5cc1a5e644010b855e86fbf85ed795896',
 requiresProtocol:14,
 loader:Object.freeze({path:'/kaihen/bin/game/main',bytes:71915,
  sha256:'b988d45167ac52e1fa777fe71fcde1a21c92d29512f0540c1f7402a3462e161e'})});
const KAIHEN_LIBS=Object.freeze([
 ['libounce.so.1',2355200,'8b69349df178a1861d782a47aabfc7668cbc32e2f7a0061783e1fe641b94e881'],
 ['libEGL.so.1',12288,'02df70d8d7d7a5d150de2fb72455fe04fab0bb2f7451e6606f4da2c31e1e3120'],
 ['libvulkan.so.1',12288,'93f7b556817df5f7b0aa0a32a75aabd923a907714d82b3ae85a12c4f70ca67c0'],
 ['libouncevk.so.1',9277440,'9bc713564fbcf8b26cb0ff3733996d989b864d519e1c9ac05a3256fc0af664fb'],
 ['libGLESv2.so.2',12288,'a55d9de52f315899143cd5d8c8ff785ac16a31aef68ccc6942c4065264d2bdc2'],
 ['libGL.so.1',12288,'66d8131cdbea276cfd1147a6a9ee7cc6f918bda7249c2b43b5beb3f63b3856ae'],
 ['libouncevk-gl.so.1',12644352,'65b927e5f5117450690f7d7c09ceafa939486ac935a22d79e349028098168f4b'],
 ['libstdc++.so.6',2756608,'559276ade71fcec0a6f72304871d8774843448aec1154465132efb3318117c8c'],
]);
const IDS=Object.freeze(['iz2s','dual','kaihen']);
const VALUE=Object.freeze({iz2s:'iz2s',dual:'dual',kaihen:'kaihen-frontend'});
const PROFILE='shared-hen14';
const REQUIRED=Object.freeze([
 'iz2s/core/bin/bootstrap.bin','iz2s/core/bin/ro/main',
 'iz2s/core/bin/core/main',
 'iz2s/core/bin/game/main','iz2s/core/bin/game/exefs.nsp','iz2s/izlauncher.iza',
]);
const MUTABLE=Object.freeze(new Set(['iz2s/core/bin/game/exefs.nsp']));
const sha=bytes=>createHash('sha256').update(bytes).digest('hex');
const PIN_BYTES=Buffer.from(KAIHEN.loader.sha256+'\n','ascii');
const COMPAT_BYTES=Buffer.from('protocol='+KAIHEN.requiresProtocol+' sha256='+KAIHEN.loader.sha256+'\n','ascii');

function verifyKit(kit,profile){
 kaihenRelease.verifyRecord(official);
 assert.equal(profile?.buildId,BUILD_ID,'The local IZ2S 0.5 package is unavailable');
 const manifest=kit?.manifest;
 assert.equal(manifest?.format,'iz2sciv.sd.v1','Invalid SD manifest format');
 assert.equal(manifest.buildId,BUILD_ID,'The SD package has a different build');
 assert.equal(manifest.protocolVersion,14,'The SD package has a different protocol');
 assert.equal(manifest.officialKaihenIncluded,false,'Official Kaihen must be downloaded separately');
 assert.deepEqual(manifest.officialKaihen,{tag:official.tag,releaseSha256:official.assetSha256},
  'The SD package refers to a different official Kaihen release');
 assert.deepEqual(manifest.frontends?.kaihen,KAIHEN,'The Kaihen frontend differs from the verified release');
 assert(KAIHEN.requiresProtocol<=manifest.protocolVersion,'This Kaihen frontend requires a separate runtime profile and matching save');
 assert.deepEqual(manifest.bootModeConfig,{path:MODE_FILE,loaderPinPath:PIN_FILE,loaderCompatPath:COMPAT_FILE,
  defaultsPath:DEFAULT_MODE_FILE,defaultsLoaderPinPath:DEFAULT_PIN_FILE,
  defaultsLoaderCompatPath:DEFAULT_COMPAT_FILE,modes:['iz2s','dual','kaihen-frontend']},'Invalid boot mode contract');
 const records=new Map((manifest.files||[]).map(record=>[record.path,record]));
 assert.equal(records.size,manifest.files.length,'Duplicate SD manifest path');
 assert(![...records.keys()].some(name=>name==='hbmenu.nro'||name.startsWith('kaihen/')||
  name.startsWith('switch/ounceshell/')),'The IZ2S SD archive unexpectedly embeds official Kaihen');
 const byOfficial=new Map(official.files.map(row=>[row.path,row]));
 const {loader,requiresProtocol,...frontend}=KAIHEN;
 assert.deepEqual({path:frontend.path,bytes:byOfficial.get('sdcard/hbmenu.nro')?.bytes,
  sha256:byOfficial.get('sdcard/hbmenu.nro')?.sha256},frontend,
  'The official Kaihen menu differs from this DualBoot profile');
 assert.deepEqual({path:loader.path,bytes:byOfficial.get('sdcard/kaihen/bin/game/main')?.bytes,
  sha256:byOfficial.get('sdcard/kaihen/bin/game/main')?.sha256},loader,
  'The official Kaihen game loader differs from this DualBoot profile');
 for(const [name,bytes,sha256] of KAIHEN_LIBS){
  const record=byOfficial.get('sdcard/kaihen/lib/'+name);
  assert.deepEqual({bytes:record?.bytes,sha256:record?.sha256},{bytes,sha256},'The official release has a different Kaihen library: '+name);
 }
 for(const [name,relative,anchor] of [
  ['iz2s/core/bin/bootstrap.bin','bootstrap.bin','bootstrap'],
  ['iz2s/core/bin/ro/main','ro/main','ro'],
  ['iz2s/core/bin/core/main','core/main','core']]){
  const record=records.get(name);
  assert.deepEqual(manifest.bootCompatibility?.anchors?.[anchor],
   {path:relative,bytes:record?.bytes,sha256:record?.sha256},
   'The '+anchor+' boot anchor differs from the SD package');
 }
 const defaults=new Map([[DEFAULT_MODE_FILE,Buffer.from('iz2s\n','ascii')],
  [DEFAULT_PIN_FILE,PIN_BYTES],[DEFAULT_COMPAT_FILE,COMPAT_BYTES]]);
 for(const [name,bytes] of defaults){
  const record=records.get(name.slice(1));
  assert.deepEqual(record,{path:name.slice(1),bytes:bytes.length,sha256:sha(bytes)},
   'The SD package has a different default: '+name);
 }
 const required=[...REQUIRED,...[...defaults.keys()].map(name=>name.slice(1))];
 if(records.has('iz2s/izlauncher.romfs'))required.push('iz2s/izlauncher.romfs');
 for(const name of required){
  const record=records.get(name);
  assert(record&&Number.isSafeInteger(record.bytes)&&record.bytes>0&&/^[a-f0-9]{64}$/.test(record.sha256),'Missing SD package file: '+name);
 }
 const manifestBytes=kit.files?.get('iz2s/iz2sciv-sd-manifest.json');
 assert(Buffer.isBuffer(manifestBytes)&&manifestBytes.length<=65536,'Missing local SD manifest');
 assert.deepEqual(JSON.parse(manifestBytes),manifest,'The local manifest bytes differ');
 const officialRows=official.files.filter(row=>row.path.startsWith('sdcard/'))
  .map(row=>({...row,remotePath:'/'+row.path.slice('sdcard/'.length)}));
 return {manifestBytes,records,required,officialRows};
}

async function defaultKit(root){
 const kit=await require('../core/packages/bundled-sd.cjs').read(root);
 if(!kit)throw Error('The bundled IZ2S 0.5 SD archive is unavailable.');
 return kit;
}
const defaultProfile=async root=>JSON.parse(await fs.readFile(path.join(root,'distribution/profile.json'),'utf8'));
const defaultFtp=host=>require('../engines/iz2s-core/tools/paired-sd.cjs').create(null,[host]);

function create({root,loadKit=defaultKit,loadProfile=defaultProfile,ftpFactory=defaultFtp}={}){
 let current={selected:'iz2s',checked:false,kaihenReady:false,bootConfigReady:false,
  installedKaihen:null,host:null};
 let busy=false;
 const snapshot=()=>({selected:current.selected,checked:current.checked,
  kaihenReady:current.kaihenReady,bootConfigReady:current.bootConfigReady,
  installedKaihen:current.installedKaihen,host:current.host,
  kaihenCompatibility:{tag:official.tag,protocolVersion:14,source:official.source},
  currentProfile:PROFILE,profiles:[{id:PROFILE,available:true,protocolVersion:14},
   {id:'kaihen-separate',available:false,protocolVersion:null}],
  modes:IDS.map(id=>({id,available:id==='iz2s'||!current.checked||current.kaihenReady}))});
 function requireProfile(profile){assert.equal(profile,PROFILE,'This runtime profile is unavailable in this package.');}

 async function inspect(host){
  assert(privateIP(host),'Enter the private IPv4 address of the console with FTP enabled.');
  const [kit,profile]=await Promise.all([loadKit(root),loadProfile(root)]);
  const {manifestBytes,records,required,officialRows}=verifyKit(kit,profile);
  const ftp=ftpFactory(host);
  assert(await ftp.online(),'Connect IZ2S FTP before checking console modes.');
  const remoteInfo=await ftp.call('stat',MANIFEST);
  assert(remoteInfo?.type==='file'&&remoteInfo.size===manifestBytes.length,'The console has a different IZ2S SD manifest.');
  const controller=new AbortController();
  const remoteBytes=await ftp.download(MANIFEST,remoteInfo.size,controller.signal).read(0,remoteInfo.size);
  assert.equal(sha(remoteBytes),sha(manifestBytes),'The console SD manifest differs from this package.');
  const remote=JSON.parse(remoteBytes);
  assert.equal(remote.buildId,BUILD_ID,'The console has a different IZ2S build');
  assert.equal(remote.protocolVersion,14,'The console has a different IZ2S protocol');
  for(const name of required.filter(name=>!MUTABLE.has(name))){
   const expected=records.get(name),target='/'+name;
   const info=await ftp.call('stat',target);
   assert(info?.type==='file'&&info.size===expected.bytes,'The console file is missing or has a different size: '+target);
   assert.equal(await ftp.call('digest',target),expected.sha256,'The console file differs: '+target);
  }
  const directoryState=new Map([['/',true]]);
  async function hasDirectory(directory){
   if(directoryState.has(directory))return directoryState.get(directory);
   const parent=path.posix.dirname(directory);
   if(!await hasDirectory(parent)){directoryState.set(directory,false);return false;}
   const info=await ftp.call('stat',directory);
   const present=info?.type==='dir';directoryState.set(directory,present);return present;
  }
  let kaihenReady=true;
  for(const row of officialRows){
   if(!await hasDirectory(path.posix.dirname(row.remotePath))){kaihenReady=false;break;}
   const info=await ftp.call('stat',row.remotePath);
   if(info?.type!=='file'||info.size!==row.bytes||
      await ftp.call('digest',row.remotePath)!==row.sha256){kaihenReady=false;break;}
  }
  let installedKaihen;
  try{installedKaihen=await kaihenVersion.read(ftp);}
  catch{installedKaihen={status:'unavailable'};}
  const modeInfo=await ftp.call('stat',MODE_FILE);
  const effectiveModeFile=modeInfo?MODE_FILE:DEFAULT_MODE_FILE;
  const effectiveModeInfo=modeInfo||await ftp.call('stat',DEFAULT_MODE_FILE);
  let selected='iz2s';
  if(effectiveModeInfo?.type==='file'&&effectiveModeInfo.size>0&&effectiveModeInfo.size<=32){
   const bytes=await ftp.download(effectiveModeFile,effectiveModeInfo.size,controller.signal).read(0,effectiveModeInfo.size);
   const value=bytes.toString('utf8');
   selected=IDS.find(id=>value===VALUE[id]+'\n')||'iz2s';
  }
  // The resident HEN treats the two user receipts as one pair. Exact official
  // files alone do not prove that the configured Kaihen branch can boot.
  const pinInfo=await ftp.call('stat',PIN_FILE);
  const compatInfo=await ftp.call('stat',COMPAT_FILE);
  let bootConfigReady=!pinInfo&&!compatInfo;
  if(pinInfo?.type==='file'&&pinInfo.size===PIN_BYTES.length&&
     compatInfo?.type==='file'&&compatInfo.size===COMPAT_BYTES.length){
   const [pin,compat]=await Promise.all([
    ftp.download(PIN_FILE,pinInfo.size,controller.signal).read(0,pinInfo.size),
    ftp.download(COMPAT_FILE,compatInfo.size,controller.signal).read(0,compatInfo.size)]);
   bootConfigReady=pin.equals(PIN_BYTES)&&compat.equals(COMPAT_BYTES);
  }
  return {ftp,selected,kaihenReady,bootConfigReady,installedKaihen};
 }

 async function publishTextFiles(ftp,changes){
  const records=[];
  const directories=new Set();
  try{
   for(const {file,bytes} of changes){
    assert(Buffer.isBuffer(bytes)&&bytes.length>0&&bytes.length<=128,'Invalid console configuration file');
    const directory=path.posix.dirname(file);
    const existing=await ftp.call('stat',file);
    assert(!existing||existing.type==='file','A directory occupies the console configuration path');
    if(existing?.size===bytes.length&&await ftp.call('digest',file)===sha(bytes))continue;
    if(!directories.has(directory)){
     await ftp.call('mkdir',directory,'parents');
     directories.add(directory);
    }
    const row={file,stage:directory+'/.iz2s-browser-'+randomUUID().replaceAll('-',''),
     backup:directory+'/.iz2s-browser-'+randomUUID().replaceAll('-',''),staged:false,moved:false,published:false};
    records.push(row);
    row.staged=true;
    const pipe=ftp.upload(row.stage,bytes.length,new AbortController().signal);
    await pipe.write(bytes);await pipe.finish();
    await ftp.call('verify-stage',row.stage,String(bytes.length),sha(bytes));
    if(existing){await ftp.call('rename',file,row.backup);row.moved=true;}
    await ftp.call('publish',file,row.stage);row.published=true;
    const actual=await ftp.call('stat',file);
    assert(actual?.type==='file'&&actual.size===bytes.length,'Console configuration readback size differs');
    assert.equal(await ftp.call('digest',file),sha(bytes),'Console configuration readback SHA256 differs');
   }
  }catch(error){
   const rollback=[];
   for(const row of records.reverse()){
    if(row.published)try{await ftp.call('delete',row.file);}catch(cause){rollback.push(cause);}
    if(row.moved)try{await ftp.call('rename',row.backup,row.file);}catch(cause){rollback.push(cause);}
    if(row.staged&&!row.published)try{await ftp.call('discard-stage',row.stage);}catch(cause){rollback.push(cause);}
   }
   if(rollback.length)throw new AggregateError([error,...rollback],'Console configuration changed incompletely and rollback failed.');
   throw error;
  }
  const cleanup=[];
  for(const row of records)if(row.moved)try{await ftp.call('discard-stage',row.backup);}catch(error){cleanup.push(error.message);}
  return {changed:records.length>0,...(cleanup.length?{cleanupWarning:cleanup.join('; ')}:{})};
 }

 async function prepare(host,profile=PROFILE){
  requireProfile(profile);
  assert(!busy,'Wait for the current console mode operation to finish.');busy=true;
  try{
  current={selected:'iz2s',checked:false,kaihenReady:false,bootConfigReady:false,
   installedKaihen:null,host:null};
  const {ftp,selected,kaihenReady,bootConfigReady,installedKaihen}=await inspect(host);
  // Explicit verification may repair a damaged user receipt for the exact
  // compatible loader. A normal check never creates an override over defaults.
  const repair=kaihenReady&&!bootConfigReady?
   await publishTextFiles(ftp,[{file:PIN_FILE,bytes:PIN_BYTES},{file:COMPAT_FILE,bytes:COMPAT_BYTES}]):
   {changed:false};
  current={selected,checked:true,kaihenReady,bootConfigReady:kaihenReady?true:bootConfigReady,
   installedKaihen,host};
  return {ok:true,...snapshot(),...repair};
  }finally{busy=false;}
 }

 async function select(id,host,profile=PROFILE){
  requireProfile(profile);
  assert(!busy,'Wait for the current console mode operation to finish.');busy=true;
  try{
  assert(IDS.includes(id),'Unknown console mode.');
  const {ftp,selected,kaihenReady,bootConfigReady,installedKaihen}=await inspect(host);
  current={selected,checked:true,kaihenReady,bootConfigReady,installedKaihen,host};
  assert(id==='iz2s'||kaihenReady,
   'Download and verify official Kaihen 20261201.1 before selecting DualBoot or Kaihen');
  const changes=[];
  if(id!=='iz2s')changes.push({file:PIN_FILE,bytes:PIN_BYTES},{file:COMPAT_FILE,bytes:COMPAT_BYTES});
  changes.push({file:MODE_FILE,bytes:Buffer.from(VALUE[id]+'\n','ascii')});
  let result;
  try{
   result=await publishTextFiles(ftp,changes);
  }catch(error){
   try{await publishTextFiles(ftp,[{file:MODE_FILE,bytes:Buffer.from('iz2s\n','ascii')}]);}
   catch(fallback){current={selected,checked:false,kaihenReady:false,bootConfigReady:false,
    installedKaihen:null,host:null};throw new AggregateError([error,fallback],
    'Mode change failed. The IZ2S fallback could not be confirmed over FTP.');}
   current={selected:'iz2s',checked:false,kaihenReady:false,bootConfigReady:false,
    installedKaihen:null,host:null};
   throw error;
  }
  current={selected:id,checked:true,kaihenReady,
   bootConfigReady:id==='iz2s'?bootConfigReady:true,installedKaihen,host};
  return {ok:true,mode:id,...result};
  }finally{busy=false;}
 }
 return {snapshot,prepare,select};
}

module.exports={create,verifyKit,BUILD_ID,KAIHEN,KAIHEN_LIBS,MODE_FILE,PIN_FILE,COMPAT_FILE,
 DEFAULT_MODE_FILE,DEFAULT_PIN_FILE,DEFAULT_COMPAT_FILE};
