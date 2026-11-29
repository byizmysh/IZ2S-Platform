// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#include "storage_bindings.hpp"

#include <cassert>
#include <thread>

int main() {
    constexpr std::uint64_t ProgramA = 0x0100f2c0115b6000ull;
    constexpr std::uint64_t NativeProgramA = 0x0400f2c0115b6001ull;
    constexpr std::uint64_t ProgramB = 0x0100c9100b06a000ull;
    LayeredFs::StorageBindingTable table = {};
    LayeredFs::MountedView view_a = {};
    LayeredFs::MountedView view_b = {};
    view_a.program_id = ProgramA;
    view_b.program_id = ProgramB;
    int objects[LayeredFs::MaxStorageBindings + 1] = {};

    assert(!LayeredFs::bindStorage(&table, &objects[0], ProgramB, &view_a));
    assert(!LayeredFs::lookupStorage(&table, &objects[0]));
    assert(LayeredFs::baseApplicationId(NativeProgramA) == ProgramA);
    // A Switch 1 game's 01 ID is its own application ID and folder.
    assert(LayeredFs::baseApplicationId(0x0100b8e016f76000ull) ==
           0x0100b8e016f76000ull);
    assert(LayeredFs::contentsFolderId(0x0100b8e016f76000ull) ==
           0x0100b8e016f76000ull);
    assert(LayeredFs::contentsFolderId(0x0400f2c0115b6001ull) ==
           0x0400f2c0115b6000ull);
    assert(!LayeredFs::contentsFolderId(0x010000000000100dull));
    assert(!LayeredFs::baseApplicationId(0x0400000000000000ull));
    LayeredFs::StorageBindingTable native_binding = {};
    assert(LayeredFs::bindStorage(&native_binding, &objects[0], NativeProgramA,
                                  &view_a));
    assert(LayeredFs::lookupStorage(&native_binding, &objects[0]) == &view_a);
    assert(native_binding.entries[0].program_id == NativeProgramA);
    assert(LayeredFs::releaseStorage(&native_binding, &objects[0]));
    for (std::size_t index = 0; index < LayeredFs::MaxStorageBindings; index++) {
        assert(LayeredFs::bindStorage(&table, &objects[index], ProgramA, &view_a));
        assert(LayeredFs::lookupStorage(&table, &objects[index]) == &view_a);
    }
    assert(!LayeredFs::bindStorage(&table, &objects[0], ProgramA, &view_a));
    assert(!LayeredFs::bindStorage(&table, &objects[LayeredFs::MaxStorageBindings],
                                   ProgramB, &view_b));
    assert(table.bound_count == LayeredFs::MaxStorageBindings);
    assert(table.full_count == 1 && table.retired_count == 0);
    assert(!LayeredFs::lookupStorage(&table,
                                    &objects[LayeredFs::MaxStorageBindings]));

    assert(LayeredFs::releaseStorage(&table, &objects[0]));
    assert(!LayeredFs::releaseStorage(&table, &objects[0]));
    assert(!LayeredFs::lookupStorage(&table, &objects[0]));
    assert(LayeredFs::bindStorage(
        &table, &objects[LayeredFs::MaxStorageBindings], ProgramB, &view_b));
    assert(LayeredFs::lookupStorage(
        &table, &objects[LayeredFs::MaxStorageBindings]) == &view_b);
    assert(table.bound_count == LayeredFs::MaxStorageBindings + 1);
    assert(table.next_slot == LayeredFs::MaxStorageBindings);
    assert(table.full_count == 1);
    assert(table.retired_count == 1);

    LayeredFs::StorageBindingTable reused_address = {};
    assert(LayeredFs::bindStorage(&reused_address, &objects[0], ProgramA,
                                  &view_a));
    assert(LayeredFs::releaseStorage(&reused_address, &objects[0]));
    assert(LayeredFs::bindStorage(&reused_address, &objects[0], ProgramB,
                                  &view_b));
    assert(LayeredFs::lookupStorage(&reused_address, &objects[0]) == &view_b);
    assert(reused_address.next_slot == 1);
    assert(LayeredFs::releaseStorage(&reused_address, &objects[0]));
    for (std::size_t index = 0;
         index < LayeredFs::MaxStorageBindings * 3; index++) {
        int* object = &objects[index % LayeredFs::MaxStorageBindings];
        assert(LayeredFs::bindStorage(&reused_address, object,
                                      ProgramA, &view_a));
        assert(LayeredFs::lookupStorage(&reused_address, object) == &view_a);
        assert(LayeredFs::releaseStorage(&reused_address, object));
        assert(!LayeredFs::lookupStorage(&reused_address, object));
    }
    assert(reused_address.next_slot == 1);
    assert(reused_address.full_count == 0);

    LayeredFs::StorageBindingTable concurrent = {};
    constexpr std::size_t WorkerCount = 8;
    constexpr std::size_t OpensPerWorker = 400;
    int worker_objects[WorkerCount] = {};
    std::thread workers[WorkerCount];
    for (std::size_t worker = 0; worker < WorkerCount; worker++) {
        workers[worker] = std::thread([&, worker] {
            for (std::size_t opened = 0;
                 opened < OpensPerWorker; opened++) {
                int* object = &worker_objects[worker];
                assert(LayeredFs::bindStorage(&concurrent, object,
                                              ProgramA, &view_a));
                assert(LayeredFs::lookupStorage(&concurrent, object) ==
                       &view_a);
                assert(LayeredFs::releaseStorage(&concurrent, object));
            }
        });
    }
    for (std::thread& worker : workers)
        worker.join();
    assert(concurrent.bound_count == WorkerCount * OpensPerWorker);
    assert(concurrent.retired_count == concurrent.bound_count);
    assert(concurrent.full_count == 0);
    assert(concurrent.next_slot <= WorkerCount);
}
