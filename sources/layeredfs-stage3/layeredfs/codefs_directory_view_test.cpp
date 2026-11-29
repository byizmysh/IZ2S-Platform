// SPDX-License-Identifier: GPL-2.0-only
#include "codefs_directory_view.hpp"

#include <assert.h>
#include <string.h>

using namespace LayeredFs;

int main() {
    CodeFsViewEntry entries[2] = {};
    strcpy(entries[0].name, "main");
    entries[0].size = 42;
    strcpy(entries[1].name, "extra.bin");
    entries[1].size = 99;

    uint64_t count = 0;
    assert(countCodeFsDirectoryView(2, 2, &count) == 0 && count == 2);
    assert(countCodeFsDirectoryView(2, 1, &count) == 0 && count == 0);
    assert(countCodeFsDirectoryView(2, 2, nullptr) == 0x401);

    CodeFsDirectoryEntry rows[2] = {};
    CodeFsDirectoryBuffer one = {rows, sizeof(rows[0])};
    uint32_t cursor = 0;
    assert(readCodeFsDirectoryView(entries, 2, &cursor, 2, &count, &one) == 0);
    assert(count == 1 && cursor == 1);
    assert(strcmp(rows[0].name, "main") == 0);
    assert(rows[0].type == 1 && rows[0].file_size == 42);
    assert(readCodeFsDirectoryView(entries, 2, &cursor, 2, &count, &one) == 0);
    assert(count == 1 && cursor == 2);
    assert(strcmp(rows[0].name, "extra.bin") == 0);
    assert(rows[0].file_size == 99);
    assert(readCodeFsDirectoryView(entries, 2, &cursor, 2, &count, &one) == 0);
    assert(count == 0 && cursor == 2);

    cursor = 0;
    assert(readCodeFsDirectoryView(entries, 2, &cursor, 0x80000002u,
                                   &count, &one) == 0);
    assert(count == 1 && rows[0].file_size == 0);

    assert(readCodeFsDirectoryView(entries, 2, nullptr, 2,
                                   &count, &one) == 0x401);
    return 0;
}
