// SPDX-License-Identifier: GPL-2.0-only
#include "codefs_nso.hpp"

#include <array>
#include <cassert>
#include <cstring>
#include <vector>

namespace {

void put32(std::vector<uint8_t>& bytes, size_t offset, uint32_t value) {
    for (size_t index = 0; index < 4; index++)
        bytes[offset + index] = static_cast<uint8_t>(value >> (index * 8));
}

uint32_t get32(const uint8_t* bytes) {
    return static_cast<uint32_t>(bytes[0]) |
           static_cast<uint32_t>(bytes[1]) << 8 |
           static_cast<uint32_t>(bytes[2]) << 16 |
           static_cast<uint32_t>(bytes[3]) << 24;
}

bool readSource(void* context, uint64_t offset, void* output, size_t size) {
    const auto& bytes = *static_cast<std::vector<uint8_t>*>(context);
    if (offset > bytes.size() || size > bytes.size() - offset)
        return false;
    std::memcpy(output, bytes.data() + offset, size);
    return true;
}

std::vector<uint8_t> makeNso() {
    std::vector<uint8_t> bytes(0x130);
    std::memcpy(bytes.data(), "NSO0", 4);
    put32(bytes, 0x0c, 0x39); // LZ4 text and stale hash bits.
    put32(bytes, 0x10, 0x100);
    put32(bytes, 0x14, 0);
    put32(bytes, 0x18, 12);
    put32(bytes, 0x20, 0x110);
    put32(bytes, 0x24, 0x20);
    put32(bytes, 0x28, 3);
    put32(bytes, 0x30, 0x120);
    put32(bytes, 0x34, 0x40);
    put32(bytes, 0x38, 3);
    put32(bytes, 0x3c, 16);
    put32(bytes, 0x60, 7);
    // One LZ4 sequence: four literal bytes and an eight-byte back reference.
    const uint8_t packed[] = {0x44, 'A', 'B', 'C', 'D', 4, 0};
    std::memcpy(bytes.data() + 0x100, packed, sizeof(packed));
    std::memcpy(bytes.data() + 0x110, "ro!", 3);
    std::memcpy(bytes.data() + 0x120, "DAT", 3);
    return bytes;
}

void testCompressedAndPatchedReads() {
    std::vector<uint8_t> bytes = makeNso();
    const uint8_t first_data[] = {'x', 'y'};
    const uint8_t repeat_data[] = {'Z'};
    const uint8_t bss_data[] = {'1', '2', '3', '4'};
    const LayeredFs::NsoPatchRecord bss = {
        nullptr, bss_data, 0x43, sizeof(bss_data), false};
    const LayeredFs::NsoPatchRecord repeat = {
        &bss, repeat_data, 5, 3, true};
    const LayeredFs::NsoPatchRecord first = {
        &repeat, first_data, 4, sizeof(first_data), false};
    const LayeredFs::NsoSource source = {
        &bytes, readSource, bytes.size()};
    LayeredFs::NsoVirtualView view = {};
    assert(LayeredFs::buildNsoVirtualView(&view, source, &first) ==
           LayeredFs::NsoViewStatus::Success);
    assert(get32(view.header + 0x0c) == 0);
    assert(get32(view.header + 0x3c) == 12);
    assert(view.segments[2].virtual_size == 7);

    LayeredFs::NsoLz4Decoder decoder = {};
    LayeredFs::NsoVirtualReader reader = {&decoder};
    std::array<char, 12> text = {};
    size_t actual = 0;
    assert(LayeredFs::readNsoVirtualView(
        view, &reader, view.segments[0].virtual_offset,
        text.data(), text.size(), &actual) ==
        LayeredFs::NsoViewStatus::Success);
    assert(actual == text.size());
    assert(std::memcmp(text.data(), "ABCDxZZZABCD", 12) == 0);

    // A backward seek must restart the LZ4 decoder and produce the same data.
    std::array<char, 4> prefix = {};
    assert(LayeredFs::readNsoVirtualView(
        view, &reader, view.segments[0].virtual_offset,
        prefix.data(), prefix.size(), &actual) ==
        LayeredFs::NsoViewStatus::Success);
    assert(std::memcmp(prefix.data(), "ABCD", 4) == 0);

    std::array<char, 7> data = {};
    assert(LayeredFs::readNsoVirtualView(
        view, &reader, view.segments[2].virtual_offset,
        data.data(), data.size(), &actual) ==
        LayeredFs::NsoViewStatus::Success);
    assert(std::memcmp(data.data(), "DAT1234", 7) == 0);
}

void testInvalidInputs() {
    std::vector<uint8_t> bytes = makeNso();
    LayeredFs::NsoSource source = {&bytes, readSource, bytes.size()};
    LayeredFs::NsoVirtualView view = {};
    const uint8_t data[] = {'X'};
    const LayeredFs::NsoPatchRecord out_of_range = {
        nullptr, data, 0x10000, 1, false};
    assert(LayeredFs::buildNsoVirtualView(&view, source, &out_of_range) ==
           LayeredFs::NsoViewStatus::PatchOutOfRange);

    bytes[0x100 + 5] = 0;
    bytes[0x100 + 6] = 0;
    assert(LayeredFs::buildNsoVirtualView(&view, source, nullptr) ==
           LayeredFs::NsoViewStatus::Success);
    LayeredFs::NsoLz4Decoder decoder = {};
    LayeredFs::NsoVirtualReader reader = {&decoder};
    uint8_t output[12] = {};
    size_t actual = 0;
    assert(LayeredFs::readNsoVirtualView(
        view, &reader, view.segments[0].virtual_offset,
        output, sizeof(output), &actual) ==
        LayeredFs::NsoViewStatus::ReadFailed);
}

} // namespace

int main() {
    testCompressedAndPatchedReads();
    testInvalidInputs();
}
