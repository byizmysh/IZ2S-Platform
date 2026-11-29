// SPDX-License-Identifier: GPL-2.0-only
#include "romfs_mount_bindings.hpp"

#include <stdint.h>

namespace LayeredFs {
namespace {

void* claimedStorage() {
    return reinterpret_cast<void*>(static_cast<uintptr_t>(1));
}

void enqueueRetiredOwner(RomfsMountBindingTable* table,
                         RomfsMountOwner* owner) {
    RomfsMountOwner* head = __atomic_load_n(&table->retired,
                                            __ATOMIC_ACQUIRE);
    do {
        owner->next_retired = head;
    } while (!__atomic_compare_exchange_n(&table->retired, &head, owner,
                                           false, __ATOMIC_RELEASE,
                                           __ATOMIC_ACQUIRE));
}

} // namespace

const MountedView* lookupRomfsMount(const RomfsMountBindingTable* table,
                                    void* storage) {
    if (!table || !storage) return nullptr;
    for (const RomfsMountBinding& entry : table->entries) {
        const uint64_t before = __atomic_load_n(&entry.generation,
                                                 __ATOMIC_ACQUIRE);
        if (before & 1) continue;
        if (__atomic_load_n(&entry.storage, __ATOMIC_ACQUIRE) != storage)
            continue;
        const MountedView* view = __atomic_load_n(&entry.view,
                                                  __ATOMIC_ACQUIRE);
        const uint64_t after = __atomic_load_n(&entry.generation,
                                                __ATOMIC_ACQUIRE);
        if (before == after &&
            __atomic_load_n(&entry.storage, __ATOMIC_ACQUIRE) == storage)
            return view;
    }
    return nullptr;
}

bool bindRomfsMount(RomfsMountBindingTable* table, void* storage,
                    const MountedView* view, RomfsMountOwner* owner) {
    if (!table || !storage || storage == claimedStorage() || !view ||
        !owner || !owner->destroy)
        return false;

    uint32_t unlocked = 0;
    if (!__atomic_compare_exchange_n(&table->bind_lock, &unlocked, 1,
                                     false, __ATOMIC_ACQUIRE,
                                     __ATOMIC_RELAXED))
        return false;
    if (lookupRomfsMount(table, storage)) {
        __atomic_store_n(&table->bind_lock, 0, __ATOMIC_RELEASE);
        return false;
    }

    for (RomfsMountBinding& entry : table->entries) {
        void* empty = nullptr;
        if (!__atomic_compare_exchange_n(&entry.storage, &empty,
                                         claimedStorage(), false,
                                         __ATOMIC_ACQ_REL,
                                         __ATOMIC_ACQUIRE))
            continue;
        __atomic_fetch_add(&entry.generation, 1, __ATOMIC_ACQ_REL);
        __atomic_store_n(&entry.view, view, __ATOMIC_RELAXED);
        entry.owner = owner;
        __atomic_fetch_add(&entry.generation, 1, __ATOMIC_RELEASE);
        __atomic_store_n(&entry.storage, storage, __ATOMIC_RELEASE);
        __atomic_fetch_add(&table->bound_count, 1, __ATOMIC_RELAXED);
        __atomic_store_n(&table->bind_lock, 0, __ATOMIC_RELEASE);
        return true;
    }
    __atomic_fetch_add(&table->full_count, 1, __ATOMIC_RELAXED);
    __atomic_store_n(&table->bind_lock, 0, __ATOMIC_RELEASE);
    return false;
}

bool retireRomfsMount(RomfsMountBindingTable* table, void* storage) {
    if (!table || !storage) return false;
    for (RomfsMountBinding& entry : table->entries) {
        void* expected = storage;
        if (!__atomic_compare_exchange_n(&entry.storage, &expected,
                                         claimedStorage(), false,
                                         __ATOMIC_ACQ_REL,
                                         __ATOMIC_ACQUIRE))
            continue;
        __atomic_fetch_add(&entry.generation, 1, __ATOMIC_ACQ_REL);
        RomfsMountOwner* owner = entry.owner;
        entry.owner = nullptr;
        __atomic_store_n(&entry.view, nullptr, __ATOMIC_RELAXED);
        __atomic_fetch_add(&entry.generation, 1, __ATOMIC_RELEASE);
        __atomic_store_n(&entry.storage, nullptr, __ATOMIC_RELEASE);
        enqueueRetiredOwner(table, owner);
        __atomic_fetch_add(&table->retired_count, 1, __ATOMIC_RELAXED);
        return true;
    }
    return false;
}

void retireUnboundRomfsOwner(RomfsMountBindingTable* table,
                            RomfsMountOwner* owner) {
    if (table && owner && owner->destroy)
        enqueueRetiredOwner(table, owner);
}

bool drainRetiredRomfsMounts(RomfsMountBindingTable* table,
                             const uint64_t* active_entries) {
    if (!table || !active_entries ||
        __atomic_load_n(active_entries, __ATOMIC_ACQUIRE))
        return false;

    RomfsMountOwner* owner = __atomic_exchange_n(&table->retired, nullptr,
                                                 __ATOMIC_ACQ_REL);
    while (owner) {
        RomfsMountOwner* next = owner->next_retired;
        if (!owner->destroy(owner)) enqueueRetiredOwner(table, owner);
        owner = next;
    }
    return true;
}

} // namespace LayeredFs
