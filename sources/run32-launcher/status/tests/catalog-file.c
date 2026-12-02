/* Compile with -D__SWITCH2__ and the SDK shim, ASan/UBSan. */
#define _DEFAULT_SOURCE
#include <limits.h>
#include <stdlib.h>
#include <switch.h>
#include "catalog-file.h"
static unsigned cases;
static void reset(void){
 assert(!sdk_live);sdk_calls=sdk_fail_at=sdk_memory_once=sdk_memory_always=0;
 sdk_short=sdk_oversized=sdk_missing=0;cases++;
}
int main(void){
 char tmp[]="/tmp/iz2-catalog-file-XXXXXX";assert(mkdtemp(tmp)&&!chdir(tmp)&&!mkdir("sdmc:",0700));
 u8 data[0x3070],out[sizeof data];for(size_t i=0;i<sizeof data;i++)data[i]=(u8)(i*13);
 FILE *f=fopen("sdmc:/probe.nro","wb");assert(f&&fwrite(data,1,sizeof data,f)==sizeof data&&!fclose(f));
 assert(!symlink("probe.nro","sdmc:/link.nro"));
 IzCatalogFile file;
 reset();assert(!catalog_open(&file,"romfs:/probe.nro"));
 reset();sdk_missing=1;assert(!catalog_open(&file,"sdmc:/probe.nro")&&!catalog_regular("sdmc:/probe.nro"));
 reset();assert(!catalog_open(&file,"sdmc:/missing.nro"));
 reset();assert(!catalog_open(&file,"sdmc:/")&&!catalog_regular("sdmc:/"));
 reset();assert(!catalog_open(&file,"sdmc:/link.nro")&&!catalog_regular("sdmc:/link.nro"));
 reset();assert(catalog_regular("sdmc:/probe.nro"));
 for(unsigned failure=1;failure<=2;failure++){
  reset();sdk_fail_at=failure;assert(!catalog_open(&file,"sdmc:/probe.nro")&&!sdk_live);
 }
 reset();assert(catalog_open(&file,"sdmc:/probe.nro")&&file.bytes==sizeof data);
 assert(catalog_read(&file,0,out,sizeof out)==sizeof out&&!memcmp(data,out,sizeof data));
 assert(catalog_read(&file,71,out,63)==63&&!memcmp(data+71,out,63));
 unsigned calls=sdk_calls;assert(!catalog_read(&file,UINT64_MAX,out,1));
 assert(!catalog_read(&file,sizeof data,out,1)&&sdk_calls==calls);assert(catalog_close(&file));
 reset();assert(catalog_open(&file,"sdmc:/probe.nro"));sdk_fail_at=sdk_calls+1;
 assert(!catalog_read(&file,0,out,128));assert(catalog_close(&file));
 reset();assert(catalog_open(&file,"sdmc:/probe.nro"));sdk_memory_once=1;
 assert(catalog_read(&file,0,out,sizeof out)==sizeof out&&!memcmp(data,out,sizeof data));assert(catalog_close(&file));
 reset();assert(catalog_open(&file,"sdmc:/probe.nro"));sdk_memory_always=1;
 assert(!catalog_read(&file,0,out,sizeof out));assert(catalog_close(&file));
 reset();assert(catalog_open(&file,"sdmc:/probe.nro"));sdk_oversized=1;
 assert(!catalog_read(&file,0,out,sizeof out));assert(catalog_close(&file));
 reset();assert(catalog_open(&file,"sdmc:/probe.nro"));sdk_short=1;
 assert(catalog_read(&file,0,out,128)==17&&!memcmp(data,out,17));assert(catalog_close(&file));
 reset();assert(catalog_open(&file,"sdmc:/probe.nro"));sdk_memory_once=sdk_short=1;
 assert(catalog_read(&file,0,out,sizeof out)==17&&!memcmp(data,out,17));assert(catalog_close(&file));
 reset();assert(catalog_open(&file,"sdmc:/probe.nro"));sdk_memory_once=1;sdk_fail_at=sdk_calls+3;
 assert(catalog_read(&file,0,out,sizeof out)==4096&&!memcmp(data,out,4096));assert(catalog_close(&file));
 assert(!sdk_live&&!fsdevCommitDevice("sdmc"));
 assert(!unlink("sdmc:/probe.nro")&&!unlink("sdmc:/link.nro")&&!rmdir("sdmc:"));assert(!chdir("/")&&!rmdir(tmp));
 printf("{\"passed\":true,\"cases\":%u,\"scope\":\"SDK reader fault injection; ASan/UBSan\"}\n",cases);
}
