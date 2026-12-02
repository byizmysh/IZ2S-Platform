// SPDX-License-Identifier: GPL-2.0-only
// The view half of LayeredFsInstallation: scanning a title's loose files,
// caching view metadata on SD, and publishing and retiring views in the FS
// resident. layeredfs_install_plan.cpp installs the resident itself.
#include "layeredfs_install_plan.hpp"

#include "layeredfs_heap_channel.hpp"
#include "layeredfs_heap_layout.hpp"
#include "layeredfs_snapshot.hpp"
#include "../../layeredfs/resident_package.hpp"

using namespace LayeredFsHeapLayout;

namespace {

bool alignVersion(u64 value, u64* aligned) {
    if (value > UINT64_MAX - 0xfff) return false;
    *aligned = (value + 0xfff) & ~u64(0xfff);
    return true;
}

/// Formats the SD path of a part of the title's RomFS image: the image's
/// file, or the part's file in the image's folder.
bool formatRomfsImagePartPath(
    u64 program_id, bool in_parts, size_t part,
    char (&path)[LayeredFs::SdTreePathCapacity]) {
    if (!formatLayeredFsRomfsImagePath(program_id, path)) return false;
    if (!in_parts) return part == 0;
    char name[LayeredFs::RomfsImagePartNameSize] = {};
    const size_t length = __builtin_strlen(path);
    if (!LayeredFs::formatRomfsImagePartName(part, name) ||
        length + sizeof(name) > sizeof(path))
        return false;
    __builtin_memcpy(path + length, name, sizeof(name));
    return true;
}

u64 nextPublicationRequest(u64 completed) {
    const u64 sequence =
        (completed & LayeredFs::ResidentRequestSequenceMask) + 1;
    return sequence <= LayeredFs::ResidentRequestSequenceMask
        ? sequence | LayeredFs::ResidentRequestPublish : 0;
}

Result stageVersionBytes(LayeredFsHeapChannel& writer,
                         u64 address, const u8* bytes, size_t size) {
    u8 observed[0x1000] = {};
    for (size_t offset = 0; offset < size; offset += sizeof(observed)) {
        const size_t count = size - offset < sizeof(observed)
            ? size - offset : sizeof(observed);
        Result result = writer.write(address + offset,
                                     bytes + offset, count);
        if (R_SUCCEEDED(result))
            result = writer.read(address + offset, observed, count);
        if (R_FAILED(result)) return result;
        if (__builtin_memcmp(bytes + offset, observed, count))
            return InvalidState;
    }
    return 0;
}

} // namespace

LayeredFs::SdTreeScanResult LayeredFsInstallation::scanLooseFiles(
    u64 program_id, LayeredFsLooseCatalog* catalog) {
    if (!forwarding_active_ || !serviceIsActive(&sd_.s))
        return {LayeredFs::SdTreeScanStatus::InvalidInput, 0, 0, 0};
    return scanLayeredFsLooseFiles(&sd_, program_id, catalog);
}

bool LayeredFsInstallation::describeRomfsImage(
    u64 program_id, LayeredFs::RomfsImageLayout* layout) {
    char path[LayeredFs::SdTreePathCapacity] = {};
    FsDirEntryType type = FsDirEntryType_Dir;
    if (!layout || !forwarding_active_ || !serviceIsActive(&sd_.s) ||
        !formatLayeredFsRomfsImagePath(program_id, path) ||
        R_FAILED(fsFsGetEntryType(&sd_, path, &type)))
        return false;

    *layout = {};
    const bool in_parts = type == FsDirEntryType_Dir;
    // A folder's parts end at the first name that is not there.
    const size_t limit = in_parts ? LayeredFs::MaxRomfsImageParts : 1;
    for (size_t part = 0; part < limit; part++) {
        FsFile file = {};
        if (!formatRomfsImagePartPath(program_id, in_parts, part, path) ||
            R_FAILED(fsFsOpenFile(&sd_, path, FsOpenMode_Read, &file)))
            break;
        s64 size = 0;
        const Result result = fsFileGetSize(&file, &size);
        fsFileClose(&file);
        if (R_FAILED(result) || size <= 0) return false;
        const bool added = in_parts
            ? LayeredFs::addRomfsImagePart(layout, static_cast<u64>(size))
            : LayeredFs::setRomfsImageFile(layout, static_cast<u64>(size));
        if (!added) return false;
    }
    return layout->size != 0;
}

Result LayeredFsInstallation::openRomfsImagePart(
    u64 program_id, const LayeredFs::RomfsImageLayout& layout, size_t part,
    FsFile* file) {
    char path[LayeredFs::SdTreePathCapacity] = {};
    const bool in_parts = layout.part_count != 0;
    if (!forwarding_active_ || !serviceIsActive(&sd_.s) || !file ||
        part >= (in_parts ? layout.part_count : 1) ||
        !formatRomfsImagePartPath(program_id, in_parts, part, path))
        return InvalidState;
    return fsFsOpenFile(&sd_, path, FsOpenMode_Read, file);
}

bool LayeredFsInstallation::romfsImageReplaces(u64 program_id) {
    char path[LayeredFs::SdTreePathCapacity] = {};
    FsDirEntryType type = FsDirEntryType_Dir;
    return forwarding_active_ && serviceIsActive(&sd_.s) &&
           formatLayeredFsRomfsReplacePath(program_id, path) &&
           R_SUCCEEDED(fsFsGetEntryType(&sd_, path, &type)) &&
           type == FsDirEntryType_File;
}

Result LayeredFsInstallation::writeMetadataCache(const char* sd_path,
                                                 const u8* bytes,
                                                 size_t size) {
    if (!serviceIsActive(&sd_.s) || !sd_path || !bytes || !size)
        return InvalidState;
    // The directory exists after the first view; an error here is reported
    // by the file creation below.
    fsFsCreateDirectory(&sd_, LayeredFsMetadataCacheDirectory);
    fsFsDeleteFile(&sd_, sd_path);
    Result result = fsFsCreateFile(&sd_, sd_path, static_cast<s64>(size), 0);
    if (R_FAILED(result)) return result;

    FsFile file = {};
    result = fsFsOpenFile(&sd_, sd_path, FsOpenMode_Write, &file);
    if (R_FAILED(result)) {
        fsFsDeleteFile(&sd_, sd_path);
        return result;
    }
    result = fsFileWrite(&file, 0, bytes, size, FsWriteOption_Flush);
    fsFileClose(&file);
    if (R_FAILED(result)) fsFsDeleteFile(&sd_, sd_path);
    return result;
}

void LayeredFsInstallation::deleteCacheFile(const char* sd_path) {
    if (sd_path && sd_path[0] && serviceIsActive(&sd_.s))
        fsFsDeleteFile(&sd_, sd_path);
}

void LayeredFsInstallation::discardSnapshot(LayeredFsSnapshot* snapshot) {
    if (!snapshot) return;
    deleteCacheFile(snapshot->cache_path);
    delete snapshot;
}

u64 LayeredFsInstallation::nextVersionAddress() const {
    return forwarding_active_ && !publication_disabled_
        ? next_version_address_ : 0;
}

Result LayeredFsInstallation::publishLooseSnapshot(
    Handle storage, s64 pointer_offset, s64 data_offset,
    FsStorage* base, LayeredFsSnapshot* snapshot) {
    if (!snapshot) return InvalidState;
    if (!forwarding_active_ || publication_disabled_ ||
        !serviceIsActive(&base->s) || storage == INVALID_HANDLE ||
        snapshot->remote_address != next_version_address_ ||
        !snapshot->bytes || !snapshot->byte_count) {
        discardSnapshot(snapshot);
        return InvalidState;
    }

    LayeredFs::MountedView mounts[LayeredFs::MaxMountedViews] = {};
    size_t mount_count = 0;
    mounts[mount_count++] = snapshot->mount;
    for (const LayeredFsSnapshot* old = versions_; old; old = old->next) {
        bool already_selected = false;
        for (size_t index = 0; index < mount_count; index++) {
            if (mounts[index].program_id == old->program_id)
                already_selected = true;
        }
        if (already_selected) continue;
        if (mount_count == LayeredFs::MaxMountedViews) {
            discardSnapshot(snapshot);
            return InvalidState;
        }
        mounts[mount_count++] = old->mount;
    }

    const size_t table_size = LayeredFs::overlayTableSize(mount_count);
    u64 table_address = 0;
    u64 next_address = 0;
    const u64 region_end = plan_.heap_source + HeapExpansion;
    if (!table_size ||
        snapshot->remote_address > region_end ||
        snapshot->byte_count > region_end - snapshot->remote_address ||
        !alignVersion(snapshot->remote_address + snapshot->byte_count,
                      &table_address) ||
        table_address > region_end ||
        table_size > region_end - table_address ||
        !alignVersion(table_address + table_size, &next_address) ||
        next_address > region_end) {
        discardSnapshot(snapshot);
        return InvalidState;
    }

    auto* table = static_cast<u8*>(__builtin_malloc(table_size));
    if (!table) {
        discardSnapshot(snapshot);
        return MAKERESULT(Module_Libnx, LibnxError_OutOfMemory);
    }
    const u64 text_base = plan_.image.text_base;
    const LayeredFs::FsPlan& fs = *plan_.image.plan;
    bool built = LayeredFs::buildOverlayTable(
        table, table_size, table_address,
        text_base + fs.callable_original_read.entry,
        text_base + fs.callable_original_size.entry,
        mounts, mount_count);
    if (built) {
        const auto bindings = reinterpret_cast<LayeredFs::StorageBindingTable*>(
            static_cast<uintptr_t>(plan_.heap_source + StorageBindingsOffset));
        const auto romfs_mounts =
            reinterpret_cast<LayeredFs::RomfsMountBindingTable*>(
                static_cast<uintptr_t>(plan_.romfs_binding_table));
        __builtin_memcpy(
            table + offsetof(LayeredFs::ResidentContext, bindings),
            &bindings, sizeof(bindings));
        __builtin_memcpy(
            table + offsetof(LayeredFs::ResidentContext, romfs_mounts),
            &romfs_mounts, sizeof(romfs_mounts));
    }
    if (!built) {
        __builtin_free(table);
        discardSnapshot(snapshot);
        return InvalidState;
    }

    Result result = 0;
    // Reserve the entire span before any write. Partial writes can never be
    // reused because another FS worker may observe a later request.
    next_version_address_ = next_address;
    LayeredFsHeapChannel writer(storage, pointer_offset, data_offset);
    result = writer.begin();
    const bool writer_started = R_SUCCEEDED(result);
    const u64 root_address = plan_.heap_source + DataOffset +
                             VersionRootOffset;
    LayeredFs::ResidentRoot before = {};
    if (R_SUCCEEDED(result))
        result = writer.read(root_address, &before, sizeof(before));
    if (R_SUCCEEDED(result) &&
        (before.request != before.completed || before.processing ||
         reinterpret_cast<u64>(before.active) !=
             current_context_address_))
        result = InvalidState;
    if (R_SUCCEEDED(result))
        result = stageVersionBytes(writer, snapshot->remote_address,
                                   snapshot->bytes, snapshot->byte_count);
    if (R_SUCCEEDED(result))
        result = stageVersionBytes(writer, table_address, table, table_size);
    __builtin_free(table);

    struct PublicationTargets {
        const LayeredFs::ResidentContext* expected;
        const LayeredFs::ResidentContext* desired;
    };
    const PublicationTargets targets = {
        before.active,
        reinterpret_cast<const LayeredFs::ResidentContext*>(
            static_cast<uintptr_t>(table_address)),
    };
    if (R_SUCCEEDED(result)) {
        result = writer.write(
            root_address + offsetof(LayeredFs::ResidentRoot, expected),
            &targets, sizeof(targets));
    }
    PublicationTargets observed_targets = {};
    if (R_SUCCEEDED(result)) {
        result = writer.read(
            root_address + offsetof(LayeredFs::ResidentRoot, expected),
            &observed_targets, sizeof(observed_targets));
        if (R_SUCCEEDED(result) &&
            __builtin_memcmp(&targets, &observed_targets, sizeof(targets)))
            result = InvalidState;
    }

    const u64 request = nextPublicationRequest(before.completed);
    bool request_may_be_visible = false;
    if (R_SUCCEEDED(result) && request) {
        request_may_be_visible = true;
        result = writer.write(
            root_address + offsetof(LayeredFs::ResidentRoot, request),
            &request, sizeof(request));
    } else if (R_SUCCEEDED(result)) {
        result = InvalidState;
    }
    const Result restore = writer_started ? writer.restore() : 0;
    if (R_FAILED(restore)) {
        memory_channel_safe_ = false;
        if (R_SUCCEEDED(result)) result = restore;
    }

    if (!request_may_be_visible) {
        discardSnapshot(snapshot);
        return result;
    }

    s64 ignored_size = 0;
    const Result trigger_result = fsStorageGetSize(base, &ignored_size);
    LayeredFsHeapChannel observer(storage, pointer_offset, data_offset);
    Result observation = observer.begin();
    const bool observer_started = R_SUCCEEDED(observation);
    LayeredFs::ResidentRoot after = {};
    if (R_SUCCEEDED(observation))
        observation = observer.read(root_address, &after, sizeof(after));
    const Result observer_restore = observer_started ? observer.restore() : 0;
    if (R_FAILED(observer_restore)) {
        memory_channel_safe_ = false;
        if (R_SUCCEEDED(observation)) observation = observer_restore;
    }

    // A request can finish after its triggering call failed. Keep all file
    // references on uncertainty; a later reader may still use this view.
    if (R_FAILED(result) || R_FAILED(observation) ||
        after.completed != request || after.result ||
        after.active != targets.desired) {
        publication_disabled_ = true;
        snapshot->next = versions_;
        versions_ = snapshot;
        return R_FAILED(result) ? result :
            R_FAILED(observation) ? observation :
            R_FAILED(trigger_result) ? trigger_result : InvalidState;
    }
    current_context_address_ = table_address;
    snapshot->next = versions_;
    versions_ = snapshot;
    __builtin_free(snapshot->bytes);
    snapshot->bytes = nullptr;
    snapshot->byte_count = 0;
    return 0;
}

Result LayeredFsInstallation::requestResidentOperation(
    Handle storage, s64 pointer_offset, s64 data_offset, u64 kind,
    const LayeredFs::ResidentContext* desired) {
    if (!trigger_ || storage == INVALID_HANDLE || !forwarding_active_ ||
        (kind != LayeredFs::ResidentRequestFreeze &&
         kind != LayeredFs::ResidentRequestQuiesce &&
         kind != LayeredFs::ResidentRequestPublish &&
         kind != LayeredFs::ResidentRequestThaw))
        return InvalidState;

    const u64 root_address = plan_.heap_source + DataOffset +
                             VersionRootOffset;
    LayeredFsHeapChannel writer(storage, pointer_offset, data_offset);
    Result result = writer.begin();
    if (R_FAILED(result)) return result;

    LayeredFs::ResidentRoot before = {};
    result = writer.read(root_address, &before, sizeof(before));
    if (R_SUCCEEDED(result) &&
        (before.request != before.completed || before.processing ||
         reinterpret_cast<u64>(before.active) != current_context_address_))
        result = InvalidState;

    if (R_SUCCEEDED(result) && kind == LayeredFs::ResidentRequestPublish) {
        if (!desired) {
            result = InvalidState;
        } else {
            const u64 targets[] = {
                reinterpret_cast<u64>(before.active),
                reinterpret_cast<u64>(desired),
            };
            result = writer.write(
                root_address + offsetof(LayeredFs::ResidentRoot, expected),
                targets, sizeof(targets));
        }
    }

    const u64 sequence =
        (before.completed & LayeredFs::ResidentRequestSequenceMask) + 1;
    const u64 request = sequence <= LayeredFs::ResidentRequestSequenceMask
        ? sequence | kind : 0;
    bool submitted = false;
    if (R_SUCCEEDED(result) && request) {
        submitted = true;
        result = writer.write(
            root_address + offsetof(LayeredFs::ResidentRoot, request),
            &request, sizeof(request));
    } else if (R_SUCCEEDED(result)) {
        result = InvalidState;
    }
    const Result restore = writer.restore();
    if (R_FAILED(restore)) {
        memory_channel_safe_ = false;
        if (R_SUCCEEDED(result)) result = restore;
    }
    if (R_FAILED(result)) {
        if (submitted) publication_disabled_ = true;
        return result;
    }

    const Result trigger_result = trigger_->pulse();
    LayeredFsHeapChannel observer(storage, pointer_offset, data_offset);
    result = observer.begin();
    const bool observing = R_SUCCEEDED(result);
    LayeredFs::ResidentRoot after = {};
    if (R_SUCCEEDED(result))
        result = observer.read(root_address, &after, sizeof(after));
    const Result observer_restore = observing ? observer.restore() : 0;
    if (R_FAILED(observer_restore)) {
        memory_channel_safe_ = false;
        if (R_SUCCEEDED(result)) result = observer_restore;
    }
    if (R_FAILED(result) || after.completed != request || after.processing) {
        publication_disabled_ = true;
        return R_FAILED(result) ? result :
            R_FAILED(trigger_result) ? trigger_result : InvalidState;
    }
    if (after.result)
        return MAKERESULT(Module_Libnx, LibnxError_OutOfMemory);
    if (kind == LayeredFs::ResidentRequestPublish) {
        if (after.active != desired) {
            publication_disabled_ = true;
            return InvalidState;
        }
        current_context_address_ = reinterpret_cast<u64>(desired);
    }
    return 0;
}

Result LayeredFsInstallation::retireLooseSnapshots(
    Handle storage, s64 pointer_offset, s64 data_offset) {
    if (!versions_) return 0;
    if (publication_disabled_ || !memory_channel_safe_)
        return InvalidState;

    const Result busy = MAKERESULT(Module_Libnx, LibnxError_OutOfMemory);
    Result result = requestResidentOperation(
        storage, pointer_offset, data_offset,
        LayeredFs::ResidentRequestFreeze, nullptr);
    if (R_FAILED(result)) {
        if (result != busy) publication_disabled_ = true;
        return result;
    }

    for (unsigned attempt = 0; attempt < 10; attempt++) {
        result = requestResidentOperation(
            storage, pointer_offset, data_offset,
            LayeredFs::ResidentRequestQuiesce, nullptr);
        if (result != busy) break;
        svcSleepThread(1000000);
    }
    if (R_FAILED(result)) {
        const Result thaw = requestResidentOperation(
            storage, pointer_offset, data_offset,
            LayeredFs::ResidentRequestThaw, nullptr);
        if (R_FAILED(thaw)) publication_disabled_ = true;
        if (result != busy) publication_disabled_ = true;
        return R_FAILED(thaw) ? thaw : result;
    }

    const auto* fallback = reinterpret_cast<const LayeredFs::ResidentContext*>(
        static_cast<uintptr_t>(plan_.heap_source + DataOffset));
    result = requestResidentOperation(
        storage, pointer_offset, data_offset,
        LayeredFs::ResidentRequestPublish, fallback);
    if (R_FAILED(result)) publication_disabled_ = true;
    if (R_SUCCEEDED(result)) {
        // No FS worker can reach a view any more: its cache file can go.
        while (versions_) {
            LayeredFsSnapshot* next = versions_->next;
            deleteCacheFile(versions_->cache_path);
            delete versions_;
            versions_ = next;
        }
        next_version_address_ = plan_.heap_source + VersionStartOffset;
    }

    const Result thaw = requestResidentOperation(
        storage, pointer_offset, data_offset,
        LayeredFs::ResidentRequestThaw, nullptr);
    if (R_FAILED(thaw)) publication_disabled_ = true;
    return R_FAILED(result) ? result : thaw;
}
