// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include "codefs_mount.hpp"

namespace LayeredFs {

constexpr size_t CodeFsBindingCapacity = 4;
constexpr size_t CodeFsDirectoryCapacity = 8;
constexpr size_t CodeFsFileCapacity = 16;
// Application IDs use a 01/04 high byte. Keep the frontend choice in the
// existing one-word publication so FS never observes a mismatched ID/path.
constexpr uint64_t HomebrewKaihenBit = uint64_t{1} << 63;
inline uint64_t encodeHomebrewProgram(uint64_t program_id, bool kaihen) {
    return program_id | (kaihen ? HomebrewKaihenBit : 0);
}
inline uint64_t decodeHomebrewProgram(uint64_t value) {
    return value & ~HomebrewKaihenBit;
}
inline bool homebrewUsesKaihen(uint64_t value) {
    return (value & HomebrewKaihenBit) != 0;
}
/// The most games whose own setting overrides [modules] attach.
constexpr size_t CodeFsModuleOverrideCapacity = 64;

/// A game whose own section of kaiHEN's configuration sets attach.
struct CodeFsModuleOverride {
    uint64_t program_id;
    uint32_t attach;
    uint32_t reserved;
};

/// [modules] attach of kaiHEN's configuration: whether a Switch 2 game's
/// view gets kaiHEN's attach module, and the games that override it.
struct CodeFsModuleSettings {
    uint32_t attach;
    uint32_t override_count;
    CodeFsModuleOverride overrides[CodeFsModuleOverrideCapacity];
};

enum class CodeFsBindingState : uint32_t {
    Empty,
    Building,
    Ready,
    NativeOnly,
    Retiring,
};

struct CodeFsBinding {
    void* filesystem;
    uint32_t state;
    uint32_t readers;
    uint32_t open_lock;
    char open_path[CodeFsModPathCapacity + CodeFsNameCapacity + 2];
    CodeFsMountWorkspace workspace;
};

enum class CodeFsDirectoryState : uint32_t {
    Empty,
    Ready,
    Retiring,
};

struct CodeFsDirectoryBinding {
    void* directory;
    void* filesystem;
    uint32_t state;
    uint32_t readers;
    uint32_t cursor;
    uint32_t mode;
};

enum class CodeFsFileState : uint32_t {
    Empty,
    Building,
    Ready,
    Retiring,
    Cleaning,
};

/// What a virtual file does in place of the native file it is bound to: an
/// NSO with IPS patches applied, or a member of an ExeFS package.
struct CodeFsVirtualFileOps {
    uint32_t (*read)(void* view, uint64_t* out_count, int64_t offset,
                     const CodeFsFileBuffer* buffer, int64_t size,
                     uint32_t option);
    uint32_t (*get_size)(void* view, int64_t* out_size);
    void (*destroy)(void* view);
};

struct CodeFsFileBinding {
    void* file;
    void* view;
    CodeFsVirtualFileOps ops;
    uint32_t state;
    uint32_t readers;
    uint32_t external_released;
};

// FS-owned writable memory, separate from the mapped RX resident. An object
// may be prepared by one worker while other workers forward it natively.
struct CodeFsBindingTable {
    uint32_t claim_lock;
    uint32_t directory_claim_lock;
    uint32_t file_claim_lock;
    // HEN publishes its package donor object's base address before swapping
    // it into Loader's CodeFS row. FS methods receive its +8 interface.
    uint64_t excluded_donor_object;
    // HEN sets this to a Switch 1 game's program ID before it releases
    // Loader for an R launch of that game, and clears it once the game's
    // process exists. That game's code mounts serve nx-hbloader as its rtld
    // (prepareCodeFsHomebrewMount).
    uint64_t homebrew_program_id;
    // HEN writes these before it turns forwarding on, and does not change
    // them while the table is in use.
    CodeFsModuleSettings modules;
    CodeFsBinding slots[CodeFsBindingCapacity];
    CodeFsDirectoryBinding directories[CodeFsDirectoryCapacity];
    CodeFsFileBinding files[CodeFsFileCapacity];
};

enum class CodeFsBindingLookup {
    Missing,
    Building,
    NativeOnly,
    Ready,
};

struct CodeFsBindingLease {
    CodeFsBinding* slot;
    const CodeFsMountWorkspace* workspace;
};

/// Claims one empty slot without waiting. Null means another worker owns
/// this object, the table is full, or the brief claim lock was contended.
CodeFsBinding* claimCodeFsBinding(CodeFsBindingTable* table,
                                  void* filesystem);

/// Publishes a fully prepared view or a native-only decision.
bool publishCodeFsBinding(CodeFsBinding* slot, bool ready);

/// A ready lookup owns a reader lease until releaseCodeFsBinding is called.
/// Building and native-only lookups never wait for the other worker.
CodeFsBindingLookup lookupCodeFsBinding(CodeFsBindingTable* table,
                                        void* filesystem,
                                        CodeFsBindingLease* lease);

void releaseCodeFsBinding(CodeFsBindingLease* lease);

/// Called before the FS object's final release. No slot is reused until all
/// readers that entered before retirement have left.
bool retireCodeFsBinding(CodeFsBindingTable* table, void* filesystem);

/// Whether a game's view gets kaiHEN's attach module: the game's override,
/// or else the default.
bool codeFsAttachesModule(const CodeFsBindingTable* table, uint64_t program_id);

/// Reject HEN's package donor even though its signed main.npdm carries a
/// normal game ID. This is an additional guard, not proof of native origin.
bool isCodeFsPackageDonor(const CodeFsBindingTable* table,
                          const void* filesystem_interface);

struct CodeFsDirectoryLease {
    CodeFsDirectoryBinding* slot;
    void* filesystem;
    uint32_t mode;
};

/// Record a native directory whose filesystem already has a ready view.
/// The native directory retains its parent filesystem until final release.
bool claimCodeFsDirectory(CodeFsBindingTable* table, void* directory,
                          void* filesystem, uint32_t mode);

bool lookupCodeFsDirectory(CodeFsBindingTable* table, void* directory,
                           CodeFsDirectoryLease* lease);

void releaseCodeFsDirectory(CodeFsDirectoryLease* lease);

/// Called from the directory's final release, after the native count
/// reaches zero and before that directory releases its parent filesystem.
bool retireCodeFsDirectory(CodeFsBindingTable* table, void* directory);

// A binding keeps one native reference to the file after its client closes.
// The last reader releases that reference and the prepared view without
// blocking the final external Release call.
CodeFsFileBinding* claimCodeFsFile(CodeFsBindingTable* table, void* file,
                                   void* view,
                                   const CodeFsVirtualFileOps& ops);
bool publishCodeFsFile(CodeFsFileBinding* slot);

struct CodeFsFileLease {
    CodeFsFileBinding* slot;
    void* view;
};

bool lookupCodeFsFile(CodeFsBindingTable* table, void* file,
                      CodeFsFileLease* lease);
void releaseCodeFsFileLease(CodeFsFileLease* lease);
CodeFsFileBinding* findCodeFsFile(CodeFsBindingTable* table, void* file);
bool beginCodeFsFileRetirement(CodeFsFileBinding* slot, void* file);
void finishCodeFsFileRetirement(CodeFsFileBinding* slot);

} // namespace LayeredFs
