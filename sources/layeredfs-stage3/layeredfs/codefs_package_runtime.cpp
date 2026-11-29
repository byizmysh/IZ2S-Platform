// SPDX-License-Identifier: GPL-2.0-only
// Members of a title's exefs.nsp, served to Loader as virtual files: the
// package file opened on SD and bound to a window over the member's bytes.
#include "codefs_virtual_file.hpp"

extern "C" {
extern void* layeredfsSdFilesystem __attribute__((visibility("hidden")));
}

namespace LayeredFs {
namespace {

/// FS's block allocator hands out pages; one holds a window.
constexpr uint64_t WindowAllocationSize = 0x1000;
constexpr uint32_t InvalidFileResult = 0xd401;

/// A member's bytes: [offset, offset + size) of the package file.
struct PackageWindow {
    void* file;
    FsBlockMethods blocks;
    uint64_t offset;
    uint64_t size;
};
static_assert(sizeof(PackageWindow) <= WindowAllocationSize);

uint32_t readWindow(void* view, uint64_t* count, int64_t offset,
                    const CodeFsFileBuffer* buffer, int64_t size,
                    uint32_t option) {
    const auto* window = static_cast<const PackageWindow*>(view);
    if (!count || !buffer || offset < 0 || size < 0 ||
        static_cast<uint64_t>(size) > buffer->capacity ||
        static_cast<uint64_t>(offset) > window->size)
        return InvalidFileResult;
    // Reads end at the member's end, as a file's reads end at its size.
    uint64_t length = static_cast<uint64_t>(size);
    const uint64_t remaining = window->size - static_cast<uint64_t>(offset);
    if (length > remaining) length = remaining;
    if (!length) {
        *count = 0;
        return 0;
    }
    return nativeCodeFsFileMethods().read(
        window->file, count,
        static_cast<int64_t>(window->offset + static_cast<uint64_t>(offset)),
        buffer, static_cast<int64_t>(length), option);
}

uint32_t sizeWindow(void* view, int64_t* size) {
    const auto* window = static_cast<const PackageWindow*>(view);
    if (!size || window->size > INT64_MAX) return InvalidFileResult;
    *size = static_cast<int64_t>(window->size);
    return 0;
}

/// Drops the binding's reference to the package file and frees the window.
void destroyWindow(void* view) {
    auto* window = static_cast<PackageWindow*>(view);
    const FsBlockMethods blocks = window->blocks;
    nativeCodeFsFileMethods().release(window->file);
    blocks.release(blocks.manager, window, WindowAllocationSize);
}

} // namespace
} // namespace LayeredFs

/// Opens member member of the workspace's package as a virtual file.
extern "C" uint32_t layeredfsOpenCodeFsPackageFile(
    const LayeredFs::CodeFsMountWorkspace* workspace, uint32_t member,
    LayeredFs::CodeFsFileOutput* output) {
    using namespace LayeredFs;
    if (!workspace || !workspace->has_package ||
        member >= workspace->package_count || !output || !output->value ||
        !layeredfsSdFilesystem)
        return InvalidFileResult;

    const CodeFsFileMethods methods = nativeCodeFsFileMethods();
    void* file = nullptr;
    CodeFsFileOutput opened = {&file};
    const uint32_t result = methods.open(layeredfsSdFilesystem, &opened,
                                         workspace->package_path, 1);
    if (result) return result;
    if (!file) return InvalidFileResult;

    const FsBlockMethods blocks = fsBlockMethods();
    void* memory = nullptr;
    if (blocks.allocate(blocks.manager, &memory, WindowAllocationSize) ||
        !memory) {
        methods.release(file);
        return InvalidFileResult;
    }
    auto* window = static_cast<PackageWindow*>(memory);
    window->file = file;
    window->blocks = blocks;
    window->offset = workspace->package_files[member].offset;
    window->size = workspace->package_files[member].size;
    CodeFsVirtualFileOps ops = {};
    ops.read = readWindow;
    ops.get_size = sizeWindow;
    ops.destroy = destroyWindow;
    if (!bindVirtualFile(file, window, ops)) {
        blocks.release(blocks.manager, window, WindowAllocationSize);
        methods.release(file);
        return InvalidFileResult;
    }
    *output->value = file;
    return 0;
}
