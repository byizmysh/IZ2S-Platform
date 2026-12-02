import test from 'node:test';
import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readFile} from 'node:fs/promises';
import {buildPersistentImage} from './persist-build.mjs';

const core = await readFile(new URL('../persist/core.js', import.meta.url), 'utf8');
const section = core.slice(core.indexOf('    window.log = function lazyLog'), core.indexOf('    function sleep(ms)'));
const visuals = (await readFile(new URL('../src/core/visuals.mjs', import.meta.url), 'utf8')).replace(/^export /gm, '');
class Element {
    constructor(root=false) {this.root=root;this.children=[];this.style={};this.parentNode=null;}
    get isConnected(){return this.root || !!this.parentNode?.isConnected;}
    setAttribute(){}
    appendChild(child){child.parentNode?.removeChild(child);this.children.push(child);child.parentNode=this;return child;}
    removeChild(child){this.children.splice(this.children.indexOf(child),1);child.parentNode=null;}
    set textContent(value){this.children.forEach(c=>c.parentNode=null);this.children=[];this.text=value;}
    get scrollHeight(){return this.children.length*24;}
}
function fixture(kind, raf=true) {
    const body=new Element(true),frames=new Map(),timers=new Map();let id=0;
    const context={document:{body,documentElement:{clientWidth:1280},createElement:()=>new Element(),querySelectorAll:()=>[]},
        Promise,Date,innerWidth:1280,setTimeout:(fn,ms)=>{assert.equal(ms,50);timers.set(++id,fn);return id;},
        clearTimeout:i=>timers.delete(i),cancelAnimationFrame:i=>frames.delete(i)};
    if(raf)context.requestAnimationFrame=fn=>{frames.set(++id,fn);return id;};
    context.window=context;vm.createContext(context);
    vm.runInContext(kind==='persist'?section:visuals+'\ninstallLoaderLogPatch();',context);
    return {context,body,frames,timers,
        frame(){for(const [id,fn]of [...frames]){frames.delete(id);fn();}},
        timeout(){for(const [id,fn]of [...timers]){timers.delete(id);fn();}}};
}
for(const kind of ['persist','visual']) {
    test(kind+': burst logs share a frame and release the fallback timer',async()=>{
        const f=fixture(kind), waits=[];
        for(let i=0;i<120;i++)waits.push(f.context.log('line '+i));
        assert.equal(f.frames.size,1);assert.equal(f.timers.size,1);
        assert.equal(f.body.children[0].children.length,100);
        f.frame();await Promise.all(waits);
        assert.equal(f.timers.size,0);assert.equal(f.frames.size,0);
        assert.equal(f.context.log.displayPaced,true);
    });
    test(kind+': suspended paint completes via timer; late RAF cannot complete the next wait',async()=>{
        const f=fixture(kind);let completed=false;
        const p=f.context.log('Starting').then(()=>completed=true), late=[...f.frames.values()][0];
        await Promise.resolve();assert.equal(completed,false);
        f.timeout();await p;assert.equal(completed,true);assert.equal(f.frames.size,0);
        let next=false;const second=f.context.log('Next').then(()=>next=true);
        late();await Promise.resolve();assert.equal(next,false);
        f.frame();await second;assert.equal(next,true);assert.equal(f.timers.size,0);
    });
    test(kind+': absent RAF yields via timer',async()=>{
        const f=fixture(kind,false);const p=f.context.log('Starting');
        assert.equal(f.timers.size,1);f.timeout();await p;
    });
    test(kind+': logging after a scene clears the DOM recreates or reattaches visible output',async()=>{
        const f=fixture(kind);let p=f.context.log('Starting');f.frame();await p;
        f.body.textContent='';p=f.context.log('CORE IS RUNNING');f.frame();await p;
        assert.equal(f.body.children.length,1);assert.equal(f.body.children[0].isConnected,true);
    });
}
test('persistent clear is bounded when frames stop',async()=>{
    const f=fixture('persist');let p=f.context.log('Checks');f.frame();await p;
    f.body.textContent='';p=f.context.log.clear();assert.equal(f.body.children.length,1);
    assert.equal(f.body.children[0].children.length,0);f.timeout();await p;
});
test('kaihen logger avoids duplicate delay only for display-paced loggers',async()=>{
    const source=await readFile(new URL('../src/kaihen/state.mjs',import.meta.url),'utf8');
    const chunk=source.slice(source.indexOf('const KH_LOG_PAUSE_MS'),source.indexOf('export function hex')).replace('export async','async');
    for(const paced of [true,false]){
        const lines=[],pauses=[];const log=async line=>lines.push(line);log.displayPaced=paced;
        const c=vm.createContext({log,waitMs:async ms=>pauses.push(ms)});vm.runInContext(chunk,c);
        await c.khLog('stage');assert.deepEqual(lines,['IZ2SCiv: stage']);assert.deepEqual(pauses,paced?[]:[30]);
    }
});
test('generated save relay preserves clear, display pacing and each forwarded line',async()=>{
    const built=await buildPersistentImage({chain:true});
    const start=built.standalone.indexOf('const _loader_initial_log=');
    const marker='window.log=_loader_relay_log;';
    const end=built.standalone.indexOf(marker,start)+marker.length;
    assert(start>=0&&end>start);
    const f=fixture('persist'),forwarded=[];f.context.__CIVSWITCHFS_PERSIST_LOG_FORWARDER__=line=>forwarded.push(line);
    vm.runInContext(built.standalone.slice(start,end),f.context);
    let p=f.context.log('first');f.frame();await p;
    assert.equal(f.context.log.displayPaced,true);assert.equal(typeof f.context.log.clear,'function');
    p=f.context.log('second');f.timeout();await p;
    assert.deepEqual(forwarded,['first','second']);
});
test('saved launch image is identical when built from another working directory',async()=>{
    const before=await buildPersistentImage({chain:true});
    const cwd=process.cwd();let after;
    try {process.chdir('/tmp');after=await buildPersistentImage({chain:true});}
    finally {process.chdir(cwd);}
    assert.equal(after.standalone,before.standalone);
    assert.equal(after.image.stage,before.image.stage);
    assert.equal(after.bootstrap,before.bootstrap);
});
