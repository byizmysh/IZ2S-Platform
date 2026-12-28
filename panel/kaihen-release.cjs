'use strict';
// Fetch the official upstream release only when the user requests installation.
// The pinned identity below remains the separately verified DualBoot contract.
const assert=require('node:assert/strict');
const fs=require('node:fs/promises');
const path=require('node:path');
const {createHash,randomUUID}=require('node:crypto');
const {privateIP}=require('../core/session/network-discovery.cjs');
const archive=require('../core/archive.cjs');

const TAG='20261201.1';
const SOURCE='https://github.com/ouncebrew/kaihen/releases/download/20261201.1/kaiHEN-20261201.1.zip';
const PAGE='https://github.com/ouncebrew/kaihen/releases/tag/20261201.1';
const ARCHIVE_BYTES=20965958;
const ARCHIVE_SHA='352ab7668b3bea2aa096718bc9aef687880dcddac31ca634b1229c5d6559d1be';
const LATEST_API='https://api.github.com/repos/ouncebrew/kaihen/releases/latest';
const MAX_METADATA_BYTES=1024*1024;
const MAX_ARCHIVE_BYTES=128*1024*1024;
const MAX_EXPANDED_BYTES=256*1024*1024;
const MAX_MEMBER_BYTES=64*1024*1024;
const MAX_MEMBERS=256;
const REDIRECT_HOSTS=new Set(['release-assets.githubusercontent.com','objects.githubusercontent.com']);
const DUALBOOT_MODE='/dualboot/boot-mode.txt';
const IZ2S_MODE=Buffer.from('iz2s\n','ascii');
const VALID_MODES=new Set(['iz2s\n','dual\n','kaihen-frontend\n']);
const SD_PATHS=new Set([
 'hbmenu.nro','kaihen/bin/attach/subsdk','kaihen/bin/game/main',
 'kaihen/bin/hen/main','kaihen/bin/ro/main',
 'kaihen/lib/libEGL.so.1','kaihen/lib/libGL.so.1',
 'kaihen/lib/libGLESv2.so.2','kaihen/lib/libounce.so.1',
 'kaihen/lib/libouncevk-gl.so.1','kaihen/lib/libouncevk.so.1',
 'kaihen/lib/libstdc++.so.6','kaihen/lib/libvulkan.so.1',
 'kaihen/system.json','switch/ounceshell/ounceshell.nro',
]);
const sha=bytes=>createHash('sha256').update(bytes).digest('hex');
const validPath=name=>typeof name==='string'&&name&&!name.startsWith('/')&&
 !/[\\:\x00-\x1f]/.test(name)&&!name.split('/').some(part=>!part||part==='.'||part==='..');

async function boundedBody(response,limit){
 const length=response.headers?.get('content-length');
 if(length!==null&&(!/^\d+$/.test(length)||Number(length)>limit)){
  await response.body?.cancel();throw Error('Official Kaihen response exceeds the size limit');
 }
 assert(response.body,'Official Kaihen response has no body');
 const chunks=[];let total=0;
 for await(const chunk of response.body){
  total+=chunk.length;
  if(total>limit)throw Error('Official Kaihen response exceeds the size limit');
  chunks.push(chunk);
 }
 return Buffer.concat(chunks,total);
}

function parseLatestRelease(metadata){
 assert(metadata&&typeof metadata==='object'&&!Array.isArray(metadata),
  'Invalid official Kaihen release metadata');
 const tag=metadata.tag_name;
 assert(typeof tag==='string'&&/^\d{8}(?:\.\d+)?$/.test(tag)&&
  metadata.draft===false&&metadata.prerelease===false,
  'The latest official Kaihen release has an unsupported identity');
 const page=`https://github.com/ouncebrew/kaihen/releases/tag/${tag}`;
 assert.equal(metadata.html_url,page,'Unexpected official Kaihen release page');
 const assetName=`kaiHEN-${tag}.zip`;
 const matches=metadata.assets?.filter(asset=>asset?.name===assetName);
 assert(Array.isArray(matches)&&matches.length===1,'The official Kaihen ZIP is missing or ambiguous');
 const asset=matches[0];
 const source=`https://github.com/ouncebrew/kaihen/releases/download/${tag}/${assetName}`;
 assert.equal(asset.browser_download_url,source,'Unexpected official Kaihen download address');
 assert(asset.state==='uploaded'&&Number.isSafeInteger(asset.size)&&
  asset.size>0&&asset.size<=MAX_ARCHIVE_BYTES,'The official Kaihen ZIP size is invalid');
 let assetSha256=null;
 if(asset.digest!=null){
  assert(/^sha256:[a-f0-9]{64}$/i.test(asset.digest),'The official Kaihen asset digest is invalid');
  assetSha256=asset.digest.slice(7).toLowerCase();
 }
 const body=typeof metadata.body==='string'?metadata.body:'';
 const lines=body.match(/^SHA-256:\s*([a-f0-9]{64})\s*$/gim)||[];
 assert(lines.length<=1,'The official Kaihen release has ambiguous SHA-256 metadata');
 const bodySha256=lines.length?lines[0].match(/[a-f0-9]{64}/i)[0].toLowerCase():null;
 if(assetSha256&&bodySha256)
  assert.equal(assetSha256,bodySha256,'Official Kaihen asset and release SHA-256 differ');
 const expected=assetSha256||bodySha256;
 assert(expected,'The official Kaihen release has no SHA-256 for its ZIP');
 return {tag,page,source,assetName,assetBytes:asset.size,assetSha256:expected,
  knownCompatible:tag===TAG&&asset.size===ARCHIVE_BYTES&&expected===ARCHIVE_SHA};
}

async function fetchLatestRelease({request=fetch,signal=AbortSignal.timeout(30000)}={}){
 const response=await request(new URL(LATEST_API),{redirect:'error',signal,headers:{
  Accept:'application/vnd.github+json','X-GitHub-Api-Version':'2022-11-28',
  'User-Agent':'IZ2S-Panel',
 }});
 if(!response.ok){await response.body?.cancel();throw Error('Could not read the latest official Kaihen release');}
 const bytes=await boundedBody(response,MAX_METADATA_BYTES);
 let metadata;
 try{metadata=JSON.parse(bytes.toString('utf8'));}
 catch{throw Error('Invalid official Kaihen release metadata');}
 return parseLatestRelease(metadata);
}

// Bound the ZIP central directory before its entries are inflated by archive.decode.
function checkArchiveBounds(bytes){
 assert(Buffer.isBuffer(bytes)&&bytes.length>=22&&bytes.length<=MAX_ARCHIVE_BYTES,
  'The official Kaihen ZIP size is invalid');
 let end=-1;
 for(let i=bytes.length-22;i>=Math.max(0,bytes.length-65557);i--)
  if(bytes.readUInt32LE(i)===0x06054b50&&i+22+bytes.readUInt16LE(i+20)===bytes.length){end=i;break;}
 assert(end>=0,'The official Kaihen ZIP has no directory');
 const count=bytes.readUInt16LE(end+10),directoryBytes=bytes.readUInt32LE(end+12);
 let at=bytes.readUInt32LE(end+16),total=0;
 assert(count>0&&count<=MAX_MEMBERS&&at+directoryBytes===end,
  'The official Kaihen ZIP exceeds the member limit');
 for(let i=0;i<count;i++){
  assert(at+46<=end&&bytes.readUInt32LE(at)===0x02014b50,
   'The official Kaihen ZIP directory is invalid');
  const memberBytes=bytes.readUInt32LE(at+24);
  assert(memberBytes<=MAX_MEMBER_BYTES,'The official Kaihen ZIP member is too large');
  total+=memberBytes;
  assert(total<=MAX_EXPANDED_BYTES,'The official Kaihen ZIP expands beyond the limit');
  at+=46+bytes.readUInt16LE(at+28)+bytes.readUInt16LE(at+30)+bytes.readUInt16LE(at+32);
 }
 assert.equal(at,end,'The official Kaihen ZIP directory is invalid');
}

function decodeLatestVerified(bytes,release){
 assert(Buffer.isBuffer(bytes)&&bytes.length===release.assetBytes&&
  sha(bytes)===release.assetSha256,'The official Kaihen download failed its SHA-256 check');
 checkArchiveBounds(bytes);
 const entries=archive.decode(bytes,{allowDirectories:true});
 const rows=[];const names=new Set();const sdFiles=new Map();let system=null;
 for(const {name,bytes:data} of entries){
  assert(validPath(name),'The official Kaihen ZIP contains an unsafe path');
  if(!name.startsWith('sdcard/'))continue;
  const relative=name.slice('sdcard/'.length);
  assert(validPath(relative)&&
   (relative==='hbmenu.nro'||relative.startsWith('kaihen/')||relative.startsWith('switch/')),
   'The official Kaihen ZIP contains an unexpected SD path');
  const folded=relative.toLowerCase();
  assert(!names.has(folded),'The official Kaihen ZIP contains duplicate SD paths');
  names.add(folded);
  sdFiles.set(relative,data);
  if(relative==='kaihen/system.json')system=data;
  rows.push({path:'/'+relative,bytes:data,expected:sha(data)});
 }
 assert(rows.length>0&&system&&system.length<=65536,'The official Kaihen system manifest is missing');
 for(const required of ['hbmenu.nro','kaihen/bin/game/main','kaihen/bin/hen/main',
  'kaihen/bin/ro/main','kaihen/system.json'])
  assert(names.has(required),'The official Kaihen ZIP is missing '+required);
 let manifest;
 try{manifest=JSON.parse(system.toString('utf8'));}
 catch{throw Error('The official Kaihen system manifest is invalid');}
 assert.equal(manifest?.version,release.tag,'The official Kaihen manifest version differs from the release');
 assert(Array.isArray(manifest.components),'The official Kaihen component list is invalid');
 const declared=new Set();
 for(const component of manifest.components){
  assert(component&&Array.isArray(component.files),'The official Kaihen component file list is invalid');
  for(const file of component.files){
   const name=file?.path;
   assert(validPath(name)&&!declared.has(name.toLowerCase()),
    'The official Kaihen component path is unsafe or duplicated');
   declared.add(name.toLowerCase());
   assert(Number.isSafeInteger(file.size)&&file.size>=0&&
    typeof file.sha256==='string'&&/^[a-f0-9]{64}$/i.test(file.sha256),
    'The official Kaihen component identity is invalid: '+name);
   const data=sdFiles.get(name);
   assert(data&&data.length===file.size&&sha(data)===file.sha256.toLowerCase(),
    'The official Kaihen component differs: '+name);
  }
 }
 rows.sort((a,b)=>a.path==='/kaihen/system.json'?1:b.path==='/kaihen/system.json'?-1:
  a.path.localeCompare(b.path));
 return rows;
}

async function downloadLatestVerified(release,{request=fetch,signal=AbortSignal.timeout(90000)}={}){
 assert(release&&release.source&&release.assetSha256&&release.assetBytes,
  'Invalid official Kaihen release identity');
 const source=new URL(release.source);
 let response=await request(source,{redirect:'manual',signal});
 if([301,302,303,307,308].includes(response.status)){
  const location=response.headers.get('location');
  await response.body?.cancel();
  const target=location&&new URL(location,source);
  if(target?.protocol!=='https:'||target.port||target.username||target.password||
     !REDIRECT_HOSTS.has(target.hostname))
   throw Error('The official repository returned an unexpected download address');
  response=await request(target,{redirect:'error',signal});
 }
 if(!response.ok){await response.body?.cancel();throw Error('The official Kaihen download failed');}
 const bytes=await boundedBody(response,release.assetBytes);
 assert(bytes.length===release.assetBytes&&sha(bytes)===release.assetSha256,
  'The official Kaihen download failed its SHA-256 check');
 return bytes;
}

function verifyRecord(record){
 assert.equal(record?.format,'iz2s.official-kaihen-release.v1');
 assert.equal(record.tag,TAG);
 assert.equal(record.source,PAGE);
 assert.equal(record.asset,'kaiHEN-'+TAG+'.zip');
 assert.equal(record.assetSha256,ARCHIVE_SHA);
 assert(Array.isArray(record.files)&&record.files.length===55,'Incomplete official Kaihen release record');
 const names=new Set();
 for(const row of record.files){
  assert(validPath(row.path)&&!names.has(row.path.toLowerCase()),'Invalid official Kaihen member');
  assert(Number.isSafeInteger(row.bytes)&&row.bytes>=0&&/^[a-f0-9]{64}$/.test(row.sha256),
   'Invalid official Kaihen identity');
  names.add(row.path.toLowerCase());
 }
 assert.equal(record.files.filter(row=>row.path.startsWith('sdcard/')).length,SD_PATHS.size);
 assert.deepEqual(new Set(record.files.filter(row=>row.path.startsWith('sdcard/'))
  .map(row=>row.path.slice('sdcard/'.length))),SD_PATHS,'The official SD file set differs');
 return record;
}

function decodeVerified(bytes,record){
 verifyRecord(record);
 assert(Buffer.isBuffer(bytes)&&bytes.length===ARCHIVE_BYTES&&sha(bytes)===ARCHIVE_SHA,
  'The official Kaihen download failed its SHA-256 check');
 const entries=archive.decode(bytes,{allowDirectories:true});
 const byName=new Map(entries.map(row=>[row.name,row.bytes]));
 assert.equal(byName.size,record.files.length,'The official Kaihen archive member set differs');
 for(const row of record.files){
  const data=byName.get(row.path);
  assert(data&&data.length===row.bytes&&sha(data)===row.sha256,
   'The official Kaihen member differs: '+row.path);
 }
 assert.deepEqual(new Set(byName.keys()),new Set(record.files.map(row=>row.path)),
  'The official Kaihen archive has unexpected files');
 const rows=record.files.filter(row=>row.path.startsWith('sdcard/'))
  .map(row=>({path:'/'+row.path.slice('sdcard/'.length),bytes:byName.get(row.path),
   expected:row.sha256}));
 rows.sort((a,b)=>a.path==='/kaihen/system.json'?1:b.path==='/kaihen/system.json'?-1:
  a.path.localeCompare(b.path));
 return rows;
}

async function downloadVerified(record,{request=fetch,signal=AbortSignal.timeout(90000)}={}){
 verifyRecord(record);
 const source=new URL(SOURCE);
 let response=await request(source,{redirect:'manual',signal});
 if([301,302,303,307,308].includes(response.status)){
  const location=response.headers.get('location');
  await response.body?.cancel();
  const target=location&&new URL(location,source);
  if(target?.protocol!=='https:'||target.port||target.username||target.password||
     !REDIRECT_HOSTS.has(target.hostname))
   throw Error('The official repository returned an unexpected download address');
  response=await request(target,{redirect:'error',signal});
 }
 const length=response.headers.get('content-length');
 if(!response.ok||!response.body||(length!==null&&Number(length)!==ARCHIVE_BYTES)){
  await response.body?.cancel();
  throw Error('The official repository did not return the pinned Kaihen release');
 }
 const bytes=Buffer.alloc(ARCHIVE_BYTES);
 let offset=0;
 for await(const chunk of response.body){
  if(offset+chunk.length>bytes.length)throw Error('The official download exceeded the pinned size');
  bytes.set(chunk,offset);offset+=chunk.length;
 }
 if(offset!==bytes.length||sha(bytes)!==ARCHIVE_SHA)
  throw Error('The official Kaihen download failed its SHA-256 check');
 return bytes;
}

async function installRows(ftp,rows){
 const changed=[],skipped=[];
 try{
  for(const row of rows){
   const folder=path.posix.dirname(row.path);
   if(folder!=='/')await ftp.call('mkdir',folder,'parents');
   const existing=await ftp.call('stat',row.path);
   assert(!existing||existing.type==='file','A folder occupies an official Kaihen file path');
   if(existing?.size===row.bytes.length&&await ftp.call('digest',row.path)===row.expected){
    skipped.push(row.path);continue;
   }
   const token=randomUUID().replaceAll('-','');
   const prefix=folder==='/'?'':folder;
   const state={path:row.path,stage:prefix+'/.iz2s-browser-'+token,
    backup:prefix+'/.iz2s-browser-'+randomUUID().replaceAll('-',''),
    staged:false,moved:false,published:false};
   changed.push(state);
   const pipe=ftp.upload(state.stage,row.bytes.length,new AbortController().signal);
   state.staged=true;
   await pipe.write(row.bytes);await pipe.finish();
   await ftp.call('verify-stage',state.stage,String(row.bytes.length),row.expected);
   if(existing){await ftp.call('rename',row.path,state.backup);state.moved=true;}
   await ftp.call('publish',row.path,state.stage);state.published=true;
   const actual=await ftp.call('stat',row.path);
   assert(actual?.type==='file'&&actual.size===row.bytes.length,'Official Kaihen readback size differs');
   assert.equal(await ftp.call('digest',row.path),row.expected,'Official Kaihen readback SHA-256 differs');
  }
 }catch(error){
  const rollback=[];
  for(const state of changed.reverse()){
   if(state.published)try{await ftp.call('delete',state.path);}catch(cause){rollback.push(cause);}
   if(state.moved)try{await ftp.call('rename',state.backup,state.path);}catch(cause){rollback.push(cause);}
   if(state.staged&&!state.published)try{await ftp.call('discard-stage',state.stage);}catch(cause){rollback.push(cause);}
  }
  if(rollback.length)throw new AggregateError([error,...rollback],
   'Official Kaihen installation failed and FTP rollback was incomplete');
  throw error;
 }
 const cleanupWarnings=[];
 for(const state of changed)if(state.moved)
  try{await ftp.call('discard-stage',state.backup);}
  catch(error){cleanupWarnings.push(state.backup+': '+error.message);}
 return {changed:changed.length,unchanged:skipped.length,
  ...(cleanupWarnings.length?{cleanupWarnings}:{})};
}

// Updating a multi-file Kaihen release cannot be atomic as a group. Route
// new launches to IZ2S until every official file has passed FTP readback.
async function withSafeBootMode(ftp,knownCompatible,install){
 const info=await ftp.call('stat',DUALBOOT_MODE);
 assert(!info||info.type==='file','A folder occupies the DualBoot mode path');
 let previous=null;
 if(info?.size>0&&info.size<=32){
  const bytes=await ftp.download(DUALBOOT_MODE,info.size,new AbortController().signal).read(0,info.size);
  if(VALID_MODES.has(bytes.toString('ascii')))previous=Buffer.from(bytes);
 }
 if(previous?.equals(IZ2S_MODE))return {...await install(),modeAction:'unchanged'};
 await installRows(ftp,[{path:DUALBOOT_MODE,bytes:IZ2S_MODE,expected:sha(IZ2S_MODE)}]);
 const result=await install();
 if(!knownCompatible||info&&previous===null)
  return {...result,modeAction:'iz2s-fallback'};
 try{
  if(previous)await installRows(ftp,[{path:DUALBOOT_MODE,bytes:previous,expected:sha(previous)}]);
  else{
   await ftp.call('delete',DUALBOOT_MODE);
   assert(!await ftp.call('stat',DUALBOOT_MODE),'The DualBoot default could not be restored');
  }
  return {...result,modeAction:'restored'};
 }catch(error){
  return {...result,modeAction:'iz2s-fallback',modeRestoreWarning:error.message};
 }
}

function create({root,loadRecord=async()=>JSON.parse(await fs.readFile(
 path.join(root,'dependencies/iz2s-core/runtime/official-kaihen-release.json'),'utf8')),
 request=fetch,ftpFactory=host=>require('../dependencies/iz2s-core/tools/paired-sd.cjs').create(null,[host])}={}){
 let busy=false;
 async function install(host,{knownCompatible=false}={}){
  assert(!busy,'Wait for the current Kaihen download to finish');busy=true;
  try{
   assert(privateIP(host),'Enter the private IPv4 address of the console with FTP enabled');
   const ftp=ftpFactory(host);
   assert(await ftp.online(),'Enable console FTP before downloading Kaihen');
   let release,rows;
   if(knownCompatible){
    const record=verifyRecord(await loadRecord());
    const bytes=await downloadVerified(record,{request});
    rows=decodeVerified(bytes,record);
    release={tag:TAG,page:PAGE,assetSha256:ARCHIVE_SHA,knownCompatible:true};
   }else{
    release=await fetchLatestRelease({request});
    const bytes=await downloadLatestVerified(release,{request});
    rows=decodeLatestVerified(bytes,release);
   }
   const result=await withSafeBootMode(ftp,release.knownCompatible,()=>installRows(ftp,rows));
   return {ok:true,tag:release.tag,knownCompatible:release.knownCompatible,
    protocolVersion:release.knownCompatible?14:null,
    source:release.page,assetSha256:release.assetSha256,
    installedFiles:rows.length,...result};
  }finally{busy=false;}
 }
 return {install,installKnownCompatible:host=>install(host,{knownCompatible:true})};
}

module.exports={create,verifyRecord,decodeVerified,downloadVerified,installRows,
 withSafeBootMode,
 parseLatestRelease,fetchLatestRelease,decodeLatestVerified,downloadLatestVerified,
 TAG,SOURCE,PAGE,ARCHIVE_BYTES,ARCHIVE_SHA,SD_PATHS,LATEST_API};
