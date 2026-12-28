// SPDX-License-Identifier: GPL-2.0-or-later
// Memory and HostMemory are registry identities here. The gate, mappings,
// guest accessors and physical reservation storage are the actual Split code.
#include "core/reservation_domain.h"
#include "quantum_coherence.hpp"
#include "split_pad_delivery.hpp"
#include <atomic>
#include <cassert>
#include <stdexcept>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>
namespace Core::Memory { class Memory {}; }
namespace Common { class HostMemory {}; }
using namespace Ns1::CoreReservations;
using namespace Ns1::CoreReservations::Detail;
using Clock = std::chrono::steady_clock;
int main() {
    assert(!setenv("NS1_GPU_SERIALIZED","1",1));
    assert(!setenv("NS1_COHERENT_STORAGE","1",1));
    Ns1::PhysicalReservations::Provider provider{};
    provider.allocate=[](void*,size_t size,size_t alignment) {
        return std::aligned_alloc(alignment,size);
    };
    provider.release=[](void*,void* addr,size_t,size_t) noexcept {std::free(addr);};
    auto domain=std::make_shared<Domain>(16<<20,provider);
    Common::HostMemory host;
    Core::Memory::Memory a,b;
    BindHost(host,domain);
    bool deny=false;
    unsigned offset=0, visits=0;
    auto resolve=[&](std::uint64_t va,std::size_t n,Access access)->Resolution {
        ++visits;
        if (va+n>8192 || (deny && (access==Access::Execute || va>=4096)))
            return {Status::PermissionDenied};
        return {Status::Ok,va+offset,&host};
    };
    auto bind=[&](auto& m){ BindMemory(m,host,resolve,[]{return 123;}); };
    bind(a); bind(b);
    static Ns1SplitMailbox mail[2];
    static Ns1NativeInputMailbox pads[2];
    for(unsigned i=0;i<2;i++) {
        ns1_split_initialize(mail+i);
        ns1_input_initialize(pads+i,NS1_INPUT_BUTTONS);
        Ns1::SplitPad::bind(i?b:a,pads+i,pads+i,mail+i);
    }
    unsigned value=0x11223344, read=0;
    auto probe=[&](auto& m){return QuantumWindow::transfer(m,32,&read,nullptr,4,false);};
    QuantumWindow q;
    assert(!probe(a));
    assert(q.acquire(a) && q);
    assert(WriteGuest(a,32,&value,4)==Status::Ok && probe(a)==Status::Ok && read==value);
    auto exercise=[&](const ReadGroup& g) {
        auto get=[&](unsigned addr,bool fetch=false,unsigned bytes=4) {
            unsigned data{};
            return g.read(g.context,addr,&data,bytes,fetch) && data==value;
        };
        assert(get(32));
        offset=8192;
        unsigned zero=1;
        assert(g.read(g.context,32,&zero,4,false) && !zero);
        offset=0;
        deny=true;
        assert(!get(32,true) && !get(4096) && get(32));
        deny=false;
        assert(!get(4094) && !g.read(g.context,32,nullptr,4,false));
        unsigned char buf[160]{};
        assert(!g.read(g.context,32,buf,9,false) && !g.read(g.context,32,buf,129,true));
        assert(g.read(g.context,32,buf,128,true));
        {
            QuantumWindow other;
            assert(other.acquire(b) && other && !get(32));
        }
        assert(get(32));
        return 17u;
    };
    auto invoke=[](void* f,const ReadGroup& group) {
        return (*static_cast<decltype(exercise)*>(f))(group);
    };
    assert(WithGuestReads(a,&exercise,invoke)==17);
    assert(WithGuestReads(a,nullptr,[](void*,const ReadGroup& group) {
        unsigned temp{};
        for(unsigned i=0;i<32;++i)assert(group.read(group.context,32,&temp,4,false));
        assert(!group.read(group.context,32,&temp,4,false));
        return 32u;
    })==32);
    puts("PASS: scoped read group, fresh mappings and permissions, nested suspension, budget and page bounds");
    assert(mail[0].startup_pages==1 && mail[1].startup_pages==0);
    assert(!probe(b));
    std::thread t([&]{unsigned v{};assert(!QuantumWindow::transfer(a,32,&v,nullptr,4,false));});
    t.join();
    {
        QuantumWindow inner;
        assert(inner.acquire(b) && inner && probe(b)==Status::Ok);
        assert(!probe(a));
    }
    assert(probe(a)==Status::Ok);
    {
        QuantumWindow inner;
        assert(inner.acquire(b) && inner);
        q.reset();
        assert(probe(b)==Status::Ok && !probe(a));
    }
    assert(!probe(a) && !probe(b));
    assert(q.acquire(a) && q);
    offset=8192;
    assert(probe(a)==Status::Ok && read==0);
    offset=0;
    assert(probe(a)==Status::Ok && read==value);
    deny=true;
    assert(ReadGuest(a,32,&read,4,true)==Status::PermissionDenied);
    assert(ReadGuest(a,32,&read,4,false)==Status::Ok);
    assert(WriteGuest(a,4096,&value,4)==Status::PermissionDenied);
    assert(!QuantumWindow::transfer(a,4094,nullptr,&value,4,false));
    assert(WriteGuest(a,4094,&value,4)==Status::PermissionDenied);
    assert(ReadGuest(a,4094,&read,2,false)==Status::Ok && !(read&0xffff));
    assert(!QuantumWindow::transfer(a,UINT64_MAX-3,&read,nullptr,4,false));
    assert(!QuantumWindow::transfer(a,32,nullptr,nullptr,4,false));
    puts("PASS: Split owner scope, independent CPU threads, nested guests, fresh remaps and complete write validation");
    assert(mail[0].startup_pages==1 && mail[1].startup_pages==1);
    deny=false;
    // Content is unchanged. A repeated pass cannot earn more time by
    // rewriting it. Fetching from a different code page starts a new pass.
    assert(QuantumWindow::transfer(a,32,&read,nullptr,4,true)==Status::Ok);
    assert(WriteGuest(a,32,&value,4)==Status::Ok);
    assert(mail[0].startup_pages==2);
    for(unsigned i=0;i<100;i++)assert(WriteGuest(a,32,&value,4)==Status::Ok);
    assert(mail[0].startup_pages==2);
    assert(QuantumWindow::transfer(a,4096,&read,nullptr,4,true)==Status::Ok);
    assert(WriteGuest(a,32,&value,4)==Status::Ok);
    assert(mail[0].startup_pages==4);
    assert(QuantumWindow::transfer(a,32,&read,nullptr,4,true)==Status::Ok);
    assert(WriteGuest(a,32,&value,4)==Status::Ok);
    assert(mail[0].startup_pages==4 && mail[1].startup_pages==1);
    puts("PASS: buffer initialization, separate writer, repeated pass and sibling isolation");
    __atomic_store_n(&mail[0].startup_pages,NS1_SPLIT_STARTUP_DONE,__ATOMIC_RELAXED);
    assert(QuantumWindow::transfer(a,4096,&read,nullptr,4,true)==Status::Ok);
    assert(mail[0].startup_pages==NS1_SPLIT_STARTUP_DONE && mail[1].startup_pages==1);
    deny=true;
    puts("PASS: distinct successful pages only, denied accesses, per-pane counts and sealed mailbox");
    UnbindMemory(a);
    assert(!probe(a));
    assert(ReadGuest(a,32,&read,4,true)==Status::UnknownPointer);
    bind(a);
    assert(!probe(a));
    q.reset();
    assert(!probe(a));
    deny=false;
    assert(q.acquire(a) && probe(a)==Status::Ok);
    q.reset();
    puts("PASS: Split binding retirement, address reuse and next quantum re-entry");
    for(int pass=0;pass<4;++pass) {
        const bool fast=pass==1 || pass==2;
        const auto start=Clock::now();
        const unsigned before=visits;
        for(unsigned j=0;j<100000;j+=64) {
            GuestQuantum normal;
            if(fast)assert(q.acquire(a) && q);
            else {
                normal=TryGuestQuantum(a);
                assert(normal.access);
            }
            for(unsigned i=j;i<j+64 && i<100000;++i)
                assert(ReadGuest(a,32,&read,4,true)==Status::Ok && read==value);
            q.reset();
        }
        assert(visits-before==100000);
        const auto dt=std::chrono::duration<double,std::milli>(Clock::now()-start);
        printf("100000 %s fetches, %.3f ms\n",fast?"scoped":"ordinary",dt.count());
        q.reset();
    }
    namespace GPU=Ns1::GpuCoherence;
    auto waitUntil=[](auto condition) {
        const auto deadline=Clock::now()+std::chrono::seconds(10);
        while(!condition()) {
            assert(Clock::now()<deadline);
            std::this_thread::yield();
        }
    };
    assert(q.acquire(a) && q);
    assert(GPU::GetStatistics(host).cpu_grants==1);
    std::atomic<bool> writing{},finish{},publishing{},published{};
    std::thread writer([&] {
        GPU::GpuBatch batch(host);
        QuantumWindow inside;
        bool rejected=false;
        try {inside.acquire(a);} catch(const std::logic_error&) {rejected=true;}
        assert(rejected && !inside);
        writing=true;
        waitUntil([&]{return finish.load();});
        GPU::RunOrDeferKernel([&] {
            publishing=true;
            waitUntil([&]{return published.load();});
        });
        batch.FinishAndPublish([]{});
    });
    waitUntil([&] {return GPU::GetStatistics(host).waiting_gpu_batches==1;});
    std::thread queued([&] {
        QuantumWindow denied;
        assert(denied.acquire(b) && !denied && GPU::WasGateBusy());
        assert(!QuantumWindow::transfer(b,32,&read,nullptr,4,false));
    });
    queued.join();
    {
        QuantumWindow nested;
        assert(nested.acquire(b) && nested && probe(b)==Status::Ok);
        assert(GPU::GetStatistics(host).cpu_grants==1 && !writing);
        q.reset();
        assert(!writing && probe(b)==Status::Ok);
    }
    waitUntil([&]{return writing.load();});
    assert(q.acquire(a) && !q && GPU::WasGateBusy() && !probe(a));
    finish=true;
    waitUntil([&]{return publishing.load();});
    std::thread second([&] {
        GPU::GpuBatch batch(host);
        batch.FinishAndPublish([]{});
    });
    waitUntil([&]{return GPU::GetStatistics(host).waiting_gpu_batches==1;});
    assert(q.acquire(a) && q && !GPU::WasGateBusy() && probe(a)==Status::Ok);
    assert(GPU::GetStatistics(host).publishing);
    published=true;
    writer.join();
    assert(GPU::GetStatistics(host).cpu_grants==1 && probe(a)==Status::Ok);
    q.reset();
    second.join();
    auto stats=GPU::GetStatistics(host);
    assert(!stats.gpu_active && !stats.cpu_grants && !stats.waiting_gpu_batches &&
           !stats.publishing && stats.completed_batches==2 && stats.busy_admissions>=2);
    puts("PASS: Split reader handoff, waiting writer, nested owner, active writer and publication");
    {
        auto other=std::make_shared<Domain>(16<<20,provider);
        Common::HostMemory guest;
        Core::Memory::Memory c;
        BindHost(guest,other);
        BindMemory(c,guest,resolve,[]{return 456;});
        QuantumWindow pending;
        std::atomic<bool> opened{},close{};
        std::thread failed([&] {
            GPU::GpuBatch batch(guest);
            GPU::RunOrDeferKernel([&] {
                opened=true;
                waitUntil([&]{return close.load();});
                throw std::runtime_error("test publication failure");
            });
            try {batch.FinishAndPublish([]{});assert(false);}
            catch(const std::runtime_error&) {}
        });
        waitUntil([&]{return opened.load();});
        assert(pending.acquire(c) && pending && probe(c)==Status::Ok);
        close=true;
        failed.join();
        assert(GPU::GetStatistics(guest).poisoned);
        const auto count=visits;
        try {probe(c);assert(false);} catch(const std::runtime_error&) {}
        assert(visits==count);
        pending.reset();
        try {pending.acquire(c);assert(false);} catch(const std::runtime_error&) {}
        assert(!pending && GPU::GetStatistics(guest).cpu_grants==0);
        UnbindMemory(c);
        UnbindHost(guest);
    }
    puts("PASS: failed publication revokes a live Split reader before the next memory lookup");
    assert(q.acquire(a) && q);
    std::atomic<bool> retired{};
    std::thread retiring([&] {
        GPU::LifecycleRetirement stop(host);
        retired=true;
    });
    waitUntil([&]{
        try {assert(probe(a)==Status::Ok);}
        catch(const std::runtime_error&) {return true;}
        return false;
    });
    assert(!retired);
    const auto count=visits;
    try {WriteGuest(a,32,&value,4);assert(false);} catch(const std::runtime_error&) {}
    assert(count==visits && !retired);
    q.reset();
    retiring.join();
    assert(retired && !probe(a));
    try {q.acquire(a);assert(false);} catch(const std::runtime_error&) {}
    assert(!q && GPU::GetStatistics(host).cpu_grants==0);
    puts("PASS: retirement blocks new work, interrupts active read and write, waits for final grant");
    UnbindMemory(a); UnbindMemory(b);
    UnbindHost(host);
}
