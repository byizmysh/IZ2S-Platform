#include "split_bus.hpp"
#include "split_host_fault.hpp"
#include <thread>
#include <cassert>
#include <cstdio>
int main() {
    using Fault=Ns1::SplitHostFault;
    int first{},second{},unknown{};
    std::weak_ptr<std::mutex> previous;
    {
        auto a=Ns1::AcquireSplitBus(&first);
        auto b=Ns1::AcquireSplitBus(&second);
        previous=a;
        assert(a!=b);
        std::unique_lock busy(*a);
        std::thread peer([&]{
            auto mine=Ns1::AcquireSplitBus(&second);
            assert(mine==b && Ns1::AcquireSplitBus(&first)==a);
            std::scoped_lock access(*mine);
        });
        peer.join();
        busy.unlock();
        unsigned count=0;
        auto same=[&]{
            auto local=Ns1::AcquireSplitBus(&first);
            assert(local==a);
            for(int i=0;i<5000;++i) {
                std::scoped_lock access(*local);
                ++count;
            }
        };
        std::thread x(same),y(same),z(same);
        x.join();y.join();z.join();
        assert(count==15000);
    }
    assert(previous.expired());
    auto fresh=Ns1::AcquireSplitBus(&first);
    assert(fresh && previous.expired());
    puts("PASS: same guest CPUs serialize, independent memory progresses, bus expires at teardown");
    Fault left,right;
    left.bind(&first); right.bind(&second);
    bool rejected=false;
    try{Fault other;other.bind(&first);}catch(const std::logic_error&){rejected=true;}
    assert(rejected && !Fault::mark(&unknown));
    std::atomic<unsigned> marks{};
    auto report=[&]{for(int i=0;i<10000;i++)marks+=Fault::mark(&second);};
    std::thread one(report),two(report);
    one.join();two.join();
    assert(marks==1 && right.failed() && !left.failed());
    left.release();
    assert(!Fault::mark(&first) && !Fault::mark(&second));
    right.release();
    left.bind(&second);
    assert(!left.failed() && Fault::mark(&second) && left.failed());
    puts("PASS: one CPU stop per guest across concurrent reports and address reuse");
}
