// SPDX-License-Identifier: GPL-2.0-only
#include "fs_memory.h"

#include <cstring>
#include <cstdlib>
#include <switch/result.h>
extern "C" {
#include <switch/kernel/svc.h>
#include <switch/kernel/virtmem.h>
#include <switch/arm/cache.h>
#include <switch/sf/hipc.h>
#include <switch/sf/cmif.h>
}
#include "../../common/ro_dmnt.h"
#include "session.h"
#include "wire.h"
#include "ips_patches.hpp"

namespace {

constexpr u64 FilesystemProgramId = 0x0400000000000000ULL;
constexpr u64 PageSize = 0x1000;
constexpr u64 MaximumReadSize = 0x400000;
constexpr u64 MaximumWriteSize = 256;
constexpr u64 MaximumCodePatchSize = 16;
// The FS text sizes that LayeredFS has plans for: FS with and without the
// exFAT driver (layeredfs/fs_plan.cpp). Only their last page changes
// permission.
constexpr u64 PlannedFsTextSizes[] = {0x24e000, 0x23e000};
constexpr size_t MessageSize = 0x100;

// The earlier live FS patch endpoint used this exact publication sequence.
// Keep it for executable aliases until a separate remote I-cache test
// qualifies a different cache helper on native Switch 2.
void publishFsCode(const void* address, u64 size) {
#if defined(__aarch64__)
    const u64 base = reinterpret_cast<u64>(address);
    for (u64 offset = 0; offset < size; offset += sizeof(u32))
        asm volatile("dc cvau, %0" :: "r"(base + offset) : "memory");
    asm volatile("dsb ish" ::: "memory");
    for (u64 offset = 0; offset < size; offset += sizeof(u32))
        asm volatile("ic ivau, %0" :: "r"(base + offset) : "memory");
    asm volatile("dsb ish; isb" ::: "memory");
#else
    armDCacheClean(const_cast<void*>(address), size);
    armICacheInvalidate(const_cast<void*>(address), size);
#endif
}

struct PatchRecord {
    PatchRecord* next;
    RoFsPatchSession* owner;
    Handle process;
    u64 process_id;
    u64 address;
    u64 size;
    bool retain_on_close;
    u8 original[16];
    u8 replacement[16];
};

struct CodeMappingRecord {
    CodeMappingRecord* next;
    RoFsPatchSession* owner;
    Handle process;
    OuncehenFsCodeMapping mapping;
};

// RO serves these sessions on one thread. Records remain here until an
// explicit unpatch or successful cleanup when their session closes.
PatchRecord* g_patches = nullptr;
CodeMappingRecord* g_code_mappings = nullptr;

bool overlaps(u64 first, u64 first_size, u64 second, u64 second_size) {
    return first < second + second_size && second < first + first_size;
}

PatchRecord* findPatch(RoFsPatchSession* owner, u64 process_id, u64 address) {
    for (PatchRecord* patch = g_patches; patch; patch = patch->next) {
        if (patch->owner == owner && patch->process_id == process_id &&
            patch->address == address)
            return patch;
    }
    return nullptr;
}

void releaseRecord(PatchRecord* record) {
    PatchRecord** link = &g_patches;
    while (*link && *link != record)
        link = &(*link)->next;
    if (*link == record)
        *link = record->next;
    svcCloseHandle(record->process);
    std::free(record);
}

CodeMappingRecord* findCodeMapping(const OuncehenFsCodeMapping& mapping) {
    for (CodeMappingRecord* record = g_code_mappings; record; record = record->next) {
        if (!std::memcmp(&record->mapping, &mapping, sizeof(mapping)))
            return record;
    }
    return nullptr;
}

void releaseCodeMapping(CodeMappingRecord* record) {
    CodeMappingRecord** link = &g_code_mappings;
    while (*link && *link != record)
        link = &(*link)->next;
    if (*link == record)
        *link = record->next;
    svcCloseHandle(record->process);
    std::free(record);
}

/// Checks that @p process is FS with the requested process ID, and that the
/// range fits the caller's buffer and the command's limit.
Result checkFsRequest(Handle process, const RoProcessMemoryRequest& request, u64 limit, u64 capacity) {
    u64 process_id = 0;
    u64 program_id = 0;
    Result rc = svcGetProcessId(&process_id, process);
    if (R_SUCCEEDED(rc))
        rc = svcGetInfo(&program_id, InfoType_ProgramId, process, 0);
    if (R_FAILED(rc))
        return rc;

    if (program_id != FilesystemProgramId || request.process_id != process_id || !request.size ||
        request.size > limit || request.size > capacity || request.address > UINT64_MAX - request.size)
        return RoResult_BadRequest;
    return 0;
}

Result queryFsMemory(Handle process, const RoProcessMemoryRequest& request,
                     void* output, u64 capacity) {
    u64 process_id = 0;
    u64 program_id = 0;
    Result rc = svcGetProcessId(&process_id, process);
    if (R_SUCCEEDED(rc))
        rc = svcGetInfo(&program_id, InfoType_ProgramId, process, 0);
    if (R_FAILED(rc))
        return rc;
    if (program_id != FilesystemProgramId || request.process_id != process_id ||
        request.size || request.reserved || !output || capacity < sizeof(MemoryInfo))
        return RoResult_BadRequest;

    MemoryInfo info = {};
    u32 page = 0;
    rc = svcQueryProcessMemory(&info, &page, process, request.address);
    if (R_SUCCEEDED(rc))
        std::memcpy(output, &info, sizeof(info));
    return rc;
}

/// Checks that the range lies in one block of FS code memory: static or
/// mutable code for a read, writable mutable code for a write.
Result checkCodeBlock(Handle process, const RoProcessMemoryRequest& request, bool write) {
    MemoryInfo info = {};
    u32 page = 0;
    const Result rc = svcQueryProcessMemory(&info, &page, process, request.address);
    if (R_FAILED(rc))
        return rc;

    const bool inside = request.address >= info.addr && request.size <= info.size &&
                        request.address - info.addr <= info.size - request.size;
    const bool code = write ? (info.type == MemType_CodeMutable && (info.perm & Perm_W))
                            : (info.type == MemType_CodeStatic || info.type == MemType_CodeMutable);
    if (!inside || !code || info.attr)
        return RoResult_BadRequest;
    return 0;
}

Result checkHeapBlock(Handle process, const RoProcessMemoryRequest& request) {
    MemoryInfo info = {};
    u32 page = 0;
    const Result rc = svcQueryProcessMemory(&info, &page, process, request.address);
    if (R_FAILED(rc))
        return rc;
    if (info.type != MemType_Heap || info.perm != Perm_Rw || info.attr ||
        request.address < info.addr || request.size > info.size ||
        request.address - info.addr > info.size - request.size)
        return RoResult_BadRequest;
    return 0;
}

Result checkMutableBlock(Handle process, const RoProcessMemoryRequest& request) {
    MemoryInfo info = {};
    u32 page = 0;
    const Result rc = svcQueryProcessMemory(&info, &page, process, request.address);
    if (R_FAILED(rc))
        return rc;
    if (info.type != MemType_CodeMutable || info.perm != Perm_Rw || info.attr ||
        request.address < info.addr || request.size > info.size ||
        request.address - info.addr > info.size - request.size)
        return RoResult_BadRequest;
    return 0;
}

/// The pages of a range, mapped into RO.
struct MappedRange {
    void* local;
    u64 page_address;
    u64 mapping_size;
    u8* bytes; ///< The range itself, within the mapped pages.
};

Result mapRange(Handle process, u64 address, u64 size, MappedRange* out) {
    const u64 page_address = address & ~(PageSize - 1);
    const u64 within_page = address - page_address;
    const u64 mapping_size = (within_page + size + PageSize - 1) & ~(PageSize - 1);

    virtmemLock();
    void* local = virtmemFindAslr(mapping_size, PageSize);
    if (!local) {
        virtmemUnlock();
        return MAKERESULT(Module_Libnx, LibnxError_OutOfMemory);
    }
    const Result rc = svcMapProcessMemory(local, process, page_address, mapping_size);
    virtmemUnlock();
    if (R_FAILED(rc))
        return rc;

    *out = MappedRange{local, page_address, mapping_size, static_cast<u8*>(local) + within_page};
    return 0;
}

Result unmapRange(Handle process, const MappedRange& range) {
    return svcUnmapProcessMemory(range.local, process, range.page_address, range.mapping_size);
}

Result readFsMemory(Handle process, const RoProcessMemoryRequest& request, void* output, u64 capacity) {
    Result rc = checkFsRequest(process, request, MaximumReadSize, capacity);
    if (R_SUCCEEDED(rc))
        rc = checkCodeBlock(process, request, false);
    MappedRange range;
    if (R_SUCCEEDED(rc))
        rc = mapRange(process, request.address, request.size, &range);
    if (R_FAILED(rc))
        return rc;

    std::memcpy(output, range.bytes, request.size);
    return unmapRange(process, range);
}

Result writeFsMemory(Handle process, const RoProcessMemoryRequest& request, const void* input, u64 capacity) {
    Result rc = checkFsRequest(process, request, MaximumWriteSize, capacity);
    if (R_SUCCEEDED(rc))
        rc = checkCodeBlock(process, request, true);
    MappedRange range;
    if (R_SUCCEEDED(rc))
        rc = mapRange(process, request.address, request.size, &range);
    if (R_FAILED(rc))
        return rc;

    std::memcpy(range.bytes, input, request.size);
    armDCacheFlush(range.bytes, request.size);
    return unmapRange(process, range);
}

Result readFsHeap(Handle process, const RoProcessMemoryRequest& request,
                  void* output, u64 capacity) {
    if (!output)
        return RoResult_BadRequest;
    Result rc = checkFsRequest(process, request, MaximumReadSize, capacity);
    if (R_SUCCEEDED(rc))
        rc = checkHeapBlock(process, request);
    MappedRange range;
    if (R_SUCCEEDED(rc))
        rc = mapRange(process, request.address, request.size, &range);
    if (R_FAILED(rc))
        return rc;
    std::memcpy(output, range.bytes, request.size);
    return unmapRange(process, range);
}

Result publishFsContext(Handle process,
                        const OuncehenFsContextPublication& publication) {
    if ((publication.address & 7) || !publication.expected ||
        !publication.replacement)
        return RoResult_BadRequest;
    const RoProcessMemoryRequest range = {
        publication.process_id, publication.address, sizeof(u64), 0,
    };
    Result rc = checkFsRequest(process, range, sizeof(u64), sizeof(u64));
    if (R_SUCCEEDED(rc))
        rc = checkHeapBlock(process, range);
    MappedRange mapped;
    if (R_SUCCEEDED(rc))
        rc = mapRange(process, range.address, range.size, &mapped);
    if (R_FAILED(rc))
        return rc;

    MemoryInfo alias = {};
    u32 page = 0;
    rc = svcQueryMemory(&alias, &page, reinterpret_cast<u64>(mapped.local));
    if (R_SUCCEEDED(rc) && (alias.perm != Perm_Rw || alias.attr))
        rc = RoResult_BadRequest;
    if (R_SUCCEEDED(rc)) {
        u64 expected = publication.expected;
        if (!__atomic_compare_exchange_n(
                reinterpret_cast<u64*>(mapped.bytes), &expected,
                publication.replacement, false,
                __ATOMIC_RELEASE, __ATOMIC_ACQUIRE)) {
            rc = RoResult_BadRequest;
        } else {
            armDCacheFlush(mapped.bytes, sizeof(u64));
        }
    }
    const Result unmap = unmapRange(process, mapped);
    return R_FAILED(unmap) ? unmap : rc;
}

Result replaceFsData(Handle process, const RoProcessMemoryRequest& request,
                     const void* expected, u64 expected_size,
                     const void* replacement, u64 replacement_size,
                     bool mutable_code) {
    if (!expected || !replacement)
        return RoResult_BadRequest;
    Result rc = checkFsRequest(process, request, MaximumWriteSize,
                               expected_size < replacement_size ? expected_size : replacement_size);
    if (R_SUCCEEDED(rc))
        rc = mutable_code ? checkMutableBlock(process, request)
                          : checkHeapBlock(process, request);
    MappedRange range;
    if (R_SUCCEEDED(rc))
        rc = mapRange(process, request.address, request.size, &range);
    if (R_FAILED(rc))
        return rc;

    MemoryInfo alias = {};
    u32 page = 0;
    rc = svcQueryMemory(&alias, &page, reinterpret_cast<u64>(range.local));
    if (R_SUCCEEDED(rc) && (alias.perm != Perm_Rw || alias.attr))
        rc = RoResult_BadRequest;
    if (R_SUCCEEDED(rc) && std::memcmp(range.bytes, expected, request.size))
        rc = RoResult_BadRequest;
    if (R_SUCCEEDED(rc)) {
        std::memcpy(range.bytes, replacement, request.size);
        armDCacheFlush(range.bytes, request.size);
    }
    const Result unmap_result = unmapRange(process, range);
    return R_FAILED(unmap_result) ? unmap_result : rc;
}

Result mapFsCode(RoFsPatchSession* owner, Handle process,
                 const OuncehenFsCodeMapping& mapping, bool* retain_process) {
    constexpr u64 MaximumMappingSize = 0x400000;
    if (!mapping.size || mapping.size > MaximumMappingSize ||
        ((mapping.source | mapping.destination | mapping.size) & (PageSize - 1)) ||
        mapping.source > UINT64_MAX - mapping.size ||
        mapping.destination > UINT64_MAX - mapping.size)
        return RoResult_BadRequest;

    const RoProcessMemoryRequest source = {
        mapping.process_id, mapping.source, mapping.size, 0,
    };
    Result rc = checkFsRequest(process, source, MaximumMappingSize, MaximumMappingSize);
    if (R_SUCCEEDED(rc))
        rc = checkHeapBlock(process, source);
    if (R_FAILED(rc))
        return rc;

    MemoryInfo free_region = {};
    u32 page = 0;
    rc = svcQueryProcessMemory(&free_region, &page, process, mapping.destination);
    if (R_FAILED(rc))
        return rc;
    if (free_region.type != MemType_Unmapped || mapping.destination < free_region.addr ||
        mapping.size > free_region.size ||
        mapping.destination - free_region.addr > free_region.size - mapping.size)
        return RoResult_BadRequest;
    if (findCodeMapping(mapping))
        return RoResult_BadRequest;

    auto* record = static_cast<CodeMappingRecord*>(std::calloc(1, sizeof(CodeMappingRecord)));
    if (!record)
        return MAKERESULT(Module_Libnx, LibnxError_OutOfMemory);
    rc = svcMapProcessCodeMemory(process, mapping.destination, mapping.source, mapping.size);
    if (R_FAILED(rc)) {
        std::free(record);
        return rc;
    }

    // Record ownership before changing permissions. If rollback fails, the
    // mapping and process handle remain available for explicit cleanup.
    *record = {g_code_mappings, owner, process, mapping};
    g_code_mappings = record;
    *retain_process = true;
    rc = svcSetProcessMemoryPermission(process, mapping.destination, mapping.size, Perm_Rx);
    if (R_FAILED(rc)) {
        const Result rollback = svcUnmapProcessCodeMemory(
            process, mapping.destination, mapping.source, mapping.size);
        if (R_SUCCEEDED(rollback)) {
            releaseCodeMapping(record);
        }
        return R_FAILED(rollback) ? rollback : rc;
    }
    return 0;
}

Result unmapFsCode(RoFsPatchSession* owner, const OuncehenFsCodeMapping& mapping) {
    CodeMappingRecord* record = findCodeMapping(mapping);
    if (!record || (record->owner && record->owner != owner))
        return RoResult_BadRequest;
    const Result rc = svcUnmapProcessCodeMemory(record->process, mapping.destination,
                                                mapping.source, mapping.size);
    if (R_SUCCEEDED(rc))
        releaseCodeMapping(record);
    return rc;
}

bool isPlannedFsTextSize(u64 size) {
    for (const u64 planned : PlannedFsTextSizes) {
        if (size == planned) return true;
    }
    return false;
}

Result setFsTextTailPermission(Handle process,
                               const OuncehenFsTextPermission& request) {
    const RoProcessMemoryRequest range = {
        request.process_id, request.address, request.size, 0,
    };
    Result rc = checkFsRequest(process, range, PageSize, PageSize);
    if (R_FAILED(rc))
        return rc;
    if ((request.address & (PageSize - 1)) || request.size != PageSize ||
        (request.permission != Perm_X && request.permission != Perm_Rx))
        return RoResult_BadRequest;

    MemoryInfo region = {};
    u32 page = 0;
    rc = svcQueryProcessMemory(&region, &page, process, request.address);
    if (R_FAILED(rc))
        return rc;
    if (region.type != MemType_CodeStatic || region.attr ||
        (region.perm != Perm_X && region.perm != Perm_Rx))
        return RoResult_BadRequest;

    // X -> RX starts from a complete planned text mapping. RX -> X starts
    // from the single-page mapping made by the first permission change.
    if (request.permission == Perm_Rx) {
        if (region.perm != Perm_X || !isPlannedFsTextSize(region.size) ||
            request.address != region.addr + region.size - PageSize)
            return RoResult_BadRequest;
    } else {
        if (region.perm != Perm_Rx || region.addr != request.address ||
            region.size != PageSize)
            return RoResult_BadRequest;
    }
    return svcSetProcessMemoryPermission(
        process, request.address, request.size,
        static_cast<u32>(request.permission));
}

/// Replaces a short FS executable span through RO's writable process alias.
/// This is the native instruction-patch route used by the acquisition probe
/// (ns2jb/engine/switch2/ro/payload/process.c, command 0x524f0014).
Result patchFsCode(Handle process, const RoProcessCodePatchRequest& patch, bool* changed) {
    *changed = false;
    const RoProcessMemoryRequest& request = patch.range;
    Result rc = checkFsRequest(process, request, MaximumCodePatchSize,
                               MaximumCodePatchSize);
    if (R_FAILED(rc))
        return rc;

    if ((request.address & 3) || (request.size != 4 && request.size != 16) ||
        (request.address & (PageSize - 1)) + request.size > PageSize)
        return RoResult_BadRequest;

    MemoryInfo remote = {};
    u32 page = 0;
    rc = svcQueryProcessMemory(&remote, &page, process, request.address);
    if (R_FAILED(rc))
        return rc;
    if (remote.type != MemType_CodeStatic || !(remote.perm & Perm_X) || remote.attr ||
        request.address < remote.addr || request.size > remote.size ||
        request.address - remote.addr > remote.size - request.size)
        return RoResult_BadRequest;

    MappedRange range;
    rc = mapRange(process, request.address, request.size, &range);
    if (R_FAILED(rc))
        return rc;

    MemoryInfo alias = {};
    rc = svcQueryMemory(&alias, &page, reinterpret_cast<u64>(range.local));
    if (R_SUCCEEDED(rc) && (alias.perm != Perm_Rw || alias.attr))
        rc = RoResult_BadRequest;
    if (R_SUCCEEDED(rc) && std::memcmp(range.bytes, patch.expected, request.size))
        rc = RoResult_BadRequest;

    if (R_SUCCEEDED(rc)) {
        // The caller arranges that the affected code is not executing. A
        // four-byte branch patch is one aligned instruction store.
        auto* instructions = reinterpret_cast<volatile u32*>(range.bytes);
        for (u64 offset = 0; offset < request.size; offset += sizeof(u32)) {
            u32 replacement;
            std::memcpy(&replacement, patch.replacement + offset, sizeof(replacement));
            instructions[offset / sizeof(u32)] = replacement;
        }
        *changed = true;
        publishFsCode(range.bytes, request.size);
        if (std::memcmp(range.bytes, patch.replacement, request.size))
            rc = RoResult_BadRequest;
    }

    const Result unmap_result = unmapRange(process, range);
    return R_FAILED(unmap_result) ? unmap_result : rc;
}

Result installFsPatch(RoFsPatchSession* owner, Handle process,
                      const RoProcessCodePatchRequest& patch, bool* retain_process) {
    if (patch.range.reserved & ~u64(OuncehenCodePatchFlag_RetainOnClose))
        return RoResult_BadRequest;
    u64 process_id = 0;
    Result rc = svcGetProcessId(&process_id, process);
    if (R_FAILED(rc))
        return rc;
    for (PatchRecord* current = g_patches; current; current = current->next) {
        if (current->process_id == process_id &&
            overlaps(current->address, current->size, patch.range.address,
                     patch.range.size))
            return MAKERESULT(Module_Libnx, LibnxError_AlreadyInitialized);
    }

    auto* record = static_cast<PatchRecord*>(std::malloc(sizeof(PatchRecord)));
    if (!record)
        return MAKERESULT(Module_Libnx, LibnxError_OutOfMemory);
    bool changed = false;
    rc = patchFsCode(process, patch, &changed);
    if (!changed) {
        std::free(record);
        return rc;
    }

    record->next = g_patches;
    record->owner = owner;
    record->process = process;
    record->process_id = process_id;
    record->address = patch.range.address;
    record->size = patch.range.size;
    record->retain_on_close =
        (patch.range.reserved & OuncehenCodePatchFlag_RetainOnClose) != 0;
    std::memcpy(record->original, patch.expected, sizeof(record->original));
    std::memcpy(record->replacement, patch.replacement, sizeof(record->replacement));
    g_patches = record;
    *retain_process = true;
    // Keep ownership even if publication or unmapping failed after the
    // instruction store. Closing this session can still restore the bytes.
    return rc;
}

Result restoreFsPatch(PatchRecord* record) {
    RoProcessCodePatchRequest request = {};
    request.range = {record->process_id, record->address, record->size, 0};
    std::memcpy(request.expected, record->replacement, sizeof(request.expected));
    std::memcpy(request.replacement, record->original, sizeof(request.replacement));
    bool changed = false;
    return patchFsCode(record->process, request, &changed);
}

/// The CMIF header, or null when it does not fit with @p payload_size bytes
/// after it.
const CmifInHeader* getHeader(void* message, const HipcParsedRequest& request, size_t payload_size) {
    const u8* end = reinterpret_cast<const u8*>(request.data.data_words + request.meta.num_data_words);
    const auto* header = static_cast<const CmifInHeader*>(cmifGetAlignedDataStart(request.data.data_words, message));
    if (end > static_cast<const u8*>(message) + MessageSize ||
        reinterpret_cast<const u8*>(header + 1) + payload_size > end)
        return nullptr;
    return header;
}

/// True for a Request without a PID or descriptors other than the given buffers.
bool hasShape(const HipcParsedRequest& request, u32 copy_handles, u32 send_buffers, u32 recv_buffers) {
    const HipcMetadata& meta = request.meta;
    return meta.type == CmifCommandType_Request && !meta.send_pid &&
           meta.num_copy_handles == copy_handles && !meta.num_move_handles &&
           !meta.num_send_statics && meta.num_send_buffers == send_buffers &&
           meta.num_recv_buffers == recv_buffers && !meta.num_exch_buffers && !meta.num_recv_statics;
}

/// Answers RoDiagnosticsCommand, if that is the request.
bool serveDiagnostics(void* message, const HipcParsedRequest& request) {
    const CmifInHeader* header = getHeader(message, request, 0);
    if (!header || !hasShape(request, 0, 0, 1) || header->magic != CMIF_IN_HEADER_MAGIC ||
        header->command_id != RoDiagnosticsCommand)
        return false;

    const RoDiagnostics diagnostics = roGetDiagnostics();
    void* output = hipcGetBufferAddress(&request.data.recv_buffers[0]);
    const u64 capacity = hipcGetBufferSize(&request.data.recv_buffers[0]);
    Result rc = RoResult_BadRequest;
    if (output && capacity >= sizeof(diagnostics)) {
        std::memcpy(output, &diagnostics, sizeof(diagnostics));
        rc = 0;
    }
    roWriteReply(message, rc, 0, false);
    return true;
}

/// Runs a read or write request, or returns RoResult_BadRequest for any other.
Result runMemoryCommand(void* message, const HipcParsedRequest& request,
                        RoFsPatchSession* owner, bool* retain_process) {
    const CmifInHeader* header = getHeader(message, request, sizeof(RoProcessMemoryRequest));
    if (!header || header->magic != CMIF_IN_HEADER_MAGIC)
        return RoResult_BadRequest;

    const bool read = header->command_id == RoProcessReadCommand;
    const bool write = header->command_id == RoProcessWriteCommand;
    const bool patch_code = header->command_id == RoProcessPatchCodeCommand;
    const bool unpatch_code = header->command_id == RoProcessUnpatchCodeCommand;
    const bool query = header->command_id == OuncehenRoQueryFsMemoryCommand;
    const bool read_heap = header->command_id == OuncehenRoReadFsHeapCommand;
    const bool replace_heap = header->command_id == OuncehenRoReplaceFsHeapCommand;
    const bool replace_mutable = header->command_id == OuncehenRoReplaceFsMutableCommand;
    const bool map_code = header->command_id == OuncehenRoMapFsCodeCommand;
    const bool unmap_code = header->command_id == OuncehenRoUnmapFsCodeCommand;
    const bool set_text_permission =
        header->command_id == OuncehenRoSetFsTextPermissionCommand;
    const bool publish_context =
        header->command_id == OuncehenRoPublishFsContextCommand;
    if (!read && !write && !patch_code && !unpatch_code && !query &&
        !read_heap && !replace_heap && !replace_mutable && !map_code &&
        !unmap_code && !set_text_permission && !publish_context)
        return RoResult_BadRequest;

    if (unpatch_code) {
        if (!hasShape(request, 0, 0, 0))
            return RoResult_BadRequest;
        RoProcessMemoryRequest range;
        std::memcpy(&range, header + 1, sizeof(range));
        PatchRecord* record = findPatch(owner, range.process_id, range.address);
        if (!record || record->size != range.size)
            return RoResult_BadRequest;
        Result rc = restoreFsPatch(record);
        if (R_SUCCEEDED(rc))
            releaseRecord(record);
        return rc;
    }
    if (unmap_code) {
        if (!hasShape(request, 0, 0, 0))
            return RoResult_BadRequest;
        OuncehenFsCodeMapping mapping;
        std::memcpy(&mapping, header + 1, sizeof(mapping));
        return unmapFsCode(owner, mapping);
    }
    if (!hasShape(request, 1, (replace_heap || replace_mutable) ? 2 : write ? 1 : 0,
                  (patch_code || read || query || read_heap) ? 1 : 0))
        return RoResult_BadRequest;

    const Handle process = request.data.copy_handles[0];
    if (process == INVALID_HANDLE)
        return RoResult_BadRequest;

    if (publish_context) {
        OuncehenFsContextPublication publication;
        std::memcpy(&publication, header + 1, sizeof(publication));
        return publishFsContext(process, publication);
    }

    if (set_text_permission) {
        OuncehenFsTextPermission permission;
        std::memcpy(&permission, header + 1, sizeof(permission));
        return setFsTextTailPermission(process, permission);
    }

    if (patch_code) {
        header = getHeader(message, request, sizeof(RoProcessCodePatchRequest));
        void* owned_out = hipcGetBufferAddress(&request.data.recv_buffers[0]);
        if (!header || !owned_out ||
            hipcGetBufferSize(&request.data.recv_buffers[0]) != sizeof(u8))
            return RoResult_BadRequest;
        RoProcessCodePatchRequest patch;
        std::memcpy(&patch, header + 1, sizeof(patch));
        const Result rc = installFsPatch(owner, process, patch, retain_process);
        *static_cast<u8*>(owned_out) = *retain_process ? 1 : 0;
        return rc;
    }
    if (map_code) {
        OuncehenFsCodeMapping mapping;
        std::memcpy(&mapping, header + 1, sizeof(mapping));
        return mapFsCode(owner, process, mapping, retain_process);
    }

    RoProcessMemoryRequest args;
    std::memcpy(&args, header + 1, sizeof(args));
    if (query)
        return queryFsMemory(process, args,
                             hipcGetBufferAddress(&request.data.recv_buffers[0]),
                             hipcGetBufferSize(&request.data.recv_buffers[0]));
    if (read_heap)
        return readFsHeap(process, args,
                          hipcGetBufferAddress(&request.data.recv_buffers[0]),
                          hipcGetBufferSize(&request.data.recv_buffers[0]));
    if (replace_heap || replace_mutable)
        return replaceFsData(process, args,
                             hipcGetBufferAddress(&request.data.send_buffers[0]),
                             hipcGetBufferSize(&request.data.send_buffers[0]),
                             hipcGetBufferAddress(&request.data.send_buffers[1]),
                             hipcGetBufferSize(&request.data.send_buffers[1]),
                             replace_mutable);
    if (read) {
        return readFsMemory(process, args, hipcGetBufferAddress(&request.data.recv_buffers[0]),
                            hipcGetBufferSize(&request.data.recv_buffers[0]));
    }
    return writeFsMemory(process, args, hipcGetBufferAddress(&request.data.send_buffers[0]),
                         hipcGetBufferSize(&request.data.send_buffers[0]));
}

void closeRequestHandles(const HipcParsedRequest& request, bool retain_process) {
    for (u32 i = 0; i < request.meta.num_copy_handles; i++) {
        if (!(retain_process && i == 0) && request.data.copy_handles[i] != INVALID_HANDLE)
            svcCloseHandle(request.data.copy_handles[i]);
    }
    for (u32 i = 0; i < request.meta.num_move_handles; i++) {
        if (request.data.move_handles[i] != INVALID_HANDLE)
            svcCloseHandle(request.data.move_handles[i]);
    }
}

} // namespace

void roFsMemoryDispatch(void* message, RoFsPatchSession* owner) {
    if (roReplyQueryPointerBufferSize(message))
        return;

    const HipcParsedRequest request = hipcParseRequest(message);
    if (serveDiagnostics(message, request))
        return;

    const CmifInHeader* header = getHeader(message, request, 0);
    if (header && header->magic == CMIF_IN_HEADER_MAGIC &&
        header->command_id == RoAdoptPatchFilesystemCommand) {
        Result rc = RoResult_BadRequest;
        if (hasShape(request, 1, 0, 0))
            rc = roAdoptPatchFilesystem(request.data.copy_handles[0]);
        closeRequestHandles(request, R_SUCCEEDED(rc));
        roWriteReply(message, rc, 0, false);
        return;
    }

    bool retain_process = false;
    const Result rc = runMemoryCommand(message, request, owner, &retain_process);
    closeRequestHandles(request, retain_process);
    roWriteReply(message, rc, 0, false);
}

Result roFsMemoryClose(RoFsPatchSession* owner) {
    Result result = 0;
    PatchRecord* record = g_patches;
    while (record) {
        PatchRecord* next = record->next;
        if (record->owner == owner) {
            if (record->retain_on_close) {
                record->owner = nullptr;
            } else {
                Result rc = restoreFsPatch(record);
                if (R_SUCCEEDED(rc))
                    releaseRecord(record);
                else if (R_SUCCEEDED(result))
                    result = rc;
            }
        }
        record = next;
    }
    // Removing entry patches prevents new calls, but a thread may still be
    // executing inside a mapped resident. Leave its executable pages intact
    // until an explicit, quiesced unmap or FS process exit.
    if (R_SUCCEEDED(result)) {
        for (CodeMappingRecord* mapping = g_code_mappings; mapping; mapping = mapping->next) {
            if (mapping->owner == owner)
                mapping->owner = nullptr;
        }
    }
    return result;
}
