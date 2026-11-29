// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#include "storage_bindings.hpp"

#include "program_id.hpp"

namespace LayeredFs {

namespace {

std::uint32_t reservedSlots(const StorageBindingTable* table) {
    const std::uint32_t count =
        __atomic_load_n(&table->next_slot, __ATOMIC_ACQUIRE);
    return count < MaxStorageBindings ? count : MaxStorageBindings;
}

// FS storage objects are aligned pointers. This value is visible only while
// one worker fills or retires a slot; readers must never return its mount.
void* claimedStorage() {
    return reinterpret_cast<void*>(static_cast<std::uintptr_t>(1));
}

StorageBinding* claimSlot(StorageBindingTable* table) {
    for (;;) {
        const std::uint32_t count = reservedSlots(table);
        for (std::uint32_t index = 0; index < count; index++) {
            StorageBinding& entry = table->entries[index];
            void* empty = nullptr;
            if (__atomic_compare_exchange_n(&entry.storage, &empty,
                                            claimedStorage(), false,
                                            __ATOMIC_ACQ_REL,
                                            __ATOMIC_ACQUIRE))
                return &entry;
        }

        if (count == MaxStorageBindings) {
            __atomic_fetch_add(&table->full_count, 1, __ATOMIC_RELAXED);
            return nullptr;
        }

        // Claim the next slot before raising the visible high-water mark.
        // Another worker can otherwise mistake the new slot for a retired
        // one and fill it while this worker is still preparing it.
        StorageBinding& entry = table->entries[count];
        void* empty = nullptr;
        if (!__atomic_compare_exchange_n(&entry.storage, &empty,
                                         claimedStorage(), false,
                                         __ATOMIC_ACQ_REL,
                                         __ATOMIC_ACQUIRE))
            continue;
        std::uint32_t expected_count = count;
        if (__atomic_compare_exchange_n(&table->next_slot, &expected_count,
                                        count + 1, false,
                                        __ATOMIC_RELEASE,
                                        __ATOMIC_ACQUIRE))
            return &entry;
        __atomic_store_n(&entry.storage, nullptr, __ATOMIC_RELEASE);
    }
}

} // namespace

std::uint64_t baseApplicationId(std::uint64_t program_id) {
    if (!isApplicationProgramId(program_id)) return 0;
    // A Switch 2 Edition's RomFS opens report its 04 program ID (for
    // example 0400...6001), while NCM and the loose-file path use the 01
    // application ID (0100...6000). This mapping is inferred from that
    // title and guarded by findView's size/signature checks before a
    // prepared view can bind. A Switch 1 game runs with its 01 ID.
    return (program_id & 0x00fffffffffff000ull) |
           0x0100000000000000ull;
}

std::uint64_t contentsFolderId(std::uint64_t program_id) {
    if (!isApplicationProgramId(program_id)) return 0;
    return program_id & ~0xfffull;
}

bool bindStorage(StorageBindingTable* table, void* storage,
                 std::uint64_t program_id, const MountedView* mount) {
    if (!table || !storage || storage == claimedStorage() ||
        !program_id || !mount ||
        (mount->program_id != program_id &&
         mount->program_id != baseApplicationId(program_id)) ||
        lookupStorage(table, storage))
        return false;

    StorageBinding* entry = claimSlot(table);
    if (!entry)
        return false;

    __atomic_store_n(&entry->mount, mount, __ATOMIC_RELAXED);
    entry->program_id = program_id;
    __atomic_store_n(&entry->storage, storage, __ATOMIC_RELEASE);
    __atomic_fetch_add(&table->bound_count, 1, __ATOMIC_RELAXED);
    return true;
}

const MountedView* lookupStorage(StorageBindingTable* table, void* storage) {
    if (!table || !storage)
        return nullptr;
    const std::uint32_t count = reservedSlots(table);
    for (std::uint32_t index = 0; index < count; index++) {
        const StorageBinding& entry = table->entries[index];
        if (__atomic_load_n(&entry.storage, __ATOMIC_ACQUIRE) != storage)
            continue;
        const MountedView* mount =
            __atomic_load_n(&entry.mount, __ATOMIC_ACQUIRE);
        if (__atomic_load_n(&entry.storage, __ATOMIC_ACQUIRE) == storage)
            return mount;
    }
    return nullptr;
}

bool releaseStorage(StorageBindingTable* table, void* storage) {
    if (!table || !storage)
        return false;
    const std::uint32_t count = reservedSlots(table);
    for (std::uint32_t index = 0; index < count; index++) {
        StorageBinding& entry = table->entries[index];
        void* expected = storage;
        if (__atomic_compare_exchange_n(&entry.storage, &expected,
                                        claimedStorage(),
                                        false, __ATOMIC_ACQ_REL,
                                        __ATOMIC_ACQUIRE)) {
            __atomic_fetch_add(&table->retired_count, 1, __ATOMIC_RELAXED);
            __atomic_store_n(&entry.storage, nullptr, __ATOMIC_RELEASE);
            return true;
        }
    }
    return false;
}

} // namespace LayeredFs
