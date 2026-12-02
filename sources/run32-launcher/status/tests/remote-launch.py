"""Exercise the exact native queue implementation, including cancel/reply races."""
from pathlib import Path
import subprocess,tempfile
native=Path(__file__).resolve().parents[2]/'native'
queue=(native/'apps.c').read_text().split('/* Worker prepares one explicit request;')[1]
queue='/* Worker prepares one explicit request;'+queue
stub=r'''
#include <assert.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <stdbool.h>
typedef uint64_t u64;
typedef struct {char path[512],arguments[1024];unsigned char header[128];size_t header_bytes;} IzOunceLaunch;
static bool read_header(FILE*f,void*h,size_t cap,size_t*n,u64*s){(void)f;(void)h;(void)cap;*n=128;*s=128;return true;}
static bool iz_nro_arguments(const char*p,char*a,size_t n){return snprintf(a,n,"%s",p)>0;}
static FILE* fake_open(const char*p,const char*m){(void)m;return strstr(p,"missing")?NULL:tmpfile();}
#define fopen fake_open
'''
main=r'''
int main(void){
 char path[512],args[516];IzOunceLaunch value;
 const unsigned char valid[]="sdmc:/iz2s/modules/app/launcher.nro\0--test";
 assert(iz_remote_parse(valid,sizeof valid,path,args));assert(!strcmp(args,"--test"));
 const unsigned char bad[]="sdmc:/iz2s/../x.nro\0";
 assert(!iz_remote_parse(bad,sizeof bad,path,args));
 for(size_t n=0;n<sizeof valid-1;n++)if(n!=sizeof valid-7)assert(!iz_remote_parse(valid,n,path,args));
 assert(iz_remote_offer(valid,sizeof valid)==EBUSY);
 iz_remote_enable(true);assert(!iz_remote_offer(valid,sizeof valid));
 assert(iz_remote_offer(valid,sizeof valid)==EBUSY);assert(!iz_remote_take(&value));
 iz_remote_reply(true);assert(iz_remote_take(&value));assert(!iz_remote_take(&value));
 assert(!strcmp(value.path,"sdmc:/iz2s/modules/app/launcher.nro"));
 assert(!iz_remote_offer(valid,sizeof valid));iz_remote_reply(false);assert(!iz_remote_take(&value));
 assert(!iz_remote_offer(valid,sizeof valid));iz_remote_enable(false);iz_remote_enable(true);
 iz_remote_reply(true);assert(!iz_remote_take(&value));
 assert(!iz_remote_offer(valid,sizeof valid));iz_remote_reply(true);iz_remote_enable(false);iz_remote_enable(true);assert(!iz_remote_take(&value));
 const unsigned char missing[]="sdmc:/missing.nro\0";
 assert(iz_remote_offer(missing,sizeof missing)==ENOENT);assert(!iz_remote_offer(valid,sizeof valid));iz_remote_reply(true);assert(iz_remote_take(&value));
 puts("remote parse and queue: PASS");
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'test.c';p.write_text(stub+queue+main)
 subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-Wno-misleading-indentation','-fsanitize=address,undefined','-I'+str(native),str(p),'-o',d+'/test'],check=True)
 subprocess.run([d+'/test'],check=True)
