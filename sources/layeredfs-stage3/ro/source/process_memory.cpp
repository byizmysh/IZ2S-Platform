// SPDX-License-Identifier: GPL-2.0-only
#include "process_memory.h"

#include <cstring>
#include <switch/result.h>
extern "C" {
#include <switch/kernel/virtmem.h>
#include <switch/arm/cache.h>
}

namespace {

constexpr u64 PageSize = 0x1000;
constexpr u64 WordSize = sizeof(u32);

} // namespace

Result roMapProcessRange(Handle process, u64 address, u64 size, RoMappedRange* out) {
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

    *out = RoMappedRange{local, page_address, mapping_size, static_cast<u8*>(local) + within_page};
    return 0;
}

Result roUnmapProcessRange(Handle process, const RoMappedRange& range) {
    return svcUnmapProcessMemory(range.local, process, range.page_address, range.mapping_size);
}

bool roIsRangeInRegion(const MemoryInfo& info, u64 address, u64 size) {
    return address >= info.addr && size <= info.size && address - info.addr <= info.size - size;
}

// The live FS patch endpoint qualified this sequence on Switch 2: a clean and
// an invalidate for each word, each pass completed by a DSB. The range is
// widened to whole words so that its last bytes are covered.
void roPublishCode(const void* address, u64 size) {
    const u64 start = reinterpret_cast<u64>(address) & ~(WordSize - 1);
    const u64 end = (reinterpret_cast<u64>(address) + size + WordSize - 1) & ~(WordSize - 1);
#if defined(__aarch64__)
    for (u64 word = start; word < end; word += WordSize)
        asm volatile("dc cvau, %0" :: "r"(word) : "memory");
    asm volatile("dsb ish" ::: "memory");
    for (u64 word = start; word < end; word += WordSize)
        asm volatile("ic ivau, %0" :: "r"(word) : "memory");
    asm volatile("dsb ish; isb" ::: "memory");
#else
    armDCacheClean(reinterpret_cast<void*>(start), end - start);
    armICacheInvalidate(reinterpret_cast<void*>(start), end - start);
#endif
}

void roStoreCode(void* target, const void* bytes, u64 size) {
    if ((reinterpret_cast<u64>(target) | size) & (WordSize - 1)) {
        std::memcpy(target, bytes, size);
    } else {
        auto* words = static_cast<volatile u32*>(target);
        const auto* source = static_cast<const u8*>(bytes);
        for (u64 offset = 0; offset < size; offset += WordSize) {
            u32 word;
            std::memcpy(&word, source + offset, sizeof(word));
            words[offset / WordSize] = word;
        }
    }
    roPublishCode(target, size);
}
