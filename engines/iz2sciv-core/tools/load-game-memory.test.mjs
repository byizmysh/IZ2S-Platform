import test from 'node:test';
import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readFile} from 'node:fs/promises';
const source=await readFile(new URL('../src/core/memory.js',import.meta.url),'utf8');
function fixture(start, length) {
    const data=Buffer.alloc(length);for(let i=0;i<length;i++)data[i]=(i*137+(i>>>8)*39)&255;
    let calls=0;
    const bounds=(p,n)=>{calls++;const at=Number(p)-start;assert(at>=0&&at+n<=length);return at;};
    const c=vm.createContext({read8:p=>BigInt(data[bounds(p,1)]),
        read32:p=>{assert.equal(Number(p)&3,0);return BigInt(data.readUInt32LE(bounds(p,4)));}});
    vm.runInContext(source,c);
    return {data,c,calls:()=>calls};
}
test('native snapshot reads preserve every byte for alignments and chunk tails',()=>{
    for(let offset=0;offset<8;offset++)for(const length of [0,1,2,3,4,5,7,8,9,63,64,65,65535,65536,65537,215558]) {
        const start=4096+offset,f=fixture(start,length);
        assert.deepEqual(Buffer.from(f.c.read_bytes(BigInt(start),length)),f.data);
        const head=Math.min(length,(4-(start&3))&3),rest=length-head;
        assert.equal(f.calls(),head+Math.floor(rest/4)+(rest%4));
    }
});
test('64 KiB aligned snapshot uses 16384 reads instead of 65536',()=>{
    const f=fixture(4096,65536);f.c.read_bytes(4096n,65536);assert.equal(f.calls(),16384);
});
