// SPDX-License-Identifier: GPL-2.0-only
#include "codefs_bindings.hpp"
#include "codefs_directory_view.hpp"
#include "program_id.hpp"

#include <stdint.h>

extern "C" {
extern void* layeredfsSdFilesystem __attribute__((visibility("hidden")));
extern LayeredFs::CodeFsBindingTable* layeredfsCodeFsBindings
    __attribute__((visibility("hidden")));
// FS functions, from HEN's profile of the FS image (codefs_entry.S).
extern uintptr_t layeredfsFsFileRead __attribute__((visibility("hidden")));
extern uintptr_t layeredfsFsFileSize __attribute__((visibility("hidden")));
extern uintptr_t layeredfsFsFileRelease __attribute__((visibility("hidden")));
extern uintptr_t layeredfsFsDirectoryRelease
    __attribute__((visibility("hidden")));
extern uintptr_t layeredfsCodeFsOpenFileOriginal
    __attribute__((visibility("hidden")));
extern uintptr_t layeredfsCodeFsGetTypeOriginal
    __attribute__((visibility("hidden")));
extern uintptr_t layeredfsCodeFsOpenDirectoryOriginal
    __attribute__((visibility("hidden")));
extern uintptr_t layeredfsCodeFsDirectoryReadOriginal
    __attribute__((visibility("hidden")));
extern uintptr_t layeredfsCodeFsDirectoryCountOriginal
    __attribute__((visibility("hidden")));
extern uintptr_t layeredfsCodeFsFileReadOriginal
    __attribute__((visibility("hidden")));
extern uintptr_t layeredfsCodeFsFileSizeOriginal
    __attribute__((visibility("hidden")));
extern uintptr_t layeredfsCodeFsFileReleaseOriginal
    __attribute__((visibility("hidden")));
void layeredfsTryPatchCodeFsFile(
    void* file, const LayeredFs::CodeFsMountWorkspace* workspace);
uint32_t layeredfsOpenCodeFsPackageFile(
    const LayeredFs::CodeFsMountWorkspace* workspace, uint32_t member,
    LayeredFs::CodeFsFileOutput* output);
}

namespace LayeredFs {
namespace {

/// FS's path-not-found result (module 2, description 1).
constexpr uint32_t PathNotFound = 0x202;

bool sameName(const char* first, const char* second) {
    if (!first || !second) return false;
    for (size_t index = 0; index < CodeFsNameCapacity; index++) {
        if (first[index] != second[index]) return false;
        if (first[index] == '\0') return true;
    }
    return false;
}

bool existedNatively(const CodeFsMountWorkspace& workspace,
                     const char* name) {
    for (size_t index = 0; index < workspace.native_count; index++) {
        if (sameName(workspace.native_files[index].name, name)) return true;
    }
    return false;
}

/// True when path names a native root file that the view leaves out: one
/// that a stub hides or the package replaces. Loader must find it absent.
bool hiddenNatively(const CodeFsMountWorkspace& workspace, const char* path,
                    const CodeFsViewEntry* entry) {
    const char* name = codeFsRootName(path);
    return !entry && name && existedNatively(workspace, name);
}

/// The SD path of kaiHEN's attach module, into the slot's open path.
bool makeModuleFilePath(CodeFsBinding* slot) {
    const char* const path = slot->workspace.module_path;
    size_t length = 0;
    for (; path[length]; length++) slot->open_path[length] = path[length];
    slot->open_path[length] = '\0';
    return length != 0;
}

bool makeLooseFilePath(CodeFsBinding* slot, const char* name) {
    // An R launch of a Switch 1 game serves nx-hbloader as its rtld.
    const char* const rtld = slot->workspace.rtld_path;
    if (rtld[0] && sameName(name, "rtld")) {
        size_t length = 0;
        for (; rtld[length]; length++) slot->open_path[length] = rtld[length];
        slot->open_path[length] = '\0';
        return true;
    }
    size_t used = 0;
    for (; used < CodeFsModPathCapacity - 1 &&
           slot->workspace.loose_path[used]; used++) {
        slot->open_path[used] = slot->workspace.loose_path[used];
    }
    if (!used || used == CodeFsModPathCapacity - 1) return false;
    slot->open_path[used++] = '/';
    for (size_t index = 0; index < CodeFsNameCapacity; index++) {
        const char ch = name[index];
        slot->open_path[used++] = ch;
        if (ch == '\0') return true;
    }
    return false;
}

/// The FS methods mount preparation calls. Open bypasses the OpenFile hook;
/// Read, GetSize and Release are FS's own entries, so a virtual file stays
/// virtual for them.
CodeFsFileMethods fileMethods() {
    return {
        reinterpret_cast<decltype(CodeFsFileMethods::open)>(
            layeredfsCodeFsOpenFileOriginal),
        reinterpret_cast<decltype(CodeFsFileMethods::read)>(
            layeredfsFsFileRead),
        reinterpret_cast<decltype(CodeFsFileMethods::get_size)>(
            layeredfsFsFileSize),
        reinterpret_cast<decltype(CodeFsFileMethods::release)>(
            layeredfsFsFileRelease),
    };
}

CodeFsDirectoryMethods directoryMethods() {
    return {
        reinterpret_cast<decltype(CodeFsDirectoryMethods::open)>(
            layeredfsCodeFsOpenDirectoryOriginal),
        reinterpret_cast<decltype(CodeFsDirectoryMethods::read)>(
            layeredfsCodeFsDirectoryReadOriginal),
        reinterpret_cast<decltype(CodeFsDirectoryMethods::release)>(
            layeredfsFsDirectoryRelease),
    };
}

} // namespace
} // namespace LayeredFs

extern "C" void layeredfsObserveCodeFsMount(
    uint32_t result, LayeredFs::CodeFsFileOutput* output,
    uint64_t requested_program_id) {
    using namespace LayeredFs;
    if (!layeredfsCodeFsBindings) return;
    if (result || !output || !output->value || !*output->value ||
        !layeredfsSdFilesystem ||
        !layeredfsFsFileRead || !layeredfsCodeFsOpenFileOriginal ||
        !isApplicationProgramId(requested_program_id)) return;

    // The native mount returns the wrapper base through the output slot.
    // Its filesystem interface is at +8, like the qualified SD wrapper.
    auto* filesystem = static_cast<uint8_t*>(*output->value) + 8;
    if (isCodeFsPackageDonor(layeredfsCodeFsBindings, filesystem)) return;
    CodeFsBinding* slot = claimCodeFsBinding(layeredfsCodeFsBindings,
                                            filesystem);
    if (!slot) return;

    const uint64_t published_homebrew =
        __atomic_load_n(&layeredfsCodeFsBindings->homebrew_program_id,
                        __ATOMIC_ACQUIRE);
    const bool homebrew = decodeHomebrewProgram(published_homebrew) ==
                          requested_program_id;
    const CodeFsMountResult prepared = homebrew
        ? prepareCodeFsHomebrewMount(filesystem, layeredfsSdFilesystem,
                                     requested_program_id, fileMethods(),
                                     directoryMethods(), &slot->workspace,
                                     homebrewUsesKaihen(published_homebrew))
        : prepareCodeFsMount(filesystem, layeredfsSdFilesystem,
                             requested_program_id, fileMethods(),
                             directoryMethods(), &slot->workspace,
                             codeFsAttachesModule(layeredfsCodeFsBindings,
                                                  requested_program_id));
    publishCodeFsBinding(slot,
        prepared.status == CodeFsMountStatus::Ready &&
        slot->workspace.program_id == requested_program_id);
}

extern "C" uint32_t layeredfsOpenCodeFsFile(
    void* filesystem, LayeredFs::CodeFsFileOutput* output,
    const char* path, uint32_t mode) {
    using namespace LayeredFs;
    const CodeFsFileMethods methods = fileMethods();
    if (!methods.open) return 0x401;
    if (!layeredfsCodeFsBindings || !layeredfsSdFilesystem || !path ||
        mode != 1) return methods.open(filesystem, output, path, mode);

    CodeFsBindingLease lease = {};
    if (lookupCodeFsBinding(layeredfsCodeFsBindings, filesystem, &lease) !=
        CodeFsBindingLookup::Ready) {
        return methods.open(filesystem, output, path, mode);
    }

    CodeFsBinding* slot = lease.slot;
    const CodeFsViewEntry* entry = findCodeFsViewEntry(
        lease.workspace->view, lease.workspace->view_count, path);
    if (hiddenNatively(*lease.workspace, path, entry)) {
        releaseCodeFsBinding(&lease);
        return PathNotFound;
    }
    // A package member has no native file to fall back to.
    if (entry && entry->source == CodeFsSource::Package) {
        const uint32_t opened = layeredfsOpenCodeFsPackageFile(
            lease.workspace, entry->source_index, output);
        releaseCodeFsBinding(&lease);
        return opened;
    }
    uint32_t result = 0;
    uint32_t unlocked = 0;
    bool selected = false;
    const bool from_sd = entry && (entry->source == CodeFsSource::Loose ||
                                   entry->source == CodeFsSource::Module);
    if (from_sd &&
        __atomic_compare_exchange_n(&slot->open_lock, &unlocked, 1,
                                    false, __ATOMIC_ACQUIRE,
                                    __ATOMIC_RELAXED)) {
        // A renumbered module keeps its own name on the SD card.
        const bool path_ready = entry->source == CodeFsSource::Module
            ? makeModuleFilePath(slot)
            : makeLooseFilePath(slot, lease.workspace->loose_specs[entry->source_index].name);
        if (path_ready) {
            void* replacement = nullptr;
            CodeFsFileOutput replacement_output = {&replacement};
            result = methods.open(layeredfsSdFilesystem,
                                  &replacement_output, slot->open_path, mode);
            if (!result && replacement && output && output->value) {
                *output->value = replacement;
                selected = true;
            } else if (replacement) {
                methods.release(replacement);
            }
        }
        __atomic_store_n(&slot->open_lock, 0, __ATOMIC_RELEASE);
    }
    if (selected) {
        releaseCodeFsBinding(&lease);
        return 0;
    }
    result = methods.open(filesystem, output, path, mode);
    if (!result && output && output->value && *output->value)
        layeredfsTryPatchCodeFsFile(*output->value, lease.workspace);
    releaseCodeFsBinding(&lease);
    return result;
}

extern "C" uint32_t layeredfsGetCodeFsEntryType(
    void* filesystem, uint32_t* type, const char* path) {
    using namespace LayeredFs;
    const auto original = reinterpret_cast<uint32_t (*)(void*, uint32_t*,
                                                        const char*)>(
        layeredfsCodeFsGetTypeOriginal);
    if (!original) return 0x401;
    if (!type || !path || !layeredfsCodeFsBindings)
        return original(filesystem, type, path);

    CodeFsBindingLease lease = {};
    if (lookupCodeFsBinding(layeredfsCodeFsBindings, filesystem, &lease) !=
        CodeFsBindingLookup::Ready) {
        return original(filesystem, type, path);
    }

    const CodeFsViewEntry* entry = findCodeFsViewEntry(
        lease.workspace->view, lease.workspace->view_count, path);
    const bool added_file = entry && entry->source != CodeFsSource::Native &&
        !existedNatively(*lease.workspace, entry->name);
    const bool hidden = hiddenNatively(*lease.workspace, path, entry);
    releaseCodeFsBinding(&lease);
    if (hidden) return PathNotFound;
    if (added_file) {
        // The native GetEntryType publishes a full u32, not a byte.
        *type = 1; // FsDirEntryType_File.
        return 0;
    }
    return original(filesystem, type, path);
}

extern "C" uint32_t layeredfsOpenCodeFsDirectory(
    void* filesystem, LayeredFs::CodeFsDirectoryOutput* output,
    const char* path, uint32_t mode) {
    using namespace LayeredFs;
    const auto original = reinterpret_cast<decltype(CodeFsDirectoryMethods::open)>(
        layeredfsCodeFsOpenDirectoryOriginal);
    if (!original) return 0x401;
    const uint32_t result = original(filesystem, output, path, mode);
    if (result || !layeredfsCodeFsBindings || !output || !output->value ||
        !*output->value || !sameName(path, "/") || !(mode & 2))
        return result;

    CodeFsBindingLease lease = {};
    if (lookupCodeFsBinding(layeredfsCodeFsBindings, filesystem, &lease) ==
        CodeFsBindingLookup::Ready) {
        // The native OpenDirectory retains the parent filesystem in the
        // directory wrapper, so the view remains alive until final release.
        claimCodeFsDirectory(layeredfsCodeFsBindings, *output->value,
                             filesystem, mode);
        releaseCodeFsBinding(&lease);
    }
    return result;
}

extern "C" uint32_t layeredfsReadCodeFsDirectory(
    void* directory, uint64_t* count,
    const LayeredFs::CodeFsDirectoryBuffer* buffer) {
    using namespace LayeredFs;
    const auto original = reinterpret_cast<decltype(CodeFsDirectoryMethods::read)>(
        layeredfsCodeFsDirectoryReadOriginal);
    if (!original) return 0x401;

    CodeFsDirectoryLease directory_lease = {};
    if (!lookupCodeFsDirectory(layeredfsCodeFsBindings, directory,
                               &directory_lease))
        return original(directory, count, buffer);

    CodeFsBindingLease filesystem_lease = {};
    if (lookupCodeFsBinding(layeredfsCodeFsBindings,
                            directory_lease.filesystem,
                            &filesystem_lease) != CodeFsBindingLookup::Ready) {
        releaseCodeFsDirectory(&directory_lease);
        return original(directory, count, buffer);
    }
    const CodeFsMountWorkspace& workspace = *filesystem_lease.workspace;
    const uint32_t result = readCodeFsDirectoryView(
        workspace.view, workspace.view_count,
        &directory_lease.slot->cursor, directory_lease.mode, count, buffer);
    releaseCodeFsBinding(&filesystem_lease);
    releaseCodeFsDirectory(&directory_lease);
    return result;
}

extern "C" uint32_t layeredfsCountCodeFsDirectory(void* directory,
                                                    uint64_t* count) {
    using namespace LayeredFs;
    const auto original = reinterpret_cast<uint32_t (*)(void*, uint64_t*)>(
        layeredfsCodeFsDirectoryCountOriginal);
    if (!original) return 0x401;
    CodeFsDirectoryLease directory_lease = {};
    if (!lookupCodeFsDirectory(layeredfsCodeFsBindings, directory,
                               &directory_lease))
        return original(directory, count);

    CodeFsBindingLease filesystem_lease = {};
    if (lookupCodeFsBinding(layeredfsCodeFsBindings,
                            directory_lease.filesystem,
                            &filesystem_lease) != CodeFsBindingLookup::Ready) {
        releaseCodeFsDirectory(&directory_lease);
        return original(directory, count);
    }
    const uint32_t result = countCodeFsDirectoryView(
        filesystem_lease.workspace->view_count, directory_lease.mode, count);
    releaseCodeFsBinding(&filesystem_lease);
    releaseCodeFsDirectory(&directory_lease);
    return result;
}

extern "C" void layeredfsRetireCodeFsDirectory(void* directory) {
    if (layeredfsCodeFsBindings && directory)
        LayeredFs::retireCodeFsDirectory(layeredfsCodeFsBindings, directory);
}

extern "C" void layeredfsRetireCodeFsMount(void* object) {
    if (!object || !layeredfsCodeFsBindings) return;
    // The native release decremented the wrapper reference from one to zero
    // before reaching this branch. The interface is still intact until the
    // displaced load resumes the native destructor.
    LayeredFs::retireCodeFsBinding(
        layeredfsCodeFsBindings, static_cast<uint8_t*>(object) + 8);
}
