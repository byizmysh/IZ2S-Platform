// SPDX-License-Identifier: GPL-2.0-only
// Host test of the production barrier. No Horizon/FS emulation.
#include <cassert>
#include <cstdio>
#include "../../../sources/layeredfs-stage3/hen/source/bootstrap_barrier.hpp"

static Result wait_result;
static unsigned waits, closes;
extern "C" Result svcWaitSynchronization(s32* index, const Handle* handles,
                                         s32 count, u64 timeout) {
    assert(count == 1 && handles[0] == 77 && timeout == 0);
    *index = wait_result ? -1 : 0;
    ++waits;
    return wait_result;
}
extern "C" Result svcCloseHandle(Handle handle) {
    assert(handle == 77); ++closes; return 0;
}

int main() {
    {
        BootstrapBarrier barrier;
        assert(!barrier.pending());
        assert(barrier.poll(0, 250) == 0 && waits == 0);
        barrier.adopt(77);
        assert(barrier.pending());
        wait_result = KERNELRESULT(TimedOut);
        assert(barrier.poll(0, 250) == 0 && waits == 1 && barrier.pending());
        // Several loop passes while Civ7 remains open do not add syscalls.
        for (u64 now = 1; now < 250; ++now) assert(barrier.poll(now, 250) == 0);
        assert(waits == 1 && closes == 0);
        assert(barrier.poll(250, 250) == 0 && waits == 2 && barrier.pending());
        wait_result = KERNELRESULT(InvalidHandle);
        assert(barrier.poll(500, 250) == wait_result && barrier.pending());
        assert(closes == 0); // An error never opens the barrier.
        wait_result = 0;
        assert(barrier.poll(501, 250) == 0 && !barrier.pending());
        assert(waits == 4 && closes == 1);
        for (u64 now = 502; now < 1000; ++now) assert(barrier.poll(now, 250) == 0);
        assert(waits == 4 && closes == 1);
    }
    assert(closes == 1); // No double close on destruction after completion.
    {
        BootstrapBarrier barrier;
        barrier.adopt(77);
        wait_result = KERNELRESULT(TimedOut);
        assert(barrier.poll(0, 250) == 0 && barrier.pending());
    }
    assert(closes == 2); // Teardown releases a still-retained process handle.
    std::puts("Bootstrap barrier: ownership, timeout, throttling, error, exit, teardown PASS");
}
