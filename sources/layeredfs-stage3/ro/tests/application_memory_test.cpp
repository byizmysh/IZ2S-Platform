// SPDX-License-Identifier: GPL-2.0-only
// The application-memory commands on ro:dmnt against a mocked kernel: a game
// with text, data and heap, and a system process. Requests are built with
// libnx's HIPC encoder; replies are checked word by word.
#include <cassert>
#include <cstring>

#include "../source/application_memory.h"
#include "../source/process_memory.h"
#include "../source/results.h"
extern "C" {
#include <switch/kernel/virtmem.h>
#include <switch/arm/cache.h>
}

namespace {

constexpr Handle Game = 42;
constexpr Handle SystemProcess = 43;
constexpr u64 GamePid = 0x81;
constexpr u64 SystemPid = 0x51;
constexpr u64 GameProgramId = 0x0400486024dec000;
constexpr u64 SystemProgramId = 0x0100000000001000;
constexpr u64 PageSize = 0x1000;

constexpr u64 Text = 0x80000000; // CodeStatic, R-X.
constexpr u64 Data = 0x80001000; // CodeMutable, RW-.
constexpr u64 Heap = 0x80002000; // Heap, RW-.
constexpr u64 Shared = 0x80003000; // SharedMem: not application memory.

alignas(4096) u8 g_game[4 * PageSize];
alignas(4096) u8 g_view[2 * PageSize];
u64 g_view_source;
u64 g_view_size;
u32 g_published_bytes;
Handle g_closed[16];
u32 g_close_count;

u8* gameBytes(u64 address) {
    assert(address >= Text && address <= Text + sizeof(g_game));
    return g_game + (address - Text);
}

} // namespace

Result svcGetProcessId(u64* out, Handle process) {
    if (process == Game) {
        *out = GamePid;
        return 0;
    }
    if (process == SystemProcess) {
        *out = SystemPid;
        return 0;
    }
    return KERNELRESULT(InvalidHandle);
}

Result svcGetInfo(u64* out, u32 type, Handle process, u64) {
    assert(type == InfoType_ProgramId);
    *out = process == Game ? GameProgramId : SystemProgramId;
    return 0;
}

Result svcQueryProcessMemory(MemoryInfo* info, u32* page, Handle process, u64 address) {
    assert(process == Game || process == SystemProcess);
    *page = 0;
    const u64 region = address & ~(PageSize - 1);
    *info = {region, PageSize, MemType_Unmapped, 0, Perm_None, 0, 0, 0};
    if (region == Text)
        *info = {Text, PageSize, MemType_CodeStatic, 0, Perm_Rx, 0, 0, 0};
    else if (region == Data)
        *info = {Data, PageSize, MemType_CodeMutable, 0, Perm_Rw, 0, 0, 0};
    else if (region == Heap)
        *info = {Heap, PageSize, MemType_Heap, 0, Perm_Rw, 0, 0, 0};
    else if (region == Shared)
        *info = {Shared, PageSize, MemType_SharedMem, 0, Perm_Rw, 0, 0, 0};
    return 0;
}

Result svcCloseHandle(Handle handle) {
    assert(g_close_count < 16);
    g_closed[g_close_count++] = handle;
    return 0;
}

extern "C" void virtmemLock(void) {}
extern "C" void virtmemUnlock(void) {}
extern "C" void* virtmemFindAslr(size_t size, size_t alignment) {
    assert(size && size <= sizeof(g_view) && alignment == PageSize);
    return g_view;
}

// A view holds a copy of the game's pages while it is mapped. As the kernel
// does, the mock refuses heap: its state has no CanMapProcess flag.
Result svcMapProcessMemory(void* local, Handle process, u64 address, u64 size) {
    assert(local == g_view && process == Game && !g_view_size && size <= sizeof(g_view));
    if (address < Heap + PageSize && address + size > Heap)
        return KERNELRESULT(InvalidMemoryState);
    std::memcpy(g_view, gameBytes(address), size);
    g_view_source = address;
    g_view_size = size;
    return 0;
}

Result svcUnmapProcessMemory(void* local, Handle process, u64 address, u64 size) {
    assert(local == g_view && process == Game && address == g_view_source && size == g_view_size);
    std::memcpy(gameBytes(address), g_view, size);
    g_view_size = 0;
    return 0;
}

extern "C" void armDCacheClean(void*, size_t size) {
    g_published_bytes += size;
}
extern "C" void armICacheInvalidate(void*, size_t) {}

// The ldr:ro client contexts: the game and the system process have one each.
Handle roFindClientProcess(const RoSession*, u32, u64 process_id) {
    if (process_id == GamePid)
        return Game;
    if (process_id == SystemPid)
        return SystemProcess;
    return INVALID_HANDLE;
}

namespace {

u32 g_words[64];

/// Builds a ro:dmnt request as libnx's serviceDispatch sends it.
void* request(u32 command, const void* payload, u32 payload_size, Handle process,
              const void* send, u64 send_size, void* receive, u64 receive_size) {
    std::memset(g_words, 0, sizeof(g_words));
    HipcRequest hipc = hipcMakeRequestInline(g_words,
        .type = CmifCommandType_Request,
        .num_send_buffers = send ? 1u : 0u,
        .num_recv_buffers = receive ? 1u : 0u,
        .num_data_words = u32((sizeof(CmifInHeader) + payload_size + 0x10 + 3) / 4),
        .num_copy_handles = process ? 1u : 0u);
    if (send)
        hipc.send_buffers[0] = hipcMakeBuffer(send, send_size, HipcBufferMode_Normal);
    if (receive)
        hipc.recv_buffers[0] = hipcMakeBuffer(receive, receive_size, HipcBufferMode_Normal);
    if (process)
        hipc.copy_handles[0] = process;
    auto* header = static_cast<CmifInHeader*>(cmifGetAlignedDataStart(hipc.data_words, g_words));
    header->magic = CMIF_IN_HEADER_MAGIC;
    header->command_id = command;
    std::memcpy(header + 1, payload, payload_size);
    return g_words;
}

Result replyResult() {
    const HipcParsedRequest reply = hipcParseRequest(g_words);
    const auto* header = static_cast<const CmifOutHeader*>(cmifGetAlignedDataStart(reply.data.data_words, g_words));
    return header->result;
}

Handle replyHandle() {
    const HipcParsedRequest reply = hipcParseRequest(g_words);
    return reply.meta.num_copy_handles ? reply.data.copy_handles[0] : INVALID_HANDLE;
}

Result send(void* message) {
    assert(roServeApplicationMemory(message, nullptr, 0));
    return replyResult();
}

void findsTheApplication() {
    u64 pid = GamePid;
    assert(send(request(KaihenRoMemoryCommand_GetApplicationProcess, &pid, sizeof(pid), 0,
                        nullptr, 0, nullptr, 0)) == 0);
    assert(replyHandle() == Game);

    // A system process's handle is not given out, and a process without an
    // ldr:ro session is not found.
    pid = SystemPid;
    assert(send(request(KaihenRoMemoryCommand_GetApplicationProcess, &pid, sizeof(pid), 0,
                        nullptr, 0, nullptr, 0)) == MAKERESULT(Module_Libnx, LibnxError_NotFound));
    assert(replyHandle() == INVALID_HANDLE);
    pid = 0x99;
    assert(send(request(KaihenRoMemoryCommand_GetApplicationProcess, &pid, sizeof(pid), 0,
                        nullptr, 0, nullptr, 0)) == MAKERESULT(Module_Libnx, LibnxError_NotFound));
    // RO keeps the handles of its client contexts.
    assert(g_close_count == 0);
}

void queriesReadsAndWrites() {
    for (u64 i = 0; i < sizeof(g_game); i++)
        g_game[i] = u8(i);

    MemoryInfo info = {};
    KaihenApplicationMemoryRange range = {GamePid, Heap + 0x10, 0};
    assert(send(request(KaihenRoMemoryCommand_QueryApplicationMemory, &range, sizeof(range), Game,
                        nullptr, 0, &info, sizeof(info))) == 0);
    assert(info.addr == Heap && info.type == MemType_Heap);

    u8 bytes[8] = {};
    range = {GamePid, Data + 0x20, sizeof(bytes)};
    assert(send(request(KaihenRoMemoryCommand_ReadApplicationMemory, &range, sizeof(range), Game,
                        nullptr, 0, bytes, sizeof(bytes))) == 0);
    assert(!std::memcmp(bytes, gameBytes(Data + 0x20), sizeof(bytes)));

    // Data is written as it is; code is published as well.
    const u8 value[4] = {9, 8, 7, 6};
    range = {GamePid, Data + 0x31, sizeof(value)};
    assert(send(request(KaihenRoMemoryCommand_WriteApplicationMemory, &range, sizeof(range), Game,
                        value, sizeof(value), nullptr, 0)) == 0);
    assert(!std::memcmp(gameBytes(Data + 0x31), value, sizeof(value)) && g_published_bytes == 0);
    const u32 nop = 0xd503201f;
    range = {GamePid, Text + 0x40, sizeof(nop)};
    assert(send(request(KaihenRoMemoryCommand_WriteApplicationMemory, &range, sizeof(range), Game,
                        &nop, sizeof(nop), nullptr, 0)) == 0);
    assert(!std::memcmp(gameBytes(Text + 0x40), &nop, sizeof(nop)) && g_published_bytes == 4);

    // Each request's copied handle is closed.
    assert(g_close_count == 4);
    for (u32 i = 0; i < g_close_count; i++)
        assert(g_closed[i] == Game);
    g_close_count = 0;
}

void rejectsOtherProcessesAndMemory() {
    u8 bytes[8] = {};
    const u8 before = *gameBytes(Data);

    // A system process.
    KaihenApplicationMemoryRange range = {SystemPid, Data, sizeof(bytes)};
    assert(send(request(KaihenRoMemoryCommand_ReadApplicationMemory, &range, sizeof(range),
                        SystemProcess, nullptr, 0, bytes, sizeof(bytes))) == RoResult_BadRequest);
    // A process ID that is not the handle's.
    range = {SystemPid, Data, sizeof(bytes)};
    assert(send(request(KaihenRoMemoryCommand_WriteApplicationMemory, &range, sizeof(range), Game,
                        bytes, sizeof(bytes), nullptr, 0)) == RoResult_BadRequest);
    // Heap, which RO cannot map, is refused before the kernel is asked.
    const u8 heap_before = *gameBytes(Heap);
    range = {GamePid, Heap, sizeof(bytes)};
    assert(send(request(KaihenRoMemoryCommand_ReadApplicationMemory, &range, sizeof(range), Game,
                        nullptr, 0, bytes, sizeof(bytes))) == RoResult_BadRequest);
    assert(send(request(KaihenRoMemoryCommand_WriteApplicationMemory, &range, sizeof(range), Game,
                        bytes, sizeof(bytes), nullptr, 0)) == RoResult_BadRequest);
    assert(*gameBytes(Heap) == heap_before);
    // Memory that is not the application's own, and a range across regions.
    range = {GamePid, Shared, sizeof(bytes)};
    assert(send(request(KaihenRoMemoryCommand_ReadApplicationMemory, &range, sizeof(range), Game,
                        nullptr, 0, bytes, sizeof(bytes))) == RoResult_BadRequest);
    range = {GamePid, Data - 4, sizeof(bytes)};
    assert(send(request(KaihenRoMemoryCommand_WriteApplicationMemory, &range, sizeof(range), Game,
                        bytes, sizeof(bytes), nullptr, 0)) == RoResult_BadRequest);
    // A receive buffer smaller than the range, and a write over the limit.
    range = {GamePid, Data, sizeof(bytes)};
    assert(send(request(KaihenRoMemoryCommand_ReadApplicationMemory, &range, sizeof(range), Game,
                        nullptr, 0, bytes, 4)) == RoResult_BadRequest);
    range = {GamePid, Data, KAIHEN_APPLICATION_WRITE_MAX + 1};
    assert(send(request(KaihenRoMemoryCommand_WriteApplicationMemory, &range, sizeof(range), Game,
                        bytes, KAIHEN_APPLICATION_WRITE_MAX + 1, nullptr, 0)) == RoResult_BadRequest);
    assert(*gameBytes(Data) == before && g_view_size == 0);
    assert(g_close_count == 8);
    g_close_count = 0;
}

void leavesOtherCommands() {
    const u64 payload = 0;
    request(0x524f0016, &payload, sizeof(payload), 0, nullptr, 0, nullptr, 0);
    u32 copy[64];
    std::memcpy(copy, g_words, sizeof(copy));
    assert(!roServeApplicationMemory(g_words, nullptr, 0));
    assert(!std::memcmp(copy, g_words, sizeof(copy)));
}

} // namespace

int main() {
    findsTheApplication();
    queriesReadsAndWrites();
    rejectsOtherProcessesAndMemory();
    leavesOtherCommands();
    return 0;
}
