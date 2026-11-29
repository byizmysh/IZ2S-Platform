// SPDX-License-Identifier: GPL-2.0-only
#include "romfs_mount_bindings.hpp"

#include <cassert>
#include <thread>

using namespace LayeredFs;

namespace {

struct FakeOwner {
    RomfsMountOwner owner;
    int* destroyed;
};

bool destroyOwner(RomfsMountOwner* owner) {
    auto* fake = reinterpret_cast<FakeOwner*>(owner);
    ++*fake->destroyed;
    return true;
}

FakeOwner makeOwner(int* destroyed) {
    return {{nullptr, destroyOwner}, destroyed};
}

} // namespace

int main() {
    RomfsMountBindingTable table = {};
    MountedView first_view = {};
    MountedView second_view = {};
    int first_destroyed = 0;
    int second_destroyed = 0;
    FakeOwner first_owner = makeOwner(&first_destroyed);
    FakeOwner second_owner = makeOwner(&second_destroyed);
    int object = 0;
    uint64_t active_entries = 1;

    assert(bindRomfsMount(&table, &object, &first_view,
                          &first_owner.owner));
    assert(lookupRomfsMount(&table, &object) == &first_view);
    assert(!bindRomfsMount(&table, &object, &second_view,
                           &second_owner.owner));
    assert(retireRomfsMount(&table, &object));
    assert(!lookupRomfsMount(&table, &object));
    assert(!drainRetiredRomfsMounts(&table, &active_entries));
    assert(first_destroyed == 0);

    assert(bindRomfsMount(&table, &object, &second_view,
                          &second_owner.owner));
    assert(lookupRomfsMount(&table, &object) == &second_view);
    __atomic_store_n(&active_entries, 0, __ATOMIC_RELEASE);
    assert(drainRetiredRomfsMounts(&table, &active_entries));
    assert(first_destroyed == 1 && second_destroyed == 0);
    assert(retireRomfsMount(&table, &object));
    assert(drainRetiredRomfsMounts(&table, &active_entries));
    assert(first_destroyed == 1 && second_destroyed == 1);

    RomfsMountBindingTable full = {};
    int objects[MaxRomfsMountBindings + 1] = {};
    FakeOwner owners[MaxRomfsMountBindings + 1] = {};
    int destroyed = 0;
    for (size_t index = 0; index < MaxRomfsMountBindings; index++) {
        owners[index] = makeOwner(&destroyed);
        assert(bindRomfsMount(&full, &objects[index], &first_view,
                              &owners[index].owner));
    }
    owners[MaxRomfsMountBindings] = makeOwner(&destroyed);
    assert(!bindRomfsMount(&full, &objects[MaxRomfsMountBindings],
                           &first_view,
                           &owners[MaxRomfsMountBindings].owner));
    assert(full.full_count == 1);
    for (size_t index = 0; index < MaxRomfsMountBindings; index++)
        assert(retireRomfsMount(&full, &objects[index]));
    assert(drainRetiredRomfsMounts(&full, &active_entries));
    assert(destroyed == MaxRomfsMountBindings);

    RomfsMountBindingTable concurrent = {};
    int competing_object = 0;
    int concurrent_destroyed = 0;
    FakeOwner competing_owners[2] = {
        makeOwner(&concurrent_destroyed),
        makeOwner(&concurrent_destroyed),
    };
    bool won[2] = {};
    std::thread workers[2];
    for (size_t index = 0; index < 2; index++) {
        workers[index] = std::thread([&, index] {
            won[index] = bindRomfsMount(&concurrent, &competing_object,
                                         &first_view,
                                         &competing_owners[index].owner);
        });
    }
    for (auto& worker : workers) worker.join();
    assert(won[0] != won[1]);
    assert(retireRomfsMount(&concurrent, &competing_object));
    assert(drainRetiredRomfsMounts(&concurrent, &active_entries));
    assert(concurrent_destroyed == 1);
}
