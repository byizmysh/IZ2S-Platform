// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include <switch.h>
#include <kaihen/protocol.h>
#include "application_launch_hook.hpp"
#include "game_arm.hpp"
#include "launch_watchdog.hpp"
#include "sm_proxy.hpp"
#include "config.hpp"
#include "../../layeredfs/codefs_bindings.hpp"

class LayeredFsInstallation;

/// Runs LayeredFS from HEN's main loop. Once game arming allows it, it
/// installs the FS resident one step per pass. When the resident is Ready,
/// it holds each new application launch while it prepares and publishes the
/// title's view, and retires the views after their application exits. It
/// keeps the status that HEN reports over IPC and writes to the SD card.
///
/// The game arm, the SM proxy and the handles given to the setters are
/// borrowed from HenServer, which outlives the controller's use of them.
class LayeredFsController {
  public:
    LayeredFsController(GameArm& game, SmProxy& sm_proxy);
    ~LayeredFsController();
    LayeredFsController(const LayeredFsController&) = delete;
    LayeredFsController& operator=(const LayeredFsController&) = delete;

    /// HEN's FS root, once the bootstrap has given it to HEN.
    void setFilesystemRoot(Handle fs_root);
    /// kaiHEN's configuration: [layeredfs] enabled, and the [modules]
    /// attach settings that installation gives the resident. Set before
    /// installation starts.
    void setConfig(const KaihenConfig& config);
    /// FS's SM session, once the bootstrap has given it to HEN. Installation
    /// waits for it; services are opened through the SM proxy.
    void setServiceManager(Handle sm_session);

    /// One pass of the main loop between requests: retires a view whose
    /// application has exited, advances a held launch, and advances the
    /// installation. Returns true when game arming may take its step in this
    /// pass: false when the pass went to an installation step, or after FS
    /// was left unsafe.
    [[nodiscard]] bool step();

    /// The reply of GetLayeredFsStatus.
    HenLayeredFsStatus status() const;
    /// The reply of GetApplicationLaunchStatus.
    HenApplicationLaunchStatus launchStatus() const;

    /// Deletes the installation and closes its RO session. HEN calls it
    /// before it closes the FS root and SM session that they came from.
    void closeInstallation();

  private:
    // Launches and views
    void stepApplicationLaunch();
    void retireExitedOverlay();
    Result prepareApplicationOverlay(u64 program_id);
    Result openGameRomfs(GameMemory& memory, Service* program_root,
                         FsStorage* storage);

    // Installation
    bool installing() const;
    void stepInstallation();
    Result prepareInstallation();
    void failInstallation(Result result);
    Result publishModuleSettings(u64 binding_table);

    // Status
    void disable(HenLayeredFsDisabledReason reason, Result result);
    void checkHealth();
    void writeStatusFile() const;

    GameArm& game_;
    SmProxy& sm_proxy_;
    Handle fs_root_ = INVALID_HANDLE;
    Handle sm_session_ = INVALID_HANDLE;
    ApplicationLaunchHook application_hook_ = {};
    LaunchWatchdog launch_watchdog_;
    LayeredFsInstallation* installation_ = nullptr;
    Service ro_ = {};
    HenLayeredFsStatus status_ = {HenLayeredFsPhase_Waiting, 0, 0};
    bool enabled_ = true;
    LayeredFs::CodeFsModuleSettings module_settings_ = {};
    u64 last_prepared_process_ = 0;
    u64 overlay_process_id_ = 0;
    u64 next_overlay_exit_check_ = 0;
    /// What the last launch's scan found, for the status file: its mod
    /// folder's ID (zero before the first launch), its loose RomFS files,
    /// whether it has a romfs.bin, in how many parts (zero for one file),
    /// and whether that image replaces the game's RomFS.
    u64 last_folder_id_ = 0;
    u32 last_loose_files_ = 0;
    bool last_has_image_ = false;
    u32 last_image_parts_ = 0;
    bool last_image_replaces_ = false;
};
