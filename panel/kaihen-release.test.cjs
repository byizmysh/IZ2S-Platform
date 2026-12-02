'use strict';
const test=require('node:test');
const assert=require('node:assert/strict');
const fs=require('node:fs');
const {createHash}=require('node:crypto');
const release=require('./kaihen-release.cjs');
const archive=require('../core/archive.cjs');
const record=require('../engines/iz2s-core/runtime/official-kaihen-release.json');
const sha=bytes=>createHash('sha256').update(bytes).digest('hex');

test('only the pinned official release and complete SD set are accepted',()=>{
 assert.equal(release.verifyRecord(record),record);
 assert.throws(()=>release.verifyRecord({...record,tag:'20261201.2'}),/20261201.1/);
 assert.throws(()=>release.verifyRecord({...record,files:record.files.slice(1)}),/Incomplete/);
 assert.throws(()=>release.verifyRecord({...record,files:[...record.files.slice(0,-1),
  {...record.files.at(-1),path:'sdcard/../unsafe'}]}),/Invalid official/);
});

function mockFtp(initial={},failAt=0){
 const stored=new Map(Object.entries(initial).map(([name,value])=>[name,Buffer.from(value)]));
 const directories=new Set(['/']);let publishes=0;
 const ftp={
  online:async()=>true,
  async call(op,name,...args){
   if(op==='mkdir'){directories.add(name);return true;}
   if(op==='stat')return directories.has(name)?{type:'dir',size:0}:
    stored.has(name)?{type:'file',size:stored.get(name).length}:null;
   if(op==='digest'){assert(stored.has(name));return sha(stored.get(name));}
   if(op==='verify-stage'){
    assert.equal(stored.get(name).length,Number(args[0]));
    assert.equal(sha(stored.get(name)),args[1]);return true;
   }
   if(op==='rename'){
    assert(stored.has(name));assert(!stored.has(args[0]));
    stored.set(args[0],stored.get(name));stored.delete(name);return true;
   }
   if(op==='publish'){
    if(++publishes===failAt)throw Error('Simulated FTP publication failure');
    assert(stored.has(args[0]));assert(!stored.has(name));
    stored.set(name,stored.get(args[0]));stored.delete(args[0]);return true;
   }
   if(op==='delete'||op==='discard-stage'){stored.delete(name);return true;}
   throw Error('Unexpected FTP operation: '+op);
  },
  upload(name,size,signal){assert(signal);let buffer;return {
   write:async bytes=>{assert.equal(bytes.length,size);buffer=Buffer.from(bytes);},
   finish:async()=>{stored.set(name,buffer);},
  };},
  download(name,size,signal){assert(signal);return {read:async(offset,length)=>{
   assert.equal(offset,0);assert.equal(length,size);return Buffer.from(stored.get(name));
  }};},
 };
 return {ftp,stored};
}

test('already matching official files are skipped; root hbmenu stages safely',async()=>{
 const old=Buffer.from('old'),next=Buffer.from('new'),same=Buffer.from('same');
 const {ftp,stored}=mockFtp({'/hbmenu.nro':old,'/kaihen/bin/game/main':same});
 const result=await release.installRows(ftp,[
  {path:'/hbmenu.nro',bytes:next,expected:sha(next)},
  {path:'/kaihen/bin/game/main',bytes:same,expected:sha(same)},
 ]);
 assert.deepEqual(result,{changed:1,unchanged:1});
 assert.deepEqual(stored.get('/hbmenu.nro'),next);
 assert.equal([...stored.keys()].some(name=>name.includes('.iz2s-browser-')),false);
});

function latestFixture(tag='20261202.2',extra=[],components=[]){
 const zip=archive.encode([
  {name:'sdcard/hbmenu.nro',bytes:Buffer.from('menu')},
  {name:'sdcard/kaihen/bin/game/main',bytes:Buffer.from('game')},
  {name:'sdcard/kaihen/bin/hen/main',bytes:Buffer.from('hen')},
  {name:'sdcard/kaihen/bin/ro/main',bytes:Buffer.from('ro')},
  {name:'sdcard/kaihen/system.json',bytes:Buffer.from(JSON.stringify({version:tag,components}))},
  ...extra,
 ]);
 const digest=sha(zip),name=`kaiHEN-${tag}.zip`;
 const metadata={tag_name:tag,draft:false,prerelease:false,
  html_url:`https://github.com/ouncebrew/kaihen/releases/tag/${tag}`,
  body:`SHA-256: ${digest}`,
  assets:[{name,state:'uploaded',size:zip.length,digest:`sha256:${digest}`,
   browser_download_url:`https://github.com/ouncebrew/kaihen/releases/download/${tag}/${name}`}],
 };
 return {zip,digest,metadata};
}

test('new official release is installable but has no inferred DualBoot compatibility',async()=>{
 const {zip,digest,metadata}=latestFixture();
 const {ftp,stored}=mockFtp();
 const urls=[];
 const request=async(url,options)=>{
  urls.push(url.toString());
  if(url.hostname==='api.github.com'){
   assert.equal(options.redirect,'error');
   return new Response(JSON.stringify(metadata),{headers:{'content-type':'application/json'}});
  }
  if(url.hostname==='github.com'){
   assert.equal(options.redirect,'manual');
   return new Response(null,{status:302,headers:{location:
    'https://release-assets.githubusercontent.com/new.zip'}});
  }
  assert.equal(url.hostname,'release-assets.githubusercontent.com');
  return new Response(zip,{headers:{'content-length':String(zip.length)}});
 };
 const result=await release.create({request,ftpFactory:()=>ftp}).install('10.42.0.20');
 assert.deepEqual({tag:result.tag,knownCompatible:result.knownCompatible,
  protocolVersion:result.protocolVersion,assetSha256:result.assetSha256},
  {tag:'20261202.2',knownCompatible:false,protocolVersion:null,assetSha256:digest});
 assert.equal(result.installedFiles,5);
 assert.equal(result.modeAction,'iz2s-fallback');
 assert.equal(stored.get('/dualboot/boot-mode.txt').toString(),'iz2s\n');
 assert.equal(urls[0],release.LATEST_API);
 assert.deepEqual(stored.get('/kaihen/system.json'),
  Buffer.from(JSON.stringify({version:'20261202.2',components:[]})));
});

test('Kaihen update guards DualBoot until all files pass and restores only a compatible route',async()=>{
 const original=Buffer.from('dual\n');
 const compatible=mockFtp({'/dualboot/boot-mode.txt':original});
 const ready=await release.withSafeBootMode(compatible.ftp,true,async()=>{
  assert.equal(compatible.stored.get('/dualboot/boot-mode.txt').toString(),'iz2s\n');
  return {changed:2};
 });
 assert.equal(ready.modeAction,'restored');
 assert.deepEqual(compatible.stored.get('/dualboot/boot-mode.txt'),original);

 const future=mockFtp({'/dualboot/boot-mode.txt':original});
 const pending=await release.withSafeBootMode(future.ftp,false,async()=>({changed:2}));
 assert.equal(pending.modeAction,'iz2s-fallback');
 assert.equal(future.stored.get('/dualboot/boot-mode.txt').toString(),'iz2s\n');

 const failed=mockFtp({'/dualboot/boot-mode.txt':original});
 await assert.rejects(release.withSafeBootMode(failed.ftp,true,async()=>{
  assert.equal(failed.stored.get('/dualboot/boot-mode.txt').toString(),'iz2s\n');
  throw Error('Interrupted official file transfer');
 }),/Interrupted official file transfer/);
 assert.equal(failed.stored.get('/dualboot/boot-mode.txt').toString(),'iz2s\n');
});

test('release metadata requires one official ZIP and a trusted SHA-256',()=>{
 const {metadata}=latestFixture();
 assert.equal(release.parseLatestRelease(metadata).tag,'20261202.2');
 assert.throws(()=>release.parseLatestRelease({...metadata,assets:[...metadata.assets,...metadata.assets]}),
  /missing or ambiguous/);
 assert.throws(()=>release.parseLatestRelease({...metadata,assets:[{
  ...metadata.assets[0],browser_download_url:'https://example.com/kaihen.zip'}]}),
  /Unexpected official Kaihen download/);
 assert.throws(()=>release.parseLatestRelease({...metadata,assets:[{
  ...metadata.assets[0],digest:null}],body:''}),/no SHA-256/);
 assert.throws(()=>release.parseLatestRelease({...metadata,assets:[{
  ...metadata.assets[0],digest:'sha256:'+'0'.repeat(64)}]}),/SHA-256 differ/);
 const fallback=release.parseLatestRelease({...metadata,assets:[{...metadata.assets[0],digest:null}]});
 assert.equal(fallback.assetSha256,metadata.assets[0].digest.slice(7));
});

test('new official ZIP rejects writes outside Kaihen namespaces and changed bytes',()=>{
 const fixture=latestFixture();
 const metadata=release.parseLatestRelease(fixture.metadata);
 assert.equal(release.decodeLatestVerified(fixture.zip,metadata).length,5);
 const altered=Buffer.from(fixture.zip);altered[100]^=1;
 assert.throws(()=>release.decodeLatestVerified(altered,metadata),/SHA-256/);
 const unsafe=latestFixture('20261202.2',[
  {name:'sdcard/iz2s/launcher.nro',bytes:Buffer.from('wrong')},
 ]);
 assert.throws(()=>release.decodeLatestVerified(unsafe.zip,
  release.parseLatestRelease(unsafe.metadata)),/unexpected SD path/);
});

test('new release verifies every declared component against the extracted SD files',()=>{
 const name='kaihen/lib/libfuture.so.1',data=Buffer.from('future library');
 const extra=[{name:'sdcard/'+name,bytes:data}];
 const declared={path:name,size:data.length,sha256:sha(data)};
 const fixture=latestFixture('20261202.2',extra,[{name:'future',files:[declared]}]);
 assert.equal(release.decodeLatestVerified(fixture.zip,
  release.parseLatestRelease(fixture.metadata)).length,6);
 const mismatches=[
  [{...declared,size:data.length+1}],
  [{...declared,sha256:'0'.repeat(64)}],
  [{...declared,path:'kaihen/lib/missing.so'}],
  [declared,declared],
 ];
 for(const files of mismatches){
  const bad=latestFixture('20261202.2',extra,[{name:'future',files}]);
  assert.throws(()=>release.decodeLatestVerified(bad.zip,
   release.parseLatestRelease(bad.metadata)),/component (differs|path)/);
 }
});

test('an interrupted multi-file install restores every prior file',async()=>{
 const old1=Buffer.from('first old'),old2=Buffer.from('second old');
 const next1=Buffer.from('first new'),next2=Buffer.from('second new');
 const {ftp,stored}=mockFtp({'/hbmenu.nro':old1,'/kaihen/bin/game/main':old2},2);
 await assert.rejects(release.installRows(ftp,[
  {path:'/hbmenu.nro',bytes:next1,expected:sha(next1)},
  {path:'/kaihen/bin/game/main',bytes:next2,expected:sha(next2)},
 ]),/Simulated FTP publication failure/);
 assert.deepEqual(stored.get('/hbmenu.nro'),old1);
 assert.deepEqual(stored.get('/kaihen/bin/game/main'),old2);
 assert.equal([...stored.keys()].some(name=>name.includes('.iz2s-browser-')),false);
});

const officialZip=process.env.IZ2S_KAIHEN_RELEASE_ZIP;
test('the official ZIP is downloaded, pinned and decoded as exactly 15 SD files',
 {skip:!officialZip||!fs.existsSync(officialZip)},async()=>{
 const bytes=fs.readFileSync(officialZip);
 const request=async (url,options)=>{
  if(url.hostname==='github.com'){
   assert.equal(options.redirect,'manual');
   return new Response(null,{status:302,headers:{location:'https://release-assets.githubusercontent.com/pinned.zip'}});
  }
  assert.equal(url.hostname,'release-assets.githubusercontent.com');
  return new Response(bytes,{status:200,headers:{'content-length':String(bytes.length)}});
 };
 const downloaded=await release.downloadVerified(record,{request});
 assert.equal(sha(downloaded),release.ARCHIVE_SHA);
 const rows=release.decodeVerified(downloaded,record);
 assert.equal(rows.length,15);
 assert.equal(rows.at(-1).path,'/kaihen/system.json');
 const altered=Buffer.from(downloaded);altered[100]^=1;
 assert.throws(()=>release.decodeVerified(altered,record),/SHA-256/);
});
