// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <kaihen.h>

typedef struct {
    const char *state;
    Result session_rc, status_rc, layeredfs_rc, launch_rc;
    bool status_queried, layeredfs_queried, launch_queried, ready;
    HenStatus hen;
    HenLayeredFsStatus layeredfs;
    HenApplicationLaunchStatus launch;
} IzLayeredFsSnapshot;

static inline IzLayeredFsSnapshot izLayeredFsQuery(void) {
    IzLayeredFsSnapshot out = {.state = "api-unavailable"};
    Service ro = {0}, hen = {0};
    out.session_rc = kaihenGetRoSession(&ro);
    if (R_FAILED(out.session_rc)) return out;
    out.session_rc = kaihenOpenHomebrewSession(&ro, &hen);
    if (R_FAILED(out.session_rc)) return out;
    out.status_queried = true;
    out.status_rc = henGetStatus(&hen, &out.hen);
    if (R_FAILED(out.status_rc)) goto done;
    // No speculative commands on the old IZ2S HEN or an unknown future ABI.
    if (out.hen.protocol_version != HEN_PROTOCOL_VERSION) {
        out.state = "protocol-unsupported";
        goto done;
    }
    if (R_FAILED(out.hen.initialization_result)) {
        out.state = "hen-initialization-failed";
        goto done;
    }
    out.layeredfs_queried = true;
    out.layeredfs_rc = henGetLayeredFsStatus(&hen, &out.layeredfs);
    if (R_FAILED(out.layeredfs_rc)) goto done;
    static const char *const names[] = {
        "waiting", "preparing", "installing-tail", "growing-heap",
        "staging-image", "cleaning-image", "mapping-code", "testing-code",
        "verifying-code", "activating", "ready", "failed", "unsafe", "disabled"
    };
    out.state = (unsigned)out.layeredfs.phase < sizeof(names)/sizeof(names[0])
        ? names[out.layeredfs.phase] : "unknown-phase";
    out.ready = out.layeredfs.phase == HenLayeredFsPhase_Ready &&
                R_SUCCEEDED(out.layeredfs.result);
    if (out.layeredfs.phase == HenLayeredFsPhase_Ready && !out.ready)
        out.state = "inconsistent-ready-result";
    out.launch_queried = true;
    out.launch_rc = henGetApplicationLaunchStatus(&hen, &out.launch);
done:
    serviceClose(&hen);
    // ro is borrowed from hbloader; never close its handle.
    return out;
}
