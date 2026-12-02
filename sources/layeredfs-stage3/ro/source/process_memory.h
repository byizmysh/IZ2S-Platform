// SPDX-License-Identifier: GPL-2.0-only
// Views of another process's memory in RO, through svcMapProcessMemory, and
// the publication of code written through such a view.
#pragma once

#include <switch/types.h>
extern "C" {
#include <switch/kernel/svc.h>
}

/// The pages of a range in another process, mapped into RO.
struct RoMappedRange {
    void* local;
    u64 page_address;
    u64 mapping_size;
    u8* bytes; ///< The range itself, within the mapped pages.
};

/// Maps the pages that hold [address, address + size) of @p process into RO.
Result roMapProcessRange(Handle process, u64 address, u64 size, RoMappedRange* out);

/// Unmaps a view that roMapProcessRange mapped.
Result roUnmapProcessRange(Handle process, const RoMappedRange& range);

/// Whether [address, address + size) lies within the region of @p info.
bool roIsRangeInRegion(const MemoryInfo& info, u64 address, u64 size);

/**
 * @brief Makes instructions written through a view visible to every core's
 *        instruction fetch: cleans the data cache to the point of
 *        unification, then invalidates the instruction cache, by address.
 *        Both operations are broadcast to the inner-shareable domain and act
 *        on the physical lines, so the target process's mapping sees them.
 */
void roPublishCode(const void* address, u64 size);

/**
 * @brief Stores instructions through a view and publishes them. Aligned
 *        whole words are stored one at a time, so that a thread never
 *        fetches half of an instruction.
 */
void roStoreCode(void* target, const void* bytes, u64 size);
