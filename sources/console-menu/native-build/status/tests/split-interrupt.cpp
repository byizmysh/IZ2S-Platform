// SPDX-License-Identifier: GPL-2.0-or-later
#include "split_interrupt.hpp"
#include <array>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <memory>
#include <poll.h>
#include <thread>

using Signal = Ns1::SplitInterrupt;
using Scope = Signal::Scope;
static bool ready(int fd, int timeout=0) {
    assert(fd >= 0);
    pollfd item{fd,POLLIN,0};
    int n;
    do n=::poll(&item,1,timeout); while(n<0 && errno==EINTR);
    assert(n>=0 && !(item.revents&(POLLHUP|POLLNVAL|POLLERR)));
    return n && (item.revents&POLLIN);
}
int main() {
    assert(Scope::current()==-1);
    for(unsigned first : {0u,1u}) {
        std::array panes{std::make_unique<Signal>(),std::make_unique<Signal>()};
        const auto a=panes[first]->reader(), b=panes[first^1]->reader();
        assert(a!=b && !ready(a) && !ready(b));
        std::atomic<bool> started=false;
        std::thread worker([&]{
            assert(Scope::current()==-1);
            Scope wait(*panes[first]);
            started=true;
            assert(ready(Scope::current(),3000));
        });
        {
            Scope wait(*panes[first^1]);
            while(!started)std::this_thread::yield();
            assert(Scope::current()==b);
            assert(panes[first]->cancel());
            worker.join();
            assert(!ready(Scope::current()));
            {
                Scope nested(*panes[first]);
                assert(Scope::current()==a && ready(a));
                assert(panes[first]->reset() && !ready(a));
            }
            assert(Scope::current()==b);
            panes[first].reset();
            assert(::fcntl(a,F_GETFD)==-1 && errno==EBADF);
            assert(!ready(b));
            Signal replacement;
            assert(replacement.cancel() && ready(replacement.reader()));
            assert(!ready(b));
            assert(panes[first^1]->cancel() && ready(b));
            assert(replacement.reset() && ready(b));
            assert(panes[first^1]->reset() && !ready(b));
        }
        assert(Scope::current()==-1);
    }
    std::puts("PASS: independent Split interrupt scopes, concurrent wakeup and both shutdown orders");
    Signal pipe;
    for(int i=0;i<131072;i++)assert(pipe.cancel());
    assert(ready(pipe.reader()) && pipe.reset() && !ready(pipe.reader()));
    assert(pipe.reset() && pipe.cancel() && ready(pipe.reader()));
    std::puts("PASS: repeated nonblocking cancellation, drain and reuse");
}
