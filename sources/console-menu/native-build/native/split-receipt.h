#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "runtime_exit.h"
#include "split-engine-manifest.h"

typedef struct {
    size_t status, returned, gpu_error;
} SplitReceiptLayout;

// The byte count comes from the verified snapshot, never from an SD file
// reopened after launch. The last reader releases the snapshot before join.
static inline bool split_receipt_layout(size_t verified_bytes, size_t capacity,
                                        SplitReceiptLayout *layout)
{
    SplitReceiptLayout value;
    switch (verified_bytes) {
    case IZ_SPLIT_ENGINE_BYTES:
    case IZ_SPLIT_V51_BYTES:
        value = (SplitReceiptLayout){IZ_SPLIT_ENGINE_EXIT, IZ_SPLIT_ENGINE_MAIN_RETURNED,
                                     IZ_SPLIT_ENGINE_GPU_ERROR};
        break;
    case IZ_SPLIT_DISPLAY_BYTES:
        value = (SplitReceiptLayout){IZ_SPLIT_DISPLAY_EXIT, IZ_SPLIT_DISPLAY_MAIN_RETURNED,
                                     IZ_SPLIT_DISPLAY_GPU_ERROR};
        break;
    default:
        return false;
    }
    if (capacity < value.status + sizeof(Ns1PortableRuntimeExit) ||
        capacity < value.returned + sizeof(uint64_t) ||
        capacity < value.gpu_error + sizeof(uint64_t)) return false;
    *layout = value;
    return true;
}

static inline bool split_receipt_complete(size_t verified_bytes, const uint8_t *data,
                                          size_t capacity, int result)
{
    SplitReceiptLayout layout;
    if (!data || !split_receipt_layout(verified_bytes, capacity, &layout)) return false;
    Ns1PortableRuntimeExit receipt;
    uint64_t main_returned, gpu_error;
    memcpy(&receipt, data + layout.status, sizeof receipt);
    memcpy(&main_returned, data + layout.returned, sizeof main_returned);
    memcpy(&gpu_error, data + layout.gpu_error, sizeof gpu_error);
    const bool completed = receipt.cleanup_stage == NS1_EXIT_MAIN_CLOSED && main_returned == 1;
    const bool startup_closed = receipt.cleanup_stage == NS1_EXIT_STARTUP_CLOSED && !main_returned;
    return receipt.version == 1 && receipt.bytes == sizeof receipt && receipt.entered == 1 &&
           (completed || startup_closed) && !receipt.live_threads && receipt.memory_release_returned == 1 &&
           receipt.result == (uint64_t)(int64_t)result && !gpu_error;
}
