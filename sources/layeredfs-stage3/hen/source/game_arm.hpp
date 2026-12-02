// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <optional>
#include <switch.h>
#include "../../common/game_arm.h"
#include "../../common/domain_mount.hpp"
#include "../../common/package.hpp"
#include "../../common/loader_gate.hpp"
#include "game_trace.hpp"
#include "bootstrap_barrier.hpp"
#include "iz2s_frontend_choice.hpp"
#include "iz2s_boot_mode.hpp"

using GameMemory = ounce::RetainedMemory<ounce::MemoryWriter::RoProcess>;
using GameGate = ounce::LoaderGate<ounce::MemoryWriter::RoProcess>;
using GamePackage = ounce::NativePackage<ounce::MemoryWriter::RoProcess>;
using GameMount = ounce::DomainMount<ounce::MemoryWriter::RoProcess>;

class GameArm {
  public:
    ~GameArm();

    Result configure(const HenGameConfig& config);
    Result adoptHandles0(const Handle handles[8]);
    Result adoptHandles1(const Handle handles[7]);
    /// False when pm:dmnt reports that the process no longer exists. Before
    /// HEN has the pm:dmnt session, every process counts as existing.
    bool processExists(u64 process_id);
    Result adoptLoaderRoot(Handle root);
    /// The Loader root that the bootstrap gave HEN, or INVALID_HANDLE before
    /// AdoptLoaderRoot. It stays GameArm's: a caller borrows it. Programs get
    /// clones (homebrew command 23), never the root itself. Every clone shares
    /// the system Loader's object, so a client's SetCurrentProcess on any of
    /// them would rebind it; libounce does not send it on the override.
    Handle loaderRoot() const { return loader_root_; }
    Result start(Handle filesystem_root, Handle bootstrap_process);
    /// [hbloader] override_key of kaiHEN's configuration: the HidNpadButton
    /// that, held at a game's launch, opens hbmenu.
    void setOverrideButton(u64 button) { override_button_ = button; }
    /// The FS-owned table is published only after the built-in resident and
    /// its CodeFS hooks are installed. Zero means LayeredFS is not active.
    Result setLayeredFsBindingTable(u64 address);
    bool canInstallLayeredFs() const;
    Handle filesystemProcessHandle() const;
    u64 filesystemDomainTable() const;
    const ounce::RetainedMemoryConfig& memoryChannel() const;
    void step();
    HenGameStatus status() const;

  private:
    /// What a request on the parked Loader session is.
    enum class GameRequest : u32 {
        /// Not a game's code mount: another command, or a system program's.
        Other = 0,
        /// A game's code mount, which R replaces with nx-hbloader.
        Game = 1,
        /// A game's code mount whose content attributes HEN does not
        /// handle. HEN releases Loader so that the game starts natively.
        UnsupportedGame = 2,
        /// A Switch 1 game's code mount (01 ID, no content attributes).
        /// HEN has LayeredFS serve nx-hbloader as the game's rtld, then
        /// releases Loader.
        Switch1Game = 3,
    };

    enum class InputChoice {
        Unknown,
        Released,
        Pressed,
    };

    enum class State {
        Inactive,
        OpenPackage,
        WaitForInput,
        ParkGate,
        WaitRequest,
        WaitProcess,
        CapturePolicy,
        WaitExit,
        RecoveringGate,
        Fault,
    };

    Result openPackage();
    Result waitForInput();
    Result parkGate();
    Result receiveGameMount();
    Result waitForProcess();
    Result capturePolicy();
    Result pollProcessExit();
    Result publishCodeFsDonor(u64 object);
    Result publishHomebrewProgram(u64 program_id, bool kaihen = false);
    Result restoreGate(Result result, State on_success = State::WaitProcess);
    void resumeAfterRestore(State target);
    Result inspectGameRequest(const u8 request[ounce::LoaderRequestSize], GameRequest& kind,
                              u64& title, u8& storage) const;
    Result initializeInput();
    InputChoice sampleOverrideButton();
    void fault(Result result);

    HenGameConfig configuration_ = {};
    ounce::RetainedMemoryConfig memory_config_ = {};
    ounce::LoaderGateConfig gate_config_ = {};
    ounce::DomainMountConfig mount_config_ = {};
    Handle monitor_ = INVALID_HANDLE;
    Handle reader_session_ = INVALID_HANDLE;
    Handle filesystem_process_ = INVALID_HANDLE;
    Handle filesystem_notifier_ = INVALID_HANDLE;
    Handle filesystem_root_ = INVALID_HANDLE;
    Handle loader_root_ = INVALID_HANDLE;
    u64 layeredfs_binding_table_ = 0;
    u64 published_donor_object_ = 0;
    u64 published_homebrew_program_ = 0;
    ounce::DomainMountConfig current_mount_ = {};
    std::optional<GameMemory> memory_;
    std::optional<GamePackage> package_;
    std::optional<GameGate> gate_;
    std::optional<GameMount> mount_;
    ounce::DomainEntry first_ = {};
    ounce::DomainEntry code_ = {};
    ounce::DomainEntry before_step_[ounce::MaxDomainEntries] = {};
    u32 before_step_count_ = 0;
    alignas(16) u8 request_[ounce::LoaderRequestSize] = {};
    bool step_started_ = false;
    HenGameStatus status_ = {};
    GameTrace trace_ = {};
    BootstrapBarrier bootstrap_barrier_;
    Iz2sFrontendChoice frontend_choice_;
    bool kaihen_package_selected_ = false;
    State state_ = State::Inactive;
    bool first_closed_ = false;
    bool input_ready_ = false;
    u64 override_button_ = HidNpadButton_R;
    u64 active_title_ = 0;
    u8 active_storage_ = 0;
    bool configured_ = false;
    bool bootstrap_restore_pending_ = false;
    bool allow_bridge_process_ = false;
    bool handles0_ = false;
    bool handles1_ = false;
    bool started_ = false;
    bool policy_ready_ = false;
    bool capture_pending_ = false;
    u32 capture_attempts_ = 0;
    u64 capture_next_tick_ = 0;
    Result recovery_primary_result_ = 0;
    State recovery_target_ = State::Fault;
    Result last_restore_result_ = 0;
    u32 gate_failure_step_ = 0;
};
