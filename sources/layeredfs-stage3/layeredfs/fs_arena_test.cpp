// SPDX-License-Identifier: GPL-2.0-only
#include "fs_arena.hpp"

#include <cassert>
#include <cstdlib>
#include <vector>

using namespace LayeredFs;

namespace {

struct Allocation {
    void* address;
    uint64_t size;
};

struct FakeAllocator {
    std::vector<Allocation> allocations;
    bool fail_allocate = false;
    bool fail_release_once = false;
};

uint32_t allocateBlock(void* context, void** output, uint64_t bytes) {
    auto& allocator = *static_cast<FakeAllocator*>(context);
    if (allocator.fail_allocate) return 0x1234;
    *output = std::malloc(bytes);
    if (!*output) return 0x1234;
    allocator.allocations.push_back({*output, bytes});
    return 0;
}

uint32_t releaseBlock(void* context, void* address, uint64_t bytes) {
    auto& allocator = *static_cast<FakeAllocator*>(context);
    if (allocator.fail_release_once) {
        allocator.fail_release_once = false;
        return 0x5678;
    }
    for (size_t index = 0; index < allocator.allocations.size(); index++) {
        if (allocator.allocations[index].address != address) continue;
        assert(allocator.allocations[index].size == bytes);
        allocator.allocations.erase(allocator.allocations.begin() + index);
        std::free(address);
        return 0;
    }
    assert(false && "release must match one allocation");
    return 0;
}

} // namespace

int main() {
    FakeAllocator allocator;
    const FsBlockMethods methods = {
        &allocator, allocateBlock, releaseBlock,
    };
    FsArena arena(methods, 2 * 0x10000);

    auto* first = static_cast<uint8_t*>(arena.allocate(0x1000));
    auto* second = static_cast<uint8_t*>(arena.allocate(50));
    assert(first && second && first != second);
    assert((reinterpret_cast<uintptr_t>(first) & 15) == 0);
    assert((reinterpret_cast<uintptr_t>(second) & 15) == 0);
    assert(arena.committedBytes() == 0x10000);
    for (size_t index = 0; index < 17; index++) assert(first[index] == 0);

    allocator.fail_allocate = true;
    assert(!arena.allocate(0xf000));
    assert(arena.lastResult() == 0x1234);
    allocator.fail_allocate = false;
    assert(arena.allocate(0xf000));
    assert(arena.committedBytes() == 2 * 0x10000);
    assert(!arena.allocate(0xf000));

    allocator.fail_release_once = true;
    assert(arena.releaseAll() == 0x5678);
    assert(arena.committedBytes() == 0x10000);
    assert(allocator.allocations.size() == 1);
    assert(arena.releaseAll() == 0);
    assert(arena.committedBytes() == 0);
    assert(allocator.allocations.empty());
}
