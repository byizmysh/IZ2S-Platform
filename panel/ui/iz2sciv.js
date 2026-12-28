'use strict';
globalThis.IZ2S_IZ2SCIV={setupStep(current){
 const phase=current?.phase;
 if(current?.busy){
  if(['prepare','permissions'].includes(phase))return 2;
  if(phase==='install')return 4;
  if(['launch','check-launcher'].includes(phase))return 5;
  return 3;
 }
 if(!current?.sdReady&&!current?.installed)return 1;
 if(phase==='confirm-sd-done')return 2;
 if(['prepare-done','permissions-done'].includes(phase))return 2;
 if(['start-done'].includes(phase))return current?.loaderReady?4:3;
 if(['failed','interrupted'].includes(phase)&&current?.lastAction){
  return {prepare:2,permissions:2,install:4,launch:5,'check-launcher':5}[current.lastAction]||3;
 }
 if(current?.installed)return 5;
 if(current?.loaderReady||phase==='install-done')return 4;
 if(!current?.sdReady)return 1;
 return current?.prepared?3:2;
},pcAction(current){
 const setup=current?.setup||{};
 if(!setup.supported)return 'unsupported';
 if(!setup.keysReady)return 'keys';
 if(!setup.dependenciesReady)return 'prepare';
 if(!setup.capabilitiesReady)return 'permissions';
 if(!setup.networkManager||!setup.radios?.length)return 'refresh';
 if(!setup.radios.includes(current.phy))return 'radio';
 return 'continue';
},errorSummary(error,translate=value=>value){
 if(/\[Errno 19\] No such device/.test(error)&&/LDN|wireless lobby|Temporary LDN interface/i.test(error))
  return translate('The Wi-Fi interface became unavailable during the console connection. Reconnect the adapter and try again. Technical details are in Full output.');
 const lines=error.split('\n');
 const firstErrorLine=lines.find(line=>/^(?:Error:|FAILED\b)/i.test(line.trim()))||lines.find(line=>line.trim());
 return error.length>350?[translate('Technical details are in Full output.'),firstErrorLine?.slice(0,240)].filter(Boolean).join(' '):error;
},create({document,act,downloadSd,isUnavailable=()=>false,isPanelBusy=()=>false,showLog=()=>{},openLibrary=()=>{},openFtp=()=>{},refreshLink=()=>{},resetSession=()=>{},getFtp=()=>null,closeFtp=()=>{}}){
 const $=id=>document.getElementById('iz2sciv-'+id),t=value=>globalThis.RUN21_LANGUAGE?.t(value)||value;
 let snapshot=null,current=null,step=1,view='setup',posting=false,stamp='',radioStamp='',initialized=false;
 let actionError='',wasOnline=false,setupChosen=false,launchContext='';
 let resettingSession=false, freshRun=false;
 let repeatSetup=false,installScenario='first';
 const navigationKey='iz2s.stock-setup-navigation.v1';
 let navigation;
 try{navigation=JSON.parse(document.defaultView.sessionStorage.getItem(navigationKey));}catch{}
 let downloading=null,keyLoading=false,keyName='',keyError='',keyImported=false;
 const phases={idle:'Ready for setup.',prepare:'Preparing PC dependencies…',permissions:'Waiting for network permissions…',
  start:'Connecting to the console…','restore-network':'Restoring PC Wi-Fi…','restore-network-done':'PC Wi-Fi restored.',
  install:'Transferring and verifying the KaiHEN launch save…',launch:'Starting KaiHEN…',
  'check-launcher':'Checking IZ2S FTP…','prepare-done':'PC dependencies prepared.','permissions-done':'Network permissions enabled.',
  'confirm-sd-done':'SD copy confirmed. Continue with PC setup.','start-done':'Connection operation complete.',
  'install-done':'KaiHEN launch save installed. Continue with Launch.',
  'launch-done':'KaiHEN started. Follow the console steps to open the menu.',
  'check-launcher-done':'IZ2S FTP is available and the required files are present.',failed:'Operation failed.',interrupted:'Operation stopped.'};
 function text(id,value){const translated=t(value);if($(id).textContent!==translated)$(id).textContent=translated;}
 function focusStep(){
  const target=[3,4].includes(step)&&!$('stage-4').hidden?$('stage-4'):$('stage-'+step);
  target.querySelector('h3').focus({preventScroll:true});
 }
 function go(next){
  if(view==='setup')setupChosen=true;
  if(next===3&&![3,4].includes(step)){
   $('lobby').checked=false;
   $('save-cleared').checked=false;
  }
  step=next;
  try{document.defaultView.sessionStorage.setItem(navigationKey,JSON.stringify({view,step,repeatSetup,installScenario}));}catch{}
  render(snapshot);
  focusStep();
 }
 function mode(next){
  if(posting||current?.busy||isPanelBusy())return;
  view=next;
  setupChosen=next==='setup';
  if(next==='run')document.getElementById('session-activity').open=false;
  if(next==='run')freshRun=!getFtp()?.online;
  if(next==='setup'){
   installScenario=repeatSetup||!!current?.installed||!!current?.needsSaveUpdate?'repeat':'first';
   $('save-cleared').checked=false;
  }
  if(freshRun){$('lobby').checked=false;}
  go(next==='run'?5:1);
 }
 // Launch is a read-only guide. A fresh installation always starts at step 1.
 for(const i of [1,2,3,5])$('step-'+i).onclick=()=>{if(view==='setup'&&!$('step-'+i).disabled)go(i);};
 $('restart-run').onclick=()=>{repeatSetup=true;freshRun=true;mode('setup');};
 for(const button of document.querySelectorAll('[data-iz2sciv-next]'))button.onclick=()=>go(Number(button.dataset.iz2scivNext));
 $('view-setup').onclick=()=>{repeatSetup=false;mode('setup');};$('view-run').onclick=()=>{repeatSetup=false;mode('run');};
 for(const scenario of ['first','repeat'])$('scenario-'+scenario).onchange=()=>{
  if(!$('scenario-'+scenario).checked)return;
  installScenario=scenario;
  repeatSetup=scenario==='repeat';
  $('save-cleared').checked=false;
  $('lobby').checked=false;
  try{document.defaultView.sessionStorage.setItem(navigationKey,JSON.stringify({view,step,repeatSetup,installScenario}));}catch{}
  render(snapshot);
 };
 $('save-cleared').onchange=()=>render(snapshot);
 async function execute(action,extra={},options={}){
  if(posting||resettingSession||current?.busy||isPanelBusy()||isUnavailable()||snapshot?.preview)return;
  posting=true;actionError='';render(snapshot);
  try{
   const result=await act('/api/iz2sciv',{action,...extra},{...options,onError:error=>{actionError=error.message;options.onError?.(error);}});
   if(result?.ok&&action==='start')$('lobby').checked=false;
   return result;
  }catch(error){actionError=error.message;options.onError?.(error);}
  finally{posting=false;render(snapshot);}
 }
 for(const action of ['refresh','restore-network'])$(action).onclick=()=>execute(action);
 $('open-log').onclick=()=>showLog();
 $('installed-next').onclick=()=>{if(current?.installed)go(5);};
 $('pc-action').onclick=()=>{
  if(snapshot?.preview){go(3);return;}
  if(posting||keyLoading||current?.busy||isPanelBusy()||isUnavailable())return;
  const action=globalThis.IZ2S_IZ2SCIV.pcAction(current);
  if(action==='keys')$('keys').click();
  else if(action==='continue')go(3);
  else if(action==='radio')$('radio').focus();
  else if(action!=='unsupported')execute(action);
 };
 $('keys-replace').onclick=()=>$('keys').click();
 const saveLink=$('download-save');
 function resetDownload(){
  downloading?.abort();
  downloading=null;
  if(saveLink.hasAttribute('href'))URL.revokeObjectURL(saveLink.href);
  saveLink.removeAttribute('href');
  saveLink.hidden=true;
  text('download-status','');
 }
 $('download-cancel').onclick=()=>{
  resetDownload();
  text('download-status','Download cancelled.');
  render(snapshot);
 };
 $('download-sd').onclick=async()=>{
  if(downloading)return;
  resetDownload();

  const job=new AbortController();
  downloading=job;
  const timer=setTimeout(()=>job.abort(),150000);
  try{
   render(snapshot);
   text('download-status','Preparing the SD archive…');
   const {blob,filename}=await downloadSd('dual',job.signal);
   if(downloading!==job)return;
   saveLink.href=URL.createObjectURL(blob);
   saveLink.download=filename;
   saveLink.hidden=false;
   text('download-status','ZIP ready. If the download did not start, use the save link.');
   saveLink.click();
  }catch(error){
   if(downloading!==job)return;
   text('download-status',job.signal.aborted||error.name==='TimeoutError'
    ?'Download timed out. Try again.'
    :error.message==='Failed to fetch'||error.message==='fetch failed'
     ?'Download failed. Check the connection and try again.':error.message);
  }finally{
   clearTimeout(timer);
   if(downloading===job){downloading=null;render(snapshot);}
  }
 };
 $('confirm-sd').onclick=async()=>{
  if($('confirm-sd').disabled||!$('sd-copied').checked)return;
  if(snapshot?.preview){go(2);return;}
  const result=await execute('confirm-sd',{copied:true,selection:snapshot?.platform?.stockSetup?.selection});
  // Repeating confirmation after going back or resetting returns the same phase.
  if(result?.ok&&view==='setup'&&(step===1||step===2))go(2);
 };
 $('start').onclick=()=>{
  if(![3,4].includes(step)||$('start').disabled||!$('lobby').checked||installScenario==='repeat'&&!$('save-cleared').checked)return;
  return execute('start',{confirm:true,installAfterSuccess:true,scenario:installScenario,savesCleared:$('save-cleared').checked});
 };
 $('connection-reset').onclick=async()=>{
  if($('connection-reset').disabled)return;
  const result=await execute('reset-connection');
  if(result?.ok){freshRun=false;$('lobby').checked=false;go(3);}
 };
 $('library').onclick=()=>openLibrary();
 $('files').onclick=()=>openFtp({reuse:true});
 $('link-refresh').onclick=()=>refreshLink();
 $('ftp-open').onclick=()=>openFtp();
 $('ftp-close').onclick=()=>closeFtp();
 $('reset-session').onclick=async()=>{
  if($('reset-session').disabled)return;
  resettingSession=true;
  render(snapshot);
  try{
   if(!(await resetSession())?.ok)return;
   for(const id of ['lobby','sd-copied','save-cleared'])$(id).checked=false;
   actionError='';repeatSetup=false;installScenario='first';
   mode('setup');
  }finally{
   resettingSession=false;
   render(snapshot);
  }
 };
 $('stop').onclick=()=>{if(!$('stop').disabled)return act('/api/stop',{});};
 $('radio').onchange=()=>execute('configure',{phy:$('radio').value});
 $('keys').onchange=async()=>{
  const file=$('keys').files[0];if(!file)return;
  keyLoading=true;keyError='';keyImported=false;render(snapshot);
  try{
   if(file.size>65536)throw Error('Choose a prod.keys file smaller than 64 KB.');
   const result=await execute('import-keys',{content:await file.text()},{onError:error=>{keyError=error.message;}});
   if(result?.ok){keyName=file.name;keyImported=true;}
   else keyError||='The file was not imported. Choose a valid prod.keys and try again.';
  }catch(error){keyError=error.message;actionError=error.message;}
  finally{keyLoading=false;$('keys').value='';render(snapshot);}
 };
 for(const id of ['lobby','sd-copied'])$(id).onchange=()=>render(snapshot);
 function render(state){
  const previousStep=step,wasInitialized=initialized;
  let restored=false;
  snapshot=state;
  const shown=state?.platform?.loaderId==='iz2sciv-core';$('flow').hidden=!shown;$('result').hidden=!shown;if(!shown)return;
  current=state.iz2sciv;if(!current)return;
  // A preview opens a fresh guide, independent of the live console's last phase.
  if(state.preview)current={...current,phase:'preview',id:'preview',busy:false,installed:false,needsSaveUpdate:false,loaderReady:false,error:null,networkRecoveryAvailable:false,host:'',selectedHost:'',addressOptions:[]};
  if(!initialized){
   installScenario=current.installed||current.needsSaveUpdate?'repeat':'first';
   initialized=true;step=state.preview?1:globalThis.IZ2S_IZ2SCIV.setupStep(current);
   if(!current.busy&&navigation?.view==='setup'&&[1,2,3].includes(navigation.step)){
    step=navigation.step;setupChosen=true;repeatSetup=navigation.repeatSetup===true;
    installScenario=navigation.installScenario==='repeat'||repeatSetup?'repeat':'first';freshRun=repeatSetup;restored=true;
   }
   if(!current.busy&&navigation?.view==='run'){step=5;restored=true;}
   if(step===5){
    view='run';document.getElementById('session-activity').open=false;
    if(!current.busy&&!getFtp()?.online){freshRun=true;}
   }
  }
  const serverOffline=isUnavailable();
  const working=posting||keyLoading||resettingSession||current.busy||isPanelBusy()||state.platform?.stockSetup?.busy;
  const locked=working||state.preview||serverOffline,setup=current.setup||{};
  $('boot-installed-version').textContent='KaiHEN '+(state.platform?.stockSetup?.kaihenVersion||'');
  text('download-sd',downloading?'Preparing the SD archive…':'Download DualBoot for SD');
  const operationStamp=JSON.stringify([current.id,current.phase,current.busy]);
  if(stamp!==operationStamp){
   stamp=operationStamp;
   if(wasInitialized&&(current.busy||current.phase==='start-done'))freshRun=false;
   const next=current.busy?globalThis.IZ2S_IZ2SCIV.setupStep(current):
    {'confirm-sd-done':2,'start-done':current.loaderReady?4:3,'install-done':current.installed?5:4}[current.phase];
   if(next&&!freshRun&&!restored){step=next;if([3,4].includes(next))view='setup';}
  }
  $('preview').hidden=!state.preview;
  const connectionVerified=!!current.loaderReady&&!serverOffline&&!freshRun;
  const connectionFinished=['start-done'].includes(current.phase);
  const installationComplete=!!current.installed&&!connectionFinished&&!freshRun&&!current.busy&&!current.error;
  const connectionPending=current.busy&&current.phase==='start';
  const primaryLoaded=connectionVerified;
  text('connect-title','Connect and install the save');
  $('connection-preflight').hidden=primaryLoaded||current.busy;
  const connectionStatus=serverOffline?'Waiting for the local server…':
   connectionPending?'Connecting to the console…':
   connectionVerified?'Console connection verified.':
   !freshRun&&connectionFinished?'The previous connection result is saved. Connect again if the console was restarted or the loader was removed.':'';
  $('connection-reset').hidden=!(current.loaderReady||connectionFinished||current.installed);
  $('connection-reset').disabled=locked;
  $('connect-state').hidden=!connectionStatus;
  text('connect-state',connectionStatus);
  $('connect-help').hidden=!!connectionStatus;
  text('connect-help',!current.sdReady?'Copy the SD archive and confirm it in step 1 first.':!current.prepared?'Complete PC setup in step 2 before connecting.':'LDN sends the initial loader. After PC Wi-Fi is restored, the save is transferred and verified over LAN or Wi-Fi.');
  $('save-instructions').hidden=!connectionVerified&&!current.busy;
  $('installed-next').hidden=!installationComplete;$('installed-next').disabled=locked;
  const ftp=getFtp();
  const ftpOnline=!!ftp?.online&&!ftp?.refreshError&&!state.preview&&!serverOffline;
  const connected=ftpOnline;
  if(connected&&!wasOnline&&!setupChosen){
   view='run';
   step=5;freshRun=false;
   document.getElementById('session-activity').open=false;
  }
  wasOnline=connected;
  $('flow').dataset.connected=String(connected&&view==='run');
  const saveUpdateRequired=view==='run'&&!!current.needsSaveUpdate;
  const nextLaunchContext=String(saveUpdateRequired);
  if(nextLaunchContext!==launchContext){
   $('launch-instructions').open=!saveUpdateRequired;
   launchContext=nextLaunchContext;
  }
  $('launch-instructions').hidden=saveUpdateRequired;
  $('launch-guide').hidden=saveUpdateRequired;
  $('restart-help').hidden=saveUpdateRequired;
  if(saveUpdateRequired)$('restart-options').open=true;
  text('launch-note',current.installed?
   'This panel recorded a matching save installation. If you just installed or replaced it, fully restart the console once before Load Game. If the console, profile or save changed, verify installation first.':
   view==='run'?'This panel has no confirmed matching save installation. If IZ2S was installed elsewhere, verify that the console has a compatible save before Load Game. Otherwise, complete installation first.':
    'Install the save first, then follow these launch instructions.');
  $('restart-run').hidden=false;
  $('restart-run').disabled=working||serverOffline;
  $('scenario-first').checked=installScenario==='first';
  $('scenario-repeat').checked=installScenario==='repeat';
  $('previous-launcher').hidden=view==='run'||installScenario!=='repeat';
  $('install-scenario').hidden=view==='run';
  $('connect-back').hidden=view==='run';
  $('linux-checks').hidden=false;
  $('linux-requirements').hidden=view!=='setup'||step!==2;
  $('save-update').hidden=!saveUpdateRequired;
  text('save-update','Installation of a Civilization VII save for this IZ2S build has not been confirmed yet. Start the full procedure to update the SD files and install the matching save.');
  text('link-state',state.preview?'Preview · device commands disabled':serverOffline?'Waiting for the local server…':connected?'The console is available. No need to repeat the launch steps.':'After opening IZ2S on the console, connect FTP here to manage files and apps.');
  $('services').dataset.connected=String(connected);
  text('services-state',ftpOnline?'FTP connected':'No active connection');
  const linkControlsLocked=state.preview||serverOffline||resettingSession;
  const ftpStatus=state.preview?'Preview · device commands disabled':serverOffline||ftp?.refreshError?'Status unavailable':ftpOnline?'Connected to this panel':!ftp?'Checking connection…':ftp.enabled?'Connection lost':'Not connected to this panel';
  $('ftp-card').dataset.online=String(ftpOnline);
  text('ftp-status',t(ftpStatus)+(ftpOnline&&ftp.host?' · '+ftp.host:''));
  text('ftp-help',ftpOnline?'File access through FTP is ready.':ftp?.refreshError||serverOffline?'Refresh the status to check the connection.':'If FTP is already enabled on the console, click Connect FTP here.');
  text('ftp-open',ftp?.enabled?'Reconnect FTP':'Connect FTP');
  $('ftp-open').hidden=ftpOnline;
  $('ftp-close').hidden=!ftp?.enabled;
  $('ftp-open').disabled=$('ftp-close').disabled=linkControlsLocked||!!ftp?.busy;
  $('ftp-guide').hidden=ftpOnline||serverOffline;
  $('link-error').hidden=!ftp?.refreshError;text('link-error',ftp?.refreshError?'Refresh the status to check the connection.':'');
  text('files','Open SD files');
  $('files').hidden=!ftpOnline;
  $('library').disabled=false;
  $('files').disabled=$('link-refresh').disabled=state.preview||serverOffline||resettingSession;
  $('reset-session').disabled=locked||!!ftp?.busy;
  text('reset-session',resettingSession?'Resetting session…':'Disconnect and clear session');

  $('flow').dataset.view=view;
  $('steps').hidden=view==='run';
  text('step-3','3. Connection and save');
  text('step-5','4. Launch');
  for(const mode of ['setup','run']){$('view-'+mode).setAttribute('aria-pressed',String(view===mode));$('view-'+mode).classList.toggle('selected',view===mode);}
  // Internal steps 3 and 4 share one visible connection-and-save stage.
  for(let i=1;i<=5;i++)$('stage-'+i).hidden=[3,4].includes(i)?![3,4].includes(step):step!==i;
  for(const i of [1,2,3,5]){
   const selected=i===(step===4?3:step);
   $('step-'+i).parentElement.hidden=false;
   $('step-'+i).setAttribute('aria-current',selected?'step':'false');
   $('step-'+i).classList.toggle('selected',selected);
   $('step-'+i).parentElement.classList.toggle('current',selected);
   $('step-'+i).disabled=working;
  }
  $('step-5').disabled=working||(view!=='run'&&!state.preview&&!ftpOnline&&!installationComplete);
  $('view-setup').disabled=$('view-run').disabled=working;
  for(const id of ['pc-action','keys-replace','refresh','keys','radio'])$(id).disabled=locked;
  $('download-sd').disabled=!!downloading||working||isUnavailable();
  $('download-cancel').hidden=!downloading;
  $('confirm-sd').disabled=working||serverOffline||!$('sd-copied').checked;
  $('start').disabled=locked||current.networkRecoveryAvailable||primaryLoaded||!current.prepared||!current.sdReady||!$('lobby').checked||installScenario==='repeat'&&!$('save-cleared').checked;
  for(const id of ['lobby','sd-copied','scenario-first','scenario-repeat','save-cleared'])$(id).disabled=working||serverOffline;
  const installing=current.busy&&(current.phase==='install'||['installing','transferring','writing','save-verified'].includes(current.networkStage));
  text('save-action-title',installing?'Installation is in progress.':installationComplete?'Launch save installed.':'Connect the console');
  text('save-action-help',installing?'Keep the console screen open. PC Wi-Fi has been restored; the save is now transferred and verified over the local network.':installationComplete?'Continue on the console using the launch instructions below.':'Start a fresh connection to install the save.');
  $('stage-4').hidden=view!=='setup'||![3,4].includes(step)||(!connectionVerified&&!installing);
  $('stage-3').hidden=view!=='setup'||![3,4].includes(step)||installing||connectionVerified;
  if(view==='run'){$('stage-5').hidden=false;step=5;}
  $('services').hidden=view!=='run'&&step!==5;
  if(ftp?.refreshError)$('services').open=true;
  $('flow').dataset.step=String(step===4?3:step===5?4:step);

  $('stop').hidden=!current.busy;$('stop').disabled=posting||isUnavailable()||current.cancelAllowed===false;
  const permissionHelp='Open IZ2S 0.7.0 from the desktop applications menu, then click Allow Wi-Fi access.';
  const permissionBlocked='This session cannot open the Wi-Fi authorization dialog.';
  const error=actionError||current.error||'';
  $('result').hidden=!current.busy&&!error&&!current.networkWarning&&!current.networkRecoveryAvailable&&!(step>=3&&step<=4);
  const recovering=current.networkRecoveryAvailable&&!current.busy;
  const saveRecoveryWarning=!!current.saveVerified&&!!current.networkWarning&&!current.busy;
  const stages={preparing:'Preparing Wi-Fi for the console…',searching:'Finding and joining the wireless lobby…',sending:'Sending the initial loader…',restoring:'Restoring PC Wi-Fi…',restored:'Normal PC Wi-Fi restored.',checking:'Checking the console on LAN or Wi-Fi…',ready:'Console connection ready.',installing:'Transferring the launch save…',transferring:'Transferring the launch save…',writing:'Writing and verifying the launch save…','save-verified':'Launch save verified.'};
  const stepHelp={1:'Extract the archive to the SD card, then confirm the copy below.',2:'Complete the three PC checks below. IZ2S Platform offers the next action.',3:'Follow the connection steps below.',4:'Keep the connection screen open while the launch save is installed.',5:'Continue on the console using the launch instructions below.'};
  let status=current.busy?(['start','install'].includes(current.phase)?stages[current.networkStage]||phases[current.phase]:phases[current.phase]||'Please wait…'):error?'Operation failed.':recovering?'Wi-Fi recovery is needed.':current.phase==='install-done'&&step===5?phases['install-done']:current.phase==='launch-done'?phases['launch-done']:connectionVerified&&step>=3&&step<=4?'Console connection verified.':'Ready for the next step.';
  if(installing&&current.networkStage!=='restoring'&&current.networkStage!=='save-verified')status=current.operationProgress?.stage==='writing'?'Writing the launch save on the console…':current.operationProgress?t('Transferring the launch save: {percent}%').replace('{percent}',current.operationProgress.percent):'Preparing the launch save…';
  if(!current.busy&&!error&&!recovering&&step===4&&connectionVerified)status=installationComplete?'Launch save installed.':'Start a fresh connection to install the save.';
  if(!current.busy&&!error&&!recovering&&step===3&&primaryLoaded)status='Start a fresh connection to install the save.';
  text('stop',current.phase==='start'||current.phase==='restore-network'?'Stop and restore Wi-Fi':'Stop');
  if(current.cancelAllowed===false&&current.busy)text('stop','Writing save — please wait');
  if(saveRecoveryWarning)status='Save verified. PC Wi-Fi recovery needs attention.';
  if(isUnavailable())status='Waiting for the local server…';
  text('status',status);
  text('state-label',isUnavailable()?'Offline':error||recovering?'Needs attention':current.busy?'In progress':step===4&&connectionVerified&&!installationComplete?'Ready':'Ready');
  $('result').dataset.tone=saveRecoveryWarning?'attention':error||recovering?'error':current.busy?'busy':'ready';
  let help=current.busy?(['start','install'].includes(current.phase)&&current.networkStage==='restoring'?'The initial loader has been sent. Wait for PC Wi-Fi to reconnect; the panel will then transfer the save.':'Keep the console screen open. You can follow the details in the session log.'):recovering?'Restore the saved PC Wi-Fi connection before continuing.':error?'Check the console screen and the session log before retrying.':stepHelp[step];
  if(!current.busy&&!error&&!recovering&&step===4&&connectionVerified)help=installationComplete?'Continue on the console using the launch instructions below.':'Start a fresh console connection to retry the complete save transfer.';
  if(!current.busy&&!error&&!recovering&&step===3&&primaryLoaded)help='Start a fresh console connection to retry the complete save transfer.';
  if(!current.busy&&!error&&!recovering&&step===4&&!connectionVerified)help=stepHelp[3];
  if(saveRecoveryWarning)help='The save is installed and verified. Restore PC Wi-Fi; do not reinstall the save.';
  if(error===permissionBlocked)help=permissionHelp;
  else if(current.lastAction==='permissions'&&error)help='Check the Wi-Fi permissions on this PC and try again.';
  text('status-help',help);
  text('network-warning',current.networkWarning||'');$('network-warning').hidden=!saveRecoveryWarning;
  text('error',globalThis.IZ2S_IZ2SCIV.errorSummary(error,t));
  $('error').hidden=!error;
  text('address',current.host?t(connectionVerified?'Verified console:':'Last known console:')+' '+current.host:'');$('address').hidden=!current.host;
  $('restore-network').hidden=!recovering;$('restore-network').disabled=locked;
  $('progress').hidden=!current.busy;
  if(current.busy&&current.phase==='start'&&current.networkStage==='sending'&&current.progress?.total){$('progress').value=Math.round(100*current.progress.line/current.progress.total);}
  else if(installing&&current.networkStage!=='restoring'&&current.operationProgress?.stage==='transferring')$('progress').value=current.operationProgress.percent;
  else $('progress').removeAttribute('value');
  const nextAction=globalThis.IZ2S_IZ2SCIV.pcAction(current),radios=setup.radios||[];
  const wifiReady=setup.capabilitiesReady&&setup.networkManager&&radios.includes(current.phy);
  const readyCount=[setup.keysReady,setup.dependenciesReady,wifiReady].filter(Boolean).length;
  const pcLabels={keys:'Choose prod.keys',prepare:'Prepare PC',permissions:'Allow Wi-Fi access',refresh:'Check again',radio:'Choose Wi-Fi adapter',continue:'Continue to connection',unsupported:'Linux is required'};
  const pcHelp={keys:'Choose your prod.keys. IZ2S Platform will validate it before saving.',prepare:'The components will be installed automatically. This may take a few minutes.',permissions:'The next action opens a Linux administrator prompt for the network helper.',refresh:!setup.networkManager?'Start NetworkManager on this PC, then check again.':'Connect a Wi-Fi adapter to this PC, then check again.',radio:'Choose the adapter that will connect to the console lobby.',continue:'PC setup is complete. Continue opens step 3 only. Nothing is sent to the console until you confirm the fresh lobby and click Connect and install save.',unsupported:'First setup requires native Linux. Open IZ2S Platform on a Linux PC with Wi-Fi.'};
  text('pc-state',keyLoading?'Checking prod.keys…':current.busy?(phases[current.phase]||'Please wait…'):t('{count} of 3 ready').replace('{count}',readyCount));
  $('pc-state').dataset.ready=String(nextAction==='continue');
  text('pc-action',keyLoading?'Checking prod.keys…':current.busy?'Please wait…':pcLabels[nextAction]);
  $('pc-action').disabled=state.preview?serverOffline:locked||nextAction==='unsupported';
  const restricted=!state.preview&&nextAction==='permissions'&&setup.restrictedLaunch;
  $('permission-help').hidden=!restricted||error===permissionBlocked;
  if(restricted){
   $('pc-action').disabled=true;
   text('permission-help',t(permissionBlocked)+' '+t(permissionHelp));
  }
  if(state.preview)text('pc-action','Continue to connection');
  text('pc-help',pcHelp[nextAction]);
  for(const [id,ready] of [['keys',setup.keysReady],['tools',setup.dependenciesReady],['wifi',wifiReady]]){
   $('check-'+id).dataset.ready=String(!!ready);
   text(id+'-state',ready?(id==='keys'?'Saved and verified':'Ready'):'Needs setup');
  }
  text('keys-file',setup.keysReady?(keyName||'prod.keys'):'No file added yet.');
  $('keys-replace').hidden=!setup.keysReady;
  text('keys-feedback',keyError?(t('File was not imported.')+' '+t(keyError)+(setup.keysReady?' '+t('The previously saved file is still in use.') : '')):keyLoading?'Checking prod.keys…':keyImported?'File saved and verified. You do not need to select it again.':'');
  $('keys-feedback').hidden=!keyError&&!keyLoading&&!keyImported;
  $('keys-feedback').dataset.error=String(!!keyError);
  $('keys-feedback').setAttribute('role',keyError?'alert':'status');
  text('radio-state',radios.length===1?t('Wi-Fi adapter: {name} · selected automatically').replace('{name}',radios[0]):radios.length?'Select a Wi-Fi adapter below.':'No Wi-Fi radio found');
  $('radio-state').dataset.ready=String(!!current.phy&&radios.includes(current.phy));
  $('radio-field').hidden=!radios.length||(radios.length===1&&radios[0]===current.phy);
  text('system-state','Linux: '+t(setup.supported?'Ready':'Required')+' · NetworkManager: '+t(setup.networkManager?'Ready':'Required'));
  $('system-state').dataset.ready=String(!!setup.supported&&!!setup.networkManager);
  const nextRadio=JSON.stringify([radios,current.phy,t('Choose Wi-Fi adapter')]);
  if(radioStamp!==nextRadio){radioStamp=nextRadio;$('radio').replaceChildren();
   if(radios.length>1){const option=document.createElement('option');option.value='';option.textContent=t('Choose Wi-Fi adapter');$('radio').append(option);}
   for(const value of radios.length?radios:['']){const option=document.createElement('option');option.value=value;option.textContent=value||t('No Wi-Fi radio found');$('radio').append(option);}
   $('radio').value=current.phy||(radios.length===1?radios[0]:'')||'';
  }
  if(wasInitialized&&previousStep!==step)focusStep();
 }
 function activityLog(state,full){
  const entries=state.log||[];if(full)return entries;
  const result=[];
  for(const entry of entries){
   let message;
   const phase=/^IZ2SCiv: (.+)$/.exec(entry.message)?.[1];
   const progress=/^Sending payload: (\d+)%/.exec(entry.message),host=/^Game loader found at ([\d.]+):/.exec(entry.message);
   if(progress){
    const row={...entry,message:t('Sending initial loader: {percent}%').replace('{percent}',progress[1]),progress:true};
    if(result.at(-1)?.progress)result[result.length-1]=row;else result.push(row);
    continue;
   }
   if(phase&&phases[phase])message=t(phases[phase]);
   else if(entry.message===state.iz2sciv?.error||/^Error:|^LDN delivery stopped:/.test(entry.message))
    message=globalThis.IZ2S_IZ2SCIV.errorSummary(entry.message,t).split('\n')[0];
   else if(host)message=t('Game loader found: {address}').replace('{address}',host[1]);
   else if(entry.message.startsWith('Remote JS Loader verified'))message=t('Game loader connection verified.');
   else if(entry.message.startsWith('[net] Restoring'))message=t('Restoring PC Wi-Fi…');
   else if(entry.message==='CIV7_LDN_NETWORK_RESTORED')message=t('PC Wi-Fi restored.');
   else if(entry.message==='Lobby joined.')message=t('Console lobby joined.');
   else if(entry.message==='CIVSWITCH_LOADER_TIMEOUT')message=t('Game loader did not respond. See Full output for details.');
   else if(entry.message==='=== KAIHEN IS RUNNING ===')message=t('KaiHEN started. Follow the console steps to open the menu.');
   if(message)result.push({...entry,message});
  }
  return result;
 }
 return {render,activityLog};
}};
