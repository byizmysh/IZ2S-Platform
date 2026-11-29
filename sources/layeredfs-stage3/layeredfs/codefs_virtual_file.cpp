// SPDX-License-Identifier: GPL-2.0-only
#include "codefs_virtual_file.hpp"

extern "C" {
extern LayeredFs::CodeFsBindingTable* layeredfsCodeFsBindings
    __attribute__((visibility("hidden")));
// FS functions and data, from HEN's profile of the FS image.
extern uintptr_t layeredfsFsFileAddReference
    __attribute__((visibility("hidden")));
extern uintptr_t layeredfsFsBlockAllocate __attribute__((visibility("hidden")));
extern uintptr_t layeredfsFsBlockRelease __attribute__((visibility("hidden")));
extern uintptr_t layeredfsFsBlockManager __attribute__((visibility("hidden")));
extern uintptr_t layeredfsCodeFsOpenFileOriginal
    __attribute__((visibility("hidden")));
extern uintptr_t layeredfsCodeFsFileReadOriginal
    __attribute__((visibility("hidden")));
extern uintptr_t layeredfsCodeFsFileSizeOriginal
    __attribute__((visibility("hidden")));
extern uintptr_t layeredfsCodeFsFileReleaseOriginal
    __attribute__((visibility("hidden")));
}

namespace LayeredFs {
namespace {

/// A native file's reference count, which the FS add-reference function
/// increments.
constexpr uintptr_t FileReferenceOffset = 0x20;

} // namespace

CodeFsFileMethods nativeCodeFsFileMethods() {
    return {
        reinterpret_cast<decltype(CodeFsFileMethods::open)>(
            layeredfsCodeFsOpenFileOriginal),
        reinterpret_cast<decltype(CodeFsFileMethods::read)>(
            layeredfsCodeFsFileReadOriginal),
        reinterpret_cast<decltype(CodeFsFileMethods::get_size)>(
            layeredfsCodeFsFileSizeOriginal),
        reinterpret_cast<decltype(CodeFsFileMethods::release)>(
            layeredfsCodeFsFileReleaseOriginal),
    };
}

FsBlockMethods fsBlockMethods() {
    return {
        reinterpret_cast<void*>(layeredfsFsBlockManager),
        reinterpret_cast<decltype(FsBlockMethods::allocate)>(
            layeredfsFsBlockAllocate),
        reinterpret_cast<decltype(FsBlockMethods::release)>(
            layeredfsFsBlockRelease),
    };
}

void retainNativeFile(void* file) {
    const auto add_reference = reinterpret_cast<void (*)(void*)>(
        layeredfsFsFileAddReference);
    add_reference(file);
}

bool bindVirtualFile(void* file, void* view, const CodeFsVirtualFileOps& ops) {
    CodeFsFileBinding* binding = claimCodeFsFile(
        layeredfsCodeFsBindings, file, view, ops);
    if (!binding) return false;
    retainNativeFile(file);
    publishCodeFsFile(binding);
    return true;
}

bool readNativeFile(void* file, uint64_t offset, void* output, size_t size) {
    const auto read = nativeCodeFsFileMethods().read;
    if (!read || offset > INT64_MAX || size > INT64_MAX) return false;
    size_t done = 0;
    while (done < size) {
        const CodeFsFileBuffer buffer = {
            static_cast<uint8_t*>(output) + done, size - done};
        uint64_t count = 0;
        if (read(file, &count, offset + done, &buffer,
                 size - done, 0) || !count || count > size - done)
            return false;
        done += count;
    }
    return true;
}

} // namespace LayeredFs

extern "C" uint32_t layeredfsReadCodeFsFile(
    void* file, uint64_t* count, int64_t offset,
    const LayeredFs::CodeFsFileBuffer* buffer, int64_t size,
    uint32_t option) {
    using namespace LayeredFs;
    CodeFsFileLease lease = {};
    if (!lookupCodeFsFile(layeredfsCodeFsBindings, file, &lease))
        return nativeCodeFsFileMethods().read(file, count, offset, buffer,
                                              size, option);
    const uint32_t result = lease.slot->ops.read(lease.view, count, offset,
                                                 buffer, size, option);
    releaseCodeFsFileLease(&lease);
    return result;
}

extern "C" uint32_t layeredfsSizeCodeFsFile(void* file, int64_t* size) {
    using namespace LayeredFs;
    CodeFsFileLease lease = {};
    if (!lookupCodeFsFile(layeredfsCodeFsBindings, file, &lease))
        return nativeCodeFsFileMethods().get_size(file, size);
    const uint32_t result = lease.slot->ops.get_size(lease.view, size);
    releaseCodeFsFileLease(&lease);
    return result;
}

extern "C" void layeredfsReleaseCodeFsFile(void* file) {
    using namespace LayeredFs;
    CodeFsFileBinding* binding = findCodeFsFile(layeredfsCodeFsBindings,
                                                file);
    // Two references remain at the client's final Release: the client's and
    // the binding's.
    const uint32_t references = binding
        ? __atomic_load_n(reinterpret_cast<uint32_t*>(
              static_cast<uint8_t*>(file) + FileReferenceOffset),
              __ATOMIC_ACQUIRE)
        : 0;
    const bool retire = references == 2 &&
        beginCodeFsFileRetirement(binding, file);
    nativeCodeFsFileMethods().release(file);
    if (retire) finishCodeFsFileRetirement(binding);
}
