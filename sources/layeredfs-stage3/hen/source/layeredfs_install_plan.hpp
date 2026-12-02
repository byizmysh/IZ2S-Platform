// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include <optional>
#include <switch.h>
#include "../../layeredfs/fs_image.hpp"
#include "../../layeredfs/tail_image.hpp"
#include "../../layeredfs/stage_tail.hpp"
#include "../../layeredfs/install_hooks.hpp"
#include "../../layeredfs/resident_image.hpp"
#include "../../layeredfs/codefs_hooks.hpp"
#include "../../layeredfs/fs_sd_capture.hpp"
#include "../../layeredfs/romfs_image.hpp"
#include "layeredfs_trigger.hpp"
#include "layeredfs_service_catalog.hpp"

struct LayeredFsInstallPlan {
    LayeredFs::QualifiedFsImage image;
    LayeredFs::TailAddresses tail;
    u64 heap_source;
    u64 executable_destination;
    u64 probe_control;
    u64 expected_heap_size;
    u64 codefs_binding_table;
    u64 romfs_binding_table;
    u64 sd_interface;
    u8 tail_bytes[LayeredFs::TailImageSize];
};

struct LayeredFsSnapshot;

enum class LayeredFsPrepareStep : u32 {
    None,
    QualifyImage,
    SelectRomFs,
    ReadRomFsIdentity,
    ChooseCodeDestination,
    BuildTail,
    CaptureSdFilesystem,
    ReadResidentImages,
    OpenSdFilesystem = 61,
    CloneSdFilesystem,
    ConvertSdClone,
    ReadSdDomainRow,
    ConfirmSdLease,
};

/// Prepares the known-working FS heap bootstrap without modifying FS.
/// The NCM, FS root and RO sessions are borrowed and must outlive pulse().
///
/// The class has two halves. layeredfs_install_plan.cpp installs the FS
/// resident: prepare() through activateForwarding(), restoreNativeEntries()
/// and pulse(). layeredfs_views.cpp manages the views that the resident
/// serves: scanning loose files, the metadata cache, and publishing and
/// retiring views. layeredfs_heap_layout.hpp describes the FS heap region
/// that both halves use.
class LayeredFsInstallation {
  public:
    ~LayeredFsInstallation();

    // Installing the FS resident (layeredfs_install_plan.cpp)
    Result prepare(Service* ro, Handle fs_process, Handle fs_root,
                   Handle ncm_session, u64 domain_table);
    /// Installs the temporary heap bootstrap. A failed entry restoration
    /// leaves staging reserved; callers must not retry or proceed to a game.
    Result installTail();
    /// Called after the first successful pulse grows FS's heap. Writes the
    /// immutable image and mutable tables, then publishes the ready marker.
    Result stageMapped(Handle storage, s64 pointer_offset, s64 data_offset);
    /// Called after the second pulse cleans the staged code pages.
    Result mapResident(Handle storage, s64 pointer_offset, s64 data_offset);
    /// Called after the third pulse executes the mapped self-test in FS.
    Result verifyMapped(Handle storage, s64 pointer_offset, s64 data_offset);
    /// Publishes only forward-to-native RomFS and CodeFS hooks. Loose-file
    /// selection remains disabled until its per-open path is qualified.
    Result activateForwarding();
    /// Restores all entry branches. Staged code and aliases remain in FS
    /// until its process exits because an in-flight worker may use them.
    Result restoreNativeEntries();
    Result pulse();
    const LayeredFsInstallPlan* plan() const;
    bool tailInstalled() const;
    bool mappedStaged() const;
    bool mappedVerified() const;
    bool forwardingActive() const;
    bool memoryChannelSafe() const;
    /// True once a failed publication or retirement stopped new views.
    bool publicationDisabled() const { return publication_disabled_; }
    u64 prepareStep() const;

    // Views (layeredfs_views.cpp)
    LayeredFs::SdTreeScanResult scanLooseFiles(
        u64 program_id, LayeredFsLooseCatalog* catalog);
    /// True when the title has a RomFS image (romfs.bin) on SD, with how it
    /// is stored there: one file, or the parts of a folder. An empty file,
    /// and a folder without a part "00", are not an image.
    bool describeRomfsImage(u64 program_id,
                            LayeredFs::RomfsImageLayout* layout);
    /// Opens a part of the title's RomFS image for reading; part is zero
    /// for an image in one file.
    Result openRomfsImagePart(u64 program_id,
                              const LayeredFs::RomfsImageLayout& layout,
                              size_t part, FsFile* file);
    /// True when the title's folder has the file that makes its RomFS image
    /// replace the game's RomFS (formatLayeredFsRomfsReplacePath).
    bool romfsImageReplaces(u64 program_id);
    /// Writes a view's metadata cache file (LayeredFsMetadataCacheDirectory).
    Result writeMetadataCache(const char* sd_path, const u8* bytes,
                              size_t size);
    /// Deletes an unpublished snapshot and its cache file.
    void discardSnapshot(LayeredFsSnapshot* snapshot);
    u64 nextVersionAddress() const;
    /// The address of one of the built-in resident's entries in FS.
    u64 residentEntry(LayeredFs::ResidentEntry entry) const;
    /// Takes ownership of snapshot, retains its file objects, stages one
    /// immutable view and asks an FS worker to publish it. The base storage
    /// triggers the resident mailbox.
    Result publishLooseSnapshot(Handle storage, s64 pointer_offset,
                                s64 data_offset, FsStorage* base,
                                LayeredFsSnapshot* snapshot);
    /// Withdraws all views after their application has exited. Returns a
    /// transient busy result while an FS storage or hooked read is still live.
    Result retireLooseSnapshots(Handle storage, s64 pointer_offset,
                                s64 data_offset);

  private:
    Result captureSdFilesystem(Handle fs_root, u64 domain_table,
                               Service* ro, Handle fs_process);
    void closeSdFilesystem();
    bool fillResidentSlots(u8* image, u64 root_address) const;

    void deleteCacheFile(const char* sd_path);
    Result requestResidentOperation(Handle storage, s64 pointer_offset,
                                    s64 data_offset, u64 kind,
                                    const LayeredFs::ResidentContext* desired);

    std::optional<LayeredFsTrigger> trigger_;
    LayeredFsInstallPlan plan_ = {};
    LayeredFs::StagedTail staged_tail_ = {};
    LayeredFs::InstalledHooks tail_hooks_ = {};
    LayeredFs::MappedHooks mapped_hooks_ = {};
    LayeredFs::OpenHooks open_hooks_ = {};
    LayeredFs::CodeFsHooks codefs_hooks_ = {};
    FsFileSystem sd_ = {};
    /// The tables of the embedded tail and built-in resident images.
    LayeredFs::ResidentImage tail_image_;
    LayeredFs::ResidentImage builtin_image_;
    Service* ro_ = nullptr;
    Handle fs_process_ = INVALID_HANDLE;
    u64 domain_table_ = 0;
    u64 next_version_address_ = 0;
    u64 current_context_address_ = 0;
    LayeredFsSnapshot* versions_ = nullptr;
    bool publication_disabled_ = false;
    bool prepared_ = false;
    bool tail_installed_ = false;
    bool tail_attempted_ = false;
    bool mapped_staged_ = false;
    bool mapped_stage_attempted_ = false;
    bool mapped_ = false;
    bool mapped_verified_ = false;
    bool forwarding_active_ = false;
    bool memory_channel_safe_ = true;
    LayeredFsPrepareStep prepare_step_ = LayeredFsPrepareStep::None;
    LayeredFs::FsImageStep image_step_ = LayeredFs::FsImageStep::ProgramId;
};
