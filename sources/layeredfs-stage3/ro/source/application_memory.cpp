// SPDX-License-Identifier: GPL-2.0-only
#include "application_memory.h"

#include <cstring>
extern "C" {
#include <switch/kernel/svc.h>
}
#include "../../layeredfs/program_id.hpp"
#include "process_memory.h"
#include "results.h"
#include "wire.h"

namespace {

constexpr Result ApplicationNotFound = MAKERESULT(Module_Libnx, LibnxError_NotFound);

bool isMemoryCommand(u32 command_id) {
    switch (command_id) {
    case KaihenRoMemoryCommand_GetApplicationProcess:
    case KaihenRoMemoryCommand_QueryApplicationMemory:
    case KaihenRoMemoryCommand_ReadApplicationMemory:
    case KaihenRoMemoryCommand_WriteApplicationMemory:
        return true;
    default:
        return false;
    }
}

bool isApplication(Handle process) {
    u64 program_id = 0;
    return R_SUCCEEDED(svcGetInfo(&program_id, InfoType_ProgramId, process, 0)) &&
           LayeredFs::isApplicationProgramId(program_id);
}

/// The memory that RO can map from the application: its code and data and
/// those of its modules, and code that it generates. svcMapProcessMemory
/// needs the state flag CanMapProcess, which heap (Normal) memory does not
/// have, as on Switch 1 (Atmosphère's KMemoryState_Normal, 0x077EBD05).
/// Code inside the application reaches its heap directly.
bool isApplicationRegion(const MemoryInfo& info) {
    switch (info.type) {
    case MemType_CodeStatic:
    case MemType_CodeMutable:
    case MemType_ModuleCodeStatic:
    case MemType_ModuleCodeMutable:
    case MemType_CodeReadOnly:
    case MemType_CodeWritable:
        return true;
    default:
        return false;
    }
}

/// Checks that the copied handle is the application's with the request's
/// process ID.
Result checkProcess(Handle process, const KaihenApplicationMemoryRange& range) {
    u64 process_id = 0;
    const Result rc = svcGetProcessId(&process_id, process);
    if (R_FAILED(rc))
        return rc;
    return process_id == range.process_id && isApplication(process) ? 0 : RoResult_BadRequest;
}

/// Checks that the range fits @p limit and @p capacity and lies in one
/// region of application memory, which it returns.
Result checkRange(Handle process, const KaihenApplicationMemoryRange& range, u64 limit, u64 capacity,
                  MemoryInfo* out_region) {
    if (!range.size || range.size > limit || range.size > capacity ||
        range.address > UINT64_MAX - range.size)
        return RoResult_BadRequest;
    u32 page = 0;
    const Result rc = svcQueryProcessMemory(out_region, &page, process, range.address);
    if (R_FAILED(rc))
        return rc;
    if (!isApplicationRegion(*out_region) || !roIsRangeInRegion(*out_region, range.address, range.size))
        return RoResult_BadRequest;
    return 0;
}

Result getApplicationProcess(const RoSession* clients, u32 num_clients, u64 process_id,
                             Handle* out_process) {
    const Handle process = roFindClientProcess(clients, num_clients, process_id);
    if (process == INVALID_HANDLE || !isApplication(process))
        return ApplicationNotFound;
    *out_process = process;
    return 0;
}

Result queryMemory(Handle process, const KaihenApplicationMemoryRange& range, void* output,
                   u64 capacity) {
    if (range.size || !output || capacity < sizeof(MemoryInfo))
        return RoResult_BadRequest;
    MemoryInfo info = {};
    u32 page = 0;
    const Result rc = svcQueryProcessMemory(&info, &page, process, range.address);
    if (R_SUCCEEDED(rc))
        std::memcpy(output, &info, sizeof(info));
    return rc;
}

Result readMemory(Handle process, const KaihenApplicationMemoryRange& range, void* output,
                  u64 capacity) {
    MemoryInfo region = {};
    Result rc = output ? checkRange(process, range, KAIHEN_APPLICATION_READ_MAX, capacity, &region)
                       : RoResult_BadRequest;
    RoMappedRange view;
    if (R_SUCCEEDED(rc))
        rc = roMapProcessRange(process, range.address, range.size, &view);
    if (R_FAILED(rc))
        return rc;
    std::memcpy(output, view.bytes, range.size);
    return roUnmapProcessRange(process, view);
}

/// Writes the bytes, and publishes them when the region is executable.
Result writeMemory(Handle process, const KaihenApplicationMemoryRange& range, const void* input,
                   u64 capacity) {
    MemoryInfo region = {};
    Result rc = input ? checkRange(process, range, KAIHEN_APPLICATION_WRITE_MAX, capacity, &region)
                      : RoResult_BadRequest;
    RoMappedRange view;
    if (R_SUCCEEDED(rc))
        rc = roMapProcessRange(process, range.address, range.size, &view);
    if (R_FAILED(rc))
        return rc;
    if (region.perm & Perm_X)
        roStoreCode(view.bytes, input, range.size);
    else
        std::memcpy(view.bytes, input, range.size);
    return roUnmapProcessRange(process, view);
}

/// Runs a request of a known command. GetApplicationProcess returns the
/// handle to copy in @p out_copy.
Result runCommand(void* message, const HipcParsedRequest& request, u32 command_id,
                  const RoSession* clients, u32 num_clients, Handle* out_copy) {
    if (command_id == KaihenRoMemoryCommand_GetApplicationProcess) {
        const CmifInHeader* header = roGetRequestHeader(message, request, sizeof(u64));
        if (!header || !roHasRequestShape(request, 0, 0, 0))
            return RoResult_BadRequest;
        u64 process_id = 0;
        std::memcpy(&process_id, header + 1, sizeof(process_id));
        return getApplicationProcess(clients, num_clients, process_id, out_copy);
    }

    const CmifInHeader* header = roGetRequestHeader(message, request, sizeof(KaihenApplicationMemoryRange));
    const bool write = command_id == KaihenRoMemoryCommand_WriteApplicationMemory;
    if (!header || !roHasRequestShape(request, 1, write ? 1 : 0, write ? 0 : 1))
        return RoResult_BadRequest;
    KaihenApplicationMemoryRange range;
    std::memcpy(&range, header + 1, sizeof(range));
    const Handle process = request.data.copy_handles[0];
    Result rc = checkProcess(process, range);
    if (R_FAILED(rc))
        return rc;

    if (write)
        return writeMemory(process, range, hipcGetBufferAddress(&request.data.send_buffers[0]),
                           hipcGetBufferSize(&request.data.send_buffers[0]));
    void* output = hipcGetBufferAddress(&request.data.recv_buffers[0]);
    const u64 capacity = hipcGetBufferSize(&request.data.recv_buffers[0]);
    if (command_id == KaihenRoMemoryCommand_QueryApplicationMemory)
        return queryMemory(process, range, output, capacity);
    return readMemory(process, range, output, capacity);
}

void closeCopiedHandles(const HipcParsedRequest& request) {
    for (u32 i = 0; i < request.meta.num_copy_handles; i++) {
        if (request.data.copy_handles[i] != INVALID_HANDLE)
            svcCloseHandle(request.data.copy_handles[i]);
    }
    for (u32 i = 0; i < request.meta.num_move_handles; i++) {
        if (request.data.move_handles[i] != INVALID_HANDLE)
            svcCloseHandle(request.data.move_handles[i]);
    }
}

} // namespace

bool roServeApplicationMemory(void* message, const RoSession* clients, u32 num_clients) {
    const HipcParsedRequest request = hipcParseRequest(message);
    const CmifInHeader* header = roGetRequestHeader(message, request, 0);
    if (!header || header->magic != CMIF_IN_HEADER_MAGIC || !isMemoryCommand(header->command_id))
        return false;

    // RO keeps the handle it copies to the client: it belongs to the client
    // context of the application's ldr:ro session.
    Handle copy = INVALID_HANDLE;
    const Result rc = runCommand(message, request, header->command_id, clients, num_clients, &copy);
    closeCopiedHandles(request);
    if (copy != INVALID_HANDLE)
        roWriteHandleReply(message, rc, copy);
    else
        roWriteReply(message, rc, 0, false);
    return true;
}
