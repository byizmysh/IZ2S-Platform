"use strict";
// Read on explicit export or installation checks, never at panel startup.
const fs=require('node:fs/promises'),path=require('node:path'),assert=require('node:assert/strict');
const archive=require('../archive.cjs');
const FILENAME='iz2sciv-core-sd.zip';
async function validate(root,bytes,{signal}={}){
 signal?.throwIfAborted();
 const entries=archive.decode(bytes),files=new Map(entries.map(f=>[f.name,f.bytes]));
 assert.equal(files.size,entries.length,'Duplicate SD ZIP member');
 const manifest=JSON.parse(files.get('iz2s-setup-manifest.json'));
 assert.equal(manifest.format,'iz2s.stock-sd.v1');
 assert.equal(manifest.mode,'dual','Expected the DualBoot SD package');
 assert.equal(manifest.systemFilesUnmodified,true);
 const records=Object.entries(manifest.files||{});
 assert.equal(records.length+1,files.size,'Incomplete SD inventory');
 for(const [name,row] of records){
  signal?.throwIfAborted();
  const content=files.get(name);
  assert(content&&content.length===row.bytes,'Missing SD member: '+name);
  assert.equal(archive.sha(content),row.sha256,'SD member SHA-256 differs: '+name);
  assert(!['iz2s/core/','iz2s/modules/','dualboot/','switch/iz2s/'].some(prefix=>name.startsWith(prefix)),'Legacy IZ2S layout in stock SD package');
 }
 const base=path.join(root,'addons/kaihen-menu');
 const lock=JSON.parse(await fs.readFile(path.join(base,'upstream-lock.json')));
 const payload=JSON.parse(await fs.readFile(path.join(base,'payload.json')));
 assert.deepEqual(manifest.upstreamArchive,lock.archive,'Official release identity differs');
 const verify=(name,row)=>{const bytes=files.get(name);assert(bytes&&bytes.length===row.bytes&&archive.sha(bytes)===row.sha256,'Stock SD identity differs: '+name);};
 for(const [name,row] of Object.entries(lock.files)){
  if(name.startsWith('kaihen/'))verify(name,row);
 }
 assert.equal(payload.defaultMode,'dual');
 assert(payload.files['switch/iz2s-startup/iz2s-startup.nro'],'Missing DualBoot Settings tile');
 const receipt=JSON.parse(files.get('iz2s/addon/install.json'));
 assert.equal(receipt.selectedMenu,'dual');
 assert.equal(receipt.modeFile,payload.modeFile);
 verify('iz2s/backup/hbmenu.nro',lock.files['hbmenu.nro']);
 for(const [name,row] of Object.entries(payload.files))verify(name,row);
 assert.equal(payload.modeFile,'iz2s/config/menu-mode.txt','Invalid menu settings path');
 assert.equal(files.get(payload.modeFile)?.toString(),manifest.mode+'\n');
 const apps=JSON.parse(await fs.readFile(path.join(base,'bundled-apps.json')));
 assert.equal(apps.format,'iz2s.bundled-apps.v1');
 for(const [name,row] of Object.entries(apps.files))verify(name,row);
 const expectedApps=Object.fromEntries(Object.entries(apps.applications).map(([id,app])=>
  [id,{name:app.name,version:app.version,entry:app.entry}]));
 assert.deepEqual(manifest.bundledApplications,expectedApps,'Bundled application versions differ');
 return {entries,files,manifest};
}
async function read(root,{signal}={}){
 const inventory=JSON.parse(await fs.readFile(path.join(root,'distribution/files.json'),'utf8'));
 const external=JSON.parse(await fs.readFile(path.join(root,'distribution/external-files.json'),'utf8'));
 const row=inventory.files?.[FILENAME]||external[FILENAME];if(!row)return null;
 assert(Number.isSafeInteger(row.bytes)&&row.bytes>0&&row.bytes<=256*1024*1024&&/^[a-f0-9]{64}$/.test(row.sha256),'Invalid bundled SD inventory');
 const bytes=await fs.readFile(path.join(root,FILENAME),{signal}).catch(error=>{if(error.code==='ENOENT')return null;throw error;});
 if(!bytes)return null;
 assert.equal(bytes.length,row.bytes,'Bundled SD size differs');
 assert.equal(archive.sha(bytes),row.sha256,'Bundled SD SHA-256 differs');
 return {filename:FILENAME,bytes,sha256:row.sha256,...await validate(root,bytes,{signal})};
}
module.exports={read,validate};
