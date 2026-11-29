// SPDX-License-Identifier: GPL-2.0-only
#include "sd_file_catalog.hpp"

namespace LayeredFs {
namespace {

size_t pathLength(const char* path) {
    size_t length = 0;
    while (length < SdTreePathCapacity && path[length]) length++;
    return length;
}

struct BuildContext {
    void* filesystem;
    const CodeFsFileMethods* methods;
    FsArena* arena;
    SdFileCatalog* catalog;
    SdFileCatalogResult result;
};

bool addFile(void* opaque, const char* full_path, const char* relative_path,
             uint64_t expected_size) {
    auto& context = *static_cast<BuildContext*>(opaque);
    void* file = nullptr;
    CodeFsFileOutput output = {&file};
    const uint32_t open_result = context.methods->open(
        context.filesystem, &output, full_path, 1);
    if (open_result || !file) {
        if (file) context.methods->release(file);
        context.result.status = SdFileCatalogStatus::OpenFailed;
        context.result.fs_result = open_result;
        return false;
    }

    int64_t actual_size = -1;
    const uint32_t size_result = context.methods->get_size(file, &actual_size);
    if (size_result) {
        context.methods->release(file);
        context.result.status = SdFileCatalogStatus::SizeFailed;
        context.result.fs_result = size_result;
        return false;
    }
    if (actual_size < 0 || static_cast<uint64_t>(actual_size) != expected_size) {
        context.methods->release(file);
        context.result.status = SdFileCatalogStatus::SizeChanged;
        return false;
    }

    const size_t length = pathLength(relative_path);
    if (!length || length == SdTreePathCapacity) {
        context.methods->release(file);
        context.result.status = SdFileCatalogStatus::ScanFailed;
        return false;
    }
    auto* record = static_cast<SdFileRecord*>(
        context.arena->allocate(sizeof(SdFileRecord) + length));
    if (!record) {
        context.methods->release(file);
        context.result.status = SdFileCatalogStatus::OutOfMemory;
        context.result.fs_result = context.arena->lastResult();
        return false;
    }

    record->next = context.catalog->first;
    record->file = file;
    record->size = expected_size;
    for (size_t index = 0; index <= length; index++)
        record->path[index] = relative_path[index];
    context.catalog->first = record;
    context.catalog->count++;
    return true;
}

} // namespace

SdFileCatalogResult buildSdFileCatalog(
    SdFileCatalog* output, void* sd_filesystem, const char* root_path,
    const CodeFsDirectoryMethods& directory_methods,
    const CodeFsFileMethods& file_methods, FsArena* arena,
    CodeFsDirectoryEntry* entry_scratch,
    char (&path_scratch)[SdTreePathCapacity], size_t entry_limit) {
    SdFileCatalogResult result = {SdFileCatalogStatus::InvalidInput,
                                  SdTreeScanStatus::InvalidInput, 0};
    if (!output || !sd_filesystem || !file_methods.open ||
        !file_methods.get_size || !file_methods.release || !arena ||
        !entry_scratch || !entry_limit) return result;
    *output = {};

    BuildContext context = {sd_filesystem, &file_methods, arena, output,
                            {SdFileCatalogStatus::Ready,
                             SdTreeScanStatus::Success, 0}};
    const SdTreeScanResult scan = scanSdTree(
        sd_filesystem, root_path, directory_methods, entry_scratch,
        path_scratch, entry_limit, addFile, &context);
    if (scan.status == SdTreeScanStatus::Success) return context.result;

    result = context.result;
    result.scan_status = scan.status;
    if (result.status == SdFileCatalogStatus::Ready) {
        result.status = SdFileCatalogStatus::ScanFailed;
        result.fs_result = scan.fs_result;
    }
    releaseSdFileCatalog(output, file_methods);
    return result;
}

void releaseSdFileCatalog(SdFileCatalog* catalog,
                          const CodeFsFileMethods& file_methods) {
    if (!catalog || !file_methods.release) return;
    for (SdFileRecord* record = catalog->first; record;
         record = record->next) {
        file_methods.release(record->file);
    }
    *catalog = {};
}

} // namespace LayeredFs
