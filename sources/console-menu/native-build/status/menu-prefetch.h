#pragma once
#include <stdatomic.h>

// Only the first run, before any menu callbacks or network services start.
// Do not access the context, GPU, font atlas or timing log from the worker.
extern void iz_ounce_apps_prefetch(void);
static Thread iz2_scan_thread;
static bool iz2_scan_started;
static atomic_bool iz2_scan_done;

static void iz2_scan_worker(void *unused){
    (void)unused;
    iz_ounce_apps_prefetch();
    atomic_store_explicit(&iz2_scan_done,true,memory_order_release);
}

// Avoid time slicing with the renderer. Stay within the SDK's documented
// core range and the host process's allowed set. If unavailable, keep the
// original serial scan rather than slowing down the loading screen.
static int iz2_scan_core(void){
    u64 allowed=0;
    if(R_FAILED(svcGetInfo(&allowed,InfoType_CoreMask,CUR_PROCESS_HANDLE,0)))return -1;
    unsigned render=svcGetCurrentProcessorNumber();
    for(unsigned i=0;i<4;i++){
        if(i!=render&&(allowed&(1u<<i)))return (int)i;
    }
    return -1;
}

static void iz2_scan_begin(void){
    int core=iz2_scan_core();
    atomic_store_explicit(&iz2_scan_done,false,memory_order_relaxed);
    if(core<0||R_FAILED(threadCreate(&iz2_scan_thread,iz2_scan_worker,NULL,NULL,256*1024,0x2c,core))){
        iz2_start_mark("catalog_sync");
        return;
    }
    if(R_FAILED(threadStart(&iz2_scan_thread))){
        threadClose(&iz2_scan_thread);
        iz2_start_mark("catalog_sync");
        return;
    }
    iz2_scan_started=true;
    iz2_start_mark("catalog_prefetch");
}

static void iz2_scan_join(void){
    if(!iz2_scan_started)return;
    iz2_start_mark("catalog_join");
    Result rc=threadWaitForExit(&iz2_scan_thread);
    // Even on an interrupted wait, never let the UI or teardown race SD I/O.
    while(!atomic_load_explicit(&iz2_scan_done,memory_order_acquire))
        svcSleepThread(1000000);
    if(R_FAILED(rc))rc=threadWaitForExit(&iz2_scan_thread);
    if(R_SUCCEEDED(rc))threadClose(&iz2_scan_thread);
    iz2_scan_started=false;
    iz2_start_mark("catalog_joined");
}
