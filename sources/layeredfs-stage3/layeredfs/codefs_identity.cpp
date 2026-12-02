// SPDX-License-Identifier: GPL-2.0-only
#include "codefs_identity.hpp"

#include "program_id.hpp"

namespace LayeredFs {
namespace {

uint32_t read32(const uint8_t* bytes) {
    return static_cast<uint32_t>(bytes[0]) |
           static_cast<uint32_t>(bytes[1]) << 8 |
           static_cast<uint32_t>(bytes[2]) << 16 |
           static_cast<uint32_t>(bytes[3]) << 24;
}

uint64_t read64(const uint8_t* bytes) {
    return static_cast<uint64_t>(read32(bytes)) |
           static_cast<uint64_t>(read32(bytes + 4)) << 32;
}

bool magicEquals(const uint8_t* bytes, const char* magic) {
    for (size_t index = 0; index < 4; index++) {
        if (bytes[index] != static_cast<uint8_t>(magic[index])) {
            return false;
        }
    }
    return true;
}

CodeFsIdentityResult readExact(void* file, const CodeFsFileMethods& methods,
                               int64_t offset, uint8_t* bytes, size_t size) {
    size_t consumed = 0;
    while (consumed < size) {
        const CodeFsFileBuffer buffer = {bytes + consumed, size - consumed};
        uint64_t actual = 0;
        const uint32_t result = methods.read(file, &actual, offset + consumed,
                                             &buffer, size - consumed, 0);
        if (result) {
            return {CodeFsIdentityStatus::ReadFailed, result, 0, false};
        }
        if (actual == 0 || actual > size - consumed) {
            return {CodeFsIdentityStatus::InvalidPolicy, 0, 0, false};
        }
        consumed += actual;
    }
    return {CodeFsIdentityStatus::Success, 0, 0, false};
}

} // namespace

CodeFsIdentityResult readCodeFsIdentity(void* filesystem,
                                        const CodeFsFileMethods& methods) {
    if (!filesystem || !methods.open || !methods.read ||
        !methods.get_size || !methods.release) {
        return {CodeFsIdentityStatus::InvalidInput, 0, 0, false};
    }

    void* file = nullptr;
    CodeFsFileOutput output = {&file};
    const uint32_t open_result = methods.open(filesystem, &output,
                                               "/main.npdm", 1);
    if (open_result || !file) {
        if (file) {
            methods.release(file);
        }
        return {CodeFsIdentityStatus::OpenFailed, open_result, 0, false};
    }

    int64_t file_size = 0;
    const uint32_t size_result = methods.get_size(file, &file_size);
    CodeFsIdentityResult identity = {CodeFsIdentityStatus::SizeFailed,
                                     size_result, 0, false};
    if (size_result) {
        methods.release(file);
        return identity;
    }

    // META's ACI0 offset is at +0x70. Its first 0x20 bytes contain the
    // ACI0 magic and program ID at +0x10. Check both reads against the
    // actual file size before touching the object.
    if (file_size < 0x80) {
        identity.status = CodeFsIdentityStatus::InvalidPolicy;
    } else {
        uint8_t meta[0x80] = {};
        identity = readExact(file, methods, 0, meta, sizeof(meta));
        if (identity.status == CodeFsIdentityStatus::Success) {
            const uint64_t aci_offset = read32(meta + 0x70);
            if (!magicEquals(meta, "META") || aci_offset < sizeof(meta) ||
                aci_offset > static_cast<uint64_t>(file_size) ||
                static_cast<uint64_t>(file_size) - aci_offset < 0x20) {
                identity.status = CodeFsIdentityStatus::InvalidPolicy;
            } else {
                uint8_t aci[0x20] = {};
                identity = readExact(file, methods, aci_offset, aci,
                                     sizeof(aci));
                if (identity.status == CodeFsIdentityStatus::Success) {
                    if (!magicEquals(aci, "ACI0")) {
                        identity.status = CodeFsIdentityStatus::InvalidPolicy;
                    } else {
                        identity.program_id = read64(aci + 0x10);
                        // META +0xc: bit 0 marks a 64-bit process.
                        identity.is_64bit = (meta[0xc] & 1) != 0;
                        // Only games get a view; system modules stay native.
                        if (!isApplicationProgramId(identity.program_id)) {
                            identity.status = CodeFsIdentityStatus::UnsupportedProgram;
                            identity.program_id = 0;
                        }
                    }
                }
            }
        }
    }

    methods.release(file);
    return identity;
}

} // namespace LayeredFs
