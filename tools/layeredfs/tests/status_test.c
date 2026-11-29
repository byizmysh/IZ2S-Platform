// SPDX-License-Identifier: GPL-2.0-or-later
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../probe/status.h"

static unsigned protocol, phase, fail, closed, lfs_calls, launch_calls;
static Result initialization, lfs_result;
Result kaihenGetRoSession(Service *s) { s->handle=1; return fail==1; }
Result kaihenOpenHomebrewSession(Service *r, Service *h) { assert(r->handle==1); h->handle=2; return fail==2; }
Result henGetStatus(Service *s, HenStatus *out) {
    assert(s->handle==2); out->protocol_version=protocol; out->initialization_result=initialization; return fail==3;
}
Result henGetLayeredFsStatus(Service *s, HenLayeredFsStatus *out) {
    assert(s->handle==2); lfs_calls++; out->phase=phase; out->result=lfs_result; return fail==4;
}
Result henGetApplicationLaunchStatus(Service *s, HenApplicationLaunchStatus *out) {
    assert(s->handle==2); launch_calls++; out->overlay_files=4; return fail==5;
}
void serviceClose(Service *s) { assert(s->handle==2); closed++; }
static void reset(void) {
    protocol=13; phase=10; fail=closed=lfs_calls=launch_calls=0; initialization=lfs_result=0;
}
int main(void) {
    _Static_assert(sizeof(HenLayeredFsStatus)==16, "public status wire ABI");
    _Static_assert(sizeof(HenStatus)==16, "public HEN wire ABI");
    _Static_assert(HenHomebrewCommand_GetLayeredFsStatus==24, "documented command");
    reset(); IzLayeredFsSnapshot s=izLayeredFsQuery();
    assert(s.ready && closed==1 && lfs_calls==1 && launch_calls==1);
    for (unsigned old=0; old<2; ++old) {
        reset(); protocol=old?14:7; s=izLayeredFsQuery();
        assert(!s.ready && !lfs_calls && !launch_calls && closed==1);
        assert(!strcmp(s.state,"protocol-unsupported"));
    }
    for (unsigned error=1; error<=5; ++error) {
        reset(); fail=error; s=izLayeredFsQuery();
        assert(closed==(error>=3));
        if (error<5) assert(!s.ready);
        if (error<4) assert(!lfs_calls);
        if (error<=4) assert(!launch_calls);
    }
    reset(); initialization=1; s=izLayeredFsQuery(); assert(!s.ready && !lfs_calls && closed==1);
    for (unsigned p=0;p<16;p++) {
        reset(); phase=p; s=izLayeredFsQuery(); assert(s.ready==(p==10)); assert(closed==1);
    }
    reset(); lfs_result=1; s=izLayeredFsQuery();
    assert(!s.ready && !strcmp(s.state,"inconsistent-ready-result"));
    puts("status API: readiness, ABI gating, failure paths and ownership passed");
}
