'use strict';
// Package selection for the native IZ2SCiv installer. No alternate acquisition.
const fs=require('node:fs/promises'),path=require('node:path'),crypto=require('node:crypto');
const hash=b=>crypto.createHash('sha256').update(b).digest('hex');
const {readJson}=require('../core/session/ledger.cjs');
const MODES=Object.freeze(['dual']);
function create({root,fetcher=fetch}){
 const base=path.join(root,'addons/kaihen-menu'),cache=path.join(root,'data/cache/stock-kaihen');
 async function snapshot(){
  const [lock,payload]=await Promise.all([readJson(path.join(base,'upstream-lock.json')),fs.readFile(path.join(base,'payload.json'))]);
  if(!lock?.archive?.sha256)throw Error('Missing official KaiHEN reference');
  const mode='dual';
  return {workflow:'iz2sciv-stock-kaihen-v1',mode,kaihenVersion:lock.version,
   selection:hash(JSON.stringify([mode,lock.archive.sha256,hash(payload)])),
   releaseUrl:'https://github.com/SeanHeuc/kaihen/releases/tag/'+encodeURIComponent(lock.version),
   busy:false,consoleVerified:false};
 }
 async function verifySave(){
  const folder=path.join(root,'engines/iz2sciv-core');
  const runtime=path.join(folder,'load-game-runtime');
  const lock=await readJson(path.join(base,'upstream-lock.json'));
  const recordsBytes=await fs.readFile(path.join(runtime,'package-manifest.json'));
  const records=JSON.parse(recordsBytes);
  const expected={'bootstrap.bin':['kaihen/bin/bootstrap.bin','kaihen/bootstrap.bin'],
   'ro/main':'kaihen/bin/ro/main','core/main':'kaihen/bin/hen/main','game/main':'kaihen/bin/game/main'};
  if(records.length!==4||new Set(records.map(r=>r.path)).size!==4)throw Error('Invalid stock runtime inventory');
  for(const row of records){
   const allowed=expected[row.path];
   if(!(Array.isArray(allowed)?allowed.includes(row.upstreamPath):allowed===row.upstreamPath))throw Error('Invalid stock runtime path');
   const pinned=lock.files[row.upstreamPath],bytes=await fs.readFile(path.join(runtime,'package',row.path));
   if(!pinned||pinned.bytes!==row.bytes||pinned.sha256!==row.sha256||bytes.length!==row.bytes||hash(bytes)!==row.sha256)
    throw Error('KaiHEN SD files do not match the selected IZ2SCiv save: '+row.upstreamPath);
  }
  await require('../engines/iz2sciv-core/connection/panel-runner.cjs').prepare(path.join(folder,'connection'));
  const image=await readJson(path.join(folder,'dist/persist/install-image.json'));
  const [stage,installer]=await Promise.all(['standalone.js','persist-bootstrap.js'].map(n=>fs.readFile(path.join(folder,'dist/persist',n))));
  if(image.runtimeSha256!==hash(recordsBytes)||image.stageSha256!==hash(stage)||image.installerSha256!==hash(installer))
   throw Error('The launch save and stock runtime are inconsistent. Rebuild the native IZ2SCiv installer.');
  return image;
 }
 async function officialDownload(signal){
  signal?.throwIfAborted();
  const lock=await readJson(path.join(base,'upstream-lock.json'));
  if(!/^[a-zA-Z0-9][a-zA-Z0-9._-]*\.zip$/.test(lock.archive?.name||'')||
   !/^[a-f0-9]{64}$/.test(lock.archive?.sha256||'')||!Number.isSafeInteger(lock.archive?.bytes)||
   lock.archive.bytes<1||lock.archive.bytes>256*1024*1024)throw Error('Invalid official KaiHEN archive reference');
  const file=path.join(cache,lock.archive.name);
  let bytes=await fs.readFile(file,{signal}).catch(error=>{if(error.code==='ENOENT')return null;throw error;});
  if(bytes && (bytes.length!==lock.archive.bytes||hash(bytes)!==lock.archive.sha256))bytes=null;
  if(!bytes){
   const url='https://github.com/SeanHeuc/kaihen/releases/download/'+encodeURIComponent(lock.version)+'/'+encodeURIComponent(lock.archive.name);
   const timeout=AbortSignal.timeout(120000);
   const response=await fetcher(url,{signal:signal?AbortSignal.any([signal,timeout]):timeout});
   if(!response.ok)throw Error('Official KaiHEN download failed: '+response.status);
   const chunks=[];let total=0;
   for await(const chunk of response.body){total+=chunk.length;if(total>lock.archive.bytes)throw Error('Official KaiHEN download is larger than its verified reference');chunks.push(Buffer.from(chunk));}
   bytes=Buffer.concat(chunks);
   if(bytes.length!==lock.archive.bytes||hash(bytes)!==lock.archive.sha256)throw Error('Official KaiHEN download failed SHA-256 verification');
   await fs.mkdir(cache,{recursive:true});
   const tmp=file+'.tmp-'+crypto.randomUUID();
   try{await fs.writeFile(tmp,bytes,{flag:'wx'});await fs.rename(tmp,file);}finally{await fs.rm(tmp,{force:true});}
  }
  return {file,bytes,filename:lock.archive.name,sha256:lock.archive.sha256};
 }
 async function official(signal){
  await verifySave();
  const {file}=await officialDownload(signal);
  const lock=await readJson(path.join(base,'upstream-lock.json'));
  // Pin the actual files consumed by the native save as well as the ZIP.
  const records=await readJson(path.join(root,'engines/iz2sciv-core/load-game-runtime/package-manifest.json'));
  for(const row of records){const b=lock.files[row.upstreamPath];
   if(!b||b.bytes!==row.bytes||b.sha256!==row.sha256)throw Error('KaiHEN SD files do not match the selected IZ2SCiv save: '+row.upstreamPath);
  }
  return file;
 }
 // The external ZIP is the single source of the SD files. It also contains
 // the bundled apps, so a missing ZIP cannot be rebuilt from KaiHEN alone.
 const downloads=new Set();
 function sdPackage(mode='dual',options={}){
  const job=prepareDownload(mode,options);
  downloads.add(job);
  return job.finally(()=>downloads.delete(job));
 }
 async function prepareDownload(mode,{signal}={}){
  if(mode!=='dual')throw Error('Only the DualBoot SD package is available.');
  const bundled=await require('../core/packages/bundled-sd.cjs').read(root,{signal});
  if(!bundled)throw Error('Place iz2sciv-core-sd.zip beside start.sh and try again.');
  return {filename:bundled.filename,bytes:bundled.bytes,sha256:bundled.sha256};
 }
 return {snapshot,sdPackage,official,verifySave,idle:()=>Promise.allSettled([...downloads]),busy:false};
}
module.exports={create,MODES};
