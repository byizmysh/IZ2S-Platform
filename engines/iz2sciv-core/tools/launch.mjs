// All interactive installation goes through the unified Linux panel.
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {spawn} from 'node:child_process';
const ROOT=path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
async function child(file,args=[]){
 await new Promise((resolve,reject)=>{
  const task=spawn(process.execPath,[file,...args],{cwd:ROOT,stdio:'inherit'});
  task.once('error',reject);
  task.once('exit',(code,signal)=>code===0?resolve():reject(Error('Loader stopped: '+(signal||code))));
 });
}
export async function main(args=process.argv.slice(2)){
 const [mode='launch',...extra]=args;
 if(mode==='--help'||mode==='-h'){
  console.log('IZ2S 0.5.0 - fast: ./iz2sciv.sh [launch|install|setup|prepare-sd|build|check]\n' +
   'launch/install/setup open the unified Linux panel: LDN → verified save → normal Wi-Fi.\n' +
   'prepare-sd/build/check are offline developer commands.');return;
 }
 if(extra.length)throw Error('Use the unified panel connection settings; IP handoff is not supported.');
 if(mode==='check')return child(path.join(ROOT,'tools/check.mjs'));
 if(mode==='prepare-sd')return child(path.join(ROOT,'tools/sd-package.mjs'));
 if(mode==='build'){
  await child(path.join(ROOT,'tools/build.mjs'));
  return child(path.join(ROOT,'tools/persist-build.mjs'),['--chain']);
 }
 if(!['launch','install','setup'].includes(mode))throw Error('Unknown mode; use --help');
 return child(path.resolve(ROOT,'../../start.cjs'));
}
if(process.argv[1]&&path.resolve(process.argv[1])===fileURLToPath(import.meta.url))
 main().catch(error=>{console.error(error.message);process.exitCode=1;});
