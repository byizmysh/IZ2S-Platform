/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NS1_SPLIT_RUNTIME_MAILBOX_H
#define NS1_SPLIT_RUNTIME_MAILBOX_H

#include <stdint.h>
#include <stddef.h>
#include <string.h>

#define NS1_SPLIT_MAGIC UINT32_C(0x3152534e)
#define NS1_SPLIT_VERSION 5u
#define NS1_SPLIT_WIDTH 320u
#define NS1_SPLIT_HEIGHT 180u
#define NS1_SPLIT_STRIDE (NS1_SPLIT_WIDTH * 4u)
#define NS1_SPLIT_FRAME_BYTES (NS1_SPLIT_STRIDE * NS1_SPLIT_HEIGHT)
#define NS1_SPLIT_TOUCH_LIMIT 16u
#define NS1_SPLIT_TOUCH_WIDTH 1280u
#define NS1_SPLIT_TOUCH_HEIGHT 720u
#define NS1_SPLIT_PCM_RATE 48000u
#define NS1_SPLIT_PCM_CHANNELS 2u
#define NS1_SPLIT_PCM_FRAMES 1024u
#define NS1_SPLIT_PCM_SAMPLES (NS1_SPLIT_PCM_FRAMES * NS1_SPLIT_PCM_CHANNELS)
#define NS1_SPLIT_PCM_BYTES (NS1_SPLIT_PCM_SAMPLES * sizeof(int16_t))
#define NS1_SPLIT_PCM_BLOCKS 4u

enum {
    NS1_SPLIT_IDLE,
    NS1_SPLIT_STARTING,
    NS1_SPLIT_RUNNING,
    NS1_SPLIT_STOPPING,
    NS1_SPLIT_FINISHED,
    NS1_SPLIT_FAILED,
};
enum {
    NS1_SPLIT_EMPTY,
    NS1_SPLIT_WRITING,
    NS1_SPLIT_READY,
    NS1_SPLIT_READING,
};

typedef struct {
    uint32_t epoch;
    int16_t samples[NS1_SPLIT_PCM_SAMPLES];
} Ns1SplitPcmBlock;

/* Shared by one IZ2S pane and one runtime instance. Memory and the header
 * remain valid until the actual runtime worker is joined. Phase is display
 * status only. It never authorizes unloading code, context or device memory. */
typedef struct {
    uint32_t magic, version, bytes, reserved;
    uint32_t phase, stop, error, frame_state;
    uint64_t frame_number;
    uint8_t bgra[NS1_SPLIT_FRAME_BYTES];
    uint32_t touch_epoch, touch_count;
    uint64_t touch_points[NS1_SPLIT_TOUCH_LIMIT];
    uint32_t audio_epoch, audio_write, audio_read;
    Ns1SplitPcmBlock audio[NS1_SPLIT_PCM_BLOCKS];
    /* Optional monotonic startup hint in the previous alignment gap.
     * A zero-initialized older worker simply keeps the original deadline. */
    uint32_t startup_pages;
    /* Parent-owned file channel, initialized before starting the runtime. */
    uint64_t file_mailbox;
    uint64_t host_services;
} Ns1SplitMailbox;

#define NS1_SPLIT_STARTUP_DONE UINT32_MAX
#define NS1_SPLIT_STARTUP_BUCKETS 262144u
typedef char Ns1SplitStartupLayout[
    (sizeof(Ns1SplitMailbox)==247008 && offsetof(Ns1SplitMailbox,startup_pages)==246988 &&
     offsetof(Ns1SplitMailbox,file_mailbox)==246992) ? 1 : -1];

typedef struct {
    uint32_t id;
    uint16_t x, y;
} Ns1SplitTouchPoint;

typedef struct {
    uint32_t epoch, count;
    Ns1SplitTouchPoint points[NS1_SPLIT_TOUCH_LIMIT];
} Ns1SplitTouch;

static inline void ns1_split_initialize(Ns1SplitMailbox *mailbox)
{
    memset(mailbox, 0, sizeof *mailbox);
    mailbox->magic = NS1_SPLIT_MAGIC;
    mailbox->version = NS1_SPLIT_VERSION;
    mailbox->bytes = sizeof *mailbox;
}

static inline int ns1_split_valid(const Ns1SplitMailbox *mailbox)
{
    return mailbox && (uintptr_t)mailbox % 8 == 0 && mailbox->magic == NS1_SPLIT_MAGIC &&
           mailbox->version == NS1_SPLIT_VERSION && mailbox->bytes == sizeof *mailbox && !mailbox->reserved;
}

/* The launcher publishes complete contacts in the pane's own coordinates.
 * A zero count releases previous contacts, including when focus moves. */
static inline void ns1_split_publish_touch(Ns1SplitMailbox *mailbox, const Ns1SplitTouch *touch)
{
    const uint32_t count = touch->count <= NS1_SPLIT_TOUCH_LIMIT ? touch->count : 0;
    __atomic_fetch_add(&mailbox->touch_epoch, 1, __ATOMIC_SEQ_CST);
    for (uint32_t i = 0; i < count; i++) {
        const Ns1SplitTouchPoint *point = &touch->points[i];
        const uint64_t encoded = point->id | ((uint64_t)point->x << 32) | ((uint64_t)point->y << 48);
        __atomic_store_n(&mailbox->touch_points[i], encoded, __ATOMIC_SEQ_CST);
    }
    __atomic_store_n(&mailbox->touch_count, count, __ATOMIC_SEQ_CST);
    __atomic_fetch_add(&mailbox->touch_epoch, 1, __ATOMIC_SEQ_CST);
}

static inline int ns1_split_read_touch(const Ns1SplitMailbox *mailbox, Ns1SplitTouch *touch,
                                      uint32_t previous_epoch)
{
    const uint32_t epoch = __atomic_load_n(&mailbox->touch_epoch, __ATOMIC_SEQ_CST);
    if (epoch == previous_epoch || (epoch & 1)) return 0;
    const uint32_t count = __atomic_load_n(&mailbox->touch_count, __ATOMIC_SEQ_CST);
    if (count > NS1_SPLIT_TOUCH_LIMIT) return 0;
    touch->count = 0;
    for (uint32_t i = 0; i < count; i++) {
        const uint64_t encoded = __atomic_load_n(&mailbox->touch_points[i], __ATOMIC_SEQ_CST);
        const uint16_t x = (uint16_t)(encoded >> 32), y = (uint16_t)(encoded >> 48);
        if (x >= NS1_SPLIT_TOUCH_WIDTH || y >= NS1_SPLIT_TOUCH_HEIGHT) continue;
        touch->points[touch->count++] = (Ns1SplitTouchPoint){(uint32_t)encoded, x, y};
    }
    touch->epoch = epoch;
    return epoch == __atomic_load_n(&mailbox->touch_epoch, __ATOMIC_SEQ_CST);
}

static inline void ns1_split_request_stop(Ns1SplitMailbox *mailbox)
{
    __atomic_store_n(&mailbox->stop, 1, __ATOMIC_RELEASE);
}

static inline int ns1_split_stop_requested(const Ns1SplitMailbox *mailbox)
{
    return __atomic_load_n(&mailbox->stop, __ATOMIC_ACQUIRE) != 0;
}

/* One producer on the runtime audio thread, one consumer on the launcher
 * frame thread. Each switch gets a new epoch so a late block stays muted. */
static inline uint32_t ns1_split_audio_epoch(const Ns1SplitMailbox *mailbox)
{
    return __atomic_load_n(&mailbox->audio_epoch, __ATOMIC_ACQUIRE);
}

static inline void ns1_split_enable_audio(Ns1SplitMailbox *mailbox, int enabled)
{
    const uint32_t epoch = ns1_split_audio_epoch(mailbox);
    if ((epoch & 1u) == (uint32_t)enabled) return;
    if (!enabled) __atomic_store_n(&mailbox->audio_epoch, epoch + 1, __ATOMIC_RELEASE);
    const uint32_t write = __atomic_load_n(&mailbox->audio_write, __ATOMIC_ACQUIRE);
    __atomic_store_n(&mailbox->audio_read, write, __ATOMIC_RELEASE);
    if (enabled) __atomic_store_n(&mailbox->audio_epoch, epoch + 1, __ATOMIC_RELEASE);
}

static inline int ns1_split_publish_audio(Ns1SplitMailbox *mailbox, uint32_t epoch,
                                         const int16_t *samples)
{
    if (!(epoch & 1u) || epoch != ns1_split_audio_epoch(mailbox) ||
        ns1_split_stop_requested(mailbox)) return 0;
    const uint32_t write = __atomic_load_n(&mailbox->audio_write, __ATOMIC_RELAXED);
    const uint32_t read = __atomic_load_n(&mailbox->audio_read, __ATOMIC_ACQUIRE);
    if (write - read >= NS1_SPLIT_PCM_BLOCKS) return 0;
    Ns1SplitPcmBlock *block = &mailbox->audio[write % NS1_SPLIT_PCM_BLOCKS];
    block->epoch = epoch;
    memcpy(block->samples, samples, NS1_SPLIT_PCM_BYTES);
    __atomic_store_n(&mailbox->audio_write, write + 1, __ATOMIC_RELEASE);
    return 1;
}

static inline int ns1_split_audio_ready(const Ns1SplitMailbox *mailbox)
{
    return __atomic_load_n(&mailbox->audio_read, __ATOMIC_RELAXED) !=
           __atomic_load_n(&mailbox->audio_write, __ATOMIC_ACQUIRE);
}

static inline int ns1_split_take_audio(Ns1SplitMailbox *mailbox, int16_t *samples)
{
    const uint32_t epoch = ns1_split_audio_epoch(mailbox);
    if (!(epoch & 1u)) return 0;
    uint32_t read = __atomic_load_n(&mailbox->audio_read, __ATOMIC_RELAXED);
    const uint32_t write = __atomic_load_n(&mailbox->audio_write, __ATOMIC_ACQUIRE);
    while (read != write) {
        const Ns1SplitPcmBlock *block = &mailbox->audio[read % NS1_SPLIT_PCM_BLOCKS];
        const int current = block->epoch == epoch;
        if (current) memcpy(samples, block->samples, NS1_SPLIT_PCM_BYTES);
        __atomic_store_n(&mailbox->audio_read, ++read, __ATOMIC_RELEASE);
        if (current) return 1;
    }
    return 0;
}

static inline void ns1_split_set_phase(Ns1SplitMailbox *mailbox, uint32_t phase, uint32_t error)
{
    __atomic_store_n(&mailbox->error, error, __ATOMIC_RELAXED);
    __atomic_store_n(&mailbox->phase, phase, __ATOMIC_RELEASE);
}

/* Claim the mailbox before requesting a readback. A slow consumer keeps its
 * current frame, and a busy mailbox does not trigger another GPU readback. */
static inline int ns1_split_begin_frame(Ns1SplitMailbox *mailbox)
{
    uint32_t expected = NS1_SPLIT_EMPTY;
    return !ns1_split_stop_requested(mailbox) &&
           __atomic_compare_exchange_n(&mailbox->frame_state, &expected, NS1_SPLIT_WRITING,
                                       0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED);
}

/* Call after the Vulkan renderer has copied top-down BGRA into the claim. */
static inline void ns1_split_complete_frame(Ns1SplitMailbox *mailbox)
{
    const uint64_t number = mailbox->frame_number + 1;
    mailbox->frame_number = number ? number : 1;
    __atomic_store_n(&mailbox->frame_state, NS1_SPLIT_READY, __ATOMIC_RELEASE);
}

/* Only the joined GPU owner may release a request that never completed. */
static inline void ns1_split_cancel_frame(Ns1SplitMailbox *mailbox)
{
    uint32_t expected = NS1_SPLIT_WRITING;
    __atomic_compare_exchange_n(&mailbox->frame_state, &expected, NS1_SPLIT_EMPTY,
                                0, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
}

/* Destination may be a mapped staging buffer after its previous GPU use has
 * completed. Returns zero when no complete frame is available. */
static inline uint64_t ns1_split_take(Ns1SplitMailbox *mailbox, void *bgra, size_t capacity)
{
    uint32_t expected = NS1_SPLIT_READY;
    if (!bgra || capacity < NS1_SPLIT_FRAME_BYTES ||
        !__atomic_compare_exchange_n(&mailbox->frame_state, &expected, NS1_SPLIT_READING,
                                     0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) return 0;
    memcpy(bgra, mailbox->bgra, NS1_SPLIT_FRAME_BYTES);
    const uint64_t number = mailbox->frame_number;
    __atomic_store_n(&mailbox->frame_state, NS1_SPLIT_EMPTY, __ATOMIC_RELEASE);
    return number;
}

#endif
