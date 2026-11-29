// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#pragma once

#include "resident_adapter.hpp"

namespace LayeredFs {

// A bound view and its payload are immutable while the storage is live.
// Final release clears the object pointer so a later open can reuse the slot.
// The resident recycler can reclaim old view bytes only after every binding
// and every hooked entry has retired.
struct StorageBinding {
    void* storage;
    const MountedView* mount;
    std::uint64_t program_id;
};

constexpr std::size_t MaxStorageBindings = 96;

// This table lives in FS-owned writable heap memory, outside the mapped RX
// resident. Each open reserves a new slot and publishes its pointer last.
// Readers never wait for an FS worker holding a lock. A claimed slot has a
// sentinel storage pointer until its mount and owner have been published.
struct StorageBindingTable {
    std::uint32_t next_slot;
    // Totals of successful binds, final releases and opens that found the
    // table full. The resident only increments them.
    std::uint64_t bound_count;
    std::uint64_t retired_count;
    std::uint64_t full_count;
    StorageBinding entries[MaxStorageBindings];
};

// A full table leaves the new storage unmodified. It must not fail FS's open.
std::uint64_t baseApplicationId(std::uint64_t program_id);
// The ID that names a title's mod folder, /kaihen/contents/<ID>/: the
// running program ID with its last three hex digits cleared. It starts with
// 04 for Switch 2 games and Switch 2 Editions, and with 01 for Switch 1
// games. Zero for a program that is not a game (isApplicationProgramId).
std::uint64_t contentsFolderId(std::uint64_t program_id);
bool bindStorage(StorageBindingTable* table, void* storage,
                 std::uint64_t program_id, const MountedView* mount);
const MountedView* lookupStorage(StorageBindingTable* table, void* storage);
bool releaseStorage(StorageBindingTable* table, void* storage);

} // namespace LayeredFs
