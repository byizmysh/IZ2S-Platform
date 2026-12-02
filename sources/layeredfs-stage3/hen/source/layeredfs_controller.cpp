// SPDX-License-Identifier: GPL-2.0-only
#include "layeredfs_controller.hpp"

#include <cstdio>
#include <new>
#include <switch/arm/counter.h>
#include "config.hpp"
#include "layeredfs_install_plan.hpp"
#include "layeredfs_snapshot.hpp"
#include "layeredfs_view_prep.hpp"
#include "layeredfs_program_context.hpp"
#include "../../common/result.hpp"
#include "../../common/ro_dmnt.h"
#include "../../layeredfs/program_id.hpp"
#include "../../layeredfs/storage_bindings.hpp"
#include "../../common/sd_writer.hpp"
#include "layeredfs_heap_channel.hpp"

namespace {

/// How long preparing one title's view may take. Checked between stages;
/// past it, the game starts without its view.
constexpr u64 OverlayPreparationBudgetNs = 10000000000ull;
/// How long a launch may stay held before the launch watchdog starts the
/// game without its view. Longer than the preparation budget, which is only
/// checked between stages, so that it catches a stage that blocks.
constexpr u64 LaunchHoldLimitNs = 15000000000ull;
/// Its existence switches LayeredFS off at the next start of HEN.
/// HEN's account of LayeredFS for the user, rewritten when the state changes.
constexpr char LayeredFsStatusPath[] = "/kaihen/layeredfs/status.txt";
constexpr Result FsPathNotFound = MAKERESULT(2, 1); // FS: path not found
constexpr u64 OverlayExitPollNs = 250000000ull;
constexpr Result ProcessNotFound = MAKERESULT(15, 1);
constexpr Result OverlayRetireBusy =
    MAKERESULT(Module_Libnx, LibnxError_OutOfMemory);

enum OverlayStage : u32 {
    OverlayStage_None,
    OverlayStage_Scan,
    OverlayStage_OpenBase = 3, // Keep status values stable after removing the NCM step.
    OverlayStage_Plan,
    OverlayStage_BuildSnapshot,
    OverlayStage_Publish,
    OverlayStage_Done,
    OverlayStage_Retire,
};

struct OverlayPreparationResources {
    LayeredFsLooseCatalog* catalog = nullptr;
    FsStorage base = {};
    Service program_root = {};

    ~OverlayPreparationResources() {
        if (serviceIsActive(&base.s)) fsStorageClose(&base);
        if (serviceIsActive(&program_root)) serviceClose(&program_root);
        delete catalog;
    }
};

} // namespace

LayeredFsController::LayeredFsController(GameArm& game, SmProxy& sm_proxy)
    : game_(game), sm_proxy_(sm_proxy) {}

LayeredFsController::~LayeredFsController() {
    closeInstallation();
}

void LayeredFsController::closeInstallation() {
    delete installation_;
    installation_ = nullptr;
    if (serviceIsActive(&ro_)) serviceClose(&ro_);
}

void LayeredFsController::setFilesystemRoot(Handle fs_root) {
    fs_root_ = fs_root;
}

void LayeredFsController::setConfig(const KaihenConfig& config) {
    enabled_ = config.layeredfs_enabled;
    module_settings_ = {};
    module_settings_.attach = config.modules_attach;
    static_assert(KaihenMaxGameSections <= LayeredFs::CodeFsModuleOverrideCapacity);
    for (size_t index = 0; index < config.game_count; index++) {
        const KaihenGameSettings& game = config.games[index];
        if (!game.has_attach) continue;
        LayeredFs::CodeFsModuleOverride& entry =
            module_settings_.overrides[module_settings_.override_count++];
        entry = {game.program_id, game.attach, 0};
    }
}

/// Writes the [modules] settings into the resident's CodeFS binding table,
/// before forwarding starts, so that the first code mount already sees them.
Result LayeredFsController::publishModuleSettings(u64 binding_table) {
    const u64 address = binding_table +
        offsetof(LayeredFs::CodeFsBindingTable, modules);
    const ounce::RetainedMemoryConfig& memory = game_.memoryChannel();
    LayeredFsHeapChannel channel(memory.storage, memory.pointer_offset,
                                 memory.data_offset);
    R_TRY(channel.begin());
    Result result = channel.write(address, &module_settings_,
                                  sizeof(module_settings_));
    if (R_SUCCEEDED(result)) {
        LayeredFs::CodeFsModuleSettings observed = {};
        result = channel.read(address, &observed, sizeof(observed));
        if (R_SUCCEEDED(result) &&
            __builtin_memcmp(&observed, &module_settings_, sizeof(observed)))
            result = MAKERESULT(Module_Libnx, LibnxError_IoError);
    }
    const Result restore = channel.restore();
    return R_FAILED(result) ? result : restore;
}

void LayeredFsController::setServiceManager(Handle sm_session) {
    sm_session_ = sm_session;
}

bool LayeredFsController::step() {
    retireExitedOverlay();
    if (status_.phase == HenLayeredFsPhase_Ready ||
        application_hook_.active()) {
        stepApplicationLaunch();
    }
    if (status_.phase == HenLayeredFsPhase_Unsafe) return false;
    if (installing()) {
        stepInstallation();
        return false;
    }
    return true;
}

HenLayeredFsStatus LayeredFsController::status() const {
    return status_;
}

HenApplicationLaunchStatus LayeredFsController::launchStatus() const {
    return application_hook_.status();
}

/// Prepares a held application's view and starts the application. PM holds
/// each new application until StartProcess; the launch watchdog starts it
/// instead when this thread takes too long.
void LayeredFsController::stepApplicationLaunch() {
    application_hook_.step(false);
    if (!application_hook_.holdingLaunch()) return;
    if (launch_watchdog_.idle()) launch_watchdog_.arm(LaunchHoldLimitNs);

    // Only this launch goes without its view: the preparation already
    // recorded TimedOut when it lost publication to the watchdog, and later
    // launches are prepared as usual.
    if (launch_watchdog_.fired()) {
        application_hook_.finishStartedElsewhere(
            launch_watchdog_.firedProcess(), launch_watchdog_.firedResult());
        launch_watchdog_.disarm();
        return;
    }
    if (!application_hook_.readyToResume()) return;

    const HenApplicationLaunchStatus launch = application_hook_.status();
    launch_watchdog_.setProcess(launch.process_id);
    if (launch.process_id != last_prepared_process_) {
        last_prepared_process_ = launch.process_id;
        const Result result = prepareApplicationOverlay(launch.program_id);
        const HenApplicationLaunchStatus observed =
            application_hook_.status();
        const bool published = R_SUCCEEDED(result) &&
            observed.overlay_stage == OverlayStage_Publish;
        application_hook_.recordOverlay(
            R_SUCCEEDED(result) ? OverlayStage_Done : observed.overlay_stage,
            result, observed.overlay_files, published);
        if (published) overlay_process_id_ = launch.process_id;
        checkHealth();
    }

    // A preparation failure always resumes the native process. When the
    // watchdog started it meanwhile, the next pass ends the launch.
    if (!launch_watchdog_.claimResume()) return;
    application_hook_.step(true);
    if (application_hook_.holdingLaunch()) {
        launch_watchdog_.resumeFailed();
    } else {
        launch_watchdog_.disarm();
    }
}

bool LayeredFsController::installing() const {
    switch (status_.phase) {
    case HenLayeredFsPhase_Ready:
    case HenLayeredFsPhase_Failed:
    case HenLayeredFsPhase_Unsafe:
    case HenLayeredFsPhase_Disabled:
        return false;
    default:
        return game_.canInstallLayeredFs() &&
            R_SUCCEEDED(status_.result);
    }
}

void LayeredFsController::retireExitedOverlay() {
    if (!installation_ || !overlay_process_id_) return;
    if (status_.phase != HenLayeredFsPhase_Ready &&
        status_.phase != HenLayeredFsPhase_Disabled)
        return;

    const u64 now = armGetSystemTick();
    if (now < next_overlay_exit_check_) return;
    next_overlay_exit_check_ = now + armNsToTicks(OverlayExitPollNs);

    u64 program_id = 0;
    if (pmdmntGetProgramId(&program_id, overlay_process_id_) !=
        ProcessNotFound)
        return;

    const ounce::RetainedMemoryConfig& memory = game_.memoryChannel();
    const Result result = installation_->retireLooseSnapshots(
        memory.storage, memory.pointer_offset, memory.data_offset);
    if (R_SUCCEEDED(result)) {
        overlay_process_id_ = 0;
    } else if (result != OverlayRetireBusy) {
        overlay_process_id_ = 0;
        const HenApplicationLaunchStatus status =
            application_hook_.status();
        application_hook_.recordOverlay(
            OverlayStage_Retire, result, status.overlay_files,
            false);
    }
    checkHealth();
}

Result LayeredFsController::prepareApplicationOverlay(u64 program_id) {
    if (status_.phase != HenLayeredFsPhase_Ready ||
        !installation_ || !LayeredFs::isApplicationProgramId(program_id))
        return 0;

    const u64 deadline = armGetSystemTick() +
        armNsToTicks(OverlayPreparationBudgetNs);
    OverlayPreparationResources resources;
    resources.catalog = new (std::nothrow) LayeredFsLooseCatalog;
    if (!resources.catalog)
        return MAKERESULT(Module_Libnx, LibnxError_OutOfMemory);

    application_hook_.recordOverlay(OverlayStage_Scan, 0, 0);
    const LayeredFs::SdTreeScanResult scan =
        installation_->scanLooseFiles(program_id, resources.catalog);
    if (scan.status != LayeredFs::SdTreeScanStatus::Success)
        return scan.fs_result ? scan.fs_result :
            MAKERESULT(Module_Libnx, LibnxError_BadInput);
    const u32 file_count = static_cast<u32>(resources.catalog->count());
    application_hook_.recordOverlay(OverlayStage_Scan, 0, file_count);
    LayeredFs::RomfsImageLayout image = {};
    const bool has_image = installation_->describeRomfsImage(program_id,
                                                             &image);
    const bool image_replaces =
        has_image && installation_->romfsImageReplaces(program_id);
    last_folder_id_ = LayeredFs::contentsFolderId(program_id);
    last_loose_files_ = file_count;
    last_has_image_ = has_image;
    last_image_parts_ = static_cast<u32>(image.part_count);
    last_image_replaces_ = image_replaces;
    writeStatusFile();
    // A title with only a romfs.bin has no loose files but still gets a view.
    if (!file_count && !has_image) return 0;
    if (armGetSystemTick() >= deadline) return KERNELRESULT(TimedOut);

    application_hook_.recordOverlay(OverlayStage_OpenBase, 0, file_count);
    const ounce::RetainedMemoryConfig& channel = game_.memoryChannel();
    GameMemory process_memory(channel, ro_.session,
                              game_.filesystemProcessHandle());
    Result result = process_memory.begin();
    if (R_FAILED(result)) return result;
    result = openGameRomfs(process_memory, &resources.program_root,
                           &resources.base);
    if (R_FAILED(result)) return result;
    if (armGetSystemTick() >= deadline) return KERNELRESULT(TimedOut);

    application_hook_.recordOverlay(OverlayStage_Plan, 0, file_count);
    LayeredFsPreparedRomfs prepared = {};
    result = planLayeredFsRomfs(&resources.base, &prepared);
    if (R_FAILED(result)) return result;
    if (armGetSystemTick() >= deadline) return KERNELRESULT(TimedOut);

    application_hook_.recordOverlay(
        OverlayStage_BuildSnapshot, 0, file_count);
    LayeredFsSnapshot* snapshot = nullptr;
    result = buildLayeredFsSnapshot(
        *installation_, program_id, *resources.catalog,
        has_image ? &image : nullptr, image_replaces, prepared,
        &resources.base, installation_->nextVersionAddress(), &snapshot);
    if (R_FAILED(result)) return result;
    if (armGetSystemTick() >= deadline) {
        installation_->discardSnapshot(snapshot);
        return KERNELRESULT(TimedOut);
    }

    if (!launch_watchdog_.claimPublication()) {
        installation_->discardSnapshot(snapshot);
        return KERNELRESULT(TimedOut);
    }
    application_hook_.recordOverlay(
        OverlayStage_Publish, 0, static_cast<u32>(snapshot->input_count));
    const ounce::RetainedMemoryConfig& memory = game_.memoryChannel();
    return installation_->publishLooseSnapshot(
        memory.storage, memory.pointer_offset, memory.data_offset,
        &resources.base, snapshot);
}

/// Opens the held game's RomFS as FS gives it to the game, with its update
/// applied. Each route gets a fresh clone of the FS root, since a clone
/// becomes a domain for the identity swap.
Result LayeredFsController::openGameRomfs(GameMemory& memory,
                                          Service* program_root,
                                          FsStorage* storage) {
    constexpr LayeredFsGameRomfsRoute routes[] = {
        LayeredFsGameRomfsRoute::ProgramIndexZero,
        LayeredFsGameRomfsRoute::CurrentProcess,
    };
    Result result = MAKERESULT(Module_Libnx, LibnxError_NotFound);
    for (const LayeredFsGameRomfsRoute route : routes) {
        if (serviceIsActive(program_root)) serviceClose(program_root);
        Handle clone = INVALID_HANDLE;
        result = cmifCloneCurrentObject(fs_root_, &clone);
        if (R_FAILED(result)) return result;
        serviceCreate(program_root, clone);

        result = layeredFsOpenRetainedGameRomfs(
            program_root, memory, &ro_,
            game_.filesystemProcessHandle(), game_.memoryChannel(),
            game_.filesystemDomainTable(),
            application_hook_.status().process_id, route, storage);
        if (R_SUCCEEDED(result)) {
            application_hook_.recordOverlayRoute(static_cast<u32>(route));
            return 0;
        }
    }
    return result;
}

Result LayeredFsController::prepareInstallation() {
    if (fs_root_ == INVALID_HANDLE || sm_session_ == INVALID_HANDLE)
        return MAKERESULT(Module_Libnx, LibnxError_NotInitialized);
    installation_ = new (std::nothrow) LayeredFsInstallation;
    if (!installation_)
        return MAKERESULT(Module_Libnx, LibnxError_OutOfMemory);

    Handle ro_handle = INVALID_HANDLE;
    R_TRY(sm_proxy_.openService("ro:dmnt", &ro_handle));
    serviceCreate(&ro_, ro_handle);

    Handle patch_root = INVALID_HANDLE;
    R_TRY(cmifCloneCurrentObject(fs_root_, &patch_root));
    Result patch_result = serviceDispatch(&ro_,
        RoAdoptPatchFilesystemCommand,
        .in_num_handles = 1,
        .in_handles = {patch_root});
    svcCloseHandle(patch_root);
    R_TRY(patch_result);

    Handle ncm_handle = INVALID_HANDLE;
    R_TRY(sm_proxy_.openService("ncm", &ncm_handle));
    const Result result = installation_->prepare(
        &ro_, game_.filesystemProcessHandle(), fs_root_,
        ncm_handle, game_.filesystemDomainTable());
    svcCloseHandle(ncm_handle);
    return result;
}

void LayeredFsController::failInstallation(Result result) {
    status_.result = result;
    if (installation_ &&
        status_.phase == HenLayeredFsPhase_Preparing) {
        status_.failure_step =
            static_cast<u64>(installation_->prepareStep());
    }
    if (installation_) {
        const Result restore = installation_->restoreNativeEntries();
        if (R_FAILED(restore) || !installation_->memoryChannelSafe()) {
            status_.phase = HenLayeredFsPhase_Unsafe;
            if (R_FAILED(restore)) status_.result = restore;
            writeStatusFile();
            return;
        }
    }
    // Preserve the operation that failed. A nonzero result stops later
    // installation steps; replacing the phase with Failed would discard the
    // only useful location for a failure in the public status reply.
    writeStatusFile();
}

/// Turns mods off for the rest of this boot. Launches stop being held once
/// the current one is released, and views already bound stay until their
/// games exit.
void LayeredFsController::disable(HenLayeredFsDisabledReason reason,
                                  Result result) {
    if (status_.phase == HenLayeredFsPhase_Disabled ||
        status_.phase == HenLayeredFsPhase_Unsafe)
        return;
    status_.phase = HenLayeredFsPhase_Disabled;
    status_.result = result;
    status_.disabled_reason = reason;
    writeStatusFile();
}

/// After Ready, failures only clear flags in the installation. This turns
/// them into the status: an untrusted memory channel is Unsafe, as at boot;
/// a stopped publication disables mods.
void LayeredFsController::checkHealth() {
    if (!installation_) return;
    if (status_.phase != HenLayeredFsPhase_Ready &&
        status_.phase != HenLayeredFsPhase_Disabled)
        return;
    if (!installation_->memoryChannelSafe()) {
        status_.phase = HenLayeredFsPhase_Unsafe;
        writeStatusFile();
        return;
    }
    if (installation_->publicationDisabled()) {
        disable(HenLayeredFsDisabledReason_PublicationFailed,
                         application_hook_.status().overlay_result);
    }
}

/// Writes one line that says whether mods are on, and if not, why.
void LayeredFsController::writeStatusFile() const {
    char text[256];
    const HenLayeredFsStatus& status = status_;
    int length = 0;
    switch (status.phase) {
    case HenLayeredFsPhase_Ready:
        // Where the last game's mods were looked for, so that a misnamed
        // folder shows here.
        if (!last_folder_id_) {
            length = std::snprintf(text, sizeof(text), "LayeredFS: on\n");
        } else {
            char image[80] = "";
            if (last_has_image_ && last_image_parts_) {
                std::snprintf(image, sizeof(image), ", romfs.bin in %u part%s",
                              static_cast<unsigned>(last_image_parts_),
                              last_image_parts_ == 1 ? "" : "s");
            } else if (last_has_image_) {
                std::snprintf(image, sizeof(image), ", romfs.bin");
            }
            length = std::snprintf(text, sizeof(text),
                "LayeredFS: on\nLast game: mods read from "
                "sdmc:/kaihen/contents/%016lx/ (%u loose RomFS files%s%s)\n",
                last_folder_id_, static_cast<unsigned>(last_loose_files_),
                image,
                last_image_replaces_ ? ", replacing the game's RomFS" : "");
        }
        break;
    case HenLayeredFsPhase_Unsafe:
        length = std::snprintf(text, sizeof(text),
            "LayeredFS: off. FS could not be restored safely (result 0x%x); "
            "restart the console before launching games.\n",
            static_cast<unsigned>(status.result));
        break;
    case HenLayeredFsPhase_Disabled:
        switch (status.disabled_reason) {
        case HenLayeredFsDisabledReason_UserSwitch:
            length = std::snprintf(text, sizeof(text),
                "LayeredFS: off, because [layeredfs] enabled = 0 in sdmc:%s.\n",
                KaihenConfigPath);
            break;
        case HenLayeredFsDisabledReason_PublicationFailed:
            length = std::snprintf(text, sizeof(text),
                "LayeredFS: off. Giving a game its mods failed "
                "(result 0x%x).\n", static_cast<unsigned>(status.result));
            break;
        default:
            length = std::snprintf(text, sizeof(text),
                "LayeredFS: off (result 0x%x).\n",
                static_cast<unsigned>(status.result));
            break;
        }
        break;
    default:
        length = std::snprintf(text, sizeof(text),
            "LayeredFS: off. Installing it failed in step %u "
            "(result 0x%x).\n", static_cast<unsigned>(status.phase),
            static_cast<unsigned>(status.result));
        break;
    }
    if (length <= 0) return;
    const size_t size = static_cast<size_t>(length) < sizeof(text) ?
        static_cast<size_t>(length) : sizeof(text) - 1;

    // The status is for the user; HEN does not depend on writing it.
    SdWriter writer;
    if (R_SUCCEEDED(writer.begin(fs_root_, LayeredFsStatusPath, size)) &&
        R_SUCCEEDED(writer.write(text, size)))
        writer.finish();
}

void LayeredFsController::stepInstallation() {
    Result result = 0;
    const ounce::RetainedMemoryConfig& memory = game_.memoryChannel();
    switch (status_.phase) {
    case HenLayeredFsPhase_Waiting: {
        if (!enabled_) {
            disable(HenLayeredFsDisabledReason_UserSwitch, 0);
            return;
        }
        status_.phase = HenLayeredFsPhase_Preparing;
        result = prepareInstallation();
        if (R_SUCCEEDED(result))
            status_.phase = HenLayeredFsPhase_InstallingTail;
        break;
    }
    case HenLayeredFsPhase_InstallingTail:
        result = installation_->installTail();
        if (R_SUCCEEDED(result))
            status_.phase = HenLayeredFsPhase_GrowingHeap;
        break;
    case HenLayeredFsPhase_GrowingHeap:
        result = installation_->pulse();
        if (R_SUCCEEDED(result))
            status_.phase = HenLayeredFsPhase_StagingImage;
        break;
    case HenLayeredFsPhase_StagingImage:
        result = installation_->stageMapped(
            memory.storage, memory.pointer_offset, memory.data_offset);
        if (R_SUCCEEDED(result))
            status_.phase = HenLayeredFsPhase_CleaningImage;
        break;
    case HenLayeredFsPhase_CleaningImage:
        result = installation_->pulse();
        if (R_SUCCEEDED(result))
            status_.phase = HenLayeredFsPhase_MappingCode;
        break;
    case HenLayeredFsPhase_MappingCode:
        result = installation_->mapResident(
            memory.storage, memory.pointer_offset, memory.data_offset);
        if (R_SUCCEEDED(result))
            status_.phase = HenLayeredFsPhase_TestingCode;
        break;
    case HenLayeredFsPhase_TestingCode:
        result = installation_->pulse();
        if (R_SUCCEEDED(result))
            status_.phase = HenLayeredFsPhase_VerifyingCode;
        break;
    case HenLayeredFsPhase_VerifyingCode:
        result = installation_->verifyMapped(
            memory.storage, memory.pointer_offset, memory.data_offset);
        if (R_SUCCEEDED(result))
            status_.phase = HenLayeredFsPhase_Activating;
        break;
    case HenLayeredFsPhase_Activating:
        // Launches are held only once LayeredFS is Ready, and never without
        // the watchdog that bounds the hold.
        result = launch_watchdog_.start();
        if (R_SUCCEEDED(result))
            result = publishModuleSettings(
                installation_->plan()->codefs_binding_table);
        if (R_SUCCEEDED(result))
            result = installation_->activateForwarding();
        if (R_SUCCEEDED(result)) {
            const LayeredFsInstallPlan* plan = installation_->plan();
            result = game_.setLayeredFsBindingTable(
                plan->codefs_binding_table);
            if (R_SUCCEEDED(result)) {
                status_.codefs_binding_table =
                    plan->codefs_binding_table;
                status_.phase = HenLayeredFsPhase_Ready;
                writeStatusFile();
            }
        }
        break;
    default:
        return;
    }
    if (R_FAILED(result)) failInstallation(result);
}
