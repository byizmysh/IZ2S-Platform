// SPDX-License-Identifier: GPL-2.0-only
// FS executable patch ownership against a mocked process alias. This checks
// installation, overlap rejection, automatic restore, and retry after a
// restore conflict without touching the console.
#include <cassert>
#include <cstring>

#include "../source/fs_memory.cpp"

RoDiagnostics roGetDiagnostics() { return {}; }
Result roAdoptPatchFilesystem(Handle) { return 0; }

namespace {

constexpr Handle FsProcess = 42;
constexpr u64 FsPid = 123;
constexpr u64 FsCode = 0x4000;
constexpr u64 FsHeap = 0x5000;
constexpr u64 FsMutable = 0x6000;
constexpr u64 FsFree = 0x8000;
alignas(4096) u8 g_alias[4096];
u32 g_clean_count;
u32 g_invalidate_count;
u32 g_close_count;
bool g_fail_unmap;
u32 g_code_maps;
u32 g_code_unmaps;
u32 g_code_permissions;

} // namespace

Result svcGetProcessId(u64* out, Handle process) {
    assert(process == FsProcess);
    *out = FsPid;
    return 0;
}

Result svcGetInfo(u64* out, u32 type, Handle process, u64) {
    assert(process == FsProcess && type == InfoType_ProgramId);
    *out = FilesystemProgramId;
    return 0;
}

Result svcQueryProcessMemory(MemoryInfo* info, u32* page, Handle process, u64 address) {
    assert(process == FsProcess &&
           (address == FsCode || address == FsHeap ||
            address == FsMutable || address == FsFree));
    *info = {};
    info->addr = address;
    info->size = sizeof(g_alias);
    info->type = address == FsCode ? MemType_CodeStatic :
                 address == FsHeap ? MemType_Heap :
                 address == FsMutable ? MemType_CodeMutable : MemType_Unmapped;
    info->perm = address == FsCode ? Perm_Rx :
                 (address == FsHeap || address == FsMutable) ? Perm_Rw : Perm_None;
    *page = 0;
    return 0;
}

Result svcQueryMemory(MemoryInfo* info, u32* page, u64 address) {
    assert(address == reinterpret_cast<u64>(g_alias));
    *info = {};
    info->addr = address;
    info->size = sizeof(g_alias);
    info->perm = Perm_Rw;
    *page = 0;
    return 0;
}

void virtmemLock(void) {}
void virtmemUnlock(void) {}
void* virtmemFindAslr(size_t size, size_t alignment) {
    assert(size == 4096 && alignment == 4096);
    return g_alias;
}

Result svcMapProcessMemory(void* local, Handle process, u64 address, u64 size) {
    assert(local == g_alias && process == FsProcess &&
           (address == FsCode || address == FsHeap ||
            address == FsMutable) && size == 4096);
    return 0;
}

Result svcUnmapProcessMemory(void* local, Handle process, u64 address, u64 size) {
    assert(local == g_alias && process == FsProcess &&
           (address == FsCode || address == FsHeap ||
            address == FsMutable) && size == 4096);
    if (g_fail_unmap) {
        g_fail_unmap = false;
        return KERNELRESULT(TimedOut);
    }
    return 0;
}

Result svcCloseHandle(Handle handle) {
    assert(handle == FsProcess);
    g_close_count++;
    return 0;
}

Result svcMapProcessCodeMemory(Handle process, u64 destination, u64 source, u64 size) {
    assert(process == FsProcess && destination == FsFree &&
           source == FsHeap && size == 4096);
    g_code_maps++;
    return 0;
}

Result svcSetProcessMemoryPermission(Handle process, u64 destination, u64 size, u32 perm) {
    assert(process == FsProcess && destination == FsFree &&
           size == 4096 && perm == Perm_Rx);
    g_code_permissions++;
    return 0;
}

Result svcUnmapProcessCodeMemory(Handle process, u64 destination, u64 source, u64 size) {
    assert(process == FsProcess && destination == FsFree &&
           source == FsHeap && size == 4096);
    g_code_unmaps++;
    return 0;
}

void armDCacheClean(void* address, size_t size) {
    assert(address == g_alias && size == 4);
    g_clean_count++;
}

void armDCacheFlush(void* address, size_t size) {
    assert(address == g_alias && size == 4);
}

void armICacheInvalidate(void* address, size_t size) {
    assert(address == g_alias && size == 4);
    g_invalidate_count++;
}

int main() {
    RoProcessMemoryRequest region_request = {FsPid, FsCode, 0, 0};
    MemoryInfo region = {};
    assert(queryFsMemory(FsProcess, region_request, &region, sizeof(region)) == 0);
    assert(region.addr == FsCode && region.type == MemType_CodeStatic);

    const u8 original[4] = {0x1f, 0x20, 0x03, 0xd5};
    const u8 replacement[4] = {0x00, 0x04, 0x00, 0x14};
    std::memcpy(g_alias, original, sizeof(original));

    RoFsPatchSession owner = {};
    RoProcessCodePatchRequest patch = {};
    patch.range = {FsPid, FsCode, 4, 0};
    std::memcpy(patch.expected, original, sizeof(original));
    std::memcpy(patch.replacement, replacement, sizeof(replacement));

    bool retained = false;
    assert(installFsPatch(&owner, FsProcess, patch, &retained) == 0);
    assert(retained && !std::memcmp(g_alias, replacement, 4));
    assert(g_clean_count == 1 && g_invalidate_count == 1);

    retained = false;
    assert(R_FAILED(installFsPatch(&owner, FsProcess, patch, &retained)));
    assert(!retained && g_close_count == 0);

    // A changed span cannot be restored blindly; its record stays owned.
    g_alias[0] ^= 1;
    assert(R_FAILED(roFsMemoryClose(&owner)));
    assert(g_close_count == 0 && g_patches != nullptr);

    std::memcpy(g_alias, replacement, 4);
    assert(roFsMemoryClose(&owner) == 0);
    assert(!std::memcmp(g_alias, original, 4));
    assert(g_clean_count == 2 && g_invalidate_count == 2);
    assert(g_close_count == 1 && g_patches == nullptr);

    // An unmap failure after the instruction store must still own the
    // changed bytes and process handle so close can restore them.
    g_fail_unmap = true;
    retained = false;
    assert(R_FAILED(installFsPatch(&owner, FsProcess, patch, &retained)));
    assert(retained && g_patches != nullptr);
    assert(!std::memcmp(g_alias, replacement, 4));
    assert(roFsMemoryClose(&owner) == 0);
    assert(!std::memcmp(g_alias, original, 4));
    assert(g_patches == nullptr);
    assert(g_close_count == 2);

    // The mock maps FS heap; the kernel does not (heap has no CanMapProcess
    // state flag, and the live FS heap write returned 0xd401). These cases
    // check RO's own bookkeeping only.
    const u8 heap_original[4] = {1, 2, 3, 4};
    const u8 heap_replacement[4] = {5, 6, 7, 8};
    std::memcpy(g_alias, heap_original, 4);
    RoProcessMemoryRequest heap_request = {FsPid, FsHeap, 4, 0};
    assert(replaceFsData(FsProcess, heap_request, heap_original, 4,
                         heap_replacement, 4, false) == 0);
    u8 heap_readback[4];
    assert(readFsHeap(FsProcess, heap_request, heap_readback, 4) == 0);
    assert(!std::memcmp(heap_readback, heap_replacement, 4));
    assert(R_FAILED(replaceFsData(FsProcess, heap_request, heap_original, 4,
                                  heap_original, 4, false)));

    std::memcpy(g_alias, heap_original, 4);
    RoProcessMemoryRequest mutable_request = {FsPid, FsMutable, 4, 0};
    assert(replaceFsData(FsProcess, mutable_request, heap_original, 4,
                         heap_replacement, 4, true) == 0);
    assert(!std::memcmp(g_alias, heap_replacement, 4));
    assert(R_FAILED(replaceFsData(FsProcess, mutable_request, heap_original, 4,
                                  heap_original, 4, true)));
    assert(R_FAILED(replaceFsData(FsProcess, heap_request, heap_original, 4,
                                  heap_replacement, 4, true)));

    const OuncehenFsCodeMapping mapping = {FsPid, FsHeap, FsFree, 4096};
    retained = false;
    assert(mapFsCode(&owner, FsProcess, mapping, &retained) == 0);
    assert(retained && g_code_maps == 1 && g_code_permissions == 1);
    assert(findCodeMapping(mapping));
    // Closing the session must not pull code out from under an FS thread.
    assert(roFsMemoryClose(&owner) == 0);
    assert(findCodeMapping(mapping) && !findCodeMapping(mapping)->owner);
    RoFsPatchSession next_owner = {};
    assert(unmapFsCode(&next_owner, mapping) == 0);
    assert(g_code_unmaps == 1 && !findCodeMapping(mapping));

    // An unexpectedly closed plugin session restores entry patches but
    // leaves resident support code in place for a thread already inside it.
    std::memcpy(g_alias, original, sizeof(original));
    patch.range.reserved = OuncehenCodePatchFlag_RetainOnClose;
    retained = false;
    assert(installFsPatch(&owner, FsProcess, patch, &retained) == 0);
    assert(retained && g_patches && g_patches->retain_on_close);
    assert(roFsMemoryClose(&owner) == 0);
    assert(!std::memcmp(g_alias, replacement, sizeof(replacement)));
    assert(g_patches && !g_patches->owner);
    assert(R_FAILED(installFsPatch(&next_owner, FsProcess, patch, &retained)));
    releaseRecord(g_patches);
    std::memcpy(g_alias, original, sizeof(original));

    // The IPC wrapper must distinguish a rejected overlap from an error
    // after RO changed the instruction. Otherwise a failed client install
    // could remove an older patch owned by the same session.
    alignas(16) u8 message[256] = {};
    auto* header = reinterpret_cast<CmifInHeader*>(message);
    header->magic = CMIF_IN_HEADER_MAGIC;
    header->command_id = RoProcessPatchCodeCommand;
    patch.range.reserved = 0;
    std::memcpy(header + 1, &patch, sizeof(patch));

    u8 owned = 0;
    HipcBufferDescriptor output = hipcMakeBuffer(&owned, sizeof(owned),
                                                   HipcBufferMode_Normal);
    Handle process_handle = FsProcess;
    HipcParsedRequest request = {};
    request.meta.type = CmifCommandType_Request;
    request.meta.num_copy_handles = 1;
    request.meta.num_recv_buffers = 1;
    request.meta.num_data_words = (sizeof(*header) + sizeof(patch)) / 4;
    request.data.copy_handles = &process_handle;
    request.data.recv_buffers = &output;
    request.data.data_words = reinterpret_cast<u32*>(message);

    retained = false;
    assert(runMemoryCommand(message, request, &next_owner, &retained) == 0);
    assert(owned == 1 && retained);

    owned = 0xff;
    retained = false;
    assert(R_FAILED(runMemoryCommand(message, request, &next_owner, &retained)));
    assert(owned == 0 && !retained);
    assert(roFsMemoryClose(&next_owner) == 0);

    owned = 0xff;
    retained = false;
    g_fail_unmap = true;
    assert(R_FAILED(runMemoryCommand(message, request, &next_owner, &retained)));
    assert(owned == 1 && retained);
    assert(roFsMemoryClose(&next_owner) == 0);

    // A command that ro:dmnt does not have is UnknownCommand, also with no
    // payload, as the native endpoint's GetProcessModuleInfo might send.
    g_fail_unmap = false;
    std::memset(message, 0, sizeof(message));
    header->magic = CMIF_IN_HEADER_MAGIC;
    header->command_id = 0;
    HipcParsedRequest unknown = {};
    unknown.meta.type = CmifCommandType_Request;
    unknown.meta.num_data_words = sizeof(*header) / 4;
    unknown.data.data_words = reinterpret_cast<u32*>(message);
    retained = false;
    assert(runMemoryCommand(message, unknown, &next_owner, &retained) ==
           KAIHEN_RESULT_UNKNOWN_COMMAND && !retained);
}
