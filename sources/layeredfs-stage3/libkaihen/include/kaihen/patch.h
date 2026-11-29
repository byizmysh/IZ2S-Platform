/* SPDX-License-Identifier: ISC
 * Copyright 2026 OunceHEN contributors
 *
 * Short, reversible FS code patches through RO's process-memory alias.
 */
#pragma once

#include <string.h>
#include <switch.h>
#include "patch_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    OuncehenCodePatchRange range;
    // True when RO reports an owned patch, even if its install reply failed
    // after the instruction store.
    bool active;
} OuncehenCodePatch;

/**
 * @brief Opens the private RO patch session using the plugin's SM override.
 * @param[out] out The caller owns this service. Closing it restores ordinary
 *                 patches. Resident staging patches remain reserved until FS
 *                 exits if they were not explicitly removed after quiescence.
 */
NX_INLINE Result ouncehenOpenCodePatchService(Service* out) {
    return smGetService(out, "ro:dmnt");
}

/**
 * @brief Reads FS code bytes through the private RO session.
 * @param fs_process Borrowed handle for the FS process.
 * @param address Address in FS's code mapping.
 * @param[out] output Caller-owned destination buffer.
 * @param size Number of bytes, at most 4 MiB.
 */
NX_INLINE Result ouncehenReadFsCode(Service* ro, Handle fs_process,
                                    u64 address, void* output, size_t size) {
    if (!ro || !output || !size || size > 0x400000)
        return MAKERESULT(Module_Libnx, LibnxError_BadInput);
    OuncehenCodePatchRange range = {0};
    Result rc = svcGetProcessId(&range.process_id, fs_process);
    if (R_FAILED(rc))
        return rc;
    range.address = address;
    range.size = size;
    return serviceDispatchIn(ro, OuncehenRoProcessReadCodeCommand, range,
        .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_Out |
                         SfBufferAttr_HipcMapTransferAllowsNonSecure},
        .buffers = {{output, size}},
        .in_num_handles = 1,
        .in_handles = {fs_process},
    );
}

/**
 * @brief Queries one region of the FS process's virtual memory.
 * @param fs_process Borrowed handle for the FS process.
 * @param address Address whose containing region is requested.
 * @param[out] out Kernel memory information for the region.
 */
NX_INLINE Result ouncehenQueryFsMemory(Service* ro, Handle fs_process,
                                       u64 address, MemoryInfo* out) {
    if (!ro || !out)
        return MAKERESULT(Module_Libnx, LibnxError_BadInput);
    OuncehenCodePatchRange range = {0};
    Result rc = svcGetProcessId(&range.process_id, fs_process);
    if (R_FAILED(rc))
        return rc;
    range.address = address;
    return serviceDispatchIn(ro, OuncehenRoQueryFsMemoryCommand, range,
        .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_Out |
                         SfBufferAttr_HipcMapTransferAllowsNonSecure},
        .buffers = {{out, sizeof(*out)}},
        .in_num_handles = 1,
        .in_handles = {fs_process},
    );
}

/**
 * @brief Changes the read bit of FS's last executable text page.
 * @param fs_process Borrowed FS process handle.
 * @param tail_page Address of the last page of FS's text mapping, which
 *                  must be one of the FS builds with a LayeredFS plan.
 * @param permission Perm_X or Perm_Rx. The caller restores Perm_X only after
 *                   every hook using data in that page has been removed.
 * @note The RO service checks the FS identity and page mapping before the
 *       process-permission syscall. This does not write backing bytes.
 */
NX_INLINE Result ouncehenSetFsTextTailPermission(Service* ro,
                                                 Handle fs_process,
                                                 u64 tail_page,
                                                 u64 permission) {
    if (!ro || !tail_page || (tail_page & 0xfff) ||
        (permission != Perm_X && permission != Perm_Rx))
        return MAKERESULT(Module_Libnx, LibnxError_BadInput);
    OuncehenFsTextPermission request = {0};
    Result rc = svcGetProcessId(&request.process_id, fs_process);
    if (R_FAILED(rc))
        return rc;
    request.address = tail_page;
    request.size = 0x1000;
    request.permission = permission;
    return serviceDispatchIn(ro, OuncehenRoSetFsTextPermissionCommand, request,
        .in_num_handles = 1,
        .in_handles = {fs_process},
    );
}

/**
 * @brief Reads an FS-owned heap allocation before it is mapped as code.
 * @param fs_process Borrowed handle for the FS process.
 * @param address Address in FS heap memory.
 * @param[out] output Caller-owned destination buffer.
 * @param size Number of bytes, at most 4 MiB and within one heap region.
 */
NX_INLINE Result ouncehenReadFsHeap(Service* ro, Handle fs_process,
                                    u64 address, void* output, size_t size) {
    if (!ro || !output || !size || size > 0x400000)
        return MAKERESULT(Module_Libnx, LibnxError_BadInput);
    OuncehenCodePatchRange range = {0};
    Result rc = svcGetProcessId(&range.process_id, fs_process);
    if (R_FAILED(rc))
        return rc;
    range.address = address;
    range.size = size;
    return serviceDispatchIn(ro, OuncehenRoReadFsHeapCommand, range,
        .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_Out |
                         SfBufferAttr_HipcMapTransferAllowsNonSecure},
        .buffers = {{output, size}},
        .in_num_handles = 1,
        .in_handles = {fs_process},
    );
}

/**
 * @brief Compares and replaces bytes in an FS-owned heap allocation.
 * @param expected Bytes that must currently occupy the range.
 * @param replacement Bytes to write after the comparison.
 * @param size Number of bytes, at most 256 and within one heap region.
 * @note This stages resident code before a separate executable mapping is
 *       created. It does not allocate pages or make them executable.
 */
NX_INLINE Result ouncehenReplaceFsHeap(Service* ro, Handle fs_process,
                                       u64 address, const void* expected,
                                       const void* replacement, size_t size) {
    if (!ro || !expected || !replacement || !size || size > 256)
        return MAKERESULT(Module_Libnx, LibnxError_BadInput);
    OuncehenCodePatchRange range = {0};
    Result rc = svcGetProcessId(&range.process_id, fs_process);
    if (R_FAILED(rc))
        return rc;
    range.address = address;
    range.size = size;
    return serviceDispatchIn(ro, OuncehenRoReplaceFsHeapCommand, range,
        .buffer_attrs = {
            SfBufferAttr_HipcMapAlias | SfBufferAttr_In |
                SfBufferAttr_HipcMapTransferAllowsNonSecure,
            SfBufferAttr_HipcMapAlias | SfBufferAttr_In |
                SfBufferAttr_HipcMapTransferAllowsNonSecure,
        },
        .buffers = {{expected, size}, {replacement, size}},
        .in_num_handles = 1,
        .in_handles = {fs_process},
    );
}

/**
 * @brief Atomically publishes a new immutable FS-resident context.
 * @param fs_process Borrowed FS process handle.
 * @param address Aligned pointer cell in FS-owned heap memory.
 * @param expected Context address currently in the cell.
 * @param replacement Completely staged context address.
 * @note The caller retains both contexts until all FS readers have exited.
 */
NX_INLINE Result ouncehenPublishFsContext(Service* ro, Handle fs_process,
                                          u64 address, u64 expected,
                                          u64 replacement) {
    if (!ro || (address & 7) || !expected || !replacement)
        return MAKERESULT(Module_Libnx, LibnxError_BadInput);
    OuncehenFsContextPublication request = {0};
    Result rc = svcGetProcessId(&request.process_id, fs_process);
    if (R_FAILED(rc))
        return rc;
    request.address = address;
    request.expected = expected;
    request.replacement = replacement;
    return serviceDispatchIn(ro, OuncehenRoPublishFsContextCommand, request,
        .in_num_handles = 1,
        .in_handles = {fs_process},
    );
}

/**
 * @brief Compares and replaces bytes in FS's writable code-data mapping.
 * @param expected Bytes currently at the address.
 * @param replacement Bytes to write after a successful comparison.
 * @param size Number of bytes, at most 256, within one mutable-code region.
 */
NX_INLINE Result ouncehenReplaceFsMutable(Service* ro, Handle fs_process,
                                          u64 address, const void* expected,
                                          const void* replacement, size_t size) {
    if (!ro || !expected || !replacement || !size || size > 256)
        return MAKERESULT(Module_Libnx, LibnxError_BadInput);
    OuncehenCodePatchRange range = {0};
    Result rc = svcGetProcessId(&range.process_id, fs_process);
    if (R_FAILED(rc))
        return rc;
    range.address = address;
    range.size = size;
    return serviceDispatchIn(ro, OuncehenRoReplaceFsMutableCommand, range,
        .buffer_attrs = {
            SfBufferAttr_HipcMapAlias | SfBufferAttr_In |
                SfBufferAttr_HipcMapTransferAllowsNonSecure,
            SfBufferAttr_HipcMapAlias | SfBufferAttr_In |
                SfBufferAttr_HipcMapTransferAllowsNonSecure,
        },
        .buffers = {{expected, size}, {replacement, size}},
        .in_num_handles = 1,
        .in_handles = {fs_process},
    );
}

/**
 * @brief Maps FS-owned heap pages at a free FS address as executable code.
 * @param fs_process Borrowed FS process handle.
 * @param source Page-aligned FS heap allocation, staged before this call.
 * @param destination Page-aligned free address in FS.
 * @param size Page-aligned number of bytes.
 * @note The source becomes inaccessible while the executable alias exists.
 *       The caller must remove entry hooks and wait for in-flight users before
 *       calling ouncehenUnmapFsCode. Closing the session retains the mapping.
 */
NX_INLINE Result ouncehenMapFsCode(Service* ro, Handle fs_process,
                                  u64 source, u64 destination, u64 size) {
    if (!ro || !size || ((source | destination | size) & 0xfff))
        return MAKERESULT(Module_Libnx, LibnxError_BadInput);
    OuncehenFsCodeMapping mapping = {0};
    Result rc = svcGetProcessId(&mapping.process_id, fs_process);
    if (R_FAILED(rc))
        return rc;
    mapping.source = source;
    mapping.destination = destination;
    mapping.size = size;
    return serviceDispatchIn(ro, OuncehenRoMapFsCodeCommand, mapping,
        .in_num_handles = 1,
        .in_handles = {fs_process},
    );
}

/**
 * @brief Unmaps an executable FS alias made through ouncehenMapFsCode.
 * @note All entry patches targeting the alias must be removed and their
 *       in-flight calls finished first. The FS-owned source can then be freed.
 */
NX_INLINE Result ouncehenUnmapFsCode(Service* ro, Handle fs_process,
                                    u64 source, u64 destination, u64 size) {
    if (!ro || !size || ((source | destination | size) & 0xfff))
        return MAKERESULT(Module_Libnx, LibnxError_BadInput);
    OuncehenFsCodeMapping mapping = {0};
    Result rc = svcGetProcessId(&mapping.process_id, fs_process);
    if (R_FAILED(rc))
        return rc;
    mapping.source = source;
    mapping.destination = destination;
    mapping.size = size;
    return serviceDispatchIn(ro, OuncehenRoUnmapFsCodeCommand, mapping);
}

/**
 * @brief Installs one FS executable patch after comparing its original bytes.
 * @param ro Private RO patch session. Keep it open until all patches are gone.
 * @param fs_process Borrowed handle for the FS process.
 * @param address Address in FS's executable code.
 * @param expected Original instruction bytes.
 * @param replacement Replacement instruction bytes.
 * @param size Exactly 4 or 16 bytes, instruction aligned and within one page.
 * @param[out] out Patch record for ouncehenRemoveFsCodePatch.
 * @note The caller must arrange that no thread executes the affected span
 *       during installation or removal. Four-byte branch patches are a single
 *       aligned instruction store; sixteen-byte patches are not atomic.
 */
NX_INLINE Result _ouncehenInstallFsCodePatch(Service* ro, Handle fs_process,
                                              u64 address, const void* expected,
                                              const void* replacement, size_t size,
                                              u64 flags, OuncehenCodePatch* out) {
    if (!ro || !expected || !replacement || !out || (size != 4 && size != 16))
        return MAKERESULT(Module_Libnx, LibnxError_BadInput);

    out->active = false;

    OuncehenCodePatchRequest request = {0};
    Result rc = svcGetProcessId(&request.range.process_id, fs_process);
    if (R_FAILED(rc))
        return rc;
    request.range.address = address;
    request.range.size = size;
    request.range.reserved = flags;
    memcpy(request.expected, expected, size);
    memcpy(request.replacement, replacement, size);
    u8 owned = 0;
    rc = serviceDispatchIn(ro, OuncehenRoProcessPatchCodeCommand, request,
        .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_Out |
                         SfBufferAttr_HipcMapTransferAllowsNonSecure},
        .buffers = {{&owned, sizeof(owned)}},
        .in_num_handles = 1,
        .in_handles = {fs_process},
    );
    out->range = request.range;
    out->active = owned != 0;
    return rc;
}

NX_INLINE Result ouncehenInstallFsCodePatch(Service* ro, Handle fs_process,
                                             u64 address, const void* expected,
                                             const void* replacement, size_t size,
                                             OuncehenCodePatch* out) {
    return _ouncehenInstallFsCodePatch(ro, fs_process, address, expected,
                                       replacement, size, 0, out);
}

/**
 * @brief Installs resident support code that must survive session loss.
 * @note Explicitly unpatch it after all FS calls through the resident have
 *       retired. If the RO session closes first, the bytes remain reserved
 *       until FS exits; this avoids removing code under a running FS thread.
 */
NX_INLINE Result ouncehenInstallFsStagingPatch(Service* ro, Handle fs_process,
                                                u64 address, const void* expected,
                                                const void* replacement, size_t size,
                                                OuncehenCodePatch* out) {
    return _ouncehenInstallFsCodePatch(
        ro, fs_process, address, expected, replacement, size,
        OuncehenCodePatchFlag_RetainOnClose, out);
}

/**
 * @brief Restores the original bytes of a patch owned by this RO session.
 * @note Also try this after a failed install with an active patch record. The
 *       server may have changed the bytes before returning an error. If it
 *       changed nothing, the removal returns an error. Closing the RO session
 *       restores ordinary patches still owned by it.
 */
NX_INLINE Result ouncehenRemoveFsCodePatch(Service* ro, OuncehenCodePatch* patch) {
    if (!ro || !patch || !patch->active)
        return MAKERESULT(Module_Libnx, LibnxError_BadInput);
    Result rc = serviceDispatchIn(ro, OuncehenRoProcessUnpatchCodeCommand,
                                  patch->range);
    if (R_SUCCEEDED(rc))
        patch->active = false;
    return rc;
}

#ifdef __cplusplus
}
#endif
