// SPDX-License-Identifier: GPL-2.0-only
#include "codefs_bindings.hpp"

#include <cassert>

using namespace LayeredFs;

namespace {
CodeFsBindingTable table = {};
int first_object = 1;
int second_object = 2;
int first_directory = 3;
int second_directory = 4;
int first_file = 5;
int second_file = 6;
int first_view = 7;
int second_view = 8;
int destroyed_views = 0;

void destroyView(void* view) {
    assert(view == &first_view || view == &second_view);
    destroyed_views++;
}

uint32_t readView(void*, uint64_t*, int64_t, const CodeFsFileBuffer*,
                  int64_t, uint32_t) {
    return 0;
}

uint32_t sizeView(void*, int64_t*) {
    return 0;
}

const CodeFsVirtualFileOps view_ops = {readView, sizeView, destroyView};
}

// A game's override wins over the default; other games get the default.
static void testModuleSettings() {
    static CodeFsBindingTable table = {};
    table.modules.attach = 1;
    table.modules.override_count = 1;
    table.modules.overrides[0] = {0x0400486024dec000ull, 0, 0};
    assert(!codeFsAttachesModule(&table, 0x0400486024dec000ull));
    assert(codeFsAttachesModule(&table, 0x0400000000016000ull));
    table.modules.attach = 0;
    table.modules.overrides[0].attach = 1;
    assert(codeFsAttachesModule(&table, 0x0400486024dec000ull));
    assert(!codeFsAttachesModule(&table, 0x0400000000016000ull));
    // A count beyond the array is bounded.
    table.modules.override_count = 1000;
    assert(!codeFsAttachesModule(&table, 0x0400000000016000ull));
}

int main() {
    constexpr uint64_t switch1 = 0x010056b015fe8000ull;
    assert(decodeHomebrewProgram(encodeHomebrewProgram(switch1, false)) == switch1);
    assert(!homebrewUsesKaihen(encodeHomebrewProgram(switch1, false)));
    assert(decodeHomebrewProgram(encodeHomebrewProgram(switch1, true)) == switch1);
    assert(homebrewUsesKaihen(encodeHomebrewProgram(switch1, true)));
    testModuleSettings();
    table.excluded_donor_object = 0x100000;
    assert(isCodeFsPackageDonor(&table,
                                reinterpret_cast<void*>(0x100008)));
    assert(!isCodeFsPackageDonor(&table, &first_object));
    table.excluded_donor_object = 0;

    CodeFsBinding* slot = claimCodeFsBinding(&table, &first_object);
    assert(slot);
    assert(!claimCodeFsBinding(&table, &first_object));
    CodeFsBindingLease first = {};
    assert(lookupCodeFsBinding(&table, &first_object, &first) ==
           CodeFsBindingLookup::Building);
    assert(!first.slot);

    slot->workspace.program_id = 0x0400000000016001ull;
    assert(publishCodeFsBinding(slot, true));
    assert(!publishCodeFsBinding(slot, true));
    assert(lookupCodeFsBinding(&table, &first_object, &first) ==
           CodeFsBindingLookup::Ready);
    assert(first.workspace->program_id == 0x0400000000016001ull);
    CodeFsBindingLease second = {};
    assert(lookupCodeFsBinding(&table, &first_object, &second) ==
           CodeFsBindingLookup::Ready);

    assert(retireCodeFsBinding(&table, &first_object));
    assert(!retireCodeFsBinding(&table, &first_object));
    CodeFsBindingLease later = {};
    assert(lookupCodeFsBinding(&table, &first_object, &later) ==
           CodeFsBindingLookup::Missing);
    assert(slot->state == static_cast<uint32_t>(CodeFsBindingState::Retiring));
    releaseCodeFsBinding(&first);
    assert(slot->state == static_cast<uint32_t>(CodeFsBindingState::Retiring));
    releaseCodeFsBinding(&second);
    assert(slot->state == static_cast<uint32_t>(CodeFsBindingState::Empty));

    CodeFsBinding* reused = claimCodeFsBinding(&table, &second_object);
    assert(reused == slot);
    assert(publishCodeFsBinding(reused, false));
    CodeFsBindingLease no_view = {};
    assert(lookupCodeFsBinding(&table, &second_object, &no_view) ==
           CodeFsBindingLookup::NativeOnly);
    assert(!no_view.slot);
    assert(retireCodeFsBinding(&table, &second_object));
    assert(slot->state == static_cast<uint32_t>(CodeFsBindingState::Empty));

    assert(claimCodeFsDirectory(&table, &first_directory,
                                &first_object, 2));
    assert(!claimCodeFsDirectory(&table, &first_directory,
                                 &first_object, 2));
    CodeFsDirectoryLease directory = {};
    assert(lookupCodeFsDirectory(&table, &first_directory, &directory));
    assert(directory.filesystem == &first_object && directory.mode == 2);
    assert(retireCodeFsDirectory(&table, &first_directory));
    CodeFsDirectoryLease retired = {};
    assert(!lookupCodeFsDirectory(&table, &first_directory, &retired));
    assert(directory.slot->state ==
           static_cast<uint32_t>(CodeFsDirectoryState::Retiring));
    releaseCodeFsDirectory(&directory);
    assert(table.directories[0].state ==
           static_cast<uint32_t>(CodeFsDirectoryState::Empty));
    assert(claimCodeFsDirectory(&table, &second_directory,
                                &second_object, 0x80000002));
    assert(retireCodeFsDirectory(&table, &second_directory));

    CodeFsFileBinding* file = claimCodeFsFile(
        &table, &first_file, &first_view, view_ops);
    assert(file);
    assert(!claimCodeFsFile(&table, &first_file, &first_view, view_ops));
    CodeFsFileLease file_lease = {};
    assert(!lookupCodeFsFile(&table, &first_file, &file_lease));
    assert(publishCodeFsFile(file));
    assert(lookupCodeFsFile(&table, &first_file, &file_lease));
    assert(file_lease.view == &first_view);
    assert(beginCodeFsFileRetirement(file, &first_file));
    finishCodeFsFileRetirement(file);
    assert(destroyed_views == 0);
    assert(file->state == static_cast<uint32_t>(CodeFsFileState::Retiring));
    releaseCodeFsFileLease(&file_lease);
    assert(destroyed_views == 1);
    assert(file->state == static_cast<uint32_t>(CodeFsFileState::Empty));

    CodeFsFileBinding* reused_file = claimCodeFsFile(
        &table, &second_file, &second_view, view_ops);
    assert(reused_file == file);
    assert(publishCodeFsFile(reused_file));
    assert(beginCodeFsFileRetirement(reused_file, &second_file));
    finishCodeFsFileRetirement(reused_file);
    assert(destroyed_views == 2);
}
