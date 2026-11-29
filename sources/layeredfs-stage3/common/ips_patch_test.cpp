// SPDX-License-Identifier: GPL-2.0-only
#include "ips_patch.hpp"

#include <cassert>
#include <cstring>

namespace {

struct Buffer {
    const uint8_t* bytes;
    size_t size;
};

bool readBuffer(void* context, uint64_t offset, void* output, size_t size) {
    const auto& buffer = *static_cast<const Buffer*>(context);
    if (offset > buffer.size || size > buffer.size - offset) return false;
    std::memcpy(output, buffer.bytes + offset, size);
    return true;
}

Kaihen::IpsResult apply(const Buffer& patch, uint8_t* image,
                        size_t image_size, size_t protected_size,
                        size_t image_offset) {
    return Kaihen::applyIpsPatch(
        {const_cast<Buffer*>(&patch), readBuffer, patch.size}, image,
        image_size, protected_size, image_offset);
}

void testNroRecordsAndProtectedHeader() {
    const uint8_t patch[] = {
        'P', 'A', 'T', 'C', 'H',
        0x00, 0x00, 0x7f, 0x00, 0x03, 0x11, 0x22, 0x33,
        0x00, 0x00, 0x82, 0x00, 0x00, 0x00, 0x03, 0x55,
        'E', 'O', 'F',
    };
    uint8_t image[0x100] = {};
    assert(apply({patch, sizeof(patch)}, image, sizeof(image), 0x80, 0) ==
           Kaihen::IpsResult::Success);
    assert(image[0x7f] == 0 && image[0x80] == 0x22 &&
           image[0x81] == 0x33);
    assert(image[0x82] == 0x55 && image[0x83] == 0x55 &&
           image[0x84] == 0x55);
}

void testNsoOffsetAndIps32() {
    const uint8_t patch[] = {
        'I', 'P', 'S', '3', '2',
        0x00, 0x00, 0x01, 0x00, 0x00, 0x02, 0xde, 0xad,
        'E', 'E', 'O', 'F',
    };
    uint8_t image[0x80] = {};
    assert(apply({patch, sizeof(patch)}, image, sizeof(image),
                 0x100, 0x100) == Kaihen::IpsResult::Success);
    assert(image[0] == 0xde && image[1] == 0xad);
}

void testMalformedPatchIsNotApplied() {
    const uint8_t patch[] = {
        'P', 'A', 'T', 'C', 'H',
        0x00, 0x00, 0x81, 0x00, 0x01, 0xaa,
        0x00, 0x00, 0xff, 0x00, 0x02, 0xbb, 0xcc,
        'E', 'O', 'F',
    };
    uint8_t image[0x100] = {};
    assert(apply({patch, sizeof(patch)}, image, sizeof(image), 0x80, 0) ==
           Kaihen::IpsResult::OutOfRange);
    assert(image[0x81] == 0);
}

void testBuildIdNames() {
    uint8_t id[32] = {0x12, 0xab};
    assert(Kaihen::ipsNameMatchesBuildId("12ab.ips", id));
    assert(Kaihen::ipsNameMatchesBuildId("12AB.ips", id));
    assert(Kaihen::ipsNameMatchesBuildId("12ab.ips32", id));
    assert(!Kaihen::ipsNameMatchesBuildId("12ac.ips", id));
    assert(!Kaihen::ipsNameMatchesBuildId("12a.ips", id));
    assert(!Kaihen::ipsNameMatchesBuildId("12ab.IPS", id));
    id[31] = 1;
    assert(!Kaihen::ipsNameMatchesBuildId("12ab.ips", id));
}

} // namespace

int main() {
    testNroRecordsAndProtectedHeader();
    testNsoOffsetAndIps32();
    testMalformedPatchIsNotApplied();
    testBuildIdNames();
}
