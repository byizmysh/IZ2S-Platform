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
    const CodeFsViewEntry* subsdk9 = find(entries, count, "/subsdk9");
    assert(subsdk9 && subsdk9->source == CodeFsSource::Package &&
           subsdk9->source_index == 2);
    assert(!find(entries, count, "/sdk") && !find(entries, count, "/subsdk0"));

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

int main() {
    testLooseFiles();
    testPackage();
    testPrecedence();
    testInvalidSources();
    assert(codeFsRootName("/main") && !codeFsRootName("/") &&
           !codeFsRootName("main") && !codeFsRootName("/a/b"));
}
