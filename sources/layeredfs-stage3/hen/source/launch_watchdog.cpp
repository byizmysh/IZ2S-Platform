// SPDX-License-Identifier: GPL-2.0-only
#include <switch/arm/counter.h>
#include "launch_watchdog.hpp"

namespace {

/// How often the watchdog looks at the deadline.
constexpr u64 PollIntervalNs = 50000000;
constexpr size_t ThreadStackSize = 0x4000;
/// Above HEN's main thread, so that a busy main loop cannot starve it.
constexpr int ThreadPriority = 0x2B;

} // namespace

LaunchWatchdog::~LaunchWatchdog() {
    if (!thread_started_) return;
    running_.store(false, std::memory_order_release);
    threadWaitForExit(&thread_);
    threadClose(&thread_);
}

Result LaunchWatchdog::start() {
    if (thread_started_) return 0;
    running_.store(true, std::memory_order_release);
    Result rc = threadCreate(&thread_, threadMain, this, nullptr,
                             ThreadStackSize, ThreadPriority, -2);
    if (R_SUCCEEDED(rc)) {
        rc = threadStart(&thread_);
        if (R_FAILED(rc)) threadClose(&thread_);
    }
    if (R_FAILED(rc)) {
        running_.store(false, std::memory_order_release);
        return rc;
    }
    thread_started_ = true;
    return 0;
}

void LaunchWatchdog::arm(u64 limit_ns) {
    process_id_.store(0, std::memory_order_relaxed);
    fired_result_.store(0, std::memory_order_relaxed);
    deadline_tick_.store(armGetSystemTick() + armNsToTicks(limit_ns),
                         std::memory_order_relaxed);
    state_.store(State_Armed, std::memory_order_release);
}

void LaunchWatchdog::setProcess(u64 process_id) {
    process_id_.store(process_id, std::memory_order_release);
}

bool LaunchWatchdog::claimPublication() {
    u32 expected = State_Armed;
    return state_.compare_exchange_strong(expected, State_Publishing,
                                          std::memory_order_acq_rel);
}

bool LaunchWatchdog::claimResume() {
    u32 state = state_.load(std::memory_order_acquire);
    while (state == State_Armed || state == State_Publishing) {
        if (state_.compare_exchange_weak(state, State_Resuming,
                                         std::memory_order_acq_rel))
            return true;
    }
    return state == State_Resuming;
}

void LaunchWatchdog::resumeFailed() {
    u32 expected = State_Resuming;
    state_.compare_exchange_strong(expected, State_Armed,
                                   std::memory_order_acq_rel);
}

void LaunchWatchdog::disarm() {
    state_.store(State_Idle, std::memory_order_release);
}

bool LaunchWatchdog::idle() const {
    return state_.load(std::memory_order_acquire) == State_Idle;
}

bool LaunchWatchdog::fired() const {
    return state_.load(std::memory_order_acquire) == State_Fired;
}

u64 LaunchWatchdog::firedProcess() const {
    return process_id_.load(std::memory_order_acquire);
}

Result LaunchWatchdog::firedResult() const {
    return fired_result_.load(std::memory_order_acquire);
}

void LaunchWatchdog::threadMain(void* argument) {
    static_cast<LaunchWatchdog*>(argument)->run();
}

void LaunchWatchdog::run() {
    while (running_.load(std::memory_order_acquire)) {
        svcSleepThread(PollIntervalNs);
        if (state_.load(std::memory_order_acquire) != State_Armed) continue;
        if (armGetSystemTick() < deadline_tick_.load(std::memory_order_relaxed))
            continue;
        fire();
    }
}

/// Starts the held application. The main thread may be blocked in any
/// service call, so the watchdog uses only pm:dmnt, which is safe to share
/// between threads.
void LaunchWatchdog::fire() {
    u64 process_id = process_id_.load(std::memory_order_acquire);
    if (!process_id &&
        (R_FAILED(pmdmntGetApplicationProcessId(&process_id)) || !process_id))
        return; // PM has no application yet: try again at the next poll.

    u32 expected = State_Armed;
    if (!state_.compare_exchange_strong(expected, State_Fired,
                                        std::memory_order_acq_rel))
        return; // The main thread claimed the launch first.

    process_id_.store(process_id, std::memory_order_release);
    fired_result_.store(pmdmntStartProcess(process_id),
                        std::memory_order_release);
}
