#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <errno.h>

// The server binds only to the current LAN address. Reopen it after the
// network worker exits on an address change, without reviving a manual stop.
typedef struct {
    uint64_t due, since;
    unsigned attempts;
    bool live;
} IzFtpRetry;

static bool iz_ftp_retry_due(IzFtpRetry *r, uint64_t now, uint64_t hz,
                             bool running, bool manual, bool ready) {
    if (manual) {
        *r = (IzFtpRetry){0};
        return false;
    }
    if (running) {
        if (!r->live) r->since = now;
        r->live = true;
        r->due = 0;
        if (now - r->since >= 10 * hz) r->attempts = 0;
        return false;
    }
    if (r->live) {
        r->live = false;
        if (r->attempts < 5) r->due = now + (hz << r->attempts);
    }
    if (!ready || !r->due || now < r->due) return false;
    r->due = 0;
    r->attempts++;
    return true;
}

static void iz_ftp_retry_result(IzFtpRetry *r, uint64_t now, uint64_t hz,
                                uint32_t rc, bool running) {
    r->live = running;
    r->since = now;
    // NIFM may still be negotiating DHCP after undocking.
    bool transient = rc == 0x2586e || rc == EADDRNOTAVAIL || rc == ENETDOWN ||
                     rc == ENETUNREACH || rc == ENOTCONN || rc == EADDRINUSE;
    r->due = !running && transient && r->attempts < 5 ? now + (hz << r->attempts) : 0;
}
