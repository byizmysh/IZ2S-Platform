// SPDX-License-Identifier: GPL-2.0-only
#include "fs_image.hpp"

#include <cstring>
#include <kaihen/patch.h>
#include "../common/result.hpp"

namespace LayeredFs {
namespace {

constexpr u64 FsProgramId = 0x0400000000000000ull;
constexpr Result InvalidImage = MAKERESULT(Module_Libnx, LibnxError_BadInput);
constexpr Result ImageNotFound = MAKERESULT(Module_Libnx, LibnxError_NotFound);

/// FS's text mapping and the plan for a text of its size.
Result findText(Service* ro, Handle process, u64* base, const FsPlan** plan) {
    u64 address = 0;
    for (u32 region = 0; region < 4096; region++) {
        MemoryInfo info = {};
        R_TRY(ouncehenQueryFsMemory(ro, process, address, &info));
        const FsPlan* sized = info.type == MemType_CodeStatic &&
                (info.perm & Perm_X) ? findFsPlan(info.size) : nullptr;
        if (sized) {
            *base = info.addr;
            *plan = sized;
            return 0;
        }
        if (!info.size || info.addr > UINT64_MAX - info.size ||
            info.addr + info.size <= address) return InvalidImage;
        address = info.addr + info.size;
    }
    return ImageNotFound;
}

/// The plan's fingerprints, then the word each of its hooks displaces.
Result checkHookBytes(Service* ro, Handle process, u64 text_base,
                      const FsPlan& plan) {
    for (const FsFingerprint& fingerprint : plan.fingerprints) {
        u8 observed[sizeof(fingerprint.bytes)] = {};
        R_TRY(ouncehenReadFsCode(ro, process, text_base + fingerprint.offset,
                                 observed, sizeof(observed)));
        if (std::memcmp(observed, fingerprint.bytes, sizeof(observed)))
            return InvalidImage;
    }
    const auto matches = [&](u64 target, const u8 (&original)[4]) -> Result {
        u8 observed[sizeof(original)] = {};
        R_TRY(ouncehenReadFsCode(ro, process, text_base + target,
                                 observed, sizeof(observed)));
        return std::memcmp(observed, original, sizeof(observed)) ?
            InvalidImage : 0;
    };
    for (const FsRomFsHook& hook : plan.romfs_hooks)
        R_TRY(matches(hook.target, hook.original));
    for (const FsContinuationHook& hook : plan.codefs_hooks)
        R_TRY(matches(hook.target, hook.original));
    for (const FsContinuationHook& hook : plan.open_hooks)
        R_TRY(matches(hook.target, hook.original));
    return 0;
}

Result findHeapEnd(Service* ro, Handle process, u64 base, u64 capacity,
                   u64* size) {
    u64 address = base;
    for (u32 region = 0; region < 4096; region++) {
        MemoryInfo info = {};
        R_TRY(ouncehenQueryFsMemory(ro, process, address, &info));
        if (info.addr != address || !info.size) return InvalidImage;
        const u64 used = address - base;
        if (info.type == MemType_Unmapped) {
            if (used > capacity || capacity - used < FsHeapExpansion ||
                info.size < FsHeapExpansion) return InvalidImage;
            *size = used;
            return 0;
        }
        if (info.type != MemType_Heap || used > capacity ||
            info.size > capacity - used) return InvalidImage;
        address += info.size;
    }
    return ImageNotFound;
}

} // namespace

Result qualifyFsImage(Service* ro, Handle fs_process,
                      QualifiedFsImage* output, FsImageStep* step) {
    if (!ro || !output || !step || fs_process == INVALID_HANDLE)
        return InvalidImage;
    *output = {};
    *step = FsImageStep::ProgramId;

    u64 program_id = 0;
    R_TRY(svcGetInfo(&program_id, InfoType_ProgramId, fs_process, 0));
    if (program_id != FsProgramId) return InvalidImage;

    QualifiedFsImage found = {};
    *step = FsImageStep::TextMapping;
    R_TRY(findText(ro, fs_process, &found.text_base, &found.plan));
    *step = FsImageStep::HookBytes;
    R_TRY(checkHookBytes(ro, fs_process, found.text_base, *found.plan));
    *step = FsImageStep::HeapLayout;
    R_TRY(svcGetInfo(&found.heap_base, InfoType_HeapRegionAddress,
                     fs_process, 0));
    R_TRY(svcGetInfo(&found.heap_capacity, InfoType_HeapRegionSize,
                     fs_process, 0));
    u64 total = 0;
    u64 used = 0;
    *step = FsImageStep::MemoryBudget;
    R_TRY(svcGetInfo(&total, InfoType_TotalMemorySize, fs_process, 0));
    R_TRY(svcGetInfo(&used, InfoType_UsedMemorySize, fs_process, 0));
    if (used > total || total - used < FsHeapExpansion ||
        found.heap_capacity < FsHeapExpansion) return InvalidImage;
    *step = FsImageStep::HeapEnd;
    R_TRY(findHeapEnd(ro, fs_process, found.heap_base,
                      found.heap_capacity, &found.heap_size));
    *output = found;
    return 0;
}

Result findFsCodeDestination(Service* ro, Handle process,
                             u64 future_heap_begin, u64 future_heap_end,
                             u64 code_size, u64* destination) {
    if (!ro || process == INVALID_HANDLE || !destination ||
        !code_size || (code_size & 0xfff) ||
        future_heap_begin >= future_heap_end) return InvalidImage;

    // Adapted from the live plugin's findCodeDestination. The heap and alias
    // reservations can report Unmapped but still reject a code alias there.
    struct Region { u64 begin; u64 end; };
    Region excluded[3] = {{future_heap_begin, future_heap_end}};
    const struct { InfoType address; InfoType size; } region_info[] = {
        {InfoType_HeapRegionAddress, InfoType_HeapRegionSize},
        {InfoType_AliasRegionAddress, InfoType_AliasRegionSize},
    };
    for (size_t index = 0; index < 2; index++) {
        u64 region_size = 0;
        R_TRY(svcGetInfo(&excluded[index + 1].begin,
                         region_info[index].address, process, 0));
        R_TRY(svcGetInfo(&region_size, region_info[index].size, process, 0));
        if (excluded[index + 1].begin > UINT64_MAX - region_size)
            return InvalidImage;
        excluded[index + 1].end = excluded[index + 1].begin + region_size;
    }

    u64 aslr_begin = 0;
    u64 aslr_size = 0;
    R_TRY(svcGetInfo(&aslr_begin, InfoType_AslrRegionAddress, process, 0));
    R_TRY(svcGetInfo(&aslr_size, InfoType_AslrRegionSize, process, 0));
    if (aslr_size < 0x100000 + code_size ||
        aslr_begin > UINT64_MAX - aslr_size) return InvalidImage;

    const u64 aslr_end = aslr_begin + aslr_size;
    for (u64 address = aslr_begin; address < aslr_end;) {
        MemoryInfo info = {};
        R_TRY(ouncehenQueryFsMemory(ro, process, address, &info));
        if (!info.size || info.addr > UINT64_MAX - info.size ||
            info.addr + info.size <= address) return InvalidImage;
        const u64 block_begin = info.addr > aslr_begin ? info.addr : aslr_begin;
        const u64 block_end = info.addr + info.size < aslr_end
                                  ? info.addr + info.size : aslr_end;
        if (info.type == MemType_Unmapped && block_begin < block_end &&
            block_end - block_begin >= 0x100000 + code_size) {
            u64 candidate = block_begin + 0x100000;
            for (unsigned pass = 0; pass < 3; pass++) {
                bool shifted = false;
                for (const Region& region : excluded) {
                    if (candidate < region.end &&
                        candidate <= UINT64_MAX - code_size &&
                        candidate + code_size > region.begin) {
                        if (region.end > UINT64_MAX - 0x100000)
                            return InvalidImage;
                        candidate = region.end + 0x100000;
                        shifted = true;
                    }
                }
                if (!shifted) break;
            }
            if (candidate > UINT64_MAX - 0xfff) return InvalidImage;
            candidate = (candidate + 0xfff) & ~u64(0xfff);
            if (candidate <= block_end - code_size) {
                bool overlaps_reserved = false;
                for (const Region& region : excluded) {
                    if (candidate < region.end &&
                        candidate + code_size > region.begin) {
                        overlaps_reserved = true;
                        break;
                    }
                }
                if (overlaps_reserved) {
                    address = info.addr + info.size;
                    continue;
                }
                *destination = candidate;
                return 0;
            }
        }
        address = info.addr + info.size;
    }
    return ImageNotFound;
}

} // namespace LayeredFs
