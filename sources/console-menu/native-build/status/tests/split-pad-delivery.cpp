// SPDX-License-Identifier: GPL-2.0-or-later
#include <cassert>
#include <cstdio>
#include "split_pad_delivery.hpp"
using Ns1::SplitPad::Delivery;
using namespace std::chrono_literals;
int main() {
    constexpr auto on=NS1_SPLIT_PAD_ACTIVE;
    constexpr Delivery::Slot cell{800,1800};
    Delivery left{},right{};
    const Delivery::Clock::time_point t{};
    for(unsigned bit=0;bit<16;bit++) {
        const unsigned key=1u<<bit;
        Delivery d{};
        assert(d.sample(key,on,cell,t)==key);
        const auto retained=d.sample(0,on,{848,1848},t+1ms);
        if (!(key&0xf00f)) { assert(!retained); continue; }
        assert(retained==key);
        assert(!d.observed(792,8) && !d.observed(800,1) && !d.observed(802,32));
        assert(!d.observed(0,16) && !d.observed(UINT64_MAX-3,16));
        assert(d.observed(840,16));
        assert(!d.observed(1800,8));
        assert(!d.sample(0,on,cell,t+2ms));
    }
    assert(left.sample(1,on,cell,t)==1);
    assert(right.sample(4,on,cell,t)==4);
    assert(left.observed(1800,8));
    assert(left.sample(1,on,cell,t+5ms)==1);
    assert(!left.sample(0,on,cell,t+6ms));
    assert(right.sample(0,on,cell,t+6ms)==4);
    assert(!right.sample(0,0,cell,t+7ms));
    assert(!right.sample(0,on,cell,t+8ms));
    assert(!right.observed(800,8));
    puts("PASS: independent controller receipts, full and legacy rings, held state and neutral focus");
    Delivery d{};
    assert(d.sample(1,on,cell,t)==1);
    assert(d.sample(0,on,cell,t+1ms)==1);
    assert(!d.sample(0,on|0x10000,cell,t+2ms)); // missed overlay poll
    assert(d.sample(1,on,cell,t)==1);
    assert(d.sample(0,on,cell,t+5ms)==1);
    assert(d.sample(0,on,cell,t+254ms)==1);
    assert(!d.sample(0,on,cell,t+255ms));
    assert(d.sample(2,on,cell,t)==2);
    assert(d.sample(0,on,cell,t+1ms)==2);
    assert(!d.sample(0,on,cell,t));
    assert(d.sample(5,on,cell,t)==5);
    assert(!d.sample(0,on,cell,t+1ms));
    assert(d.sample(1,on,cell,t)==1);
    assert(d.sample(0,on,cell,t+1ms)==1);
    assert(d.sample(8,on,cell,t+2ms)==8);
    assert(!d.sample(0,0,cell,t+3ms));
    for(unsigned i=0;i<=Delivery::Slots;i++) {
        assert(d.sample(i?0:4,on,{800+i*48,1800+i*48},t+1ms*i)==4);
    }
    assert(!d.observed(800,8) && !d.observed(1800,8));
    assert(d.observed(1848,8));
    puts("PASS: tap expiry, clock reset, new focus generation, chord suppression and ring rollover");
    // A 2 s frame followed by a two-poll tap. No key was held through
    // startup. The controller is sampled 1988 ms after publication.
    constexpr auto step=NS1_SPLIT_PAD_FRAME_STEP;
    auto route=[](unsigned n){return on | ((step*n)&NS1_SPLIT_PAD_FRAME);};
    auto slow=[&](unsigned n,auto duration) {
        Delivery out{};
        assert(!out.sample(0,route(n-2),cell,t));
        assert(!out.sample(0,route(n-1),cell,t+10ms));
        assert(!out.sample(0,route(n),cell,t+10ms+duration));
        assert(out.sample(1,route(n),cell,t+31ms+duration)==1);
        assert(out.sample(0,route(n),cell,t+65ms+duration)==1);
        return out;
    };
    for(unsigned frame=2;frame<=33;++frame) {
        auto a=slow(frame,2000ms), b=a;
        auto same=route(frame);
        assert(a.sample(0,same,cell,t+4019ms)==1);
        assert(a.observed(cell.full,8));
        assert(!a.sample(0,same,cell,t+4020ms));
        assert(!a.observed(cell.legacy,8));
        assert(b.sample(0,same,cell,t+4259ms)==1);
        assert(!b.sample(0,same,cell,t+4260ms));
        assert(!b.observed(cell.full,8));
        for(auto other:{route(frame+1),same|0x10000u,same|NS1_SPLIT_PAD_MOTION,0u}) {
            auto q=slow(frame,2000ms);
            assert(!q.sample(0,other,cell,t+2600ms));
            assert(!q.sample(0,same,cell,t+2601ms));
        }
        auto newer=slow(frame,2000ms);
        assert(newer.sample(4,same,cell,t+2600ms)==4);
        assert(newer.pending==4);
    }
    puts("PASS: isolated slow frames, rollover, single receipt, newer action, focus, motion and display changes");
    for(auto interval:{20ms,250ms,2501ms,80097ms}) {
        auto a=slow(2,interval);
        assert(!a.sample(0,route(2),cell,t+interval+315ms));
    }
    auto cap=slow(2,2500ms);
    assert(cap.sample(0,route(2),cell,t+5009ms)==1);
    assert(cap.sample(0,route(2),cell,t+5064ms)==1);
    assert(!cap.sample(0,route(2),cell,t+5065ms));
    // Replay the missed OunceShell A pulse. First upload at t, next
    // upload and press at t+2473 ms. The app polls at +2516 ms.
    for (unsigned frame=2;frame<=33;++frame) {
        Delivery q{};
        auto same=route(frame);
        assert(!q.sample(0,route(frame-2),cell,t-1ms));
        assert(!q.sample(0,route(frame-1),cell,t));
        assert(q.sample(1,same,cell,t+2473ms)==1);
        assert(q.sample(0,same,cell,t+2508ms)==1);
        auto expired=q;
        assert(expired.sample(0,same,cell,t+5007ms)==1);
        assert(!expired.sample(0,same,cell,t+5008ms));
        for (auto other:{route(frame+1),same|0x10000u,same|NS1_SPLIT_PAD_MOTION,0u}) {
            auto cancelled=q;
            assert(!cancelled.sample(0,other,cell,t+4974ms));
            assert(!cancelled.sample(0,same,cell,t+4989ms));
        }
        assert(q.sample(0,same,cell,t+4974ms)==1);
        assert(q.sample(0,same,cell,t+4989ms)==1);
        assert(q.observed(cell.full,8));
        assert(!q.observed(cell.legacy,8));
        assert(!q.sample(0,same,cell,t+4990ms));
    }
    puts("PASS: OunceShell 2516 ms receipt, bounded from release and cancelled on reroute");
    auto reset=slow(2,2000ms);
    assert(!reset.sample(0,route(2),cell,t+2040ms));
    puts("PASS: no extension at normal cadence, through startup stalls, or past one capped frame");
}
