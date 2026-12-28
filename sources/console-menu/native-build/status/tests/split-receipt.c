#include <assert.h>
#include <stdio.h>
#include "split-receipt.h"

static uint8_t data[800000];
static void check(size_t bytes, size_t exit_at, size_t returned, size_t error,
                  size_t wrong_size) {
    memset(data,0,sizeof data);
    Ns1PortableRuntimeExit status = {1,sizeof status,1,NS1_EXIT_MAIN_CLOSED,0,1,(uint64_t)-5};
    memcpy(data+exit_at,&status,sizeof status);
    uint64_t one = 1;
    memcpy(data+returned,&one,sizeof one);
    assert(split_receipt_complete(bytes,data,returned+8,-5));
    assert(!split_receipt_complete(bytes,data,returned+7,-5));
    assert(!split_receipt_complete(wrong_size,data,sizeof data,-5));
    assert(!split_receipt_complete(0,data,sizeof data,-5));
    assert(!split_receipt_complete(bytes,data,sizeof data,0));
    assert(!split_receipt_complete(bytes,NULL,sizeof data,-5));
    memcpy(data+error,&one,sizeof one);
    assert(!split_receipt_complete(bytes,data,sizeof data,-5));
    memset(data+error,0,8);
    status.live_threads=1;
    memcpy(data+exit_at,&status,sizeof status);
    assert(!split_receipt_complete(bytes,data,sizeof data,-5));
    status.live_threads=0;
    status.cleanup_stage=NS1_EXIT_STARTUP_CLOSED;
    memcpy(data+exit_at,&status,sizeof status);
    assert(!split_receipt_complete(bytes,data,sizeof data,-5));
    memset(data+returned,0,8);
    assert(split_receipt_complete(bytes,data,sizeof data,-5));
    status.memory_release_returned=0;
    memcpy(data+exit_at,&status,sizeof status);
    assert(!split_receipt_complete(bytes,data,sizeof data,-5));
}
int main(void) {
    check(IZ_SPLIT_ENGINE_BYTES,648672,722776,722768,IZ_SPLIT_DISPLAY_BYTES);
    check(IZ_SPLIT_V51_BYTES,648672,722776,722768,IZ_SPLIT_DISPLAY_BYTES);
    check(IZ_SPLIT_DISPLAY_BYTES,648736,722840,722832,IZ_SPLIT_ENGINE_BYTES);
    puts("PASS: per-image shutdown receipts, wrong layout, truncation, active threads and GPU errors");
}
