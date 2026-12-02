// SPDX-License-Identifier: GPL-2.0-only
// KaihenRoCommand_WriteCode against a mocked process: one page of static
// code, one of read-only module code and one of writable data. Checks that
// every range is validated before any is written, the expected-bytes
// comparison, the order of the writes and their publication.
#include <cassert>
#include <cstring>

#include "../source/code_write.h"
#include "../source/process_memory.h"
#include "../source/results.h"
#include "../../libkaihen/include/kaihen/protocol.h"
extern "C" {
#include <switch/kernel/virtmem.h>
#include <switch/arm/cache.h>
}

namespace {

constexpr Handle Process = 42;
constexpr u64 Text = 0x80000000;        // CodeStatic, R-X: two pages.
constexpr u64 ModuleRodata = 0x80002000; // ModuleCodeStatic, R--.
constexpr u64 Data = 0x80003000;         // CodeMutable, RW-.
constexpr u64 PageSize = 0x1000;

// The process's pages, which RO's views alias.
alignas(4096) u8 g_process[4 * PageSize];
u32 g_maps;
u32 g_unmaps;
u32 g_published_bytes;
u32 g_invalidated_bytes;
alignas(4096) u8 g_view[2 * PageSize];
u64 g_view_source;
u64 g_view_size;

u8* processBytes(u64 address) {
    assert(address >= Text && address <= Text + sizeof(g_process));
    return g_process + (address - Text);
}

} // namespace

Result svcQueryProcessMemory(MemoryInfo* info, u32* page, Handle process, u64 address) {
    assert(process == Process);
    *info = {};
    *page = 0;
    if (address >= Text && address < ModuleRodata) {
        *info = {Text, 2 * PageSize, MemType_CodeStatic, 0, Perm_Rx, 0, 0, 0};
    } else if (address >= ModuleRodata && address < Data) {
        *info = {ModuleRodata, PageSize, MemType_ModuleCodeStatic, 0, Perm_R, 0, 0, 0};
    } else if (address >= Data && address < Data + PageSize) {
        *info = {Data, PageSize, MemType_CodeMutable, 0, Perm_Rw, 0, 0, 0};
    } else {
        info->addr = address & ~(PageSize - 1);
        info->size = PageSize;
    }
    return 0;
}

extern "C" void virtmemLock(void) {}
extern "C" void virtmemUnlock(void) {}
extern "C" void* virtmemFindAslr(size_t size, size_t alignment) {
    assert(size && size <= sizeof(g_view) && alignment == PageSize);
    return g_view;
}

// A view holds a copy of the process's pages while it is mapped, and the
// copy goes back when it is unmapped: what RO writes through a real view.
Result svcMapProcessMemory(void* local, Handle process, u64 address, u64 size) {
    assert(local == g_view && process == Process && !g_view_size);
    assert(!(address & (PageSize - 1)) && size && !(size & (PageSize - 1)) && size <= sizeof(g_view));
    std::memcpy(g_view, processBytes(address), size);
    g_view_source = address;
    g_view_size = size;
    g_maps++;
    return 0;
}

Result svcUnmapProcessMemory(void* local, Handle process, u64 address, u64 size) {
    assert(local == g_view && process == Process && address == g_view_source && size == g_view_size);
    std::memcpy(processBytes(address), g_view, size);
    g_view_size = 0;
    g_unmaps++;
    return 0;
}

extern "C" void armDCacheClean(void* address, size_t size) {
    assert(!(reinterpret_cast<u64>(address) & 3) && !(size & 3));
    g_published_bytes += size;
}

extern "C" void armICacheInvalidate(void* address, size_t size) {
    assert(!(reinterpret_cast<u64>(address) & 3) && !(size & 3));
    g_invalidated_bytes += size;
}

namespace {

struct Request {
    KaihenCodeWrite ranges[KAIHEN_CODE_WRITE_MAX_RANGES + 1];
    u8 payload[KAIHEN_CODE_WRITE_MAX_PAYLOAD + 8];
    u64 count = 0;
    u64 payload_size = 0;

    void add(u64 address, const void* replacement, u32 size, const void* expected = nullptr) {
        ranges[count++] = {address, size, expected ? u32(KaihenCodeWriteFlag_CheckExpected) : 0};
        if (expected) {
            std::memcpy(payload + payload_size, expected, size);
            payload_size += size;
        }
        std::memcpy(payload + payload_size, replacement, size);
        payload_size += size;
    }

    Result send(u64* written) const {
        const RoCodeWriteRequest request = {ranges, count * sizeof(KaihenCodeWrite), payload,
                                            payload_size, count};
        return roWriteProcessCode(Process, request, written);
    }
};

void resetProcess() {
    for (u64 i = 0; i < sizeof(g_process); i++)
        g_process[i] = u8(i * 7);
    g_maps = g_unmaps = g_published_bytes = g_invalidated_bytes = 0;
}

void writesInOrderAndPublishes() {
    resetProcess();
    const u32 branch = 0x14000010;
    const u32 nop = 0xd503201f;
    Request request;
    request.add(Text + 0x100, &branch, sizeof(branch), processBytes(Text + 0x100));
    request.add(Text + 0x104, &nop, sizeof(nop));
    request.add(Text + 0x100, &nop, sizeof(nop)); // A later range overrides an earlier one.
    const u8 table[3] = {1, 2, 3};
    request.add(ModuleRodata + 0x13, table, sizeof(table));

    u64 written = 0;
    assert(request.send(&written) == 0 && written == 4);
    assert(!std::memcmp(processBytes(Text + 0x100), &nop, sizeof(nop)));
    assert(!std::memcmp(processBytes(Text + 0x104), &nop, sizeof(nop)));
    assert(!std::memcmp(processBytes(ModuleRodata + 0x13), table, sizeof(table)));
    // One view to compare, then one per write; each is unmapped.
    assert(g_maps == 5 && g_unmaps == 5);
    // Three words, and three bytes at 0x13 widened to the two words they touch.
    assert(g_published_bytes == 3 * 4 + 8 && g_invalidated_bytes == g_published_bytes);
}

void mismatchWritesNothing() {
    resetProcess();
    const u32 nop = 0xd503201f;
    const u32 wrong = 0;
    Request request;
    request.add(Text + 0x200, &nop, sizeof(nop));
    request.add(Text + 0x300, &nop, sizeof(nop), &wrong);

    u8 before[sizeof(g_process)];
    std::memcpy(before, g_process, sizeof(g_process));
    u64 written = 1;
    assert(request.send(&written) == KAIHEN_RESULT_CODE_MISMATCH && written == 0);
    assert(!std::memcmp(before, g_process, sizeof(g_process)));
    assert(g_maps == g_unmaps);
}

void rejectsOtherMemory() {
    resetProcess();
    const u32 nop = 0xd503201f;
    u64 written = 0;

    // Writable data: the process writes it itself.
    Request data;
    data.add(Text + 0x10, &nop, sizeof(nop));
    data.add(Data, &nop, sizeof(nop));
    assert(data.send(&written) == RoResult_BadRequest && written == 0);

    // A range that runs past its region, into the next one.
    Request crossing;
    const u8 bytes[8] = {};
    crossing.add(ModuleRodata - 4, bytes, sizeof(bytes));
    assert(crossing.send(&written) == RoResult_BadRequest);

    // Unmapped memory.
    Request unmapped;
    unmapped.add(0x90000000, &nop, sizeof(nop));
    assert(unmapped.send(&written) == RoResult_BadRequest);
    assert(g_maps == 0 && g_unmaps == 0);
}

void rejectsMalformedRequests() {
    resetProcess();
    const u32 nop = 0xd503201f;
    u64 written = 0;

    Request extra_payload;
    extra_payload.add(Text, &nop, sizeof(nop));
    extra_payload.payload_size += 4;
    assert(extra_payload.send(&written) == RoResult_BadRequest);

    Request short_payload;
    short_payload.add(Text, &nop, sizeof(nop));
    short_payload.payload_size -= 1;
    assert(short_payload.send(&written) == RoResult_BadRequest);

    Request unknown_flag;
    unknown_flag.add(Text, &nop, sizeof(nop));
    unknown_flag.ranges[0].flags = 2;
    assert(unknown_flag.send(&written) == RoResult_BadRequest);

    Request too_large;
    static u8 page[KAIHEN_CODE_WRITE_MAX_RANGE_SIZE + 4];
    too_large.add(Text, page, sizeof(page));
    assert(too_large.send(&written) == RoResult_BadRequest);

    Request too_many;
    for (u32 i = 0; i <= KAIHEN_CODE_WRITE_MAX_RANGES; i++)
        too_many.add(Text + i * 4, &nop, sizeof(nop));
    assert(too_many.send(&written) == RoResult_BadRequest);

    Request empty;
    assert(empty.send(&written) == RoResult_BadRequest);
    assert(g_maps == 0);
}

} // namespace

int main() {
    writesInOrderAndPublishes();
    mismatchWritesNothing();
    rejectsOtherMemory();
    rejectsMalformedRequests();
    return 0;
}
