'use strict';
const test=require('node:test'),assert=require('node:assert/strict');
const fs=require('node:fs/promises'),path=require('node:path'),os=require('node:os');
const root=path.resolve(__dirname,'../..'),archive=require('../../core/archive.cjs');
const prepare=require('../../engines/iz2s-core/tools/prepare-sd-app.cjs');
const defaults=require('../../engines/iz2s-core/tools/sd-defaults.cjs');
const flag='vu-split-persist-off.flag';
const flagSha='d5ecff7e14596fdc9c09937a62705d269ca96a7abcf4f76df65b919457ceefe9';
test('stability policy matches the console-tested flag and applies only to IZPS2',()=>{
 const files=defaults.files('izps2');assert.equal(files.length,1);assert.equal(files[0].name,flag);
 assert.equal(archive.sha(files[0].bytes),flagSha);
 for(const id of ['izpsx','iztwins2','iz2s-cheese','iz-file-deck','../izps2'])assert.deepEqual(defaults.files(id),[]);
});
test('IZPS2 SD export and subsequent import retain the stability policy',async()=>{
 // A small format fixture tests optional app imports without bundling IZPS2.
 const pkg=require('../../core/console/sd-launcher/package.cjs');
 const companion=Buffer.from('IZPS2 companion fixture');
 const digest=archive.sha(companion),name='asset-'+digest+'.izdata';
 const asset={file:name,path:name,bytes:companion.length,sha256:digest};
 const shader=Buffer.alloc(20);shader.writeUInt32LE(0x07230203);
 const image=pkg.encode({id:'izps2',name:'IZPS2 policy fixture',
  manifest:{native:{format:'iz2s.native-app',abi:7,dataBytes:4096,assets:[asset]}},
  files:{state:{bytes:Buffer.alloc(1024)},vertex:{bytes:shader},fragment:{bytes:shader},
   compute:{bytes:shader},nativeCode:{bytes:Buffer.from('c0035fd6','hex')}}},
  {sb4:true,tile:Buffer.alloc(131072),pad:shader});
 const imageSha=archive.sha(image);
 const bundle=Buffer.from(JSON.stringify({format:'iz2s.sd-bundle',version:1,id:'izps2',
  launcher:{bytes:image.length,sha256:imageSha},assets:[asset]}));
 const scratch=await fs.mkdtemp(path.join(os.tmpdir(),'iz2s-stability-'));
 try{
  const prepared=await prepare.prepareBundle([{name:'launcher.iza',bytes:image},
   {name:'sd-bundle.json',bytes:bundle},{name,bytes:companion}],scratch);
  const exported=await prepare.portableApp(prepared),files=new Map(archive.decode(exported.bytes).map(f=>[f.name,f.bytes]));
  assert.equal(archive.sha(files.get(flag)),flagSha);
  assert.equal(archive.sha(files.get('launcher.iza')),imageSha);
  const input=path.join(scratch,'install.iza');await fs.writeFile(input,exported.bytes);
  const damaged=archive.encode([...files].map(([name,bytes])=>({name,bytes:name===flag?Buffer.from('changed'):bytes})));
  const bad=path.join(scratch,'damaged.iza');await fs.writeFile(bad,damaged);
  await assert.rejects(prepare.prepare(bad,scratch),/must contain only/);
  const installed=await prepare.prepare(input,scratch);
  assert.equal(archive.sha(await fs.readFile(path.join(installed.folder,flag))),flagSha);
  assert.equal(installed.assets,1);
  assert.deepEqual(await fs.readFile(path.join(installed.folder,name)),companion);
 }finally{await fs.rm(scratch,{recursive:true,force:true});}
});
