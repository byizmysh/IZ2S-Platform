import assert from 'node:assert/strict';
import fs from 'node:fs';
import vm from 'node:vm';
import {performance} from 'node:perf_hooks';
import {fileURLToPath} from 'node:url';

const root = new URL('./', import.meta.url);
const read = name => fs.readFileSync(new URL(name === 'baseline-layout.mjs' ? 'fixtures/loader-scan-full-opt1.mjs' : '../src/kaihen/layout.mjs', root), 'utf8');
const names = ['baseline', 'candidate'];
const functions = Object.fromEntries(names.map(name => {
    const text = read(name + '-layout.mjs');
    const begin = text.indexOf('export async function findLoaderRoot(');
    const end = text.indexOf('// Walk the FS thread ring', begin);
    assert(begin >= 0 && end > begin);
    return [name, text.slice(begin, end).replace('export async', 'async')];
}));
const stateSource = fs.readFileSync(new URL('../src/kaihen/state.mjs', root), 'utf8');
function exactHelper(name) {
    const begin = stateSource.indexOf('export function ' + name + '(');
    const end = stateSource.indexOf('\n}', begin) + 2;
    assert(begin >= 0 && end > begin);
    return stateSource.slice(begin, end).replace('export function', 'function');
}
const helpers = exactHelper('readU64LE') + '\n' + exactHelper('readU32LE');
function fixture(size = 0xc000, seed = 7) {
    const start = 0x7100000000;
    const layout = {captureStart:start, captureEnd:start + size,
        rootVptr:0x719f200000, manager:start + 0x800000, table:start + 0x900000};
    const memory = Buffer.alloc(size), table = Buffer.alloc(0x4000);
    let random = seed >>> 0;
    for (let i=0; i<size; i++) {
        random ^= random << 13; random ^= random >>> 17; random ^= random << 5;
        memory[i] = random & 255;
    }
    const word = (offset, value) => memory.writeBigUInt64LE(BigInt(value), offset);
    const domain = offset => {
        word(offset, layout.rootVptr + 0x28e0);
        word(offset+8, layout.rootVptr + 0x2938);
        word(offset+0x18, layout.manager);
        return start+offset;
    };
    const object = offset => {word(offset, layout.rootVptr + 0x1ea0); return start+offset;};
    const entry = (index, owner, object, metadata=layout.rootVptr+0x5880) => {
        table.writeBigUInt64LE(BigInt(owner),index*0x30+0x18);
        table.writeBigUInt64LE(BigInt(object),index*0x30+0x20);
        table.writeBigUInt64LE(BigInt(metadata),index*0x30+0x28);
    };
    const defaultDomain = domain(0x100), defaultObject = object(0x200);
    entry(0, defaultDomain, defaultObject);
    return {layout,memory,table,word,domain,object,entry,defaultDomain,defaultObject};
}
function runner(name, f, fault) {
    const reads=[], logs=[];
    const context = {layout:{...f.layout}};
    const sandbox = vm.createContext({context, reads, logs,
        check:(ok,message)=>{if(!ok)throw Error('KH: '+message);},
        hex:value=>'0x'+BigInt(value).toString(16).toUpperCase(),
        khLog:async line=>{logs.push(line);},
        readFs:async (_context,address,length)=>{
            reads.push({address,length});
            assert(length>0 && length<=0x4000);
            let data;
            if (address===f.layout.table) {
                assert.equal(length,0x4000); data=Array.from(f.table);
            } else {
                const offset=address-f.layout.captureStart;
                assert(offset>=0 && offset+length<=f.memory.length);
                data=Array.from(f.memory.subarray(offset,offset+length));
            }
            return fault ? fault(data,reads.length,address) : data;
        }
    });
    vm.runInContext(helpers+'\n'+functions[name],sandbox);
    return {context,reads,logs,run:async()=>{
        try { const result=await sandbox.findLoaderRoot(context);
            return {ok:true,result:JSON.parse(JSON.stringify(result))};
        } catch(e) { return {ok:false,error:String(e.message)}; }
    }};
}
let checks=0;
async function compare(label, f, fault, expected=true) {
    const a=runner('baseline',f,fault), b=runner('candidate',f,fault);
    const ar=await a.run(), br=await b.run();
    assert.deepEqual(br,ar,label+' selection/error');
    assert.deepEqual(b.reads,a.reads,label+' read addresses, lengths and order');
    assert.deepEqual(b.logs.map(line=>line.replace(/ readCopyMs=\d+ scanMs=\d+ totalMs=\d+$/, '')),a.logs,label+' log order/content');
    if (b.logs.some(line=>line.startsWith('FR0 '))) assert(b.logs.some(line=>/ readCopyMs=\d+ scanMs=\d+ totalMs=\d+$/.test(line)), 'Timing fields present');
    assert.equal(ar.ok,expected,label+' expected result');
    checks++;
    return {a,b,result:ar};
}
await compare('valid domain and object',fixture());
for (const length of [0x4000,0x4001,0x401f,0x4020,0x404d,0xc000])
    await compare('partial/final block '+length,fixture(length));
for (const [ownerAt,objectAt] of [[0x3fe0,0x4000],[0x4000,0x7fe0],[0xbfe0,0x3fe0]]) {
    const f=fixture();f.memory.fill(0);f.entry(0,f.domain(ownerAt),f.object(objectAt));
    await compare('boundary '+ownerAt+'/'+objectAt,f);
}
for (const offset of [0x3fe8,0x3ff0,0x3ff8]) {
    const f=fixture();f.memory.fill(0);f.entry(0,f.domain(offset),f.object(0x5000));
    await compare('domain crossing chunk retains old rejection '+offset,f,undefined,false);
}
{
    const f=fixture();f.entry(0,f.defaultDomain,f.layout.captureEnd+0x800);
    await compare('outside-window object retains old owner rule',f);
}
for (const mutate of [
    f=>f.word(0x100,BigInt(f.layout.rootVptr+0x28e0)+(1n<<32n)),
    f=>f.word(0x108,0),
    f=>f.word(0x118,f.layout.manager+8),
    f=>f.word(0x200,BigInt(f.layout.rootVptr+0x1ea0)+(1n<<32n)),
    f=>f.word(0x200,0),
    f=>f.entry(0,f.layout.captureEnd+0x80,f.defaultObject),
    f=>f.entry(0,0,f.defaultObject),
    f=>f.entry(0,f.defaultDomain,0),
    f=>f.entry(0,f.defaultDomain,f.defaultObject,0),
    f=>f.entry(1,f.domain(0x800),f.object(0x900)),
    f=>f.entry(1,f.defaultDomain,f.defaultObject),
    f=>{f.memory.fill(0);f.entry(0,f.domain(0x101),f.object(0x500));}
]) {
    const f=fixture();mutate(f);await compare('invalid/ambiguous '+checks,f,undefined,false);
}
{
    const f=fixture();f.entry(1,f.layout.captureEnd+0x80,f.defaultObject);
    await compare('stale entry filtered while valid entry remains',f);
}
for(let failAt=1;failAt<=4;failAt++)
    await compare('read failure '+failAt,fixture(),(data,n)=>{
        if(n===failAt)throw Error('model IPC failure');return data;
    },false);
// Ensure a low-word collision never replaces the full original comparison.
{
    const f=fixture();
    for(let i=0x1000;i<0x4000;i+=8)
        f.word(i,BigInt(f.layout.rootVptr+0x28e0)+(1n<<32n));
    await compare('dense false-positive low-word collisions',f);
}
// Deterministic varied layouts: same memory, errors and full read trace for both.
for(let seed=1;seed<=100;seed++) {
    const f=fixture(0x4100+(seed%7)*8,seed);f.memory.fill(0,0x100,0x220);
    const owner=0x400+(seed*104)%0x800;
    const object=0x2000+(seed*168)%0x800;
    f.entry(0,f.domain(owner),f.object(object));
    f.entry(1,f.layout.captureEnd+seed*8,f.layout.captureEnd+0x1000);
    f.word(0x3000,BigInt(f.layout.rootVptr+0x28e0)+(1n<<32n));
    await compare('varied memory '+seed,f);
}
let malformedChecks=0;
for(const bad of [
    data=>data.slice(0,-1),
    data=>[...data,0],
    data=>{delete data[7];return data;},
    data=>{data[8]=undefined;return data;},
    data=>{data[15]=NaN;return data;},
    data=>{data[25]=256;return data;},
    data=>{data[26]=-1;return data;},
    data=>{data[27]=1.5;return data;},
    data=>{data[28]='1';return data;}
]) {
    const r=runner('candidate',fixture(),(data,n)=>n===1?bad(data):data);
    const result=await r.run();assert.equal(result.ok,false);
    assert.match(result.error,/snapshot/);assert.equal(r.reads.length,1);
    assert.equal(r.context.loaderRoot,undefined);malformedChecks++;
}
const whole=fixture(0x4d8000,123);
const full=await compare('full configured window',whole);
assert.equal(full.a.reads.length,311);
assert.equal(full.a.reads.reduce((sum,r)=>sum+r.length,0),5095424);
// CPU model only: no console RPC latency, no native memory reads, and Node/V8
// rather than the game's JavaScript engine. Never extrapolate this to Load Game.
const timings={baseline:[],candidate:[]};
for(let run=0;run<5;run++) {
    const order=run%2?['candidate','baseline']:names;
    for(const name of order) {
        const r=runner(name,whole);
        const started=performance.now();const result=await r.run();
        timings[name].push(performance.now()-started);assert(result.ok);
    }
}
const median=values=>[...values].sort((a,b)=>a-b)[Math.floor(values.length/2)];
const baselineMs=median(timings.baseline),candidateMs=median(timings.candidate);
// Count the exact readU64 helper invocations in each actual search function.
const counts={};
for(const name of names) {
    let count=0;
    const script=helpers.replace('function readU64LE(bytes, offset) {',
        'function readU64LE(bytes, offset) { increment();');
    const f=whole,context={layout:f.layout};
    const c=vm.createContext({context,increment:()=>count++,
        check:(ok,m)=>{if(!ok)throw Error(m);},hex:String,khLog:async()=>{},
        readFs:async(_c,at,n)=>Array.from(at===f.layout.table?f.table:f.memory.subarray(at-f.layout.captureStart,at-f.layout.captureStart+n))});
    vm.runInContext(script+'\n'+functions[name],c);await c.findLoaderRoot(context);
    counts[name]=count;
}
const result={status:'passed-local-equivalence-study',comparisonCases:checks,
    malformedSnapshotRejectionCases:malformedChecks,
    fullWindowBytes:0x4d8000,totalReadBytes:5095424,totalReadCalls:311,
    readAddressesLengthsAndOrderIdentical:true,selectionAndErrorsIdenticalForValidSnapshots:true,
    exactU64HelperCallsInFullFixture:counts,
    nodeVersion:process.version,
    cpuModel:{includes:'Node/V8 search, mock read copies, strict validation, Promise/log bookkeeping; no real FS/native reads',
        timingsMs:timings,medianBaselineMs:baselineMs,medianCandidateMs:candidateMs,
        ratio:baselineMs/candidateMs,consoleSpeedupEstablished:false},
    consoleChanged:false,consoleTested:false,installableCandidateBuilt:false};
if(process.argv[2])fs.writeFileSync(process.argv[2],JSON.stringify(result,null,2)+'\n');
console.log(JSON.stringify(result,null,2));
