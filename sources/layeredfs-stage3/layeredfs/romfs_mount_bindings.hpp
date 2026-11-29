// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include "resident_adapter.hpp"

namespace LayeredFs {

// A prepared mount owns its files and FS heap blocks. The final storage
// release only queues this owner. Destruction waits until every hook entry
// that could have borrowed its view has left.
struct RomfsMountOwner {
    RomfsMountOwner* next_retired;
    // Return false when FS refuses to release an allocation. The owner stays
    // queued so a later hook can retry without losing its allocation record.
    bool (*destroy)(RomfsMountOwner* owner);
};

struct RomfsMountBinding {
    void* storage;
    const MountedView* view;
    RomfsMountOwner* owner;
    uint64_t generation;
};

constexpr size_t MaxRomfsMountBindings = 64;

struct RomfsMountBindingTable {
    RomfsMountBinding entries[MaxRomfsMountBindings];
    RomfsMountOwner* retired;
    uint32_t bind_lock;
    uint64_t bound_count;
    uint64_t retired_count;
    uint64_t full_count;
    uint64_t plan_attempts;
    uint64_t plans_ready;
    uint32_t last_plan_status;
    uint32_t last_fs_result;
    uint32_t last_catalog_status;
};

// The caller must own one active resident-entry reference while looking up a
// view. A successful lookup remains valid through that entry's return, even
// if another worker retires the storage in the meantime.
const MountedView* lookupRomfsMount(const RomfsMountBindingTable* table,
                                    void* storage);

// The caller still owns the plan if this returns false. An entry is published
// only after the view and owner are complete.
bool bindRomfsMount(RomfsMountBindingTable* table, void* storage,
                    const MountedView* view, RomfsMountOwner* owner);

// Called from the storage's native final-release branch. This removes the
// binding immediately but defers destruction of the owner.
bool retireRomfsMount(RomfsMountBindingTable* table, void* storage);

// Retain an unbound plan whose FS allocation could not be released. The next
// quiescent hook entry retries it through the same owner drain.
void retireUnboundRomfsOwner(RomfsMountBindingTable* table,
                            RomfsMountOwner* owner);

// Safe only when no hook entry that predated a retirement remains active.
// New entries cannot reach retired owners because the binding was removed.
bool drainRetiredRomfsMounts(RomfsMountBindingTable* table,
                             const uint64_t* active_entries);

} // namespace LayeredFs
