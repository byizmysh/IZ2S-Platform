// SPDX-License-Identifier: GPL-2.0-only
#include "fs_arena.hpp"

namespace LayeredFs {
namespace {

constexpr uint64_t BlockAlignment = 0x1000;
constexpr uint64_t DefaultBlockSize = 0x10000;
constexpr uint64_t EntryAlignment = 16;

bool alignUp(uint64_t value, uint64_t alignment, uint64_t* output) {
    if (value > UINT64_MAX - (alignment - 1)) return false;
    *output = (value + alignment - 1) & ~(alignment - 1);
    return true;
}

uint64_t blockCapacity(const FsArenaBlock& block) {
    return block.allocation_size - sizeof(FsArenaBlock);
}

} // namespace

FsArena::FsArena(const FsBlockMethods& methods, uint64_t byte_limit)
    : methods_(methods), byte_limit_(byte_limit) {}

void* FsArena::allocate(size_t bytes) {
    if (!bytes || !methods_.allocate || !methods_.release) return nullptr;

    uint64_t aligned_bytes = 0;
    if (!alignUp(bytes, EntryAlignment, &aligned_bytes)) return nullptr;

    FsArenaBlock* block = blocks_;
    if (!block || aligned_bytes > blockCapacity(*block) - block->used) {
        if (aligned_bytes > UINT64_MAX - sizeof(FsArenaBlock)) return nullptr;
        uint64_t allocation_size = 0;
        if (!alignUp(aligned_bytes + sizeof(FsArenaBlock), BlockAlignment,
                     &allocation_size)) return nullptr;
        if (allocation_size < DefaultBlockSize)
            allocation_size = DefaultBlockSize;
        if (allocation_size > byte_limit_ - committed_bytes_) return nullptr;

        void* memory = nullptr;
        last_result_ = methods_.allocate(methods_.manager, &memory,
                                         allocation_size);
        if (last_result_ || !memory) return nullptr;
        block = static_cast<FsArenaBlock*>(memory);
        block->next = blocks_;
        block->allocation_size = allocation_size;
        block->used = 0;
        blocks_ = block;
        committed_bytes_ += allocation_size;
    }

    auto* result = reinterpret_cast<uint8_t*>(block + 1) + block->used;
    block->used += aligned_bytes;
    for (uint64_t index = 0; index < aligned_bytes; index++) result[index] = 0;
    last_result_ = 0;
    return result;
}

uint32_t FsArena::releaseAll() {
    if (!methods_.release) return 0;

    uint32_t first_error = 0;
    FsArenaBlock** next = &blocks_;
    while (*next) {
        FsArenaBlock* block = *next;
        FsArenaBlock* following = block->next;
        const uint64_t size = block->allocation_size;
        const uint32_t result = methods_.release(methods_.manager, block, size);
        if (result) {
            if (!first_error) first_error = result;
            next = &block->next;
            continue;
        }
        *next = following;
        committed_bytes_ -= size;
    }
    last_result_ = first_error;
    return first_error;
}

} // namespace LayeredFs
