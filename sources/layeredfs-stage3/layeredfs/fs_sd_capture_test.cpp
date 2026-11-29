// SPDX-License-Identifier: GPL-2.0-only
#include "fs_sd_capture.hpp"

#include <cassert>
#include <cstdint>
#include <cstring>

namespace {

constexpr std::uint64_t Table = 0x100010000;
constexpr std::uint64_t Owner = 0x100020000;
constexpr std::uint64_t Object = 0x100030000;
constexpr std::uint64_t Text = 0x200000000;
// The exFAT plan's SD vtables.
constexpr LayeredFs::FsSdVtables Vtables = {Text + 0x2b1e20, Text + 0x2b1ee0};

struct Memory {
    std::uint8_t entry[0x30] = {};
    std::uint8_t object[0x30] = {};
};

template <typename T>
void put(std::uint8_t* bytes, std::size_t offset, T value) {
    std::memcpy(bytes + offset, &value, sizeof(value));
}

bool readMemory(void* context, std::uint64_t address,
                void* output, std::size_t size) {
    const auto& memory = *static_cast<const Memory*>(context);
    const std::uint8_t* source = nullptr;
    if (address >= Table && address <= Table + sizeof(memory.entry) &&
        size <= Table + sizeof(memory.entry) - address) {
        source = memory.entry + (address - Table);
    } else if (address >= Object &&
               address <= Object + sizeof(memory.object) &&
               size <= Object + sizeof(memory.object) - address) {
        source = memory.object + (address - Object);
    }
    if (!source) return false;
    std::memcpy(output, source, size);
    return true;
}

} // namespace

int main() {
    Memory memory;
    put(memory.entry, 0x18, Owner);
    put(memory.entry, 0x20, Object);
    put(memory.object, 0, Text + 0x2b1e20);
    put(memory.object, 8, Text + 0x2b1ee0);
    put(memory.object, 0x28, std::uint32_t{2});

    LayeredFs::CapturedFsSdFilesystem sd = {};
    assert(LayeredFs::captureFsSdFilesystem(
        readMemory, &memory, Table, 1, Vtables, &sd));
    assert(sd.object == Object && sd.interface == Object + 8);
    assert(sd.clone_references == 2);
    assert(!LayeredFs::confirmFsSdFilesystemLease(
        readMemory, &memory, sd, Vtables));
    put(memory.object, 0x28, std::uint32_t{1});
    assert(LayeredFs::confirmFsSdFilesystemLease(
        readMemory, &memory, sd, Vtables));

    // A malformed domain row or another FS object class is rejected.
    put(memory.entry, 0x18, std::uint64_t{0});
    assert(!LayeredFs::captureFsSdFilesystem(
        readMemory, &memory, Table, 1, Vtables, &sd));
    put(memory.entry, 0x18, Owner);
    put(memory.object, 8, Text + 0x2b2080);
    assert(!LayeredFs::captureFsSdFilesystem(
        readMemory, &memory, Table, 1, Vtables, &sd));
    put(memory.object, 8, Text + 0x2b1ee0);
    put(memory.object, 0x28, std::uint32_t{0});
    assert(!LayeredFs::captureFsSdFilesystem(
        readMemory, &memory, Table, 1, Vtables, &sd));
}
