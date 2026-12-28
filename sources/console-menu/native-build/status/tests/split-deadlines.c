#include <assert.h>
#include <stdio.h>
#include "../../native/split-runtime-host.h"

static uint32_t poll(void *ctx, void *ticket, bool *finished)
{
    (void)ctx;
    assert(ticket);
    *finished=false;
    return 0;
}

int main(void)
{
    static Ns1SplitMailbox frames[2];
    static uint8_t target[NS1_SPLIT_FRAME_BYTES];
    IzSplitRuntimeProvider runtime={.poll=poll};
    IzSplitContainer container={.mask=3};
    for(unsigned slot=0;slot<2;++slot) {
        ns1_split_initialize(&frames[slot]);
        container.pane[slot].frames=&frames[slot];
        container.pane[slot].ticket=&frames[slot];
    }
#define STEP(slot,t) split_container_poll(&runtime,&container,slot,t,100,target,17)
    assert(STEP(2,1).error==17);
    assert(!STEP(0,1).error && !STEP(1,1).error);
    ns1_split_set_phase(&frames[0],NS1_SPLIT_STARTING,0);
    assert(!STEP(0,95).error);
    assert(!STEP(0,150).error);
    assert(STEP(1,150).error==17);
    ns1_split_set_phase(&frames[0],NS1_SPLIT_RUNNING,0);
    assert(STEP(0,189).began);
    assert(!STEP(0,268).error);
    assert(STEP(0,289).error==IZ_SPLIT_NO_FRAME);
    ns1_split_set_phase(&frames[1],NS1_SPLIT_STARTING,0);
    assert(!STEP(1,155).error);
    assert(!STEP(1,190).error);
    assert(STEP(1,255).error==17);
    container=(IzSplitContainer){.mask=3};
    for(unsigned i=0;i<2;i++) {
        container.pane[i].frames=frames+i;
        container.pane[i].ticket=frames+i;
        ns1_split_initialize(frames+i);
        ns1_split_set_phase(frames+i,NS1_SPLIT_RUNNING,0);
        assert(STEP(i,1).began);
    }
    frames[0].startup_pages=4096;
    frames[1].startup_pages=255;
    assert(!STEP(0,15).error && !STEP(1,15).error);
    assert(STEP(1,101).error==IZ_SPLIT_NO_FRAME);
    frames[0].startup_pages+=7;
    assert(!STEP(0,214).error && STEP(0,215).error==IZ_SPLIT_NO_FRAME);
    // New session. Even steady growth must eventually time out.
    container.since[0]=0;
    for(unsigned i=0;i<10;i++) {
        frames[0].startup_pages+=8;
        assert(!STEP(0,1000+100*i).error);
    }
    frames[0].startup_pages+=8;
    assert(STEP(0,2000).error==IZ_SPLIT_NO_FRAME);
    // A clock reset must not turn a backwards step into a huge timeout.
    assert(!STEP(0,80).error);
    frames[0].startup_pages=NS1_SPLIT_STARTUP_DONE;
    assert(!STEP(0,279).error && STEP(0,280).error==IZ_SPLIT_NO_FRAME);
    // A complete frame at the boundary takes priority. Seal future hints.
    frames[0].startup_pages=5000;
    frames[0].frame_number=1;
    frames[0].frame_state=NS1_SPLIT_READY;
    assert(STEP(0,1080).first_frame && frames[0].startup_pages==NS1_SPLIT_STARTUP_DONE);
    assert(!STEP(0,5000).error);
    puts("PASS: independent progress, bounded idle grace, absolute startup cap and frame at boundary");
    puts("PASS: independent placement, startup and first-frame deadlines stay bounded");
}
