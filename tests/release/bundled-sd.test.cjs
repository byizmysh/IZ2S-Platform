'use strict';
const test=require('node:test'),assert=require('node:assert/strict');
const fs=require('node:fs/promises'),path=require('node:path'),os=require('node:os');
const archive=require('../../core/archive.cjs'),bundled=require('../../core/packages/bundled-sd.cjs');
let original;
test.before(async()=>{original=await (await import('../../engines/iz2sciv-core/tools/sd-package.mjs')).buildSdPackage();});
async function fixture(t,bytes=original.bytes){
 const root=await fs.mkdtemp(path.join(os.tmpdir(),'iz2s-bundled-sd-'));t.after(()=>fs.rm(root,{recursive:true,force:true}));
 await fs.mkdir(path.join(root,'distribution'));
 await fs.writeFile(path.join(root,'distribution/profile.json'),JSON.stringify({moduleDirectories:[],modules:[]}));
 await fs.writeFile(path.join(root,'distribution/files.json'),JSON.stringify({files:{'iz2sciv-core-sd.zip':{bytes:bytes.length,sha256:archive.sha(bytes)}}}));
 await fs.writeFile(path.join(root,'iz2sciv-core-sd.zip'),bytes);
 return root;
}
test('all four SD applications validate without any PC module directory',async t=>{
 const root=await fixture(t),{buildSdApplications,APP_IDS}=await import('../../engines/iz2sciv-core/tools/sd-apps.mjs');
 const result=await buildSdApplications(root);assert.deepEqual(result.apps.map(app=>app.id),APP_IDS);
 assert(result.entries.some(row=>row.name==='iz2s/modules/nx2-brerun/launcher.nro'));
 assert.deepEqual(await require('../../sdk/publish-modules.cjs').publish(root),{updated:[],errors:[]});
 assert.deepEqual(require('../../core/module-paths.cjs').discover(root),{items:[],errors:[]});
 assert.equal(await fs.stat(path.join(root,'modules')).then(()=>true,()=>false),false);
});
test('damaged outer SD ZIP is rejected before its contents can be exported',async t=>{
 const root=await fixture(t),broken=Buffer.from(original.bytes);broken[100]^=1;
 await fs.writeFile(path.join(root,'iz2sciv-core-sd.zip'),broken);
 await assert.rejects(bundled.read(root),/SHA-256/);
});
test('a rehashed ZIP cannot hide damaged member metadata',async t=>{
 const entries=archive.decode(original.bytes),file=entries.find(f=>f.name==='iz2s/iz2sciv-sd-manifest.json');
 const manifest=JSON.parse(file.bytes);manifest.files.find(f=>f.path.endsWith('/launcher.nro')).sha256='0'.repeat(64);
 file.bytes=Buffer.from(JSON.stringify(manifest));const root=await fixture(t,archive.encode(entries));
 await assert.rejects(bundled.read(root),/member SHA-256/);
});
test('NRO version consistency is checked independently of ZIP hashes',async t=>{
 const entries=archive.decode(original.bytes),file=entries.find(f=>f.name==='iz2s/iz2sciv-sd-manifest.json');
 const manifest=JSON.parse(file.bytes);manifest.apps.find(f=>f.id==='nx2-brerun').version='0.0.0';
 file.bytes=Buffer.from(JSON.stringify(manifest));const root=await fixture(t,archive.encode(entries));
 await assert.rejects((await import('../../engines/iz2sciv-core/tools/sd-apps.mjs')).buildSdApplications(root),/ABI or version/);
});
test('NRO companion binding rejects a changed runtime even in a rehashed SD inventory',async t=>{
 const entries=archive.decode(original.bytes),file=entries.find(f=>f.name==='iz2s/iz2sciv-sd-manifest.json');
 const manifest=JSON.parse(file.bytes),app=manifest.apps.find(f=>f.id==='nx2-brerun');
 const companion=entries.find(f=>f.name===app.path+'standin.nso');companion.bytes=Buffer.from(companion.bytes);companion.bytes[100]^=1;
 manifest.files.find(f=>f.path===companion.name).sha256=archive.sha(companion.bytes);
 file.bytes=Buffer.from(JSON.stringify(manifest));const root=await fixture(t,archive.encode(entries));
 await assert.rejects((await import('../../engines/iz2sciv-core/tools/sd-apps.mjs')).buildSdApplications(root),/NRO companion/);
});
test('NX2 store export uses the pinned SD copy offline when PC modules are absent',async t=>{
 const root=await fixture(t),read=bundled.read;
 t.mock.method(bundled,'read',(_root,options)=>read(root,options));
 const readFile=fs.readFile;
 t.mock.method(fs,'readFile',(file,...args)=>String(file).endsWith('modules/NX2BreRUN/switch/launcher.nro')
   ? Promise.reject(Object.assign(Error('Missing PC module'),{code:'ENOENT'})):readFile(file,...args));
 const result=await require('../../core/packages/repository-apps.cjs').download('nx2-brerun',{request:()=>assert.fail('Unexpected network download')});
 assert.equal(archive.sha(result.bytes),'35b46c4bb038e19755fb8785b940712f9e86c336543e3ce4d834efc3c08d1c52');
 assert.equal(result.name,'nx2-brerun-v0.9.nro');
});
