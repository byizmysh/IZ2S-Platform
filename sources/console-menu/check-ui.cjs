const {chromium}=require(process.env.HOME+'/.cache/ms-playwright-go/1.57.0/package');
const {spawn}=require('node:child_process'),assert=require('node:assert/strict');
const fs=require('node:fs/promises');
(async()=>{
 const server=spawn('./preview.sh',['--no-open'],{stdio:['ignore','pipe','pipe']});
 let browser;
 try{
  let state;
  for(let i=0;i<80;i++){
   await new Promise(r=>setTimeout(r,150));
   try {const x=JSON.parse(await fs.readFile('data/state/preview-window.json'));if(x.pid===server.pid && x.preview){state=x; break;}}catch{}
  }
  assert(state,'Preview did not start');
  browser=await chromium.launch({executablePath:'/usr/bin/chromium',headless:true});
  const page=await browser.newPage({locale:'ru-RU',viewport:{width:1366,height:850}});
  const errors=[];
  page.on('pageerror',e=>errors.push(e.message));
  page.setDefaultTimeout(7500);
  await page.addInitScript(()=>localStorage.setItem('run21.language','ru'));
  await page.goto(state.url);
  await page.waitForTimeout(1400);
  console.log('UI errors:',errors,'title:',await page.title());
  console.log((await page.locator('body').innerText()).slice(0,440));
  await page.locator('#iz2sciv-view-setup').click();
  await page.locator('#iz2sciv-step-1').click();
  assert.equal(await page.locator('[name=iz2sciv-boot-mode],[name=addon-mode]').count(),0);
  await page.locator('.civ-startup-note summary').click();
  for(const width of [1366,390]){
   await page.setViewportSize({width,height:850});
   await page.screenshot({path:__dirname+'/build/ui-'+width+'.png'});
   assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),'layout overflow '+width);
  }
  await page.setViewportSize({width:1366,height:850});
  const download=page.waitForEvent('download',{timeout:20000});
  await page.locator('#iz2sciv-download-sd').click();
  const file=await download;
  assert.equal(file.suggestedFilename(),'iz2sciv-core-sd.zip');
  assert.equal(await file.failure(),null);
  const bytes=await fs.readFile(await file.path());
  assert(bytes.equals(await fs.readFile('iz2sciv-core-sd.zip')));
  console.log('ZIP verified',bytes.length);
  await page.locator('#kaihen-menu-tool summary').click();
  await page.locator('#kaihen-menu-tool [data-view=addon]').click();
  await page.locator('#addon-apply').waitFor();
  console.log((await page.locator('#addon').innerText()).slice(0,300));
  assert.deepEqual(errors,[]);
 }finally{if(browser)await browser.close();server.kill();}
})().catch(err=>{console.error(err.message.slice(0,350).replace(/#\w{16,}/g,'#…'));process.exitCode=1;});
