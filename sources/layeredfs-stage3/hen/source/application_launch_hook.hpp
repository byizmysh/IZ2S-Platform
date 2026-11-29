// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include <switch.h>
#include <kaihen/protocol.h>

/// Holds a newly created application only until HEN has observed its PID.
/// RomFS preparation can later run at this pre-start boundary, outside FS.
class ApplicationLaunchHook {
  public:
    ~ApplicationLaunchHook();

    /// Call after GameArm has installed its borrowed pm:dmnt session.
    void step(bool allow_resume = true);
    bool readyToResume() const;
    /// True from the creation event until the application is started: PM
    /// holds the application in that time.
    bool holdingLaunch() const;
    /// Ends a held launch that another thread already started with
    /// StartProcess (the launch watchdog), without starting it again.
    void finishStartedElsewhere(u64 process_id, Result start_result);
    void recordOverlay(u32 stage, Result result, u32 files,
                       bool published = false);
    void recordOverlayRoute(u32 route);
    bool active() const;
    HenApplicationLaunchStatus status() const;

  private:
    enum class State {
        Unregistered,
        WaitingForEvent,
        WaitingForProcessId,
        ResumePending,
    };

    void registerHook();
    void finishLaunch();

    Event event_ = {};
    State state_ = State::Unregistered;
    HenApplicationLaunchStatus status_ = {};
    u64 next_registration_tick_ = 0;
};
