#ifndef IZ_SPLIT_RUNTIME_HOST_H
#define IZ_SPLIT_RUNTIME_HOST_H

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include "native_input_mailbox.h"
#include "split_runtime_mailbox.h"

enum {
    IZ_SPLIT_STARTUP_LIMIT = 10,
    IZ_SPLIT_NO_FRAME = 0xe91c,
    IZ_SPLIT_EARLY_EXIT = 0xe91d,
};

/* The platform resolves the catalog token and starts an offscreen runtime.
 * A non-null ticket owns both mailboxes until join proves teardown. In
 * particular, a terminal status inside the frame mailbox is not a join. */
typedef struct {
    void *context;
    bool (*supports)(void *context, uint32_t token);
    uint32_t (*start)(void *context, uint32_t token, Ns1SplitMailbox *frames,
                      Ns1NativeInputMailbox *input, void **ticket);
    uint32_t (*poll)(void *context, void *ticket, bool *finished);
    uint32_t (*join)(void *context, void *ticket, uint32_t *exit_code);
    uint32_t (*mount)(uint32_t token, Ns1SplitMailbox *frames, void **storage);
    uint32_t (*unmount)(void *storage, bool *finished);
    uint32_t (*check)(void *storage, bool *ready);
} IzSplitRuntimeProvider;

typedef struct {
    void *ticket;
    void *storage;
    Ns1SplitMailbox *frames;
    Ns1NativeInputMailbox input;
    Ns1SplitTouch last_touch;
    uint32_t token, exit_code;
} IzSplitNro;

static inline uint32_t split_nro_mount(const IzSplitRuntimeProvider *provider,
                                       IzSplitNro *pane, uint32_t token, uint32_t unavailable)
{
    pane->token = token;
    pane->frames = (Ns1SplitMailbox *)malloc(sizeof *pane->frames);
    if (!pane->frames) return unavailable;
    ns1_split_initialize(pane->frames);
    pane->last_touch.count = 0;
    ns1_input_initialize(&pane->input, NS1_INPUT_BUTTONS | NS1_INPUT_AXES | NS1_INPUT_ATTRIBUTES);
    if (provider->mount) {
        const uint32_t mount = provider->mount(token, pane->frames, &pane->storage);
        if (mount) return mount;
        if (!pane->storage || !pane->frames->file_mailbox) return unavailable;
    }
    return 0;
}

/* The session is the sole owner of both endpoints. A mount may start a
 * storage check, never a guest. A provider can start producing frames as
 * soon as start() returns, so check the entire pair before either start. */
typedef struct {
    IzSplitNro pane[2];
    unsigned mask, unchecked, starting, started, seen, stopping;
    uint64_t since[2], last_growth[2];
    uint32_t observed[2];
} IzSplitContainer;

static inline uint32_t split_container_open(const IzSplitRuntimeProvider *provider,
                                            IzSplitContainer *session, unsigned slot,
                                            uint32_t token, uint32_t unavailable)
{
    if (slot >= 2 || !(session->mask & (1u << slot)) || !token || session->pane[slot].frames)
        return unavailable;
    uint32_t rc = split_nro_mount(provider, &session->pane[slot], token, unavailable);
    if (!rc && provider->check) session->unchecked |= 1u << slot;
    return rc;
}

/* Main thread only. No waiting, no repeated checks of completed files.
 * A failed mount or partial start is drained by the same normal stop path. */
static inline uint32_t split_container_begin(const IzSplitRuntimeProvider *provider,
                                             IzSplitContainer *session, unsigned *slot,
                                             uint32_t unavailable)
{
    for (unsigned i = 0; i < 2; i++) {
        unsigned bit = 1u << i;
        if (!(session->unchecked & bit)) continue;
        *slot = i;
        bool ready = false;
        uint32_t rc = provider->check(session->pane[i].storage, &ready);
        if (rc) return rc;
        if (ready) session->unchecked &= ~bit;
    }
    if (session->unchecked) return 0;
    for (unsigned i = 0; i < 2; i++) {
        if (!(session->mask & (1u << i))) continue;
        IzSplitNro *pane = &session->pane[i];
        *slot = i;
        if (!pane->frames || pane->ticket || ns1_split_stop_requested(pane->frames))
            return unavailable;
        uint32_t rc = provider->start(provider->context, pane->token, pane->frames,
                                      &pane->input, &pane->ticket);
        if (rc || !pane->ticket) return rc ? rc : unavailable;
    }
    return 0;
}

/* Only complete frames leave the container. A missing frame is normal
 * between updates. Keep the last texture and continue polling its peer. */
typedef struct {
    uint32_t error;
    bool finished, uploaded, first_frame, began;
    const char *failure;
} IzSplitFrame;

static inline IzSplitFrame split_container_poll(const IzSplitRuntimeProvider *provider,
                                                IzSplitContainer *session, unsigned slot,
                                                uint64_t now, uint64_t timeout, void *target,
                                                uint32_t unavailable)
{
    IzSplitFrame event = {0};
    if (slot >= 2 || !(session->mask & (1u << slot))) {
        event.error = unavailable;
        return event;
    }
    const unsigned bit = 1u << slot;
    IzSplitNro *guest = &session->pane[slot];
    if (!guest->ticket || !guest->frames || session->unchecked || (session->stopping & bit)) {
        event.error = unavailable;
        return event;
    }
    event.error = provider->poll(provider->context, guest->ticket, &event.finished);
    uint64_t *since = &session->since[slot];
    if (!*since || now < *since || now < session->last_growth[slot]) {
        *since = now;
        session->last_growth[slot] = now;
    }
    const uint32_t phase = __atomic_load_n(&guest->frames->phase, __ATOMIC_ACQUIRE);
    /* Waiting for the shared snapshot and placing a worker must not spend
       that worker's app-load budget. Only reset once per real stage. */
    if (!((session->starting | session->started) & bit) && phase == NS1_SPLIT_STARTING) {
        *since = now;
        session->starting |= bit;
    }
    /* STARTING covers loading the NRO and creating its renderer. Charge
       its first-frame budget only once the application can actually run. */
    if (!(session->started & bit) && phase == NS1_SPLIT_RUNNING) {
        *since = now;
        session->started |= bit;
        session->last_growth[slot] = now;
        event.began = true;
    }
    if (!event.error && phase == NS1_SPLIT_FAILED) {
        event.error = __atomic_load_n(&guest->frames->error, __ATOMIC_RELAXED);
        if (!event.error) event.error = unavailable;
    }
    if (!event.error && !event.finished &&
        ns1_split_take(guest->frames, target, NS1_SPLIT_FRAME_BYTES)) {
        event.uploaded = true;
        event.first_frame = !(session->seen & bit);
        session->seen |= bit;
        if (event.first_frame)
            __atomic_store_n(&guest->frames->startup_pages,NS1_SPLIT_STARTUP_DONE,__ATOMIC_RELAXED);
    }
    if (!(session->seen & bit)) {
        if (event.error || event.finished) {
            event.failure = "split-before-frame-exit";
            if (!event.error) event.error = IZ_SPLIT_EARLY_EXIT;
        } else if (timeout && (session->started & bit)) {
            /* Only validated new page buckets buy time. Polls, repeated
             * accesses, other panes and setup cannot renew this lease.
             * Use division so clock frequency cannot overflow a product. */
            const uint32_t pages=__atomic_load_n(&guest->frames->startup_pages,__ATOMIC_RELAXED);
            const uint32_t prior=session->observed[slot];
            if (pages<=NS1_SPLIT_STARTUP_BUCKETS && pages>=256 && pages>=prior+8) {
                session->observed[slot]=pages;
                session->last_growth[slot]=now;
            }
            const unsigned grace=session->observed[slot]>=4096 ? 2 : 1;
            if ((now-*since)/timeout>=IZ_SPLIT_STARTUP_LIMIT || (now-session->last_growth[slot])/timeout>=grace) {
                event.failure="split-frame-timeout";
                event.error=IZ_SPLIT_NO_FRAME;
            }
        } else if (timeout && now - *since >= timeout) {
            event.failure="split-prepare-timeout";
        }
        if (event.failure && !event.error) event.error = unavailable;
    }
    return event;
}

static inline uint32_t split_nro_stop(const IzSplitRuntimeProvider *provider, IzSplitNro *pane,
                                      uint32_t pending)
{
    if (pane->ticket) {
        ns1_split_request_stop(pane->frames);
        bool finished = false;
        uint32_t result = provider->poll(provider->context, pane->ticket, &finished);
        if (result) return result;
        if (!finished) return pending;

        result = provider->join(provider->context, pane->ticket, &pane->exit_code);
        if (result) return result;
        pane->ticket = NULL;
    }
    if (pane->storage) {
        bool finished = false;
        uint32_t result = provider->unmount(pane->storage, &finished);
        if (result) return result;
        if (!finished) return pending;
        pane->storage = NULL;
        pane->frames->file_mailbox = 0;
    }
    free(pane->frames);
    pane->frames = NULL;
    return 0;
}

#endif
