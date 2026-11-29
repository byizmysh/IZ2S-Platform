// SPDX-License-Identifier: GPL-2.0-only
#include "codefs_identity.hpp"

#include <cassert>
#include <cstring>

using namespace LayeredFs;

namespace {

struct FakeFile {
    uint8_t bytes[0xc0];
    size_t size;
    size_t max_read;
    uint32_t read_result;
    uint32_t size_result;
    bool released;
};

FakeFile file = {};
uint32_t open_result = 0;

uint32_t openFile(void*, CodeFsFileOutput* out, const char* path,
                  uint32_t mode) {
    assert(std::strcmp(path, "/main.npdm") == 0);
    assert(mode == 1);
    if (!open_result) {
        *out->value = &file;
    }
    return open_result;
}

uint32_t readFile(void* object, uint64_t* out_count, int64_t offset,
                  const CodeFsFileBuffer* buffer, int64_t size,
                  uint32_t option) {
    assert(object == &file);
    assert(option == 0);
    assert(size >= 0 && static_cast<uint64_t>(size) <= buffer->capacity);
    if (file.read_result) {
        return file.read_result;
    }
    if (offset >= static_cast<int64_t>(file.size)) {
        *out_count = 0;
        return 0;
    }
    size_t available = file.size - offset;
    if (available > static_cast<size_t>(size)) available = size;
    if (available > file.max_read) available = file.max_read;
    std::memcpy(buffer->data, file.bytes + offset, available);
    *out_count = available;
    return 0;
}

uint32_t getSize(void* object, int64_t* out_size) {
    assert(object == &file);
    if (!file.size_result) *out_size = file.size;
    return file.size_result;
}

void releaseFile(void* object) {
    assert(object == &file);
    assert(!file.released);
    file.released = true;
}

const CodeFsFileMethods methods = {
    openFile, readFile, getSize, releaseFile,
};

void resetFile() {
    file = {};
    file.size = sizeof(file.bytes);
    file.max_read = sizeof(file.bytes);
    std::memcpy(file.bytes, "META", 4);
    file.bytes[0x70] = 0x80;
    std::memcpy(file.bytes + 0x80, "ACI0", 4);
    const uint64_t program_id = 0x0400000000016001ull;
    std::memcpy(file.bytes + 0x90, &program_id, sizeof(program_id));
    open_result = 0;
}

} // namespace

int main() {
    resetFile();
    file.max_read = 7;
    auto identity = readCodeFsIdentity(&file, methods);
    assert(identity.status == CodeFsIdentityStatus::Success);
    assert(identity.program_id == 0x0400000000016001ull);
    assert(file.released);

    resetFile();
    file.bytes[0x70] = 0xa1;
    identity = readCodeFsIdentity(&file, methods);
    assert(identity.status == CodeFsIdentityStatus::InvalidPolicy);
    assert(file.released);

    // A Switch 1 game runs with its 01 application ID.
    resetFile();
    const uint64_t switch1_game = 0x0100b8e016f76000ull;
    std::memcpy(file.bytes + 0x90, &switch1_game, sizeof(switch1_game));
    identity = readCodeFsIdentity(&file, methods);
    assert(identity.status == CodeFsIdentityStatus::Success);
    assert(identity.program_id == switch1_game && file.released);

    // System programs stay native.
    resetFile();
    const uint64_t system_program = 0x010000000000100dull;
    std::memcpy(file.bytes + 0x90, &system_program, sizeof(system_program));
    identity = readCodeFsIdentity(&file, methods);
    assert(identity.status == CodeFsIdentityStatus::UnsupportedProgram);
    assert(identity.program_id == 0 && file.released);

    resetFile();
    file.max_read = 0;
    identity = readCodeFsIdentity(&file, methods);
    assert(identity.status == CodeFsIdentityStatus::InvalidPolicy);
    assert(file.released);

    resetFile();
    file.read_result = 0x1234;
    identity = readCodeFsIdentity(&file, methods);
    assert(identity.status == CodeFsIdentityStatus::ReadFailed);
    assert(identity.fs_result == 0x1234 && file.released);

    resetFile();
    file.size_result = 0x5678;
    identity = readCodeFsIdentity(&file, methods);
    assert(identity.status == CodeFsIdentityStatus::SizeFailed);
    assert(identity.fs_result == 0x5678 && file.released);

    resetFile();
    open_result = 0x9abc;
    identity = readCodeFsIdentity(&file, methods);
    assert(identity.status == CodeFsIdentityStatus::OpenFailed);
    assert(identity.fs_result == 0x9abc && !file.released);

    assert(readCodeFsIdentity(nullptr, methods).status ==
           CodeFsIdentityStatus::InvalidInput);
}
