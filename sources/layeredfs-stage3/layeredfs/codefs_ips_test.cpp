// SPDX-License-Identifier: GPL-2.0-only
#include "codefs_ips.hpp"

#include <cassert>
#include <cstring>
#include <vector>

namespace {

void* allocate(void* context, size_t size) {
    auto& allocations = *static_cast<std::vector<void*>*>(context);
    void* value = ::operator new(size);
    allocations.push_back(value);
    return value;
}

void testNames() {
    uint8_t id[32] = {0xab, 0xcd};
    assert(LayeredFs::nsoIpsNameMatchesBuildId(
        "/kaihen/exefs_patches/test/abcd.ips", id));
    assert(LayeredFs::nsoIpsNameMatchesBuildId(
        "/kaihen/exefs_patches/test/ABCD.ips32", id));
    assert(!LayeredFs::nsoIpsNameMatchesBuildId("abce.ips", id));
    assert(!LayeredFs::nsoIpsNameMatchesBuildId("abc.ips", id));
    id[2] = 1;
    assert(!LayeredFs::nsoIpsNameMatchesBuildId("abcd.ips", id));
}

void testRecordOrderAndHeaderClipping() {
    const uint8_t patch[] = {
        'P','A','T','C','H',
        0,0,0xff, 0,3, 'a','b','c',
        0,1,2, 0,0, 0,4, 'Z',
        'E','O','F',
    };
    std::vector<void*> allocations;
    LayeredFs::NsoIpsList list = {};
    assert(LayeredFs::appendNsoIpsRecords(
        &list, patch, sizeof(patch), allocate, &allocations, 8) ==
        LayeredFs::NsoIpsStatus::Success);
    assert(list.count == 2);
    assert(list.first->address == 0);
    assert(list.first->size == 2);
    assert(std::memcmp(list.first->data, "bc", 2) == 0);
    assert(list.first->next->address == 2);
    assert(list.first->next->size == 4);
    assert(list.first->next->repeat);
    assert(list.first->next->data[0] == 'Z');
    assert(list.last == list.first->next);
    for (void* value : allocations) ::operator delete(value);
}

void testIps32AndMalformedInput() {
    const uint8_t patch[] = {
        'I','P','S','3','2',
        0,0,1,0, 0,1, 'Q',
        'E','E','O','F',
    };
    std::vector<void*> allocations;
    LayeredFs::NsoIpsList list = {};
    assert(LayeredFs::appendNsoIpsRecords(
        &list, patch, sizeof(patch), allocate, &allocations, 4) ==
        LayeredFs::NsoIpsStatus::Success);
    assert(list.count == 1 && list.first->address == 0);
    const uint8_t truncated[] = {'P','A','T','C','H',0,1,0,0,2,'x'};
    assert(LayeredFs::appendNsoIpsRecords(
        &list, truncated, sizeof(truncated), allocate, &allocations, 4) ==
        LayeredFs::NsoIpsStatus::InvalidPatch);
    for (void* value : allocations) ::operator delete(value);
}

} // namespace

int main() {
    testNames();
    testRecordOrderAndHeaderClipping();
    testIps32AndMalformedInput();
}
