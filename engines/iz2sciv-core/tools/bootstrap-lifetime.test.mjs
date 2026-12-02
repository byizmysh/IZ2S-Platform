import test from 'node:test';
import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readFile} from 'node:fs/promises';
import esbuild from 'esbuild';
import {ROOT} from './bundle.mjs';
import path from 'node:path';

async function threadFixture(mode, observe) {
    const memory = new Map(), events = [], context = {ro: {handle: 22, initialized: true}};
    let next = 0x800000n, now = 0, unloaded = false, waits = 0;
    const base = 0x400000n, sdk = 0x100000n;
    const runtime = {
        allocPage: () => (next += 0x1000n),
        write64: (at, value) => memory.set(at, value),
        read64: at => memory.get(at) || 0n,
        read32: at => Number(memory.get(at) || 0n),
        waitMs: async ms => { now += ms; },
        call_rop(at, out, arg, address) {
            switch (Number(at - sdk)) {
            case 0x168b0c: {
                const offset = Number(address - base);
                memory.set(out + 0x18n, unloaded ? 0 : offset === 0 ? 5 : offset === 0x10000 ? 1 : 3);
                return 0;
            }
            case 0x142180:
                events.push('create'); memory.set(out, mode === 'tag' ? 8n : 127n);
                return mode === 'create' ? 1 : 0;
            case 0x137110:
                events.push('wait'); waits++;
                return mode === 'state' ? 2 : mode === 'timeout' || waits < 4 ? 0 : 1;
            case 0x142480:
                events.push('join'); return mode === 'join' ? 1 : 0;
            default: throw Error('Unexpected native call');
            }
        }
    };
    const mocks = {
        '../core/runtime.mjs': 'export default runtime;',
        './state.mjs': `export const check=(ok,msg)=>{if(!ok)throw Error(msg)},hex=String,
          verifySdkCode=()=>{}, arenaAlloc=()=>0x900000n,writeNative=()=>{},
          arenaSlots=()=>({pkt:0x1000n}), readNative=()=>[],readU64LE=()=>0x400000n,
          readU32LE=()=>0,writeU64LE=()=>{},u64Bytes=()=>[],khLog=()=>{};`,
        './wire.mjs': 'export const cmifSend=wire,buildCmif=()=>{},requireOk=(r)=>{if(r.result)throw Error("unload failed")};',
        './endpoint.mjs': 'export const readFs=()=>{};'
    };
    const plugin = {name: 'thread-native-fixture', setup(build) {
        build.onResolve({filter: /.*/}, args => mocks[args.path] ? {path: args.path, namespace: 'fixture'} : null);
        build.onLoad({filter: /.*/, namespace: 'fixture'}, args => ({contents: mocks[args.path]}));
    }};
    const built = await esbuild.build({entryPoints: [path.join(ROOT, 'src/kaihen/ro.mjs')],
        bundle: true, format: 'cjs', platform: 'node', write: false, plugins: [plugin]});
    const module = {exports: {}};
    vm.runInNewContext(built.outputFiles[0].text, {module, exports: module.exports, runtime,
        sdk_base: sdk, Date: {now: () => now}, wire: (_, args) => {
            if (args.cmd === 1) {events.push('unload'); unloaded = true;}
            return {dataAt: 0, result: args.cmd === 1 && mode === 'unload' ? 1 : 0};
        }});
    let error;
    try { await module.exports.runNroOnRawThread(context, [0], 0xa00000n, [], {waitMs: 40, observe}); }
    catch (value) { error = value; }
    return {context, events, error};
}

for (const mode of ['create', 'tag', 'state', 'timeout', 'join', 'unload', 'success']) {
    test('native bootstrap ownership: ' + mode, async () => {
        const {context, events, error} = await threadFixture(mode);
        assert.equal(!!error, mode !== 'success');
        if (mode !== 'success') assert.match(error.message, {
            create: /pthread_create failed/, tag: /untagged thread/,
            state: /unexpected SDK thread state/, timeout: /did not exit in time/,
            join: /pthread_join failed/, unload: /unload failed/
        }[mode]);
        assert.equal(context.bootstrapThread?.started === true, mode !== 'create');
        assert.equal(context.bootstrapThread?.joined === true, ['success', 'unload'].includes(mode));
        assert.equal(events.includes('unload'), ['success', 'unload'].includes(mode));
    });
}
test('diagnostic failure cannot abandon the bootstrap; observations are throttled', async () => {
    let observations = 0;
    const result = await threadFixture('success', () => { observations++; throw Error('diagnostic failed'); });
    assert.equal(result.error, undefined);
    assert.equal(result.context.bootstrapThread.joined, true);
    assert.equal(result.context.bootstrapObservationError, 'diagnostic failed');
    assert.equal(observations, 2); // first wait and final state; not every 10 ms
});

test('storage invalidation checks transport before trusting a reply', async () => {
    const source = await readFile(path.join(ROOT, 'src/core/ipc/storage.js'), 'utf8');
    for (const [transport, result] of [[0, 0], [0, 0xf601], [0xe401, 0]]) {
        let parsed = 0;
        const c = vm.createContext({allocPage:()=>0x1000n,prepPacket(){},write32(){},write64(){},
            sendIPC:()=>BigInt(transport),cmifReply:()=>{parsed++;return {result};}});
        vm.runInContext(source, c);
        assert.equal(c.ipcStorageInvalidate(9, 0, 0x8000), transport || result);
        assert.equal(parsed, transport ? 0 : 1);
    }
});

test('outer cleanup retains borrowed resources until native handoff is validated', async () => {
    const file = await readFile(path.join(ROOT, 'src/iz2s.js'), 'utf8');
    const source = file.slice(file.indexOf('const {closeHandle, log}')).replace('export async function run', 'async function run');
    for (const mode of ['before-thread', 'live-timeout', 'joined-invalid-record', 'invalidate-failed', 'write-failed', 'success']) for (const verbose of [false, true]) {
        const events = [];
        const context = {handles:[{handle:11},{handle:12}],candidateHandle:99,fsRootPlain:111,
            loaderCopy:{handle:31},inspectionDomain:{handle:30},loaderRoot:{domain:7,entry:0x1030},
            layout:{table:0x1000},bound:{rows:[{domain:7,receive:55}]},pm:{},ep:{armed:true}};
        const runtime = {closeHandle: h => events.push(['close', h]),log:async()=>{},
            ipcStorageInvalidate:()=>{events.push(['retire']);return mode==='invalidate-failed'?1:0;},
            allocPage:()=>0x1000n,write8(){},
            ipcStorageWrite:()=>{events.push(['write']);return {transport:0,error:mode==='write-failed'?1:0};},
            openMount:()=>{events.push(['mount']);return {handle:77};}};
        const globals = {coreRuntime:runtime,runtime,SD_MANIFEST:{ro:{path:'/ro/main'}},RO_TITLE:1,
            khLog:async()=>{},isVerboseLogging:()=>verbose,takeVerifiedBootFile:()=>[],hex:String,check:(ok,msg)=>assert.ok(ok,msg),createContext:()=>context,
            stageRecord:()=>false,stageDone(){},arenaSlots(){},ensureArena(){},
            Gate:class{async parkSession(){} async restore(){}},
            openCodeFileSystem:()=>({codeInfo:{isSigned:true},added:5,handle:33}),
            captureCodeFile:async()=>({bytes:[0],size:1}),sdReadFile:()=>({bytes:[]}),
            openSdCard:()=>42,exportHandle:async()=>({handle:44}),cmifSend:()=>({result:0,transport:0}),
            runBootstrap:async()=>{
                if(['before-thread','invalidate-failed','write-failed'].includes(mode))throw Error(mode);
                context.bootstrapThread={started:true,joined:mode!=='live-timeout'};
                if(mode!=='success')throw Error(mode);
                context.henStartup={operation:10};
            }, __KH:{stages:{}},__KH_TRACKED:[]};
        for(const name of ['verifySdRuntime','armEndpoint','deriveLayout','findLoaderRoot','readThreadRing',
            'verifyEventCode','verifyNativeStubs','openNotifier','openPmSessions','openInspectionDomain',
            'copyLoaderRoot','instantSendProbe','dumpChainState','prepareApiWorkers','codeDomain',
            'prepareDonor','donorDomainRow','verifyAdapterTypes','bindSessions','prepareGateEvent',
            'launchRoFrontend','activateRoProcess','verifyHandoff','cleanupDonor','connectRoFrontend'])
            globals[name]=async()=>{};
        globals.dumpChainState=async()=>events.push(['diagnostic']);
        context.verifiedBootFiles={ro:{bytes:[1]}};
        const c=vm.createContext(globals);vm.runInContext(source,c);
        if(mode==='success')await c.run();else await assert.rejects(c.run(),new RegExp(mode));
        assert.equal(events.some(([op])=>op==='diagnostic'),verbose);
        assert.equal(context.verifiedBootFiles,undefined);
        assert.equal(events.some(([op])=>op==='retire'), ['before-thread','invalidate-failed','write-failed'].includes(mode),mode);
        if(mode==='success') {
            assert.equal(events.some(([op])=>['retire','write','mount'].includes(op)),false);
            assert.equal(events.some(([op,id])=>op==='close'&&id===99),false);
        }
        assert.equal(events.some(([op,id])=>op==='close'&&id===11),['before-thread','invalidate-failed','write-failed'].includes(mode),mode);
        if(mode==='invalidate-failed')assert.equal(events.some(([op])=>op==='write'),false);
        if(['invalidate-failed','write-failed'].includes(mode))assert.equal(events.some(([op])=>op==='mount'),false);
    }
});
