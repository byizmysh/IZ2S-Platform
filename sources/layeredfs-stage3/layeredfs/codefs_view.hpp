// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace LayeredFs {

// FsDirectoryEntry::name is 0x301 bytes (type is at entry +0x304).
constexpr size_t CodeFsNameCapacity = 0x301;

struct CodeFsFileSpec {
    const char* name;
    uint64_t size;
};

/// Where a view entry's bytes come from.
enum class CodeFsSource : uint32_t {
    Native,
    /// A loose file in the title's exefs folder.
    Loose,
    /// A member of the title's exefs.nsp.
    Package,
};

struct CodeFsViewEntry {
    char name[CodeFsNameCapacity];
    uint64_t size;
    CodeFsSource source;
    /// The entry's index in its loose or package list; zero for a native file.
    uint32_t source_index;
};

/// The files of one title's ExeFS, in Atmosphere's order of precedence:
/// loose files over stubs, stubs over the package, the package over the
/// native files. A package replaces the native ExeFS whole, and a stub hides
/// the file it names. Loader always receives the native signed main.npdm,
/// whatever the other sources hold.
struct CodeFsViewSources {
    const CodeFsFileSpec* native;
    size_t native_count;
    /// The members of the title's exefs.nsp. has_package is true even when
    /// the package holds no files.
    const CodeFsFileSpec* package;
    size_t package_count;
    bool has_package;
    /// Loose files, without the .stub files.
    const CodeFsFileSpec* loose;
    size_t loose_count;
    /// The names that .stub files hide ("subsdk9" for "subsdk9.stub").
    const char* const* stubs;
    size_t stub_count;
};

enum class CodeFsViewResult {
    Success,
    InvalidInput,
    InvalidName,
    DuplicateName,
    CapacityExceeded,
};

/// Builds one immutable root-directory view. The caller owns the inputs and
/// the destination. The count is published only after the whole view is
/// valid; on failure the caller must discard the destination.
CodeFsViewResult buildCodeFsView(const CodeFsViewSources& sources,
                                 CodeFsViewEntry* entries, size_t capacity,
                                 size_t* out_count);

/// Looks up a root-relative file path in the completed view.
const CodeFsViewEntry* findCodeFsViewEntry(const CodeFsViewEntry* entries,
                                          size_t count,
                                          const char* path);

/// The name in a root-relative file path ("/main" gives "main"), or null
/// when the path does not name a root file.
const char* codeFsRootName(const char* path);

} // namespace LayeredFs
