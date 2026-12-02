'use strict';
const test=require('node:test');
const assert=require('node:assert/strict');
const {createHash}=require('node:crypto');
const boot=require('./boot-modes.cjs');
const official=require('../engines/iz2s-core/runtime/official-kaihen-release.json');
require('./ui/iz2sciv.js');
const sha=bytes=>createHash('sha256').update(bytes).digest('hex');

function fixture({mode='iz2s',missing,failPublishAt=0}={}){
 const records=[
  ['iz2s/core/bin/bootstrap.bin','bootstrap'],
  ['iz2s/core/bin/ro/main','ro'],
  ['iz2s/core/bin/core/main','hen-core'],
  ['iz2s/core/bin/game/main','native-main'],
  ['iz2s/core/bin/game/exefs.nsp','native-exefs'],
  ['iz2s/izlauncher.iza','launcher'],
  ['iz2s/izlauncher.romfs','romfs'],
  ['dualboot/defaults/boot-mode.txt','iz2s\n'],
  ['dualboot/defaults/kaihen-loader.sha256',boot.KAIHEN.loader.sha256+'\n'],
  ['dualboot/defaults/kaihen-loader-compat.txt',
   'protocol=14 sha256='+boot.KAIHEN.loader.sha256+'\n'],
 ].map(([name,value])=>({path:name,bytes:Buffer.byteLength(value),sha256:sha(Buffer.from(value))}));
 const anchor=(name,path)=>{const row=records.find(record=>record.path===name);
  return {path,bytes:row.bytes,sha256:row.sha256};};
 const manifest={format:'iz2sciv.sd.v1',buildId:boot.BUILD_ID,protocolVersion:14,
  officialKaihenIncluded:false,officialKaihen:{tag:official.tag,releaseSha256:official.assetSha256},
  bootCompatibility:{anchors:{bootstrap:anchor('iz2s/core/bin/bootstrap.bin','bootstrap.bin'),
   ro:anchor('iz2s/core/bin/ro/main','ro/main'),core:anchor('iz2s/core/bin/core/main','core/main')}},
  frontends:{kaihen:boot.KAIHEN},bootModeConfig:{path:boot.MODE_FILE,loaderPinPath:boot.PIN_FILE,
   loaderCompatPath:boot.COMPAT_FILE,defaultsPath:boot.DEFAULT_MODE_FILE,
   defaultsLoaderPinPath:boot.DEFAULT_PIN_FILE,defaultsLoaderCompatPath:boot.DEFAULT_COMPAT_FILE,
   modes:['iz2s','dual','kaihen-frontend']},files:records};
 const manifestBytes=Buffer.from(JSON.stringify(manifest));
 const files=new Map([['iz2s/iz2sciv-sd-manifest.json',manifestBytes]]);
 const stored=new Map([['/iz2s/iz2sciv-sd-manifest.json',manifestBytes]]);
 for(const [name,value] of [['/dualboot/defaults/boot-mode.txt','iz2s\n'],
  ['/dualboot/defaults/kaihen-loader.sha256',boot.KAIHEN.loader.sha256+'\n'],
  ['/dualboot/defaults/kaihen-loader-compat.txt',
   'protocol=14 sha256='+boot.KAIHEN.loader.sha256+'\n']])stored.set(name,Buffer.from(value));
 if(mode!==null)stored.set(boot.MODE_FILE,Buffer.from(mode+'\n'));
 const recordByPath=new Map(records.map(row=>['/'+row.path,row]));
 for(const row of official.files.filter(row=>row.path.startsWith('sdcard/')))
  recordByPath.set('/'+row.path.slice('sdcard/'.length),row);
 const directories=new Set(['/']);
 for(const name of recordByPath.keys()){
  const parts=name.split('/').slice(1,-1);let cursor='';
  for(const part of parts){cursor+='/'+part;directories.add(cursor);}
 }
 const published=[];let publishCount=0;
 const ftp={
  online:async()=>true,
  address:()=> '10.42.0.20',
  async call(op,name,...args){
   if(op==='mkdir'){assert.equal(name,'/dualboot');assert.equal(args[0],'parents');directories.add(name);return true;}
   if(op==='stat'){
    if(name===missing)return null;
    const bytes=stored.get(name),record=recordByPath.get(name);
    return directories.has(name)?{type:'dir',size:0}:bytes?{type:'file',size:bytes.length}:
     record?{type:'file',size:record.bytes}:null;
   }
   if(op==='digest'){
    const bytes=stored.get(name),record=recordByPath.get(name);
    if(name===missing)throw Error('Missing file');
    return bytes?sha(bytes):record?.sha256;
   }
   if(op==='verify-stage'){
    const bytes=stored.get(name);
    assert.equal(bytes?.length,Number(args[0]));assert.equal(sha(bytes),args[1]);return true;
   }
   if(op==='rename'){
    assert(stored.has(name));assert(!stored.has(args[0]));stored.set(args[0],stored.get(name));stored.delete(name);return true;
   }
   if(op==='publish'){
    if(++publishCount===failPublishAt)throw Error('Interrupted publication');
    assert(stored.has(args[0]));assert(!stored.has(name));stored.set(name,stored.get(args[0]));stored.delete(args[0]);published.push(name);return true;
   }
   if(op==='discard-stage'||op==='delete'){stored.delete(name);return true;}
   throw Error('Unexpected FTP operation '+op);
  },
  download(name,size,signal){assert(signal);return {read:async(offset,length)=>{assert.equal(offset,0);assert.equal(length,size);return Buffer.from(stored.get(name));}};},
  upload(name,size,signal){assert(signal);let bytes;return {
   write:async value=>{assert.equal(value.length,size);bytes=Buffer.from(value);},
   finish:async()=>{stored.set(name,bytes);},
  };},
 };
 const manager=boot.create({root:'/fake',loadKit:async()=>({manifest,files}),
  loadProfile:async()=>({buildId:boot.BUILD_ID}),ftpFactory:()=>ftp});
 return {manager,stored,manifest,manifestBytes,ftp,published};
}

test('boot mode contract is gated by exact package metadata and frontend hash',()=>{
 const row=fixture();
 assert.equal(boot.verifyKit({manifest:row.manifest,files:new Map([['iz2s/iz2sciv-sd-manifest.json',row.manifestBytes]])},{buildId:boot.BUILD_ID}).required.length,10);
 assert.throws(()=>boot.verifyKit({manifest:{...row.manifest,protocolVersion:13},files:new Map()},
  {buildId:boot.BUILD_ID}),/protocol/);
 assert.throws(()=>boot.verifyKit({manifest:row.manifest,files:new Map()},
  {buildId:'iz2s-0.4.2'}),/local IZ2S 0.5/);
});

test('explicit check verifies console files and reads the current mode',async()=>{
 const {manager,stored,published}=fixture({mode:'dual'});
 assert.equal(manager.snapshot().selected,'iz2s');
 assert.equal(manager.snapshot().checked,false);
 const initial=manager.snapshot();
 assert.equal(globalThis.IZ2S_IZ2SCIV.bootModeUi({bootMode:initial.selected,bootModes:initial.modes,bootModesChecked:initial.checked},false,false).effective,'iz2s');
 assert.deepEqual(manager.snapshot().modes.map(row=>row.available),[true,true,true]);
 const result=await manager.prepare('10.42.0.20');
 assert.equal(result.selected,'dual');
 assert.equal(result.bootConfigReady,true);
 assert.deepEqual(result.modes.map(row=>row.available),[true,true,true]);
 assert.equal(result.changed,false);
 assert.deepEqual(published,[]);
 assert.equal(stored.get(boot.MODE_FILE).toString(),'dual\n');
 const generated=fixture({missing:'/iz2s/core/bin/game/exefs.nsp'});
 assert.equal((await generated.manager.prepare('10.42.0.20')).kaihenReady,true);
 const missing=fixture({missing:'/hbmenu.nro'});
 const noKaihen=await missing.manager.prepare('10.42.0.20');
 assert.equal(noKaihen.kaihenReady,false);
 assert.deepEqual(missing.manager.snapshot().modes.map(row=>row.available),[true,false,false]);
 await assert.rejects(missing.manager.select('dual','10.42.0.20'),/Download and verify official Kaihen/);
});

test('preinstalled Kaihen enables DualBoot without downloading it again',async()=>{
 const ready=fixture({mode:null});
 const result=await ready.manager.prepare('10.42.0.20');
 assert.equal(result.selected,'iz2s');
 assert.equal(result.kaihenReady,true);
 assert.equal(ready.stored.has(boot.MODE_FILE),false);
 assert.deepEqual(ready.published,[]);
});

test('explicit check repairs a partial user receipt only for a verified loader',async()=>{
 const broken=fixture({mode:'dual'});
 broken.stored.set(boot.PIN_FILE,Buffer.from('damaged\n'));
 const result=await broken.manager.prepare('10.42.0.20');
 assert.equal(result.kaihenReady,true);
 assert.equal(result.bootConfigReady,true);
 assert.equal(result.changed,true);
 assert.deepEqual(broken.published,[boot.PIN_FILE,boot.COMPAT_FILE]);
 assert.equal(broken.stored.get(boot.PIN_FILE).toString(),boot.KAIHEN.loader.sha256+'\n');
 assert.equal(broken.stored.get(boot.COMPAT_FILE).toString(),
  'protocol=14 sha256='+boot.KAIHEN.loader.sha256+'\n');
 const unknown=fixture({mode:'dual',missing:'/hbmenu.nro'});
 unknown.stored.set(boot.PIN_FILE,Buffer.from('damaged\n'));
 const noRepair=await unknown.manager.prepare('10.42.0.20');
 assert.equal(noRepair.kaihenReady,false);
 assert.equal(noRepair.bootConfigReady,false);
 assert.deepEqual(unknown.published,[]);
});

test('mode selection publishes verified file and restores old mode after failure',async()=>{
 const ready=fixture({mode:'iz2s'});
 const result=await ready.manager.select('kaihen','10.42.0.20');
 assert.deepEqual(result,{ok:true,mode:'kaihen',changed:true});
 assert.equal(ready.stored.get(boot.MODE_FILE).toString(),'kaihen-frontend\n');
 assert.equal(ready.stored.get(boot.PIN_FILE).toString(),boot.KAIHEN.loader.sha256+'\n');
 assert.equal(ready.stored.get(boot.COMPAT_FILE).toString(),
  'protocol=14 sha256='+boot.KAIHEN.loader.sha256+'\n');
 assert.deepEqual(ready.published,[boot.PIN_FILE,boot.COMPAT_FILE,boot.MODE_FILE]);
 assert.equal(ready.manager.snapshot().selected,'kaihen');
 assert.equal([...ready.stored.keys()].some(name=>name.includes('.iz2s-browser-')),false);
 const failed=fixture({mode:'dual',failPublishAt:3});
 await assert.rejects(failed.manager.select('kaihen','10.42.0.20'),/Interrupted publication/);
 assert.equal(failed.stored.get(boot.MODE_FILE).toString(),'iz2s\n');
 assert.equal(failed.stored.has(boot.PIN_FILE),false);
 assert.equal(failed.stored.has(boot.COMPAT_FILE),false);
 assert.equal([...failed.stored.keys()].some(name=>name.includes('.iz2s-browser-')),false);
});

test('panel cannot enable a mode without an available server capability',()=>{
 const normalize=globalThis.IZ2S_IZ2SCIV.bootModes;
 assert.deepEqual(normalize().map(row=>[row.id,row.available,row.selected]),[
  ['iz2s',true,true],['dual',false,false],['kaihen',false,false],
 ]);
 assert.deepEqual(normalize({bootMode:'dual',bootModes:[{id:'iz2s',available:true},{id:'dual',available:false}]}).map(row=>[row.id,row.available,row.selected]),[
  ['iz2s',true,false],['dual',false,true],['kaihen',false,false],
 ]);
});

test('panel describes the selected SD mode without making FTP a first-install prerequisite',()=>{
 const present=globalThis.IZ2S_IZ2SCIV.bootModeUi;
 const before=present({bootMode:'dual',bootModes:[{id:'iz2s',available:true},{id:'dual',available:true},{id:'kaihen',available:true}],bootModesChecked:false},false);
 assert.equal(before.summary,'DualBoot');
 assert.match(before.hint,/L \+ A opens Kaihen/);
 assert.match(before.status,/SD archive.*default mode/);
 assert.doesNotMatch(before.status,/Enable.*FTP/);
 const ready=present({bootMode:'kaihen',bootModes:[{id:'iz2s',available:true},{id:'dual',available:true},{id:'kaihen',available:true}],bootModesChecked:true,kaihenReady:true},true);
 assert.equal(ready.effective,'kaihen');
 assert.match(ready.status,/verified/);
 const missing=present({bootMode:'dual',bootModes:[{id:'iz2s',available:true},{id:'dual',available:false},{id:'kaihen',available:false}],bootModesChecked:true,kaihenReady:false},false);
 assert.equal(missing.summary,'DualBoot');
 assert.equal(missing.effective,'iz2s');
 assert.equal(missing.hint,'Kaihen unavailable; R + A opens IZ2S');
 assert.match(missing.status,/missing or incompatible/);
 const installed=present({bootMode:'dual',bootModes:[{id:'iz2s',available:true},{id:'dual',available:true},{id:'kaihen',available:true}],bootModesChecked:false},false,true);
 assert.match(installed.status,/Connect FTP after IZ2S starts/);
});

test('panel summarizes lost LDN interface and opens console IP only for loader errors',()=>{
 const ui=globalThis.IZ2S_IZ2SCIV;
 const error='minify 26000 → b25 11355 | decoder 4060\nConnecting via LDN...\nError: OSError: [Errno 19] No such device';
 assert.match(ui.errorSummary(error),/Wi-Fi interface became unavailable/);
 assert.doesNotMatch(ui.errorSummary(error),/minify/);
 assert.equal(ui.needsConsoleIp(error),false);
 assert.match(ui.errorSummary('minify metrics\nError: transfer failed\nextra'.repeat(20)),/Error: transfer failed/);
 assert.equal(ui.needsConsoleIp('The game loader is not responding on TCP 9026. Check the console IP and network.'),true);
});

test('a separate runtime profile remains unavailable without its matching boot and save',async()=>{
 const {manager}=fixture();
 assert.deepEqual(manager.snapshot().profiles.map(row=>[row.id,row.available]),[
  ['shared-hen14',true],['kaihen-separate',false],
 ]);
 await assert.rejects(manager.select('kaihen','10.42.0.20','kaihen-separate'),/runtime profile is unavailable/);
});
