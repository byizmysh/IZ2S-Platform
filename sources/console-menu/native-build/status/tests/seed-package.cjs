'use strict';
// Package integrity cases for intentionally seedless shader candidates.
const fs=require('node:fs'),path=require('node:path'),os=require('node:os');
const assert=require('node:assert/strict'),crypto=require('node:crypto');
const {verify}=require('../verify-seed.cjs');
const baseline=path.resolve(process.argv[2]);
const root=fs.mkdtempSync(path.join(os.tmpdir(),'iz2-seed-package-'));
const rt=path.join(root,'engines/iz2s-core/runtime'),pkg=path.join(rt,'package/iz2s');
const seed='iz2s/cache/menu-vulkan-seed.bin',sha=b=>crypto.createHash('sha256').update(b).digest('hex');
const original=fs.readFileSync(path.join(baseline,'engines/iz2s-core/runtime/package',seed));
const record=b=>({path:seed,bytes:b.length,sha256:sha(b)});
const manifest=rows=>fs.writeFileSync(path.join(rt,'package-manifest.json'),JSON.stringify(rows));
const save=b=>fs.writeFileSync(path.join(pkg,'cache/menu-vulkan-seed.bin'),b);
try{
 fs.mkdirSync(path.join(pkg,'cache'),{recursive:true});
 manifest([]);assert.deepEqual(verify(root),{present:false});
 manifest([record(original)]);assert.throws(()=>verify(root),/seed is missing/);
 save(original);manifest([]);assert.throws(()=>verify(root),/Undeclared seed/);
 fs.symlinkSync(path.join(baseline,'core'),path.join(root,'core'),'dir');
 const image=fs.readFileSync(path.join(baseline,'engines/iz2s-core/runtime/package/iz2s/izlauncher.iza'));
 fs.writeFileSync(path.join(pkg,'izlauncher.iza'),image);
 manifest([{...record(original),sha256:'0'.repeat(64)}]);assert.throws(()=>verify(root),/Seed manifest SHA256/);
 manifest([record(original)]);assert.equal(verify(root).present,true);
 const corrupt=Buffer.from(original);corrupt[corrupt.length-1]^=1;
 save(corrupt);manifest([record(corrupt)]);assert.throws(()=>verify(root),/Seed payload SHA256/);
 const wrong=Buffer.from(original);wrong[8]^=1;
 save(wrong);manifest([record(wrong)]);assert.throws(()=>verify(root),/Seed shaders differ/);
 console.log(JSON.stringify({passed:true,cases:7,declaredMissingRejected:true,undeclaredRejected:true,manifestPayloadAndShaderBindingPreserved:true}));
}finally{fs.rmSync(root,{recursive:true,force:true});}
