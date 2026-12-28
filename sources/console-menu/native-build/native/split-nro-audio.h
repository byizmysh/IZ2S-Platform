#ifndef IZ_SPLIT_NRO_AUDIO_H
#define IZ_SPLIT_NRO_AUDIO_H

#include <stdlib.h>

#include "split-audio.h"
#include "split_runtime_mailbox.h"

enum { SPLIT_PCM_SLOTS = 2, SPLIT_PCM_PAGE = 4096, SPLIT_PCM_ERROR = 0xe871 };
_Static_assert(NS1_SPLIT_PCM_BYTES == SPLIT_PCM_PAGE, "AudioOut sample page");

typedef struct {
    void *storage;
    IzSplitPcm buffers[SPLIT_PCM_SLOTS];
    unsigned busy;
    bool draining, unavailable;
} IzSplitNroAudio;

static uint32_t split_nro_audio_retire(IzSplitNroAudio *audio, IzSplitSoundSource source,
                                      bool *pending)
{
    *pending = false;
    if (!audio->storage) return 0;
    uint32_t result = iz_split_audio_retire(source, pending);
    if (result || *pending) {
        audio->draining = true;
        return result;
    }
    free(audio->storage);
    audio->storage = NULL;
    audio->busy = 0;
    audio->draining = false;
    return 0;
}

static uint32_t split_nro_audio_frame(IzSplitNroAudio *audio, Ns1SplitMailbox *mailbox,
                                     IzSplitSoundSource source)
{
    const bool selected = iz_split_audio_source() == source && !audio->unavailable;
    ns1_split_enable_audio(mailbox, selected && !audio->draining);
    if (audio->unavailable) return 0;
    if (!selected || audio->draining) {
        bool pending;
        return split_nro_audio_retire(audio, source, &pending);
    }

    while (audio->busy) {
        uint64_t released;
        const uint32_t result = iz_split_audio_reclaim_pcm(source, audio, &released);
        if (result) return result;
        if (!released) break;
        unsigned slot = 0;
        while (slot < SPLIT_PCM_SLOTS && released != (uintptr_t)&audio->buffers[slot]) slot++;
        if (slot == SPLIT_PCM_SLOTS || !(audio->busy & (1u << slot))) return SPLIT_PCM_ERROR;
        audio->busy &= ~(1u << slot);
    }

    unsigned slot = 0;
    while (slot < SPLIT_PCM_SLOTS && (audio->busy & (1u << slot))) slot++;
    if (slot == SPLIT_PCM_SLOTS || !ns1_split_audio_ready(mailbox)) return 0;
    if (!audio->storage) {
        audio->storage = malloc(SPLIT_PCM_PAGE * (SPLIT_PCM_SLOTS + 1) - 1);
        if (!audio->storage) return SPLIT_PCM_ERROR;
        uintptr_t page = ((uintptr_t)audio->storage + SPLIT_PCM_PAGE - 1) & ~(uintptr_t)(SPLIT_PCM_PAGE - 1);
        for (unsigned i = 0; i < SPLIT_PCM_SLOTS; i++, page += SPLIT_PCM_PAGE)
            audio->buffers[i] = (IzSplitPcm){ .samples = page, .capacity = SPLIT_PCM_PAGE,
                                              .bytes = NS1_SPLIT_PCM_BYTES };
    }

    IzSplitPcm *buffer = &audio->buffers[slot];
    if (!ns1_split_take_audio(mailbox, (int16_t *)(uintptr_t)buffer->samples)) return 0;
    /* The service can retain the descriptor and samples even on an IPC error. */
    audio->busy |= 1u << slot;
    return iz_split_audio_queue_pcm(source, audio, buffer);
}

#endif
