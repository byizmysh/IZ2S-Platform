// SPDX-License-Identifier: GPL-2.0-only
#pragma once
extern "C" {
#include <switch/types.h>
#include <switch/result.h>
#include <switch/kernel/svc.h>
}

// Local IZ2S integration: the acquisition application owns the JS side of
// the retained channel until it exits. Keep its copied process handle, not a
// guessed delay. Poll only on the existing HEN loop and stop after it signals.
class BootstrapBarrier {
  public:
    ~BootstrapBarrier() { if (pending()) svcCloseHandle(process_); }
    BootstrapBarrier() = default;
    BootstrapBarrier(const BootstrapBarrier&) = delete;
    BootstrapBarrier& operator=(const BootstrapBarrier&) = delete;

    void adopt(Handle process) { process_ = process; next_check_ = 0; }
    bool pending() const { return process_ != INVALID_HANDLE; }

    Result poll(u64 now, u64 interval) {
        if (!pending() || now < next_check_) return 0;
        const Result result = svcWaitSynchronizationSingle(process_, 0);
        if (result == KERNELRESULT(TimedOut)) {
            next_check_ = now + interval;
            return 0;
        }
        // Invalid handles and other errors do not prove that Civ7 exited.
        if (R_FAILED(result)) return result;
        svcCloseHandle(process_);
        process_ = INVALID_HANDLE;
        return 0;
    }

  private:
    Handle process_ = INVALID_HANDLE;
    u64 next_check_ = 0;
};
