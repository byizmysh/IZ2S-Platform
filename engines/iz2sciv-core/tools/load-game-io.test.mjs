import test from 'node:test';
import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readFile} from 'node:fs/promises';
import esbuild from 'esbuild';
const engine=new URL('../',import.meta.url);
const built=await esbuild.build({entryPoints:[new URL('src/kaihen/endpoint.mjs',engine).pathname],bundle:true,write:false,format:'cjs',platform:'node',plugins:[{name:'endpoint-fixture',setup(build){
    build.onResolve({filter:/^\.\.?\//},args=>{
        if(args.path.endsWith('runtime.mjs'))return {path:'runtime',namespace:'fake'};
        if(args.path.endsWith('state.mjs'))return {path:'state',namespace:'fake'};
    });
    build.onLoad({filter:/.*/,namespace:'fake'},args=>({contents:args.path==='runtime'?'export default fixture.runtime;':`
        export const check=(ok,msg)=>{if(!ok)throw Error(msg)}, khLog=async()=>{}, hex=String;
        export const readNative=fixture.read,writeNative=fixture.write;
        export const bytesEqual=(a,b)=>a.length===b.length&&a.every((x,i)=>x===b[i]);
        export const u64Bytes=n=>Array.from({length:8},(_,i)=>Number((n>>BigInt(i*8))&255n));
        export const readU64LE=(a,o)=>{let x=0n;for(let i=7;i>=0;i--)x=(x<<8n)|BigInt(a[o+i]);return x};
        export const readU32LE=(a,o)=>(a[o]|a[o+1]<<8|a[o+2]<<16|a[o+3]<<24)>>>0;`
    }));
}}]});
function endpointFixture() {
    const array=0x200000000,owner=array+0x100000,target=array+0x200000;
    const control=Buffer.alloc(0x1000),ownerData=Buffer.alloc(0x78),data=Buffer.alloc(0x20000);
    for(let i=0;i<data.length;i++)data[i]=(i*37)&255;
    control.writeBigUInt64LE(0x4000n,8);control.writeBigUInt64LE(0x4000n,0x90);control.writeBigUInt64LE(0x4000n,0x98);
    control.fill(1,0xa0,0xa3);control.writeBigUInt64LE(BigInt(array),0xb0);
    ownerData.writeBigUInt64LE(BigInt(array),0x48);ownerData.writeBigUInt64LE(0x5a0n,0x50);ownerData.writeBigUInt64LE(14n,0x60);
    const blocks=[];let next=0x100000n;
    const block=(address,n)=>{const b=blocks.find(b=>address>=b.base&&address+BigInt(n)<=b.base+BigInt(b.size));assert(b,'IPC exceeds allocated buffer');return [b,Number(address-b.base)];};
    const read=(a,n)=>{const [b,o]=block(a,n);return Array.from(b.bytes.subarray(o,o+n));};
    const write=(a,bytes)=>{const [b,o]=block(a,bytes.length);b.bytes.set(bytes,o);};
    const region=(offset,n)=>{
        if(offset!==0x4000n)return [control,Number(offset)];
        const pointer=Number(control.readBigUInt64LE(0xb0));
        if(pointer===array)return [control,0];if(pointer===owner)return [ownerData,0];
        assert(pointer>=target&&pointer+n<=target+data.length);return [data,pointer-target];
    };
    const runtime={allocPage:size=>{const base=next;next+=0x10000n;blocks.push({base,size,bytes:Buffer.alloc(size+16,0xa5)});return base;},
        ipcStorageRead:(_h,offset,n,buf,packet)=>{assert.equal(packet,blocks[2].base);const [src,at]=region(offset,n);write(buf,src.subarray(at,at+n));return {transport:0,error:0};},
        ipcStorageWrite:(_h,offset,buf,n,packet)=>{assert.equal(packet,blocks[2].base);const [dst,at]=region(offset,n);dst.set(read(buf,n),at);return {transport:0,error:0};}};
    const module={exports:{}};vm.runInNewContext(built.outputFiles[0].text,{module,exports:module.exports,fixture:{runtime,read,write}});
    return {api:module.exports,context:{candidateHandle:7,state:{endpoint:{array,owner}}},target,data,blocks};
}
test('real endpoint read/write across 16 KiB boundaries stays within both allocated buffers',async()=>{
    const f=endpointFixture();await f.api.armEndpoint(f.context);
    const before=Buffer.from(f.data.subarray(0,65537));
    assert.deepEqual(Buffer.from(await f.api.readFs(f.context,f.target,65537)),before);
    const changed=Array.from({length:32769},(_,i)=>(255-i)&255);
    await f.api.writeFs(f.context,f.target,changed);
    assert.deepEqual(Buffer.from(await f.api.readFs(f.context,f.target,changed.length)),Buffer.from(changed));
    assert.equal(f.blocks.length,3);
    for(const b of f.blocks)assert(b.bytes.subarray(b.size).every(v=>v===0xa5));
});
test('endpoint keeps range rejection and write readback checks',async()=>{
    const f=endpointFixture();await f.api.armEndpoint(f.context);
    await assert.rejects(f.api.readFs(f.context,0,8),/invalid FS read range/);
    await assert.rejects(f.api.writeFs(f.context,f.target,[]),/invalid FS write range/);
    await assert.rejects(f.api.compareWriteFs(f.context,f.target,[99],[0]),/expected FS bytes differ/);
});
const sdSource=await readFile(new URL('src/kaihen/sdcard.mjs',engine),'utf8');
const opened=sdSource.slice(sdSource.indexOf('export function sdReadOpenedFile'),sdSource.indexOf('// Read an entire SD file')).replace('export function','function');
test('opened SD read covers each chunk once and propagates short-read failures',()=>{
    const data=Buffer.alloc(3*65536+13);for(let i=0;i<data.length;i++)data[i]=i&255;
    const reads=[],c=vm.createContext({check:(ok,msg)=>assert(ok,msg),sdReadFileChunk:(_c,h,at,n)=>{assert.equal(h,7);reads.push({at,n});return Array.from(data.subarray(at,at+n));}});
    vm.runInContext(opened,c);assert.deepEqual(Buffer.from(c.sdReadOpenedFile({},7,data.length)),data);
    assert.deepEqual(reads,[{at:0,n:65536},{at:65536,n:65536},{at:131072,n:65536},{at:196608,n:13}]);
    assert.throws(()=>c.sdReadOpenedFile({},7,0),/out of bounds/);
    c.sdReadFileChunk=()=>{throw Error('file read short')};assert.throws(()=>c.sdReadOpenedFile({},7,64),/file read short/);
});
const storageSource=await readFile(new URL('src/core/ipc/storage.js',engine),'utf8');
const transportSource=await readFile(new URL('src/core/ipc/transport.js',engine),'utf8');
const prep=transportSource.slice(transportSource.indexOf('function prepPacket'),transportSource.indexOf('// Write an X'));
function packets(reuse) {
    const memory=Buffer.alloc(0x10000),sent=[];let allocated=0,transport=0,result=0;
    const c=vm.createContext({allocPage:()=>{allocated++;return 0x1000n;},
        write32:(p,v)=>memory.writeUInt32LE(Number(v),Number(p)),write64:(p,v)=>memory.writeBigUInt64LE(v,Number(p)),
        sendIPC:(_h,p)=>{sent.push(Buffer.from(memory.subarray(Number(p),Number(p)+0x200)));memory.fill(0xcc,Number(p),Number(p)+0x200);return transport;},
        cmifReply:()=>({result})});vm.runInContext(prep+'\n'+storageSource,c);
    const packet=reuse?0x1000n:undefined;
    const read=c.ipcStorageRead(7,0x4000n,0x4000,0x8000n,packet);assert.equal(read.error,0);
    const write=c.ipcStorageWrite(7,0xb0n,0x9000n,8,packet);assert.equal(write.error,0);
    result=0x202;assert.equal(c.ipcStorageRead(7,0x90n,0x30,0x8000n,packet).error,0x202);
    transport=0xf601;assert.equal(c.ipcStorageRead(7,0n,0x30,0x8000n,packet).error,0xf601);
    assert.equal(c.ipcStorageWrite(7,0n,0x9000n,8,packet).transport,0xf601);
    return {allocated,sent};
}
test('reused storage packet is byte-identical and propagates CMIF/transport errors without allocations',()=>{
    const fresh=packets(false),reused=packets(true);
    assert.deepEqual(reused.sent,fresh.sent);assert.equal(fresh.allocated,5);assert.equal(reused.allocated,0);
});
