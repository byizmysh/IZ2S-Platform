// SPDX-License-Identifier: GPL-2.0-or-later
// Compile the actual Split gate implementation into this isolated test.
#include "source/core/gpu_coherence_gate.cpp"
#include <cassert>
#include <chrono>
#include <cstdio>

using namespace Ns1::GpuCoherence;
namespace {
// This test touches no emulator storage. The gate only needs two distinct
// domain identities with normal shared ownership, never dereferenced here.
std::shared_ptr<Domain> owner() {
    struct alignas(Domain) Storage { unsigned char bytes[sizeof(Domain)]; };
    auto storage=std::make_shared<Storage>();
    return {storage,reinterpret_cast<Domain*>(storage.get())};
}
template<class Operation> void rejected(Operation op) {
    bool failed=false;
    try { op(); } catch(const std::exception&) {failed=true;}
    assert(failed);
}
}
int main() {
    assert(!setenv("NS1_GPU_SERIALIZED","1",1));
    auto a=owner(),b=owner();
    auto gate=FindGate(a),other=FindGate(b);
    assert(gate!=other);
    auto lease=TryQuantum(a);
    assert(lease && gate->readers==1);
    {
        auto local=TryScalar(a),foreign=TryScalar(b);
        assert(local.nested && !foreign.nested && gate->readers==1 && other->readers==1);
        assert(local.Status()==Admission::Ready && foreign.Status()==Admission::Ready);
        std::thread thread([&]{
            auto access=TryScalar(a);
            assert(!access.nested && access.Status()==Admission::Ready && gate->readers==2);
        });
        thread.join();
        assert(gate->readers==1);
        lease.reset();
        assert(gate->readers==1 && TryScalar(a).nested);
        gate->poisoned=true;
        rejected([&]{(void)TryScalar(a);});
        gate->poisoned=false;
        gate->retiring=true;
        rejected([&]{(void)TryScalar(a);});
        gate->retiring=false;
        BatchState state{};
        current_batch=&state;
        rejected([&]{(void)TryScalar(a);});
        current_batch=nullptr;
    }
    assert(!gate->readers && !other->readers);
    gate->writer=true;
    assert(TryScalar(a).Status()==Admission::Busy && WasGateBusy());
    gate->writer=false;
    gate->waiting=1;
    assert(!TryQuantum(a));
    gate->waiting=0;
    lease=TryQuantum(a);
    assert(lease && TryScalar(a).nested && !WasGateBusy());
    puts("PASS: thread/domain isolation, retirement, poison, writer pressure and nested grant lifetime");
    for(int pass=0;pass<4;pass++){
        const bool optimized=pass==1 || pass==2;
        const auto start=std::chrono::steady_clock::now();
        for(int i=0;i<100000;++i){
            const auto status=optimized?TryScalar(a).Status():TryGuest(a).Status();
            assert(status==Admission::Ready);
        }
        const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start);
        printf("%s 100000 calls %.3f ms\n",optimized?"nested":"ordinary",elapsed.count());
    }
    lease.reset();
    assert(!gate->readers);
}
