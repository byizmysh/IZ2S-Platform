'use strict';
const {test}=require('node:test'),assert=require('node:assert/strict');
const {payload}=require('./remote-nro.cjs'),{rowId}=require('./nro-package.cjs');
const target='SD:/iz2s/modules/test-app/launcher.nro';
const app={id:rowId(target),format:'.nro',displayPath:target};
test('remote launch uses the installed identity and canonical SD path',()=>{
 assert.equal(payload(app,'--test').toString(),'sdmc:/iz2s/modules/test-app/launcher.nro\0--test\0');
 assert.equal(payload(app).at(-1),0);
});
test('stale identities, non-NRO, path traversal and control arguments are rejected',()=>{
 for(const row of [{...app,id:'nro-'+'0'.repeat(16)},{...app,format:'.iza'},
 {...app,displayPath:'SD:/iz2s/modules/../launcher.nro'},null])assert.throws(()=>payload(row));
 for(const args of ['x\0y','x\ny','я','x'.repeat(501),3])assert.throws(()=>payload(app,args));
});
