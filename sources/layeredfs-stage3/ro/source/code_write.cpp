// SPDX-License-Identifier: GPL-2.0-only
#include "code_write.h"

#include <cstring>
#include "../../libkaihen/include/kaihen/protocol.h"
#include "process_memory.h"
#include "results.h"

namespace {

/// A validated range, with its place in the payload.
struct CodeWrite {
    u64 address;
    u64 size;
    const u8* expected; ///< Null when the range has no expected bytes.
    const u8* replacement;
};

bool isStaticCode(const MemoryInfo& info) {
    return (info.type == MemType_CodeStatic || info.type == MemType_ModuleCodeStatic) &&
           !(info.perm & Perm_W) && !info.attr;
}

/// Checks the ranges against the limits and the payload, which they must use
/// exactly, and decodes them into @p out.
Result decodeRanges(const RoCodeWriteRequest& request, CodeWrite* out) {
    if (!request.ranges || !request.payload || !request.count ||
        request.count > KAIHEN_CODE_WRITE_MAX_RANGES ||
        request.ranges_size != request.count * sizeof(KaihenCodeWrite) ||
        request.payload_size > KAIHEN_CODE_WRITE_MAX_PAYLOAD)
        return RoResult_BadRequest;

    const auto* ranges = static_cast<const KaihenCodeWrite*>(request.ranges);
    const auto* payload = static_cast<const u8*>(request.payload);
    u64 used = 0;
    for (u64 i = 0; i < request.count; i++) {
        const KaihenCodeWrite range = ranges[i];
        const bool check = range.flags & KaihenCodeWriteFlag_CheckExpected;
        const u64 bytes = check ? 2 * u64(range.size) : range.size;
        if (!range.size || range.size > KAIHEN_CODE_WRITE_MAX_RANGE_SIZE ||
            (range.flags & ~u32(KaihenCodeWriteFlag_CheckExpected)) ||
            range.address > UINT64_MAX - range.size || bytes > request.payload_size - used)
            return RoResult_BadRequest;

        out[i].address = range.address;
        out[i].size = range.size;
        out[i].expected = check ? payload + used : nullptr;
        out[i].replacement = payload + used + (check ? range.size : 0);
        used += bytes;
    }
    return used == request.payload_size ? 0 : RoResult_BadRequest;
}

/// Checks that a range lies in the process's static code, and compares its
/// expected bytes.
Result checkRange(Handle process, const CodeWrite& write) {
    MemoryInfo info = {};
    u32 page = 0;
    Result rc = svcQueryProcessMemory(&info, &page, process, write.address);
    if (R_FAILED(rc))
        return rc;
    if (!isStaticCode(info) || !roIsRangeInRegion(info, write.address, write.size))
        return RoResult_BadRequest;
    if (!write.expected)
        return 0;

    RoMappedRange view;
    rc = roMapProcessRange(process, write.address, write.size, &view);
    if (R_FAILED(rc))
        return rc;
    const bool matches = !std::memcmp(view.bytes, write.expected, write.size);
    rc = roUnmapProcessRange(process, view);
    if (R_FAILED(rc))
        return rc;
    return matches ? 0 : KAIHEN_RESULT_CODE_MISMATCH;
}

Result writeRange(Handle process, const CodeWrite& write) {
    RoMappedRange view;
    const Result rc = roMapProcessRange(process, write.address, write.size, &view);
    if (R_FAILED(rc))
        return rc;
    roStoreCode(view.bytes, write.replacement, write.size);
    return roUnmapProcessRange(process, view);
}

} // namespace

Result roWriteProcessCode(Handle process, const RoCodeWriteRequest& request, u64* out_written) {
    *out_written = 0;
    CodeWrite writes[KAIHEN_CODE_WRITE_MAX_RANGES];
    Result rc = decodeRanges(request, writes);
    for (u64 i = 0; R_SUCCEEDED(rc) && i < request.count; i++)
        rc = checkRange(process, writes[i]);
    for (u64 i = 0; R_SUCCEEDED(rc) && i < request.count; i++) {
        rc = writeRange(process, writes[i]);
        if (R_SUCCEEDED(rc))
            ++*out_written;
    }
    return rc;
}
