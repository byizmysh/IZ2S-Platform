// SPDX-License-Identifier: GPL-2.0-only
#include "codefs_view.hpp"

#include <cassert>
#include <cstring>

using namespace LayeredFs;

namespace {

const CodeFsFileSpec native_files[] = {
    {"main", 100}, {"main.npdm", 200}, {"sdk", 300}, {"subsdk0", 50},
};

CodeFsViewSources nativeAndLoose(const CodeFsFileSpec* loose,
                                 size_t loose_count) {
    return {native_files, 4, nullptr, 0, false, loose, loose_count, nullptr, 0};
}

const CodeFsViewEntry* find(const CodeFsViewEntry* entries, size_t count,
                            const char* path) {
    return findCodeFsViewEntry(entries, count, path);
}

void testLooseFiles() {
    const CodeFsFileSpec loose[] = {
        {"main", 110}, {"main.npdm", 210}, {"new_module", 400},
    };
    CodeFsViewEntry entries[8] = {};
    size_t count = 99;
    assert(buildCodeFsView(nativeAndLoose(loose, 3), entries, 8, &count) ==
           CodeFsViewResult::Success);
    assert(count == 5);
    const CodeFsViewEntry* main = find(entries, count, "/main");
    assert(main && main->size == 110 && main->source == CodeFsSource::Loose &&
           main->source_index == 0);
    // The native signed policy always stays.
    const CodeFsViewEntry* npdm = find(entries, count, "/main.npdm");
    assert(npdm && npdm->size == 200 && npdm->source == CodeFsSource::Native);
    const CodeFsViewEntry* added = find(entries, count, "/new_module");
    assert(added && added->size == 400 && added->source == CodeFsSource::Loose &&
           added->source_index == 2);
    assert(find(entries, count, "/missing") == nullptr);
    assert(find(entries, count, "/new_module/child") == nullptr);
}

void testPackage() {
    // The package replaces the native files whole, except the policy.
    const CodeFsFileSpec package[] = {
        {"main", 1000}, {"main.npdm", 2000}, {"subsdk9", 900},
    };
    const CodeFsViewSources sources = {
        native_files, 4, package, 3, true, nullptr, 0, nullptr, 0,
    };
    CodeFsViewEntry entries[8] = {};
    size_t count = 0;
    assert(buildCodeFsView(sources, entries, 8, &count) ==
           CodeFsViewResult::Success);
    assert(count == 3);
    const CodeFsViewEntry* main = find(entries, count, "/main");
    assert(main && main->size == 1000 &&
           main->source == CodeFsSource::Package && main->source_index == 0);
    const CodeFsViewEntry* npdm = find(entries, count, "/main.npdm");
    assert(npdm && npdm->size == 200 && npdm->source == CodeFsSource::Native);
    // The package's module takes the first slot, which no native one holds.
    const CodeFsViewEntry* module = find(entries, count, "/subsdk0");
    assert(module && module->source == CodeFsSource::Package &&
           module->source_index == 2);
    assert(!find(entries, count, "/sdk") && !find(entries, count, "/subsdk9"));

    // An empty package still replaces everything but the policy.
    const CodeFsViewSources empty = {
        native_files, 4, nullptr, 0, true, nullptr, 0, nullptr, 0,
    };
    assert(buildCodeFsView(empty, entries, 8, &count) ==
           CodeFsViewResult::Success);
    assert(count == 1 && find(entries, count, "/main.npdm"));
}

void testPrecedence() {
    // Loose over stub, stub over package, package over native.
    const CodeFsFileSpec package[] = {{"main", 1000}, {"subsdk9", 900}};
    const CodeFsFileSpec loose[] = {{"main", 1100}};
    const char* const stubs[] = {"main", "subsdk9", "main.npdm"};
    const CodeFsViewSources sources = {
        native_files, 4, package, 2, true, loose, 1, stubs, 3,
    };
    CodeFsViewEntry entries[8] = {};
    size_t count = 0;
    assert(buildCodeFsView(sources, entries, 8, &count) ==
           CodeFsViewResult::Success);
    assert(count == 2);
    const CodeFsViewEntry* main = find(entries, count, "/main");
    assert(main && main->size == 1100 && main->source == CodeFsSource::Loose);
    assert(!find(entries, count, "/subsdk9"));
    // A stub never hides the policy.
    assert(find(entries, count, "/main.npdm"));

    // Without a package, a stub hides a native module.
    const char* const sdk_stub[] = {"sdk"};
    const CodeFsViewSources stubbed = {
        native_files, 4, nullptr, 0, false, nullptr, 0, sdk_stub, 1,
    };
    assert(buildCodeFsView(stubbed, entries, 8, &count) ==
           CodeFsViewResult::Success);
    assert(count == 3 && !find(entries, count, "/sdk") &&
           find(entries, count, "/subsdk0"));
}

// Builds a view with the given native and loose files and stubs.
size_t buildModules(const CodeFsFileSpec* native, size_t native_count,
                    const CodeFsFileSpec* loose, size_t loose_count,
                    const char* const* stubs, size_t stub_count,
                    CodeFsViewEntry (&entries)[16]) {
    const CodeFsViewSources sources = {
        native, native_count, nullptr, 0, false, loose, loose_count, stubs, stub_count,
    };
    size_t count = 0;
    assert(buildCodeFsView(sources, entries, 16, &count) == CodeFsViewResult::Success);
    return count;
}

bool isLooseModule(const CodeFsViewEntry* entries, size_t count, const char* path,
                   uint32_t loose_index) {
    const CodeFsViewEntry* entry = find(entries, count, path);
    return entry && entry->source == CodeFsSource::Loose && entry->source_index == loose_index;
}

void testModuleNumbering() {
    CodeFsViewEntry entries[16] = {};

    // A game with subsdk0: the mod's subsdk9 is served as subsdk1.
    const CodeFsFileSpec one[] = {{"subsdk9", 900}};
    size_t count = buildModules(native_files, 4, one, 1, nullptr, 0, entries);
    assert(isLooseModule(entries, count, "/subsdk1", 0));
    assert(!find(entries, count, "/subsdk9"));
    assert(find(entries, count, "/subsdk0")->source == CodeFsSource::Native);

    // Two modules keep their order: subsdk7 before subsdk9.
    const CodeFsFileSpec two[] = {{"subsdk9", 900}, {"subsdk7", 700}};
    count = buildModules(native_files, 4, two, 2, nullptr, 0, entries);
    assert(isLooseModule(entries, count, "/subsdk1", 1));
    assert(isLooseModule(entries, count, "/subsdk2", 0));

    // After a game's subsdk0 to subsdk2, the mod's module is subsdk3.
    const CodeFsFileSpec three_native[] = {
        {"main", 1}, {"main.npdm", 1}, {"subsdk0", 1}, {"subsdk1", 1}, {"subsdk2", 1},
    };
    count = buildModules(three_native, 5, one, 1, nullptr, 0, entries);
    assert(isLooseModule(entries, count, "/subsdk3", 0));

    // A replacement of the game's subsdk0 keeps its slot.
    const CodeFsFileSpec replacing[] = {{"subsdk0", 60}, {"subsdk9", 900}};
    count = buildModules(native_files, 4, replacing, 2, nullptr, 0, entries);
    assert(isLooseModule(entries, count, "/subsdk0", 0));
    assert(isLooseModule(entries, count, "/subsdk1", 1));

    // A module fills the slot of a native one that a stub hides, and a gap
    // between native modules.
    const char* const subsdk0_stub[] = {"subsdk0"};
    count = buildModules(native_files, 4, one, 1, subsdk0_stub, 1, entries);
    assert(isLooseModule(entries, count, "/subsdk0", 0));
    const CodeFsFileSpec gap_native[] = {{"main", 1}, {"subsdk0", 1}, {"subsdk2", 1}};
    count = buildModules(gap_native, 3, one, 1, nullptr, 0, entries);
    assert(isLooseModule(entries, count, "/subsdk1", 0));

    // Other names are left alone: only subsdk0 to subsdk9 are modules.
    const CodeFsFileSpec other[] = {{"subsdk10", 1}, {"subsdk", 1}, {"new_module", 1}};
    count = buildModules(native_files, 4, other, 3, nullptr, 0, entries);
    assert(find(entries, count, "/subsdk10") && find(entries, count, "/subsdk") &&
           find(entries, count, "/new_module") && !find(entries, count, "/subsdk1"));
}

void testInvalidSources() {
    CodeFsViewEntry entries[8] = {};
    size_t count = 99;
    const CodeFsFileSpec duplicate[] = {{"main", 1}, {"main", 2}};
    assert(buildCodeFsView(nativeAndLoose(duplicate, 2), entries, 8, &count) ==
           CodeFsViewResult::DuplicateName);
    const CodeFsViewSources duplicate_package = {
        native_files, 4, duplicate, 2, true, nullptr, 0, nullptr, 0,
    };
    assert(buildCodeFsView(duplicate_package, entries, 8, &count) ==
           CodeFsViewResult::DuplicateName);
    const CodeFsFileSpec nested[] = {{"folder/file", 1}};
    assert(buildCodeFsView(nativeAndLoose(nested, 1), entries, 8, &count) ==
           CodeFsViewResult::InvalidName);
    const char* const bad_stub[] = {"a/b"};
    const CodeFsViewSources stub_sources = {
        native_files, 4, nullptr, 0, false, nullptr, 0, bad_stub, 1,
    };
    assert(buildCodeFsView(stub_sources, entries, 8, &count) ==
           CodeFsViewResult::InvalidName);
    const CodeFsFileSpec loose[] = {{"new_module", 400}};
    assert(buildCodeFsView(nativeAndLoose(loose, 1), entries, 4, &count) ==
           CodeFsViewResult::CapacityExceeded);
    assert(count == 99);

    char longest_name[CodeFsNameCapacity] = {};
    std::memset(longest_name, 'a', CodeFsNameCapacity - 1);
    const CodeFsFileSpec longest[] = {{longest_name, 1}};
    const CodeFsViewSources longest_sources = {
        longest, 1, nullptr, 0, false, nullptr, 0, nullptr, 0,
    };
    assert(buildCodeFsView(longest_sources, entries, 8, &count) ==
           CodeFsViewResult::Success);
    assert(count == 1 && std::strlen(entries[0].name) == CodeFsNameCapacity - 1);

    char invalid_name[CodeFsNameCapacity + 1] = {};
    std::memset(invalid_name, 'b', CodeFsNameCapacity);
    const CodeFsFileSpec too_long[] = {{invalid_name, 1}};
    const CodeFsViewSources too_long_sources = {
        too_long, 1, nullptr, 0, false, nullptr, 0, nullptr, 0,
    };
    count = 99;
    assert(buildCodeFsView(too_long_sources, entries, 8, &count) ==
           CodeFsViewResult::InvalidName);
    assert(count == 99);
}

} // namespace

void loosePolicyNeedsItsFlag() {
    const CodeFsFileSpec native[] = {{"main", 100}, {"main.npdm", 200}};
    const CodeFsFileSpec loose[] = {{"main.npdm", 210}};
    const char* const stubs[] = {"main.npdm"};
    CodeFsViewEntry entries[4];
    size_t count = 0;
    CodeFsViewSources sources = {native, 2, nullptr, 0, false,
                                 loose, 1, stubs, 1, false};
    assert(buildCodeFsView(sources, entries, 4, &count) ==
           CodeFsViewResult::Success);
    const CodeFsViewEntry* npdm =
        findCodeFsViewEntry(entries, count, "/main.npdm");
    assert(count == 2 && npdm && npdm->size == 200 &&
           npdm->source == CodeFsSource::Native);

    sources.loose_policy = true;
    assert(buildCodeFsView(sources, entries, 4, &count) ==
           CodeFsViewResult::Success);
    npdm = findCodeFsViewEntry(entries, count, "/main.npdm");
    assert(count == 2 && npdm && npdm->size == 210 &&
           npdm->source == CodeFsSource::Loose && npdm->source_index == 0);
}

int main() {
    loosePolicyNeedsItsFlag();
    testLooseFiles();
    testPackage();
    testPrecedence();
    testModuleNumbering();
    testInvalidSources();
    assert(codeFsRootName("/main") && !codeFsRootName("/") &&
           !codeFsRootName("main") && !codeFsRootName("/a/b"));
}
