// SPDX-License-Identifier: GPL-2.0-only
// Host test of the ExeFS package reader over an in-memory PFS0.
#include "codefs_package.hpp"

#include <cassert>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

using namespace LayeredFs;

namespace {

std::vector<uint8_t> package_bytes;
bool package_present = true;
int open_files = 0;

void put32(std::vector<uint8_t>& bytes, size_t offset, uint32_t value) {
    std::memcpy(bytes.data() + offset, &value, sizeof(value));
}

void put64(std::vector<uint8_t>& bytes, size_t offset, uint64_t value) {
    std::memcpy(bytes.data() + offset, &value, sizeof(value));
}

/// A PFS0 of the given members, with the data region in member order.
std::vector<uint8_t> buildPfs0(
    const std::vector<std::pair<std::string, std::string>>& members) {
    std::string strings;
    std::vector<uint32_t> string_offsets;
    for (const auto& [name, data] : members) {
        string_offsets.push_back(static_cast<uint32_t>(strings.size()));
        strings += name;
        strings.push_back('\0');
    }
    while (strings.size() % 0x20) strings.push_back('\0');
    const size_t header_size =
        0x10 + members.size() * 0x18 + strings.size();
    std::vector<uint8_t> bytes(header_size);
    put32(bytes, 0, 0x30534650);
    put32(bytes, 4, static_cast<uint32_t>(members.size()));
    put32(bytes, 8, static_cast<uint32_t>(strings.size()));
    uint64_t data_offset = 0;
    for (size_t index = 0; index < members.size(); index++) {
        const size_t entry = 0x10 + index * 0x18;
        put64(bytes, entry, data_offset);
        put64(bytes, entry + 8, members[index].second.size());
        put32(bytes, entry + 0x10, string_offsets[index]);
        data_offset += members[index].second.size();
    }
    std::memcpy(bytes.data() + 0x10 + members.size() * 0x18, strings.data(),
                strings.size());
    for (const auto& [name, data] : members)
        bytes.insert(bytes.end(), data.begin(), data.end());
    return bytes;
}

uint32_t openFile(void*, CodeFsFileOutput* output, const char* path, uint32_t) {
    if (!package_present || std::strcmp(path, "/pkg/exefs.nsp")) return 0x202;
    *output->value = &package_bytes;
    open_files++;
    return 0;
}

/// Returns at most seven bytes per call, so the reader must loop.
uint32_t readFile(void*, uint64_t* count, int64_t offset,
                  const CodeFsFileBuffer* buffer, int64_t size, uint32_t) {
    if (offset < 0 || static_cast<uint64_t>(offset) > package_bytes.size())
        return 0xd401;
    uint64_t available = package_bytes.size() - static_cast<uint64_t>(offset);
    uint64_t length = static_cast<uint64_t>(size);
    if (length > available) length = available;
    if (length > 7) length = 7;
    std::memcpy(buffer->data, package_bytes.data() + offset, length);
    *count = length;
    return 0;
}

uint32_t sizeFile(void*, int64_t* size) {
    *size = static_cast<int64_t>(package_bytes.size());
    return 0;
}

void releaseFile(void*) {
    open_files--;
}

const CodeFsFileMethods methods = {openFile, readFile, sizeFile, releaseFile};
int filesystem = 0;

CodeFsPackageStatus readPackage(CodeFsPackageFile* files, size_t capacity,
                                size_t* count) {
    const CodeFsPackageStatus status = readCodeFsPackage(
        &filesystem, "/pkg/exefs.nsp", methods, files, capacity, count);
    assert(open_files == 0);
    return status;
}

} // namespace

int main() {
    const std::vector<std::pair<std::string, std::string>> members = {
        {"main", std::string(300, 'm')},
        {"main.npdm", std::string(40, 'n')},
        {"subsdk9", std::string(77, 's')},
    };
    package_bytes = buildPfs0(members);
    CodeFsPackageFile files[4] = {};
    size_t count = 0;
    assert(readPackage(files, 4, &count) == CodeFsPackageStatus::Success);
    assert(count == 3);
    for (size_t index = 0; index < members.size(); index++) {
        assert(members[index].first == files[index].name);
        assert(files[index].size == members[index].second.size());
        assert(std::memcmp(package_bytes.data() + files[index].offset,
                           members[index].second.data(),
                           members[index].second.size()) == 0);
    }

    count = 99;
    assert(readPackage(files, 2, &count) ==
           CodeFsPackageStatus::CapacityExceeded);
    assert(count == 99);

    package_present = false;
    assert(readPackage(files, 4, &count) == CodeFsPackageStatus::Absent);
    package_present = true;

    // A member that runs past the end of the file.
    package_bytes = buildPfs0(members);
    package_bytes.resize(package_bytes.size() - 1);
    assert(readPackage(files, 4, &count) == CodeFsPackageStatus::Invalid);

    // Not a PFS0.
    package_bytes = buildPfs0(members);
    package_bytes[0] = 'X';
    assert(readPackage(files, 4, &count) == CodeFsPackageStatus::Invalid);

    // A name offset outside the string table.
    package_bytes = buildPfs0(members);
    put32(package_bytes, 0x10 + 0x10, 0x1000);
    assert(readPackage(files, 4, &count) == CodeFsPackageStatus::Invalid);

    // A name with no terminator in the string table.
    package_bytes = buildPfs0({{"main", "x"}});
    const size_t strings = 0x10 + 0x18;
    for (size_t index = strings; index < strings + 0x20; index++)
        package_bytes[index] = 'a';
    assert(readPackage(files, 4, &count) == CodeFsPackageStatus::Invalid);

    // An empty package.
    package_bytes = buildPfs0({});
    assert(readPackage(files, 4, &count) == CodeFsPackageStatus::Success);
    assert(count == 0);
}
