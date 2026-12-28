// Exercise the startup handoff with a real thread, plus SDK error paths.
#include <assert.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdint.h>
typedef uint64_t u64;
enum {InfoType_CoreMask=0,CUR_PROCESS_HANDLE=1};
static unsigned active;
static u64 mask;
static int svcGetInfo(u64 *out,int what,int process,int index){
    assert(what==InfoType_CoreMask&&process==CUR_PROCESS_HANDLE&&!index);
    *out=mask;return !mask;
}
static unsigned svcGetCurrentProcessorNumber(void){return active;}
#include <time.h>
typedef int Result;
#define R_FAILED(rc) ((rc)!=0)
#define R_SUCCEEDED(rc) ((rc)==0)
typedef struct {pthread_t id;void (*run)(void *);} Thread;
static int failure, closes, waits, calls;
static atomic_bool graphics;
static void iz2_start_mark(const char *label){assert(label);}
static void svcSleepThread(long ns){nanosleep(&(struct timespec){.tv_nsec=ns},NULL);}
static void *entry(void *arg){((Thread*)arg)->run(NULL);return NULL;}
static int threadCreate(Thread *t,void (*fn)(void *),void *arg,void *stack,int size,int prio,int core){
    assert(!arg&&!stack&&size>0&&prio==0x2c&&core==1);
    t->run=fn;return failure==1;
}
static int threadStart(Thread *t){return failure==2?1:pthread_create(&t->id,NULL,entry,t);}
static int threadWaitForExit(Thread *t){
    ++waits;
    if(failure==3&&waits==1)return 1;
    return pthread_join(t->id,NULL);
}
static void threadClose(Thread *t){assert(t);++closes;}
#include "menu-prefetch.h"
void iz_ounce_apps_prefetch(void){
    while(!atomic_load(&graphics))svcSleepThread(100000);
    calls++;
}
int main(void){
    mask=0;assert(iz2_scan_core()==-1);
    mask=1;iz2_scan_begin();assert(!iz2_scan_started&&!closes);
    mask=8;assert(iz2_scan_core()==3);
    active=3;assert(iz2_scan_core()==-1);
    mask=5;assert(iz2_scan_core()==0);
    mask=7;active=0;
    for(failure=0;failure<=3;++failure){
        calls=closes=waits=0;
        atomic_store(&graphics,false);
        iz2_scan_begin();
        assert(iz2_scan_started==(failure==0||failure==3));
        atomic_store(&graphics,true);
        iz2_scan_join();
        iz2_scan_join(); // cleanup after a successful run is a no-op
        assert(!iz2_scan_started);
        assert(calls==(failure==0||failure==3));
        assert(closes==(failure!=1));
        assert(waits==(failure==3?2:calls));
    }
    puts("Catalog worker | allowed alternate core, single-core fallback, concurrent setup, create/start fallback, interrupted join and cleanup passed");
}
