// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#pragma once

#include <cstdint>

namespace LayeredFs {

struct Buffer {
    void* data;
    std::uint64_t capacity;
};

} // namespace LayeredFs

extern "C" {

std::uint32_t layeredfsReadEntry(void* storage, std::int64_t offset,
                                 const LayeredFs::Buffer* buffer,
                                 std::int64_t size);
std::uint32_t layeredfsSizeEntry(void* storage, std::uint64_t* out_size);

std::uint32_t layeredfsReadDispatch(void* storage, std::int64_t offset,
                                    const LayeredFs::Buffer* buffer,
                                    std::int64_t size);
std::uint32_t layeredfsSizeDispatch(void* storage, std::uint64_t* out_size);
void layeredfsBindOpenResult(std::uint32_t result, void** output_slot);
void layeredfsRetireStorage(void* storage);

}
