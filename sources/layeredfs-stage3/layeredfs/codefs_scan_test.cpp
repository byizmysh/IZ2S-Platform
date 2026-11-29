// SPDX-License-Identifier: GPL-2.0-only
#include "codefs_scan.hpp"

#include <cassert>
#include <cstring>

using namespace LayeredFs;

namespace {

struct FakeDirectory {
    CodeFsDirectoryEntry entries[2];
    size_t cursor = 0;
    bool released = false;
    uint32_t read_error = 0;
};

FakeDirectory directory;
uint32_t open_error = 0;

uint32_t openDirectory(void*, CodeFsDirectoryOutput* out,
                       const char* path, uint32_t mode) {
    assert(std::strcmp(path, "/exefs") == 0);
    assert(mode == 3);
    if (open_error) {
        return open_error;
    }
    *out->value = &directory;
    return 0;
}

uint32_t readDirectory(void* object, uint64_t* out_count,
                       const CodeFsDirectoryBuffer* buffer) {
    assert(object == &directory);
    assert(buffer->capacity == 0x310);
    if (directory.read_error) {
        return directory.read_error;
    }
    if (directory.cursor == 2) {
        *out_count = 0;
        return 0;
    }
    std::memcpy(buffer->data, &directory.entries[directory.cursor++],
                sizeof(CodeFsDirectoryEntry));
    *out_count = 1;
    return 0;
}

void releaseDirectory(void* object) {
    assert(object == &directory);
    assert(!directory.released);
    directory.released = true;
}

void reset() {
    directory = {};
    open_error = 0;
    std::strcpy(directory.entries[0].name, "main");
    directory.entries[0].type = 1;
    directory.entries[0].file_size = 100;
    std::strcpy(directory.entries[1].name, "sdk");
    directory.entries[1].type = 1;
    directory.entries[1].file_size = 200;
}

} // namespace

int main() {
    const CodeFsDirectoryMethods methods = {
        openDirectory, readDirectory, releaseDirectory,
    };
    CodeFsDirectoryEntry scratch = {};
    CodeFsScannedFile files[2] = {};
    size_t count = 99;

    reset();
    auto result = scanCodeFsDirectory(&directory, "/exefs", methods,
                                      &scratch, files, 2, &count);
    assert(result.status == CodeFsScanStatus::Success && count == 2);
    assert(directory.released);
    assert(std::strcmp(files[0].name, "main") == 0 && files[0].size == 100);
    assert(std::strcmp(files[1].name, "sdk") == 0 && files[1].size == 200);

    reset();
    open_error = 0x202;
    count = 99;
    result = scanCodeFsDirectory(&directory, "/exefs", methods,
                                 &scratch, files, 2, &count);
    assert(result.status == CodeFsScanStatus::OpenFailed);
    assert(result.fs_result == 0x202 && count == 99);
    assert(!directory.released);

    reset();
    directory.entries[0].type = 0;
    result = scanCodeFsDirectory(&directory, "/exefs", methods,
                                 &scratch, files, 2, &count);
    assert(result.status == CodeFsScanStatus::InvalidEntry);
    assert(directory.released && count == 99);

    reset();
    directory.read_error = 0x1234;
    result = scanCodeFsDirectory(&directory, "/exefs", methods,
                                 &scratch, files, 2, &count);
    assert(result.status == CodeFsScanStatus::ReadFailed);
    assert(result.fs_result == 0x1234 && directory.released && count == 99);

    reset();
    result = scanCodeFsDirectory(&directory, "/exefs", methods,
                                 &scratch, files, 1, &count);
    assert(result.status == CodeFsScanStatus::CapacityExceeded);
    assert(directory.released && count == 99);
}
