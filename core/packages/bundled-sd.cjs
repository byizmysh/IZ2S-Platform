'use strict';
// Read only on an explicit export or installation check, never at panel startup.
const fs=require('node:fs/promises'),path=require('node:path'),assert=require('node:assert/strict');
const archive=require('../archive.cjs');
const FILENAME='iz2sciv-core-sd.zip';
async function read(root,{signal}={}) {
  signal?.throwIfAborted();
  const inventory=JSON.parse(await fs.readFile(path.join(root,'distribution/files.json'),'utf8'));
  const row=inventory.files?.[FILENAME];
  if(!row)return null;
  assert(Number.isSafeInteger(row.bytes)&&row.bytes>0&&row.bytes<=256*1024*1024&&
    /^[a-f0-9]{64}$/.test(row.sha256),'Invalid bundled SD inventory');
  const bytes=await fs.readFile(path.join(root,FILENAME),{signal});
  assert.equal(bytes.length,row.bytes,'Bundled SD size differs');
  assert.equal(archive.sha(bytes),row.sha256,'Bundled SD SHA-256 differs');
  signal?.throwIfAborted();
  const entries=archive.decode(bytes),files=new Map(entries.map(f=>[f.name,f.bytes]));
  assert.equal(files.size,entries.length,'Duplicate SD ZIP member');
  const manifest=JSON.parse(files.get('iz2s/iz2sciv-sd-manifest.json'));
  assert.equal(manifest.format,'iz2sciv.sd.v1');
  assert(Array.isArray(manifest.files)&&manifest.files.length+1===files.size,'Incomplete SD inventory');
  assert.equal(manifest.officialKaihenIncluded,false,'Kaihen must be downloaded separately');
  assert.equal(manifest.officialKaihen?.tag,'20261201.1');
  assert.equal(manifest.officialKaihen?.releaseSha256,
    '352ab7668b3bea2aa096718bc9aef687880dcddac31ca634b1229c5d6559d1be');
  const seen=new Set(['iz2s/iz2sciv-sd-manifest.json']);
  const allowedDefaults=new Set(['dualboot/defaults/boot-mode.txt',
    'dualboot/defaults/kaihen-loader.sha256',
    'dualboot/defaults/kaihen-loader-compat.txt']);
  for(const record of manifest.files){
    signal?.throwIfAborted();
    assert((record.path.startsWith('iz2s/')||allowedDefaults.has(record.path))&&
      !seen.has(record.path),
      'Duplicate or invalid SD entry');
    seen.add(record.path);const content=files.get(record.path);
    assert(content&&content.length===record.bytes,'Missing SD member: '+record.path);
    assert.equal(archive.sha(content),record.sha256,'SD member SHA-256 differs: '+record.path);
  }
  return {filename:FILENAME,bytes,sha256:row.sha256,entries,files,manifest};
}
module.exports={read};
