// Explicit offline export of the bundled stock KaiHEN + IZ2S menu kit.
import fs from 'node:fs/promises';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {createRequire} from 'node:module';
import {randomUUID} from 'node:crypto';
const require=createRequire(import.meta.url);
const engine=path.resolve(path.dirname(fileURLToPath(import.meta.url)),'..');
const platform=path.resolve(engine,'../..');
export const FILENAME='iz2sciv-core-sd.zip';
export async function getSdPackage(){
 const result=await require('../../../core/packages/bundled-sd.cjs').read(platform);
 if(!result)throw Error('Missing bundled stock SD package');
 return {filename:FILENAME,bytes:result.bytes,sha256:result.sha256};
}
export const buildSdPackage=getSdPackage;
export async function writeSdPackage(){
 const result=await getSdPackage(),output=path.join(engine,'dist',FILENAME),tmp=output+'.'+randomUUID();
 await fs.mkdir(path.dirname(output),{recursive:true});
 try{await fs.writeFile(tmp,result.bytes,{flag:'wx'});await fs.rename(tmp,output);}
 finally{await fs.rm(tmp,{force:true});}
 return {...result,path:output};
}
if(process.argv[1]&&path.resolve(process.argv[1])===fileURLToPath(import.meta.url))
 writeSdPackage().then(r=>console.log(r.path+'\nSHA-256: '+r.sha256)).catch(e=>{console.error(e.message);process.exitCode=1;});
