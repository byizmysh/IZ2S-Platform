// SPDX-License-Identifier: GPL-2.0-only
#include "signed_policy.hpp"

namespace LayeredFs {
namespace {

constexpr int64_t PolicyMaxSize = 0x4000;

uint32_t read32(const uint8_t* bytes) {
    return static_cast<uint32_t>(bytes[0]) |
           static_cast<uint32_t>(bytes[1]) << 8 |
           static_cast<uint32_t>(bytes[2]) << 16 |
           static_cast<uint32_t>(bytes[3]) << 24;
}

bool readExact(void* file, const CodeFsFileMethods& methods, int64_t offset,
               uint8_t* bytes, size_t size) {
    size_t consumed = 0;
    while (consumed < size) {
        const CodeFsFileBuffer buffer = {bytes + consumed, size - consumed};
        uint64_t actual = 0;
        if (methods.read(file, &actual, offset + consumed, &buffer,
                         size - consumed, 0) ||
            actual == 0 || actual > size - consumed)
            return false;
        consumed += actual;
    }
    return true;
}

/// Where a main.npdm has its ACID and its ACI0.
struct PolicyLayout {
    uint32_t acid_offset;
    uint32_t acid_size;
    uint32_t aci_offset;
    uint32_t aci_size;
};

bool readPolicyLayout(void* file, const CodeFsFileMethods& methods,
                      PolicyLayout* layout) {
    int64_t file_size = 0;
    uint8_t meta[0x80];
    if (methods.get_size(file, &file_size) || file_size < 0x80 ||
        file_size > PolicyMaxSize ||
        !readExact(file, methods, 0, meta, sizeof(meta)) ||
        read32(meta) != 0x4154454d)
        return false;
    const uint32_t size = static_cast<uint32_t>(file_size);
    layout->aci_offset = read32(meta + 0x70);
    layout->aci_size = read32(meta + 0x74);
    layout->acid_offset = read32(meta + 0x78);
    layout->acid_size = read32(meta + 0x7c);
    return layout->aci_offset >= sizeof(meta) && layout->aci_offset <= size &&
           layout->aci_size >= 0x20 &&
           layout->aci_size <= size - layout->aci_offset &&
           layout->acid_offset >= sizeof(meta) &&
           layout->acid_offset <= size && layout->acid_size &&
           layout->acid_size <= size - layout->acid_offset;
}

bool sameBytes(void* file, uint32_t offset, void* other,
               uint32_t other_offset, uint32_t size,
               const CodeFsFileMethods& methods) {
    uint8_t difference = 0;
    for (uint32_t position = 0; position < size;) {
        uint8_t bytes[0x80];
        uint8_t other_bytes[0x80];
        uint32_t length = size - position;
        if (length > sizeof(bytes)) length = sizeof(bytes);
        if (!readExact(file, methods, offset + position, bytes, length) ||
            !readExact(other, methods, other_offset + position, other_bytes,
                       length))
            return false;
        for (uint32_t index = 0; index < length; index++)
            difference |= bytes[index] ^ other_bytes[index];
        position += length;
    }
    return difference == 0;
}

} // namespace

bool sameSignedCodeFsPolicy(void* filesystem, void* other_filesystem,
                            const char* other_path,
                            const CodeFsFileMethods& methods) {
    if (!filesystem || !other_filesystem || !other_path || !methods.open ||
        !methods.read || !methods.get_size || !methods.release)
        return false;
    void* file = nullptr;
    void* other = nullptr;
    CodeFsFileOutput output = {&file};
    CodeFsFileOutput other_output = {&other};
    PolicyLayout layout = {};
    PolicyLayout other_layout = {};
    const bool same =
        !methods.open(filesystem, &output, "/main.npdm", 1) && file &&
        !methods.open(other_filesystem, &other_output, other_path, 1) &&
        other && readPolicyLayout(file, methods, &layout) &&
        readPolicyLayout(other, methods, &other_layout) &&
        layout.acid_size == other_layout.acid_size &&
        layout.aci_size == other_layout.aci_size &&
        sameBytes(file, layout.acid_offset, other, other_layout.acid_offset,
                  layout.acid_size, methods) &&
        sameBytes(file, layout.aci_offset, other, other_layout.aci_offset,
                  layout.aci_size, methods);
    if (other) methods.release(other);
    if (file) methods.release(file);
    return same;
}

} // namespace LayeredFs
