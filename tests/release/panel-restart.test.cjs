'use strict';
const test=require('node:test'),assert=require('node:assert/strict');
const fs=require('node:fs/promises'),os=require('node:os'),path=require('node:path');
const {EventEmitter}=require('node:events');
const {launch}=require('../../distribution/start-local.cjs');
const {handover,stopPanel}=require('../../core/session/panel-handover.cjs');

async function fixture(t){
 const root=await fs.mkdtemp(path.join(os.tmpdir(),'iz2s-restart-test-'));
 t.after(()=>fs.rm(root,{recursive:true,force:true}));
 await fs.mkdir(path.join(root,'distribution'));
 await fs.mkdir(path.join(root,'data/state'),{recursive:true});
 await fs.writeFile(path.join(root,'distribution/profile.json'),JSON.stringify({edition:'0.4.0'}));
 const save=pid=>fs.writeFile(path.join(root,'data/state/window.json'),JSON.stringify({pid,url:'http://127.0.0.1:39540/#'+'a'.repeat(48),preview:false}));
 await save(100);
 const child=new EventEmitter();child.pid=200;child.unref=()=>{};
 const spawnChild=()=>{queueMicrotask(()=>child.emit('spawn'));return child;};
 const response=pid=>({ok:true,json:async()=>({pid,edition:'0.4.0',preview:false,closing:false})});
 return {root,save,child,spawnChild,response};
}
test('desktop restart ignores the old healthy PID until the new panel is ready',async t=>{
 const f=await fixture(t);let sleeps=0,queries=0;
 const result=await launch(f.root,{spawnChild:f.spawnChild,timeout:1000,
  fetcher:async()=>{queries++;return f.response(200);},
  sleep:async()=>{sleeps++;await f.save(200);}});
 assert.equal(result.pid,200);assert.equal(sleeps,1);assert.equal(queries,1);
});
test('failed replacement cannot report success using the old healthy panel',async t=>{
 const f=await fixture(t);let queries=0;
 await assert.rejects(launch(f.root,{spawnChild:f.spawnChild,timeout:1000,
  fetcher:async()=>{queries++;return f.response(100);},
  sleep:async()=>f.child.emit('exit',1,null)}),/panel did not start/);
 assert.equal(queries,0);
});
test('explicit reuse can return the already running panel',async t=>{
 const f=await fixture(t);
 const result=await launch(f.root,{args:['--reuse'],spawnChild:f.spawnChild,timeout:1000,
  fetcher:async()=>f.response(100),sleep:async()=>assert.fail('Should reuse immediately')});
 assert.equal(result.pid,100);
});
const owner={root:'/panel/current',edition:'0.4.0',version:22,start:'111'};
const health={pid:400,version:22,preview:false};
test('restart permits bounded forced cleanup only for the verified same installation',async()=>{
 let called;
 assert.equal(await handover({root:owner.root,port:39540,edition:'0.4.0',restart:true,force:true,
  probe:async()=>health,inspect:async()=>owner,stop:async options=>{called=options;}}),true);
 assert.equal(called.pid,400);assert.equal(called.force,true);
});
test('another copy of this release must be idle and stop gracefully',async()=>{
 const order=[];
 await handover({root:'/panel/new',port:39540,edition:'0.4.0',restart:true,force:true,
  probe:async()=>health,inspect:async()=>owner,
  idle:async()=>order.push('idle'),stop:async options=>{assert.equal(options.force,false);order.push('stop');}});
 assert.deepEqual(order,['idle','stop']);
});
test('unverified owners and other releases are never terminated',async()=>{
 for(const inspected of [null,{...owner,edition:'0.3.6'}])
  await assert.rejects(handover({root:'/panel/new',port:39540,edition:'0.4.0',restart:true,force:true,
   probe:async()=>health,inspect:async()=>inspected,stop:async()=>assert.fail('Unexpected termination')}),/unverified|belongs to/);
});
test('PID reuse prevents even the initial signal',async()=>{
 await assert.rejects(stopPanel({pid:400,owner,root:owner.root,inspect:async()=>({...owner,start:'222'}),
  signal:()=>assert.fail('Reused PID must not be signalled')}),/identity changed/);
});
test('forced recovery records uncertainty before killing verified processes',async()=>{
 const events=[];let live=true;
 const result=await stopPanel({pid:400,owner,root:owner.root,inspect:async()=>owner,
  children:async()=>[],alive:async()=>live,identity:async()=>({...owner,state:'S'}),timeout:0,
  signal:(pid,name)=>{events.push(name);if(name==='SIGKILL')live=false;},
  record:async(root,receipt)=>{assert.equal(receipt.consoleRestartRequired,true);events.push('record');},
  sleep:async()=>{},force:true});
 assert.equal(result.forced,true);assert.deepEqual(events,['SIGTERM','record','SIGKILL']);
});
