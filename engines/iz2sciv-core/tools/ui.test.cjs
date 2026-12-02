'use strict';
const test=require('node:test'),assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
const root=path.resolve(__dirname,'../../..');
const html=fs.readFileSync(path.join(root,'panel/ui/panel.html'),'utf8');
function fixture({keysReady=false,importError='',preview=false,link=null,ftp=null,isUnavailable=()=>false,isPanelBusy=()=>false,resetSession,initial={},navigation=new Map()}={}){
 const elements=new Map();
 const element=()=>({hidden:false,disabled:false,checked:false,value:'',files:[],textContent:'',dataset:{},children:[],attributes:{},
  classList:{toggle(){}},parentElement:{classList:{toggle(){}},dataset:{}},
  closest(){return this.parentElement;},
  setAttribute(k,v){this.attributes[k]=v;},removeAttribute(k){delete this.attributes[k];},replaceChildren(){this.children=[];},append(x){this.children.push(x);},
  querySelector(){return {focus(){}};},focus(){this.focused=true;},click(){return this.onclick?.();}});
 for(const match of html.matchAll(/\bid="([^"]+)"/g))elements.set(match[1],element());
 const document={defaultView:{sessionStorage:{getItem:key=>navigation.get(key),setItem:(key,value)=>navigation.set(key,value)}},getElementById(id){assert(elements.has(id),'Missing UI element '+id);return elements.get(id);},createElement:element,querySelectorAll:()=>[]};
 const context={};vm.createContext(context);vm.runInContext(fs.readFileSync(path.join(root,'panel/ui/iz2sciv.js'),'utf8'),context);
 const state={preview,platform:{loaderId:'iz2sciv-core'},log:[],iz2sciv:{phase:'idle',busy:false,sdReady:true,phy:'phy0',setup:{supported:true,keysReady,dependenciesReady:true,capabilitiesReady:true,networkManager:true,radios:['phy0']},...initial}};
 const calls=[];let ui;
 ui=context.IZ2S_IZ2SCIV.create({document,isUnavailable,isPanelBusy,resetSession,getLink:()=>link,getFtp:()=>ftp,setPcLink:enabled=>calls.push(['pc-link',enabled]),closeFtp:()=>calls.push('ftp-close'),openFiles:()=>calls.push('pc-files'),openFtp:()=>calls.push('ftp-files'),openLibrary:()=>calls.push('library'),downloadSd:async mode=>calls.push({sdMode:mode}),downloadWifiReport:report=>calls.push({report}),act:async(route,body,options)=>{
  calls.push(body);
  if(body.action==='reset-connection'){Object.assign(state.iz2sciv,{phase:'connection-reset',loaderReady:false,installed:false});ui.render(state);}
  if(body.action==='import-keys'){
   if(importError){options.onError(Error(importError));return;}
   state.iz2sciv.setup.keysReady=true;ui.render(state);
  }
  return {ok:true};
 }});
 ui.render(state);
 return {ui,state,calls,api:context.IZ2S_IZ2SCIV,$:id=>elements.get('iz2sciv-'+id)};
}
test('LayeredFS reports stay historical, render as text, and are read only by button',async()=>{
 const f=fixture({initial:{layeredFsReports:{readAt:'2026-11-29',reports:[{path:'/status',text:'<b>LayeredFS: on</b>'},{path:'/probe',error:'550 inaccessible'}]}}});
 assert.match(f.$('layeredfs-read-at').textContent,/live readiness is unknown/);
 assert.match(f.$('layeredfs-report-text').textContent,/<b>LayeredFS: on<\/b>/);
 assert.equal(f.calls.length,0);
 await f.$('layeredfs-reports').click();assert.equal(f.calls[0].action,'layeredfs-reports');
 f.$('view-run').click();
 Object.assign(f.state.iz2sciv,{id:'reports',phase:'layeredfs-reports',busy:true});f.ui.render(f.state);
 assert.equal(f.$('stage-5').hidden,false,'reading reports must keep the launch view visible');
 assert.equal(f.$('layeredfs-reports').disabled,true);
 Object.assign(f.state.iz2sciv,{phase:'layeredfs-reports-done',busy:false});f.ui.render(f.state);
 assert.equal(f.$('stage-5').hidden,false);
 const preview=fixture({preview:true});await preview.$('layeredfs-reports').click();assert.equal(preview.calls.length,0);
});
test('PC action advances only when keys, tools, permissions and selected radio are ready',()=>{
 const f=fixture(),s=f.state.iz2sciv;
 assert.equal(f.api.pcAction(s),'keys');s.setup.keysReady=true;s.setup.dependenciesReady=false;
 assert.equal(f.api.pcAction(s),'prepare');s.setup.dependenciesReady=true;s.setup.capabilitiesReady=false;
 assert.equal(f.api.pcAction(s),'permissions');s.setup.capabilitiesReady=true;s.setup.networkManager=false;
 assert.equal(f.api.pcAction(s),'refresh');s.setup.networkManager=true;s.setup.radios=[];
 assert.equal(f.api.pcAction(s),'refresh');s.setup.radios=['phy1','phy2'];
 assert.equal(f.api.pcAction(s),'radio');s.phy='phy2';assert.equal(f.api.pcAction(s),'continue');
 s.setup.supported=false;assert.equal(f.api.pcAction(s),'unsupported');
});
test('saved keys remain visibly verified after rendering and without a browser file selection',()=>{
 const f=fixture({keysReady:true});f.ui.render(f.state);
 assert.equal(f.$('keys-state').textContent,'Saved and verified');assert.equal(f.$('keys-file').textContent,'prod.keys');
 assert.equal(f.$('keys-replace').hidden,false);assert.equal(f.$('pc-action').textContent,'Continue to connection');
 f.$('pc-action').click();assert.equal(f.$('stage-3').hidden,false);assert.equal(f.calls.length,0);
});
test('successful key import keeps filename and confirmation when the file input is cleared',async()=>{
 const f=fixture();f.$('keys').files=[{name:'my-prod.keys',size:100,text:async()=>'test-only fixture'}];
 await f.$('keys').onchange();f.ui.render(f.state);
 assert.equal(f.$('keys').value,'');assert.equal(f.$('keys-file').textContent,'my-prod.keys');
 assert.equal(f.$('keys-state').textContent,'Saved and verified');assert.match(f.$('keys-feedback').textContent,/saved and verified/);
 assert.equal(f.calls.length,1);assert.equal(f.calls[0].action,'import-keys');
});
test('rejected replacement shows an inline error and retains the previous verified file',async()=>{
 const f=fixture({keysReady:true,importError:'Invalid prod.keys'});
 f.$('keys').files=[{name:'bad.keys',size:40,text:async()=>'invalid fixture'}];
 await f.$('keys').onchange();f.ui.render(f.state);
 assert.equal(f.$('keys-file').textContent,'prod.keys');assert.equal(f.$('keys-feedback').attributes.role,'alert');
 assert.match(f.$('keys-feedback').textContent,/previously saved file is still in use/);
 assert.equal(f.$('keys-state').textContent,'Saved and verified');
});
test('oversized key files are rejected before upload',async()=>{
 const f=fixture();f.$('keys').files=[{name:'huge.keys',size:65537,text:()=>{throw Error('must not read');}}];
 await f.$('keys').onchange();assert.equal(f.calls.length,0);assert.match(f.$('keys-feedback').textContent,/64 KB/);
 assert.equal(f.$('pc-action').textContent,'Choose prod.keys');
});
test('summary hides dependency noise while full output preserves every event and error',()=>{
 const f=fixture();f.state.iz2sciv.error='Specific failure';
 f.state.log=[{message:'Collecting package'}, {message:'IZ2SCiv: prepare-done'}, {message:'Specific failure'}, {message:'CIV7_LDN_NETWORK_RESTORED'}];
 const summary=f.ui.activityLog(f.state,false);
 assert.equal(summary.length,3);assert.equal(summary[0].message,'PC dependencies prepared.');assert.equal(summary[1].message,'Specific failure');
 assert.equal(f.ui.activityLog(f.state,true),f.state.log);
});
test('summary keeps earlier failures and collapses consecutive payload progress',()=>{
 const f=fixture();f.state.log=[{message:'Error: Timed out'}, {message:'Sending payload: 0% (0/19 messages)'}, {message:'Sending payload: 50% (10/19 messages)'}, {message:'Sending payload: 100% (19/19 messages)'}, {message:'CIV7_LDN_NETWORK_RESTORED'}];
 const rows=f.ui.activityLog(f.state,false);
 assert.equal(rows.length,3);assert.equal(rows[0].message,'Error: Timed out');assert.equal(rows[1].message,'Sending initial loader: 100%');
 assert.equal(f.ui.activityLog(f.state,true).length,5);
});
test('one status card follows Wi-Fi progress on every step without claiming completion early',()=>{
 const f=fixture({keysReady:true}),s=f.state.iz2sciv;
 s.busy=true;s.phase='start';s.networkStage='restoring';s.progress={line:19,total:19};f.ui.render(f.state);
 for(const step of [1,2,3,5]){f.$('step-'+step).click();assert.equal(f.$('result').hidden,false);assert.equal(f.$('status').textContent,'Restoring PC Wi-Fi…');}
 assert.equal(f.$('progress').attributes.value,undefined);assert.equal(f.$('stop').hidden,false);
 s.busy=false;s.error='Network failed';s.networkRecoveryAvailable=true;f.ui.render(f.state);
 assert.equal(f.$('restore-network').hidden,false);assert.equal(f.$('result').dataset.tone,'error');assert.equal(f.$('install').disabled,true);
 f.state.platform.loaderId='iz2s-core';f.ui.render(f.state);assert.equal(f.$('result').hidden,true);assert.equal(f.$('flow').hidden,true);
});
test('connection has one route and requires the lobby confirmation',()=>{
 const f=fixture({keysReady:true});f.state.iz2sciv.prepared=true;f.$('step-3').click();
 assert.equal(f.$('start').disabled,true);
 f.$('lobby').checked=true;f.ui.render(f.state);
 assert.equal(f.$('start').disabled,false);
 assert.equal(f.$('route-loader'),undefined);
});
test('first installation can connect after a fresh lobby without save cleanup',async()=>{
 const f=fixture({keysReady:true,initial:{prepared:true}});f.$('step-3').click();
 assert.equal(f.$('scenario-first').checked,true);
 assert.equal(f.$('previous-launcher').hidden,true);
 f.$('lobby').checked=true;f.$('lobby').onchange();
 assert.equal(f.$('start').disabled,false);
 await f.$('start').click();
 assert.deepEqual(f.calls.map(row=>row.action),['start']);
});
test('full reinstall requires the Civ7 save cleanup confirmation before connecting',async()=>{
 const f=fixture({keysReady:true,initial:{prepared:true,installed:true}});
 f.$('view-setup').click();f.$('step-3').click();
 assert.equal(f.$('scenario-repeat').checked,true);
 assert.equal(f.$('previous-launcher').hidden,false);
 f.$('lobby').checked=true;f.$('lobby').onchange();
 assert.equal(f.$('start').disabled,true);
 await f.$('start').click();assert.equal(f.calls.length,0);
 f.$('save-cleared').checked=true;f.$('save-cleared').onchange();
 assert.equal(f.$('start').disabled,false);
 await f.$('start').click();assert.deepEqual(f.calls.map(row=>row.action),['start']);
});
test('returning to console preparation clears stale lobby and save cleanup confirmations',()=>{
 const f=fixture({keysReady:true,initial:{prepared:true,installed:true}});
 f.$('view-setup').click();f.$('step-3').click();
 f.$('lobby').checked=true;f.$('save-cleared').checked=true;f.ui.render(f.state);
 assert.equal(f.$('start').disabled,false);
 f.$('step-2').click();f.$('step-3').click();
 assert.equal(f.$('lobby').checked,false);
 assert.equal(f.$('save-cleared').checked,false);
 assert.equal(f.$('start').disabled,true);
});
test('a fresh panel does not claim that its launch save is installed on the console',()=>{
 const f=fixture();f.$('view-run').click();
 assert.match(f.$('launch-note').textContent,/no confirmed matching save installation/);
 assert.equal(f.$('services').hidden,false,'an existing launcher installed elsewhere may still use optional connections');
 assert.equal(f.$('kaihen-ftp-install').hidden,true);
 assert.doesNotMatch(f.$('launch-note').textContent,/already installed on the console/);
});
test('native installation progress is displayed separately from old LDN progress',()=>{
 const f=fixture();Object.assign(f.state.iz2sciv,{busy:true,phase:'install',operationProgress:{stage:'transferring',percent:50},progress:{line:19,total:19}});f.ui.render(f.state);
 assert.equal(f.$('progress').value,50);assert.equal(f.$('status').textContent,'Transferring the launch save: 50%');
});

test('preview shows the connection steps but disables console commands',()=>{
 const f=fixture({preview:true});f.$('step-3').click();assert.equal(f.$('stage-3').hidden,false);assert.equal(f.$('start').disabled,true);
});

test('PC Link pause and FTP controls stay independent during a network change',()=>{
 const link={online:true,files:true,enabled:true,service:{},consoleAddress:'10.42.0.20'};
 const ftp={enabled:false,online:false},f=fixture({link,ftp});
 assert.match(f.$('pc-status').textContent,/10.42.0.20/);
 f.$('pc-toggle').click();
 assert.deepEqual(f.calls.at(-1),['pc-link',false]);
 f.$('files').click();
 assert.equal(f.calls.at(-1),'pc-files');
 Object.assign(link,{enabled:false,online:false,files:false});
 f.ui.render(f.state);
 assert.equal(f.$('pc-toggle').textContent,'Resume PC Link');
 assert.equal(f.$('files').hidden,true);
 f.$('ftp-open').click();
 assert.equal(f.calls.at(-1),'ftp-files');
 Object.assign(ftp,{enabled:true,online:true,host:'192.168.1.20'});
 f.ui.render(f.state);
 assert.match(f.$('ftp-status').textContent,/192.168.1.20/);
 assert.equal(f.$('ftp-close').hidden,false);
 assert.equal(f.$('files').hidden,false);
 f.$('ftp-close').click();
 assert.equal(f.calls.at(-1),'ftp-close');
 f.$('pc-toggle').click();
 assert.deepEqual(f.calls.at(-1),['pc-link',true]);
 ftp.online=false;
 f.ui.render(f.state);
 assert.equal(f.$('ftp-open').textContent,'Reconnect FTP');
});
test('a diagnostic with no printable text does not break the setup screen',()=>{
 const f=fixture();
 f.state.iz2sciv.error=' \n'.repeat(200);
 assert.doesNotThrow(()=>f.ui.render(f.state));
 assert.equal(f.$('error').textContent,'Technical details are in Full output.');
});
test('session reset is blocked during transfers and reopens the first setup step on success',async()=>{
 const link={online:true,files:true,fileTransfers:true};
 let resets=0;
 const f=fixture({link,resetSession:async()=>{resets++;return {ok:true};}});
 f.state.iz2sciv.phase='confirm-sd-done';
 f.ui.render(f.state);
 await f.$('reset-session').click();
 assert.equal(resets,0);
 link.fileTransfers=false;f.ui.render(f.state);
 f.$('sd-copied').checked=true;
 await f.$('reset-session').click();
 assert.equal(resets,1);
 assert.equal(f.$('flow').dataset.view,'setup');
 assert.equal(f.$('stage-1').hidden,false);
 assert.equal(f.$('sd-copied').checked,false);
 f.$('sd-copied').checked=true;
 f.$('sd-copied').onchange();
 await f.$('confirm-sd').click();
 assert.equal(f.calls.at(-1).action,'confirm-sd');
 assert.equal(f.$('stage-2').hidden,false);
});
test('SD confirmation is available again when a separate panel operation ends',async()=>{
 let busy=true;
 const f=fixture({isPanelBusy:()=>busy});
 f.$('sd-copied').checked=true;
 f.$('sd-copied').onchange();
 assert.equal(f.$('confirm-sd').disabled,true);
 await f.$('confirm-sd').click();
 assert.equal(f.calls.length,0);
 busy=false;
 f.ui.render(f.state);
 assert.equal(f.$('confirm-sd').disabled,false);
 await f.$('confirm-sd').click();
 assert.equal(f.$('stage-2').hidden,false);
});

test('offline and network recovery block resuming a console connection',async()=>{
 let offline=true;
 const f=fixture({isUnavailable:()=>offline,initial:{phase:'start-done'}});
 assert.equal(f.$('install').disabled,true);
 offline=false;f.state.iz2sciv.networkRecoveryAvailable=true;f.ui.render(f.state);
 assert.equal(f.$('install').disabled,true);
 assert.equal(f.$('install').disabled,true);
});

test('PC Continue and lobby checkbox never send; only confirmed Connect starts delivery',async()=>{
 const f=fixture({keysReady:true,initial:{prepared:true}});
 f.$('step-2').click();
 f.$('lobby').checked=true; // Stale consent from an earlier visit must not be reused.
 f.$('pc-action').click();
 assert.equal(f.$('stage-3').hidden,false);
 assert.equal(f.$('connection-preflight').hidden,false);
 assert.equal(f.$('lobby').checked,false);
 assert.equal(f.calls.length,0);
 await f.$('start').click();assert.equal(f.calls.length,0);
 f.$('lobby').checked=true;f.$('lobby').onchange();
 assert.equal(f.calls.length,0);
 await f.$('start').click();
 assert.equal(f.calls.length,1);assert.equal(f.calls[0].action,'start');assert.equal(f.calls[0].confirm,true);
 await f.$('start').click();assert.equal(f.calls.length,1);
});
test('loading and loaded states cannot ask for a fresh reboot or repeat lobby delivery',async()=>{
 const f=fixture({keysReady:true,initial:{prepared:true}}),s=f.state.iz2sciv;
 Object.assign(s,{phase:'start',busy:true});f.ui.render(f.state);
 assert.equal(f.$('connection-preflight').hidden,true);
 Object.assign(s,{phase:'start-done',busy:false,loaderReady:true});f.ui.render(f.state);
 assert.equal(f.$('stage-4').hidden,false);
 f.$('step-3').click();
 assert.equal(f.$('connection-preflight').hidden,true);
 f.$('lobby').checked=true;f.$('lobby').onchange();
 assert.equal(f.$('start').disabled,true);
 await f.$('start').click();assert.equal(f.calls.length,0);
});

test('a historical completion without a live result keeps the lobby available',()=>{
 const f=fixture({keysReady:true,initial:{phase:'start-done',loaderReady:false,prepared:true}});
 assert.equal(f.$('stage-3').hidden,false);
 assert.equal(f.$('connection-preflight').hidden,false);
 assert.equal(f.$('install').disabled,true);
 assert.doesNotMatch(f.$('status').textContent,/loader found|verified/i);
 assert.equal(f.calls.length,0);
});
test('removed loader can clear old success and restart only after fresh lobby consent',async()=>{
 const f=fixture({keysReady:true,initial:{phase:'start-done',loaderReady:true,prepared:true,installed:true}});
 f.$('step-3').click();f.$('lobby').checked=true;
 assert.equal(f.$('connection-reset').hidden,false);
 await f.$('connection-reset').click();
 assert.equal(f.$('stage-3').hidden,false);
 assert.equal(f.$('connection-preflight').hidden,false);
 assert.equal(f.$('install').disabled,true);
 assert.equal(f.$('lobby').checked,false);
 assert.equal(f.$('start').disabled,true);
 assert.deepEqual(f.calls.map(c=>c.action),['reset-connection']);
 f.$('lobby').checked=true;f.$('lobby').onchange();
 assert.equal(f.$('start').disabled,true,'a full repeat also requires save cleanup confirmation');
 f.$('save-cleared').checked=true;f.$('save-cleared').onchange();await f.$('start').click();
 assert.deepEqual(f.calls.map(c=>c.action),['reset-connection','start']);
});
test('connection reset is blocked while busy, offline or in preview',async()=>{
 for(const options of [{preview:true},{isUnavailable:()=>true},{initial:{busy:true,phase:'start'}}]){
  const f=fixture(options);await f.$('connection-reset').click();assert.equal(f.calls.length,0);
 }
});

test('Windows network setup bypasses Linux keys and exposes loader verification without LDN delivery',async()=>{
 const f=fixture({initial:{hostPlatform:'win32',prepared:false,setup:{supported:false},windowsWifi:{adapters:[{name:'Wireless',description:'USB Wi-Fi'}]}}});
 assert.equal(f.$('windows').hidden,false);
 assert.equal(f.$('linux-checks').hidden,true);
 assert.equal(f.$('pc-action').disabled,false);
 assert.match(f.$('windows-adapters').textContent,/USB Wi-Fi/);
 f.$('pc-action').click();
 assert.equal(f.$('stage-3').hidden,false);
 assert.equal(f.$('connection-preflight').hidden,true);
 assert.equal(f.$('start').disabled,true);
 await f.$('windows-find').click();
 assert.deepEqual(f.calls.map(x=>x.action),['check-loader']);
});

test('Windows inspection failure is distinct from no adapter and is included in the downloadable report',async()=>{
 const wifi={checkedAt:'2026-11-22T00:00:00Z',status:'inspection-failed',adapters:[],error:'CIM failed'};
 const f=fixture({initial:{hostPlatform:'win32',windowsWifi:wifi}});
 assert.match(f.$('windows-status').textContent,/inspection failed/);
 assert.equal(f.$('windows-adapters').textContent,'');assert.equal(f.$('windows-error').textContent,'CIM failed');
 f.$('windows-report').click();assert.equal(f.calls[0].report,wifi);
 await f.$('windows-refresh').click();assert.equal(f.calls[1].action,'wifi-status');
});
test('Windows driver evidence stays unverified for LDN, survives polling, and updates after unplugging',()=>{
 const f=fixture({initial:{hostPlatform:'win32',windowsWifi:{checkedAt:'now',status:'ldn-unavailable',adapters:[{
  id:'one',name:'Laptop Wi-Fi',description:'<script>example</script>',phyTypes:['802.11ax'],
  monitor:{status:'advertised'},compatibility:{ordinaryWifi:true,reasons:[]}
 }]}}});
 assert.match(f.$('windows-status').textContent,/not yet verified/);
 const details=f.$('windows-checks').children[0];details.open=true;
 assert(details.children.some(p=>/reception not tested/.test(p.textContent)));
 assert(details.children.some(p=>p.textContent==='<script>example</script>'));
 f.ui.render(f.state);assert.equal(f.$('windows-checks').children[0],details);assert.equal(details.open,true);
 f.state.iz2sciv.windowsWifi={checkedAt:'later',status:'no-adapter',adapters:[]};f.ui.render(f.state);
 assert.equal(f.$('windows-checks').children.length,0);assert.match(f.$('windows-status').textContent,/does not see/);
 assert.equal(f.$('start').disabled,true);
});

test('preview navigates all four steps without sending console commands',async()=>{
 const f=fixture({preview:true});
 for(const step of [1,2,3,5]){f.$('step-'+step).click();assert.equal(f.$('stage-'+step).hidden,false);}
 f.$('view-setup').click();f.$('pc-action').click();assert.equal(f.$('stage-3').hidden,false);
 f.$('lobby').checked=true;f.ui.render(f.state);await f.$('start').click();await f.$('install').click();
 assert.equal(f.calls.length,0);assert.equal(f.$('start').disabled,true);assert.equal(f.$('install').disabled,true);
});
test('mode choices work visually in preview and do not write to the console',async()=>{
 const f=fixture({preview:true});
 assert.match(html,/id="iz2sciv-preview"[^>]*>Preview: mode choices change this screen only/);
 assert.equal(f.$('boot-mode-status').hidden,true);
 assert.equal(f.$('boot-kaihen').disabled,false);
 await f.$('boot-kaihen').onchange();
 assert.equal(f.$('boot-kaihen').checked,true);
 assert.equal(f.$('boot-summary').textContent,'Kaihen only');
 assert.equal(f.$('kaihen-recovery').hidden,false);
 assert.equal(f.$('boot-tools').hidden,true);
 assert.equal(f.$('boot-setup-help'),undefined);
 assert.match(f.$('boot-mode-status').textContent,/not been saved/);
 assert.deepEqual(f.calls,[]);
});
test('a mode choice cannot open FTP before the console launcher is running',async()=>{
 const ftp={online:false,host:'10.42.0.20'};
 const f=fixture({ftp});
 assert.equal(f.$('boot-kaihen').disabled,false);
 await f.$('boot-kaihen').onchange();
 assert.equal(f.$('boot-pending').hidden,true);
 assert.match(f.$('boot-mode-status').textContent,/download the startup archive/);
 assert.match(f.$('sd-mode-help').textContent,/KaiHEN-only mode/);
 assert.doesNotMatch(f.$('sd-mode-help').textContent,/IZ2S|DualBoot/);
 assert.equal(f.$('sd-title').textContent,'Prepare the SD card for KaiHEN');
 assert.equal(f.$('download-sd').textContent,'Download startup archive for SD');
 assert.equal(f.$('sd-folders-default').hidden,true);
 assert.equal(f.$('sd-folders-kaihen').hidden,false);
 assert.equal(f.$('sd-official-kaihen').hidden,false);
 assert.equal(f.$('boot-tools').hidden,true);
 assert.deepEqual(f.calls,[]);
 ftp.online=true;f.ui.render(f.state);
 assert.equal(f.$('boot-tools').hidden,false);
 assert.equal(f.$('boot-compatibility').hidden,false);
 assert.equal(f.$('boot-mode-check').disabled,false);
 assert.equal(f.$('boot-kaihen').disabled,false);
 await f.$('boot-kaihen').onchange();
 assert.equal(f.$('boot-pending').hidden,true);
 assert.equal(f.calls[0].mode,'kaihen');
});
test('offline preview can still switch the planned SD mode',async()=>{
 const f=fixture({preview:true,isUnavailable:()=>true});
 assert.equal(f.$('boot-summary').textContent,'IZ2S only');
 assert.equal(f.$('kaihen-archive').hidden,true);
 assert.equal(f.$('boot-tools').hidden,true);
 assert.equal(f.$('boot-compatibility').hidden,true);
 assert.equal(f.$('sd-official-kaihen').hidden,true);
 assert.equal(f.$('boot-dual').disabled,false);
 f.$('sd-copied').checked=true;
 await f.$('boot-dual').onchange();
 assert.equal(f.$('boot-summary').textContent,'DualBoot');
 assert.equal(f.$('kaihen-archive').hidden,false);
 assert.equal(f.$('sd-official-kaihen').hidden,false);
 assert.equal(f.$('sd-copied').checked,false);
 assert.match(f.$('sd-source').textContent,/Download both archives/);
 assert.match(f.$('sd-copied-label').textContent,/official KaiHEN/);
 assert.match(f.$('sd-mode-help').textContent,/both SD archives/);
 assert.deepEqual(f.calls,[]);
});
test('SD download uses the selected mode and hides KaiHEN for IZ2S-only',async()=>{
 const f=fixture({preview:true});
 assert.equal(f.$('kaihen-archive').hidden,true);
 assert.doesNotMatch(f.$('sd-mode-help').textContent,/KaiHEN|DualBoot/);
 assert.equal(f.$('sd-title').textContent,'Prepare the SD card for IZ2S');
 await f.$('download-sd').onclick();
 assert.equal(f.calls[0].sdMode,'iz2s');
 await f.$('boot-dual').onchange();
 assert.equal(f.$('kaihen-archive').hidden,false);
 await f.$('download-sd').onclick();
 assert.equal(f.calls[1].sdMode,'dual');
 await f.$('boot-kaihen').onchange();
 assert.equal(f.$('download-sd').textContent,'Download startup archive for SD');
 await f.$('download-sd').onclick();
 assert.equal(f.calls[2].sdMode,'kaihen');
 assert.doesNotMatch(f.$('sd-source').textContent,/IZ2S/);
 assert.doesNotMatch(f.$('sd-copied-label').textContent,/IZ2S/);
 assert.doesNotMatch(f.$('sd-mode-warning').textContent,/DualBoot|IZ2S/);
 await f.$('boot-iz2s').onchange();
 assert.equal(f.$('sd-folders-default').hidden,false);
 assert.equal(f.$('sd-folders-kaihen').hidden,true);
 assert.equal(f.$('sd-official-kaihen').hidden,true);
});
test('damaged boot settings never appear verified in the mode summary',()=>{
 const f=fixture();
 const status=f.api.bootModeUi({bootMode:'dual',bootModes:[{id:'iz2s',available:true},{id:'dual',available:true}],
  bootModesChecked:true,kaihenReady:true,bootConfigReady:false},true);
 assert.equal(status.effective,'iz2s');
 assert.match(status.status,/need repair/);
 assert.equal(status.availability.find(row=>row.id==='dual').label,'Mode settings need repair');
});
test('SD step links to the verified KaiHEN release and shows button glyphs',()=>{
 assert.match(html,/id="iz2sciv-kaihen-archive"[^>]+href="https:\/\/github\.com\/ouncebrew\/kaihen\/releases\/download\/20261201\.1\/kaiHEN-20261201\.1\.zip"/);
 assert.match(html,/id="iz2sciv-sd-official-kaihen"[^>]+hidden>[^<]+<code translate="no">sdcard\/<\/code>/);
 assert.match(html,/id="iz2sciv-download-sd"[^>]*>Download IZ2S SD archive/);
 assert.match(html,/id="iz2sciv-boot-hint"[\s\S]*?<span class="civ-boot-shortcut"><kbd>L<\/kbd><b>\+<\/b><kbd>A<\/kbd><span>opens Kaihen<\/span>/);
 const primary=html.match(/<small id="iz2sciv-boot-hint">([\s\S]*?)<\/small>/)?.[1];
 assert.doesNotMatch(primary,/<kbd>R<\/kbd><b>\+<\/b><kbd>L<\/kbd><b>\+<\/b><kbd>A<\/kbd>/);
 assert.match(html,/id="iz2sciv-kaihen-recovery"[\s\S]*?<kbd>R<\/kbd><b>\+<\/b><kbd>L<\/kbd><b>\+<\/b><kbd>A<\/kbd>/);
});
test('one confirmed connection requests automatic save installation',async()=>{
 const f=fixture({keysReady:true,initial:{prepared:true}});f.$('step-3').click();
 f.$('lobby').checked=true;f.ui.render(f.state);await f.$('start').click();
 assert.equal(f.calls.length,1);assert.equal(f.calls[0].action,'start');assert.equal(f.calls[0].confirm,true);assert.equal(f.calls[0].installAfterSuccess,true);
});
test('connection and save share one visible step and resume only after loader verification',()=>{
 const f=fixture({initial:{prepared:true}});f.$('step-3').click();
 Object.assign(f.state.iz2sciv,{phase:'check-loader-done',loaderReady:true});f.ui.render(f.state);
 assert.equal(f.$('flow').dataset.step,'3');assert.equal(f.$('stage-3').hidden,true);assert.equal(f.$('stage-4').hidden,false);
 assert.equal(f.$('install').disabled,false);assert.equal(f.$('step-3').attributes['aria-current'],'step');
 Object.assign(f.state.iz2sciv,{phase:'install',busy:true});f.ui.render(f.state);assert.equal(f.$('install').hidden,true);
 Object.assign(f.state.iz2sciv,{phase:'install-done',busy:false,installed:true});f.ui.render(f.state);
 assert.equal(f.$('flow').dataset.step,'4');assert.equal(f.$('stage-5').hidden,false);assert.equal(f.calls.length,0);
});
test('an unconfirmed save never unlocks the final setup step',()=>{
 const f=fixture({initial:{phase:'install-done',installed:false,needsSaveUpdate:true,loaderReady:true}});
 assert.equal(f.$('step-5').disabled,true);assert.equal(f.$('stage-4').hidden,false);assert.equal(f.$('installed-next').hidden,true);
});
test('launch view offers a full restart at step one without a partial connection route',async()=>{
 const f=fixture();f.$('view-run').click();
 assert.equal(f.$('flow').dataset.view,'run');assert.equal(f.$('stage-3').hidden,true);assert.equal(f.$('stage-4').hidden,true);
 assert.equal(f.$('launch-instructions').open,true);assert.equal(f.$('full-launch'),undefined);
 f.$('restart-run').click();assert.equal(f.$('flow').dataset.view,'setup');assert.equal(f.$('stage-1').hidden,false);assert.equal(f.calls.length,0);
});
test('PC Link and FTP remain optional without hiding launch instructions',()=>{
 for(const transport of ['pc','ftp']){
  const link={online:transport==='pc',files:true,service:true,enabled:true},ftp={online:transport==='ftp',enabled:transport==='ftp'};
  const f=fixture({link,ftp});assert.equal(f.$('flow').dataset.view,'run');assert.equal(f.$('services').hidden,false);assert.equal(f.$('launch-instructions').open,true);
  assert.equal(f.$(transport==='pc'?'pc-link-guide':'ftp-guide').hidden,true);
  assert.equal(f.$('library').disabled,false);assert.equal(f.$('files').hidden,false);
  link.online=false;ftp.online=false;f.ui.render(f.state);assert.equal(f.$('launch-instructions').open,true);
 }
});
test('optional PC connections follow the launch guide in collapsed details',()=>{
 assert.match(html,/<details id="iz2sciv-services"[^>]*hidden>/);
 assert.ok(html.indexOf('id="iz2sciv-stage-5"')<html.indexOf('id="iz2sciv-services"'));
});
test('manual setup navigation is preserved across a PC Link reconnect',()=>{
 const link={online:false,service:true};const f=fixture({link,initial:{prepared:true}});f.$('step-3').click();
 link.online=true;f.ui.render(f.state);assert.equal(f.$('flow').dataset.view,'setup');assert.equal(f.$('stage-3').hidden,false);
});
test('unavailable local server cannot expose stale connection tools',()=>{
 const f=fixture({link:{online:true,files:true,service:true},ftp:{online:true,enabled:true},isUnavailable:()=>true});
 f.$('view-run').click();assert.equal(f.$('services').dataset.connected,'false');assert.equal(f.$('library').disabled,false);assert.equal(f.$('files').disabled,true);
 assert.equal(f.$('pc-status').textContent,'Status unavailable');assert.equal(f.$('ftp-status').textContent,'Status unavailable');
});
test('connection errors remain visible and clear on recovery',()=>{
 const link={online:false,error:'Service unavailable',service:true};const f=fixture({link});
 assert.equal(f.$('link-error').hidden,false);assert.equal(f.$('link-error').textContent,'Service unavailable');
 link.error='';link.online=true;f.ui.render(f.state);assert.equal(f.$('link-error').hidden,true);assert.equal(f.$('pc-status').textContent,'Connected to this panel');
});
test('busy operations prevent mode changes or restarting the setup',()=>{
 const f=fixture({initial:{phase:'install',busy:true,loaderReady:true}});const view=f.$('flow').dataset.view;
 f.$('view-run').click();assert.equal(f.$('flow').dataset.view,view);assert.equal(f.$('view-run').disabled,true);assert.equal(f.$('restart-run').disabled,true);assert.equal(f.calls.length,0);
});


test('a manually selected setup step survives reload while active work leads the view',()=>{
 const navigation=new Map();
 const first=fixture({initial:{phase:'confirm-sd-done'},navigation});
 first.$('step-3').click();
 const reopened=fixture({initial:{phase:'confirm-sd-done'},navigation});
 assert.equal(reopened.$('flow').dataset.step,'3');
 assert.equal(reopened.$('stage-3').hidden,false);
 const active=fixture({initial:{phase:'prepare',busy:true},navigation});
 assert.equal(active.$('flow').dataset.step,'2');
});
