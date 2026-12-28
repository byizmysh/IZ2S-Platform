// SPDX-License-Identifier: GPL-3.0-or-later
#include "split_vi2.hpp"
#include <cassert>
#include <cstdio>
#include <thread>

using namespace Ns1;

struct TestSpace final : SplitSpace {
    using SplitSpace::SplitSpace;
    std::array<bool,128> mapped{};
    unsigned live{};
    bool& Slot(uint64_t at) {
        assert(at>=(8ull<<30) && at<(1ull<<34) && !(at&((64ull<<20)-1)));
        return mapped[(at-(8ull<<30))>>26];
    }
    uint64_t Attach(uint64_t at,uint64_t cpu,uint64_t) override {
        if(cpu==0xbad000)return 0;
        assert(!Slot(at));
        Slot(at)=true;
        ++live;
        return cpu;
    }
    void Detach(uint64_t at,uint64_t,uint64_t) override {
        assert(live && Slot(at));
        Slot(at)=false;
        --live;
    }
};

static void TestSegmentedTargets() {
    // Keep real CPU blocks disjoint and reverse their order. Clear two
    // 1080p views twice, then prove the release follows all six slices.
    constexpr unsigned block=4u<<20,span=1920*1152*4;
    struct Memory {
        std::unique_ptr<uint8_t[]> bytes{new uint8_t[8*block]};
        unsigned reads{},writes{};
        uint64_t fail{};
        bool ReadBlock(uint64_t at,void* out,size_t size) {
            if(at==fail || at>=8*block || size>8*block-at)return false;
            std::memcpy(out,bytes.get()+at,size);
            ++reads;
            return true;
        }
        bool WriteBlock(uint64_t at,const void* in,size_t size) {
            if(at>=8*block || size>8*block-at)return false;
            std::memcpy(bytes.get()+at,in,size);
            ++writes;
            return true;
        }
    } m;
    std::memset(m.bytes.get(),0x33,8*block);
    constexpr uint64_t va=0x200000000ull;
    TestSpace vm;
    assert(vm.Map(va,4096,4096,1));
    for(unsigned i=0;i<2;++i) {
        assert(vm.Map(va+0x1000000+i*block,(7-i)*block,block,2+i,3));
        assert(vm.Map(va+0x2000000+i*block,(4-i)*block,block,5+i));
    }
    const uint32_t commands[]={
        0x20010000,0xc797,0x20090200,2,0x2000000,1920,1080,0xd5,0x40,1,0,0,
        0x200203fd,1920u<<16,1080u<<16,0x2002035b,1920u<<16,1080u<<16,
        0x20040360,0x3f6bebec,0x3f6bebec,0x3f6bebec,0x3f800000,
        0x8010043e,0x80010651,0x200503f8,2,0x1000000,0x16,0x40,0x21c000,
        0x8001054e,0x2003048a,1920,1080,1,0x20010364,0x3f800000,0x80000368,
        0x803f0674,0x805a0368,0x80020674,0x803c0674,
        0x200406c0,2,1024,0x7a,0x1000f010,0x800003e0
    };
    std::memcpy(m.bytes.get()+4096,commands,sizeof commands);
    const uint32_t entry[]={0,2|((sizeof(commands)/4)<<10)|0x200};
    SplitQueue queue;
    auto reject=[&] {
        assert(!vm.ExecuteReleases(m,entry,1,&queue) && !m.writes && !queue.state);
    };
    reject(); // absent final depth range
    assert(vm.Map(va+0x1800000,5*block,block,4,3));
    reject(); // absent final color range
    assert(vm.Map(va+0x2800000,4*block,block,7));
    reject(); // repeats the first CPU block
    assert(vm.Exact(va+0x2800000,block,true));
    assert(vm.Map(va+0x2800000,5*block,block,7));
    reject(); // overlapping depth and color tail
    assert(vm.Exact(va+0x2800000,block,true));
    assert(vm.Map(va+0x2800000,2*block,block,7));
    m.fail=2*block;reject();
    m.fail=0;m.reads=0;
    assert(vm.ExecuteReleases(m,entry,1,&queue));
    assert(m.reads==7 && m.writes==7 && m.bytes[4096+1024]==0x7a);
    for(unsigned i=0;i<span;i+=4) {
        const unsigned y=(i/(1920*4*128))*128+((i/512)%16)*8+
                         ((i/128)%2)*4+(i/16)%4;
        unsigned z=0,c=0;
        std::memcpy(&z,&m.bytes[(7-i/block)*block+i%block],4);
        std::memcpy(&c,&m.bytes[(4-i/block)*block+i%block],4);
        assert(z==(y<1080?0x5affffffu:0x33333333u));
        assert(c==(y<1080?0xffebebebu:0x33333333u));
    }
    assert(m.bytes[2*block+span%block]==0x33 && m.bytes[5*block+span%block]==0x33);
    vm.Close();
    puts("PASS: segmented surfaces, separate CPU blocks, gaps, alias rejection and atomic validation");
}

static void TestDescriptorFifo() {
    SplitQueue::State s{};
    unsigned k=0;
    auto emit=[&](__uint128_t v){
        s.code[k++]=uint32_t(v>>64);
        s.code[k++]=uint32_t(v>>32);
        s.code[k++]=uint32_t(v);
    };
    auto field=[](unsigned v,unsigned bit){return __uint128_t(v)<<bit;};
    const auto nop=field(24,15)|field(24,20)|field(24,25)|
                   field(24,51)|field(24,56)|field(24,61);
    auto pair=[&](unsigned method,bool both=true) {
        emit(nop|field(method|0x1000,30)|field(5,82)|field(3,85)|field(both?4:0,92));
    };
    for(unsigned count:{2,3}) {
        k=0;
        pair(0x154);
        emit(nop|field(0x158,30)|field(count,66)|field(5,82)|field(6,85));
        const unsigned barrier=k;
        emit(nop|field(7,10)|field(25,20)|field(26,25)|field(0x1000,30)|field(1,66));
        pair(0xd20);
        if(count==3)pair(0xd22,false);
        emit(nop|1);emit(nop);
        s.length[0]=k;
        uint32_t args[]={2,4092,42};
        unsigned reads=0;
        bool deny=false;
        auto read=[&](uint64_t va,void* out,unsigned bytes) {
            assert(va==0x200000ffcul+reads*4 && bytes==4);
            const uint32_t word=0x7700+reads++;
            if(deny && reads==2)return false;
            std::memcpy(out,&word,4);
            return true;
        };
        auto run=[&](unsigned n=2,unsigned budget=40) {
            reads=0;
            auto reject=[](unsigned){return false;};
            return s.Run(0,args,n,budget,reject,reject,read);
        };
        assert(run() && reads==count);
        assert(s.graphics[0xd20]==0x7700 && s.graphics[0xd21]==0x7701);
        if(count==3)assert(s.graphics[0xd22]==0x7702);
        assert(!run(3) && !reads);
        assert(!run(2,4) && !reads);
        args[0]=256;assert(!run() && !reads);args[0]=2;
        args[1]=4093;assert(!run() && !reads);args[1]=4092;
        deny=true;assert(!run() && reads==2);deny=false;
        s.code[barrier]^=4;assert(!run() && !reads);s.code[barrier]^=4;
        s.code[3]^=32;assert(!run() && !reads);s.code[3]^=32;
        assert(run());
        unsigned budget=40;
        assert(!s.Run(0,args,2,budget));
        assert(!s.Set(0x154,2) && !s.Emit(0x158,2));
    }
    puts("PASS: descriptor FIFO, load barrier, split pages, denied reads and budget limits");
}

static void TestReleases() {
    struct Memory {
        std::array<uint32_t,2048> words{};
        bool ReadBlock(uint64_t at,void* out,size_t size) {
            if(at<4096 || at>=12288 || size>12288-at)return false;
            std::memcpy(out,&words[(at-4096)/4],size);
            return true;
        }
        bool WriteBlock(uint64_t at,const void* data,size_t size) {
            if(at<4096 || at>=12288 || size>12288-at)return false;
            std::memcpy(&words[(at-4096)/4],data,size);
            return true;
        }
    } m;
    {
        TestSpace space;
        constexpr uint64_t va=0x10c70000,alias=0x11870000,bytes=4ull<<20;
        for(unsigned i=1;i<=6;++i)assert(SplitSpace::ViewKind(i,i)==i);
        assert(!SplitSpace::ViewKind(7,7) && !SplitSpace::ViewKind(3,6));
        assert(!SplitSpace::ViewKind(0,0) && !SplitSpace::ViewKind(259,259));
        assert(!space.Map(va,4096,bytes,8,0) && !space.Map(va,4096,bytes,8,7));
        assert(space.Map(va,4096,bytes,8) && space.Map(alias,4096,bytes,8,3));
        assert(space.live==2 && !space.Map(alias+4096,4096,4096,8,3));
        assert(space.ChangeKind(alias+4096,4096,2)==2);
        assert(space.ChangeKind(alias+bytes-4096,4096,5)==5);
        assert(!space.ChangeKind(alias+bytes-4096,8192,1));
        assert(!space.ChangeKind(alias,0,6) && !space.ChangeKind(alias,4096,256));
        assert(!space.ChangeKind(alias+1,4096,2) && !space.ChangeKind(alias,4097,3));
        assert(!space.ChangeKind(UINT64_MAX-4095,8192,2));
        assert(space.ChangeKind(alias,bytes,3)==3 && space.live==2);
        // The command list lives in one backing. Submit through the alias
        // and target the original address. Only the original survives unmap.
        const uint32_t cmds[]={0x20010000,0xc797,0x80000451,0x200406c0,0,uint32_t(va+256),42,0x1000f010,0x800003e0};
        std::memcpy(m.words.data(),cmds,sizeof cmds);
        uint32_t list[]={uint32_t(alias),(9<<10)|0x200};
        assert(space.ExecuteReleases(m,list,1) && m.words[64]==42);
        assert(!space.Exact(alias,4096,true) && space.Exact(alias,bytes,true));
        assert(space.live==1 && space.Holds(8) && !space.ChangeKind(alias,4096,2));
        m.words[64]=0;
        assert(!space.ExecuteReleases(m,list,1) && !m.words[64]);
        list[0]=uint32_t(va);
        assert(space.ExecuteReleases(m,list,1) && m.words[64]==42);
        assert(space.Exact(va,bytes,true) && !space.Holds(8));
        space.Close();
        assert(!space.live && !space.Map(va,4096,bytes,8,3));
        m.words={};
        puts("PASS: uncompressed graphics aliases, partial kind changes and independent release");
    }
    {
        // Both guest mappings have identical low 32 bits. Execute a real
        // release from each and check that the high bits select its owner.
        TestSpace space(SplitSpace::user_limit),legacy;
        constexpr uint64_t lo=0x200000000ull,hi=0xbf00000000ull;
        assert(!legacy.Map(hi,4096,4096,1));
        assert(space.Map(lo,4096,4096,1) && space.Map(hi,8192,4096,2));
        const uint32_t cmds[]={0x20010000,0xc797,0x80000451,0x200406c0,2,256,42,0x1000f010,0x800003e0};
        std::memcpy(m.words.data(),cmds,sizeof cmds);
        std::memcpy(m.words.data()+1024,cmds,sizeof cmds);
        m.words[1028]=0xbf;m.words[1030]=83;
        uint32_t list[]={0,0xbf|(9<<10)|0x200};
        assert(space.ExecuteReleases(m,list,1) && m.words[1088]==83 && !m.words[64]);
        list[1]=2|(9<<10)|0x200;
        assert(space.ExecuteReleases(m,list,1) && m.words[64]==42 && m.words[1088]==83);
        assert(!space.Map(SplitSpace::base-4096,4096,8192,3));
        assert(!space.Map(SplitSpace::user_limit-4096,4096,8192,3));
        assert(!space.Map(UINT64_MAX-4095,4096,4096,3));
        assert(space.Exact(hi,4096,true));
        assert(space.Map(SplitSpace::user_limit-4096,8192,4096,3));
        list[1]=0xbf|(9<<10)|0x200;
        assert(!space.ExecuteReleases(m,list,1));
        space.Close();
        assert(!space.live);
        m.words={};
        puts("PASS: high GSV addresses, distinct private slots, signal hole, stale mapping and upper boundary");
    }
    {
        // The WSI rejects out-of-range IDs even if the frame was copied.
        constexpr auto reply=SplitSpace::DisplayReply(0x100000002ull);
        constexpr auto id=~uint32_t(reply[1]);
        static_assert(reply[0]==7 && reply[1]>>32==1 && id>=0xc0 && id<=0x11f);
        static_assert(reply[2]==0x100000002ull);
        constexpr auto addr=SplitSpace::base+uint64_t(id)*SplitSpace::stride;
        TestSpace a,b;
        assert(a.Map(0x200000000ull,4096,4096,1) && b.Map(0x200000000ull,4096,4096,1));
        auto& w=m.words;
        w={0x2004c004,uint32_t(addr>>32),uint32_t(addr),2,0x1004,
           0x20010000,0xc797,0x80000451,0x200406c0,2,256,123,0x1000f010,0x800003e0};
        const uint32_t entry[]={0,2|(14<<10)|0x200};
        SplitQueue q;
        auto session=std::make_shared<int>(0);
        assert(!a.ExecuteReleases(m,entry,1,&q));
        a.PublishRelease(session,reply[2]);
        assert(!b.ExecuteReleases(m,entry,1,&q));
        auto reject=[&](int i,uint32_t value){
            auto old=w[i];w[i]=value;w[64]=0;
            assert(!a.ExecuteReleases(m,entry,1,&q) && w[64]==0);
            w[i]=old;
        };
        reject(0,0x2003c004);reject(1,w[1]+1);reject(2,w[2]+4096);
        reject(3,3);reject(3,0x80000002u);reject(4,4);
        a.PublishRelease(std::make_shared<int>(0),reply[2]+1);
        reject(3,3);
        assert(a.ExecuteReleases(m,entry,1,&q) && w[64]==123);
        w[3]=UINT32_MAX;
        assert(a.ExecuteReleases(m,entry,1,&q));
        session.reset();
        assert(!a.ExecuteReleases(m,entry,1,&q));
        a.Close();b.Close();w={};
        puts("PASS: VI2 release ID, reacquisition, delayed and stale signals, VM isolation");
    }
    TestSpace queue;
    constexpr uint64_t va=0x200000000ull;
    assert(queue.Map(va,4096,8192,1));
    const uint32_t entry[]={0,2|(9<<10)|0x200,8192,2|(1<<10)|0x200};
    auto& w=m.words;
    w={0x20010000,0xc797,0x80000451,0x200406c0,2,256,99,0x1000f010,0x800003e0};
    w[63]=123;w[65]=456;
    assert(!queue.ExecuteReleases(m,entry,0));
    assert(!queue.ExecuteReleases(m,entry,17));
    assert(!queue.ExecuteReleases(m,entry,2));
    assert(!w[64]);
    for(auto index:{0,1,2,3,4,5,7,8}) {
        w[index]^=1;
        assert(!queue.ExecuteReleases(m,entry,1));
        assert(!w[64]);
        w[index]^=1;
    }
    assert(queue.ExecuteReleases(m,entry,1) && w[64]==99);
    w[6]=100;
    assert(queue.ExecuteReleases(m,entry,1) && w[64]==100);
    assert(w[63]==123 && w[65]==456);
    // SET_FALCON04 is local mailbox state. A second channel with the same
    // virtual key must never observe or acknowledge the first one's update.
    SplitQueue::State mailbox{},other{};
    mailbox.graphics[0xd01]=0x71;
    mailbox.graphics[0xd02]=0xf0;
    assert(mailbox.Emit(0x8c4,123) && mailbox.graphics[0xd00]==1);
    assert(mailbox.settings[0].bits==0x70 && mailbox.settings[0].key==123);
    mailbox.graphics[0xd02]=0x10;
    mailbox.graphics[0xd01]=0;
    assert(mailbox.Emit(0x8c4,123) && mailbox.settings[0].bits==0x60);
    assert(!other.settings[0].used && other.graphics[0xd00]==0);
    assert(!mailbox.Emit(0x884,123));
    assert(!mailbox.Set(0x5aa,0x00040004) && mailbox.Set(0x5aa,0x00030003));
    assert(!mailbox.Set(0x5e5,0x00010001) && mailbox.Set(0x5e5,0x00020002));
    const uint32_t huge[]={0,2|(8192<<10)|0x200,0,2|(9<<10)|0x200};
    assert(!queue.ExecuteReleases(m,huge,2));
    {
        // Match the 33 + 10726 + 9 word shape of the guest submission.
        // Exercise both sides of the aggregate limit before any callback.
        struct Block {
            std::array<uint32_t,SplitQueue::max_words+2> data{};
            unsigned reads{};
            bool ReadBlock(uint64_t addr,void* p,size_t size) {
                ++reads;
                assert(addr>=4096 && addr+size<=4096+sizeof(data));
                std::memcpy(p,reinterpret_cast<uint8_t*>(data.data())+addr-4096,size);
                return true;
            }
            bool WriteBlock(uint64_t addr,const void* p,size_t size) {
                assert(addr==4096 && size==4);
                std::memcpy(data.data(),p,size);
                return true;
            }
        } block;
        TestSpace large;
        assert(large.Map(va,4096,0x11000,1));
        SplitQueue batch;
        auto submit=[&](uint32_t payload,bool corrupt=false) {
            block.reads=0;
            auto& a=block.data;
            a.fill(0x80000014); // reference updates
            a[0]=0x20010000; a[1]=0xc797;
            const uint32_t end[]={0x20010000,0xc797,0x80000451,0x200406c0,2,0,71,0x1000f010,0x800003e0};
            std::memcpy(a.data()+33+payload,end,sizeof(end));
            if(corrupt)a[33+payload+8]=0x800003e1;
            const uint32_t list[]={0,0x202|(33<<10),33*4,0x202|(payload<<10),
                                   4*(33+payload),0x202|(9<<10)};
            return large.ExecuteReleases(block,list,3,&batch);
        };
        assert(submit(10726) && block.data[0]==71);
        assert(submit(SplitQueue::max_words-42) && block.data[0]==71);
        assert(!submit(SplitQueue::max_words-41) && !block.reads);
        assert(!submit(10726,true) && block.data[0]==0x20010000);
        puts("PASS: 10768 word batch, 64 KiB limit, oversize rejected before read and suffix rollback");
    }
    // Long non-incrementing inline data, a real two-instruction state
    // macro, a compute window and a separate terminal queue entry.
    SplitQueue first,second;
    w.fill(0);
    unsigned k=0;
    auto push=[&](std::initializer_list<unsigned> data){for(auto v:data)w.at(k++)=v;};
    auto instruction=[&](unsigned method,bool emit){
        __uint128_t ins=emit?1:0;
        for(unsigned shift:{0,36}) {
            for(unsigned bit:{15,20,25})ins|=__uint128_t(24)<<(shift+bit);
        }
        if(emit)ins|=(__uint128_t(method)<<30)|(__uint128_t(5)<<82)|(__uint128_t(3)<<85);
        push({uint32_t(ins>>64),uint32_t(ins>>32),uint32_t(ins)});
    };
    push({0x20010000,0xc797,0x20020047,0,0,0xa0070045,0});
    const auto program=k;
    instruction(0xd11,true);
    instruction(0,false);
    push({0xa0010e00,1234,0x200308e0});
    push({2048,2,0x900,0xa20108e3,0});
    const unsigned payload=k;
    for(unsigned i=0;i<512;++i)w[k++]=i+17;
    push({0xa0030141,0x400|3,50,51,0x20012000,0xc7c0,0x200220a8,2,7});
    const auto boundary=k;
    push({0x20010000,0xc797,0x80000451,0x200406c0,2,0x1200,555,0x1000f010,0x800003e0});
    const uint32_t pair[]={0,2|(boundary<<10)|0x200,4*boundary,2|(9<<10)|0x200};
    w[575]=93;
    assert(k<575);
    assert(queue.ExecuteReleases(m,pair,2,&first));
    assert(first.state && !second.state && first.state->graphics[0xd11]==1234);
    assert(first.state->compute[0xa9]==7 && first.state->roots[3][2]==51);
    assert(w[575]==93 && w[0x1200/4]==555);
    for(unsigned i=0;i<512;++i)assert(w[0x900/4+i]==17+i);
    w[program+7]=4321;
    w[payload]=72;
    w[boundary+7]^=1;
    assert(!queue.ExecuteReleases(m,pair,2,&first));
    assert(first.state->graphics[0xd11]==1234 && w[0x900/4]==17);
    w[boundary+7]^=1;
    assert(queue.ExecuteReleases(m,pair,2,&second));
    assert(first.state->graphics[0xd11]==1234 && second.state->graphics[0xd11]==4321);
    w[program+2]|=2; // no predicate support
    assert(!queue.ExecuteReleases(m,pair,2,&first));
    w[program+2]^=2;
    // NVK sends one zero when a macro doesn't read a parameter.
    SplitQueue::State noArgs=*first.state;
    noArgs.code[0]&=~(15u<<(85-64)); // remove the LOAD0 output
    unsigned left=12;
    uint32_t args[]={0,0};
    assert(noArgs.Run(0,args,1,left));
    assert(!noArgs.Run(0,args,2,left));
    args[0]=42;
    assert(!noArgs.Run(0,args,1,left));
    // Replace the first instruction with an unconditional branch to itself.
    w[program]=w[program+3];
    w[program+1]=w[program+4]|(0x8000u>>2);
    w[program+2]=w[program+5]|(24u<<10);
    SplitQueue::State loop=*first.state;
    std::memcpy(loop.code.data(),w.data()+program,12);
    unsigned fuel=17;
    assert(!loop.Run(0,&w[program+7],1,fuel) && !fuel);
    assert(!queue.ExecuteReleases(m,pair,2,&first));
    assert(first.state->graphics[0xd11]==1234 && second.state->graphics[0xd11]==4321);
    puts("PASS: staged channel state, bounded macros, inline CB uploads, two-entry isolation");
    // The driver sets the two classes during initialization. A later
    // submission binds tables without repeating the class headers.
    k=0;
    push({0x2003255d,2,0x200,7,0x80002091,0x2003055d,2,0x200,7,0x8000050a,
          0x20032557,2,0x600,3,0x80002509,0x20030557,2,0x600,3,0x80000509});
    push({0x20010000,0xc797,0x80000451,0x200406c0,2,0x1200,99,0x1000f010,0x800003e0});
    uint32_t entries[]={0,2|(20<<10)|0x200,80,2|(9<<10)|0x200};
    SplitQueue unbound;
    assert(!queue.ExecuteReleases(m,entries,2,&unbound) && !unbound.state);
    assert(queue.ExecuteReleases(m,entries,2,&first));
    assert(w[0x1200/4]==99);
    for(unsigned i=0;i<2;i++) {
        assert(first.state->pools[i][1].address==va+0x200);
        assert(first.state->pools[i][0].address==va+0x600);
        assert(first.state->pools[i][1].count==8 && first.state->pools[i][0].count==4);
        assert(first.state->pools[i][0].generation==2 && !second.state->pools[i][0].count);
    }
    auto invalid=[&](unsigned idx,uint32_t bad){
        auto old=w[idx];w[idx]=bad;w[0x1200/4]=42;
        assert(!queue.ExecuteReleases(m,entries,2,&first));
        assert(first.state->pools[0][0].generation==2 && w[0x1200/4]==42);
        w[idx]=old;
    };
    invalid(2,0x2000);
    invalid(2,0x201);
    invalid(3,0x400000);
    invalid(13,0x100000);
    invalid(14,0x20012509);
    invalid(28,0x800003e1);
    puts("PASS: persistent class selection, descriptor tables and transactional rebinding");
    // OunceVK copy followed by a zero-length wait and the report.
    k=0;
    push({0x20018040,0,0x800020a6,0x80002509,0x80002091,
          0x20020509,0,0,0x80100369,
          0x20088100,2,0x800,2,0x1000,64,64,64,3,
          0x838680c0,0x20028106,0,0,0x858680c0,
          0x80102087,0x80002014,0x80002044,0x80042087,0x800024a2,
          0x801025a6,0x80000014,0x8000015b,0x800020a6});
    assert(k==32);
    push({0x20010000,0xc797,0x80000451,0x200406c0,2,0x1200,99,0x1000f010,0x800003e0});
    uint32_t dma[]={0,2|(32<<10)|0x200,128,2|(9<<10)|0x200};
    auto src=w.data()+0x800/4,dst=w.data()+0x1000/4;
    for(unsigned j=0;j<48;j++)src[j]=123+j;
    auto reject_copy=[&](unsigned idx,uint32_t value) {
        auto saved=w[idx];w[idx]=value;
        auto before=w;
        assert(!queue.ExecuteReleases(m,dma,2,&first));
        assert(before==w && !first.state->copy[6] && !first.state->cache_epoch);
        w[idx]=saved;
    };
    reject_copy(10,0x100);
    reject_copy(13,0x800);
    reject_copy(13,0x1f80);
    reject_copy(14,65);
    reject_copy(17,UINT32_MAX);
    reject_copy(18,0x878680c0);
    reject_copy(20,1);
    reject_copy(23,0x81002087);
    reject_copy(23,0x81000087); // C797 reserved bits
    reject_copy(27,0x800204a2);
    reject_copy(27,0x800224a2);
    reject_copy(40,0x800003e1);
    dst[-1]=7;dst[48]=9;
    assert(queue.ExecuteReleases(m,dma,2,&first));
    assert(std::memcmp(src,dst,192)==0 && dst[-1]==7 && dst[48]==9);
    assert(w[0x1200/4]==99 && first.state->cache_epoch && !second.state->cache_epoch);
    puts("PASS: bounded pitched copy, cache barriers, wait and malformed suffix rollback");
    const auto initial_epoch=first.state->cache_epoch;
    w[23]=0x80140087; // C797 shader data flush + invalidate
    assert(queue.ExecuteReleases(m,dma,2,&first));
    assert(first.state->cache_epoch==initial_epoch*2 && !second.state->cache_epoch);
    w[27]=0x800004a2;
    assert(queue.ExecuteReleases(m,dma,2,&first));
    w[27]=0x801104a2;
    assert(queue.ExecuteReleases(m,dma,2,&first));
    assert(first.state->cache_epoch==initial_epoch*4 && !second.state->cache_epoch);
    puts("PASS: C797 and C7C0 texture invalidation, single tag, all tags and reserved bits");
    puts("PASS: shader cache barriers on both subchannels, unknown bits and scope");
    // OunceVK binds all eight color surfaces, including disabled ones.
    k=0;
    push({0x200203fd,1920u<<16,1080u<<16});
    for(unsigned rt=0;rt<8;rt++) {
        push({0x20090200+16*rt,2,0x1000+rt*0x100,8,8,0xd5,0,1,0,0,0x80000678+rt});
    }
    push({0x8000054e,0x80000564,0x200804aa,2,0x1800,32,4,0,0,0,0,
          0x20010574,1,0x20010651,1,0x8010043e,0x20040360,1,2,3,4,0x2002035b,8u<<16,8u<<16});
    unsigned state_words=k;
    push({0x200406c0,2,0x1200,102,0x1000f010,0x800003e0});
    uint32_t targets[]={0,2|(state_words<<10)|0x200,4*state_words,2|(6<<10)|0x200};
    auto reject_target=[&](unsigned idx,uint32_t value){
        unsigned saved=w[idx];w[idx]=value;
        auto before=w;
        assert(!queue.ExecuteReleases(m,targets,2,&first));
        assert(before==w && first.state->graphics[0x3fd]==0);
        w[idx]=saved;
    };
    reject_target(4,256);
    reject_target(3+7*11,0x20090271);
    reject_target(91,0x8002054e);
    reject_target(92,0x80400564);
    reject_target(94,256);
    reject_target(103,7);
    reject_target(105,3);
    reject_target(106,0x8002043e);
    reject_target(106,0x80000674);
    reject_target(state_words+5,0x800003e1);
    assert(queue.ExecuteReleases(m,targets,2,&first));
    auto& regs=first.state->graphics;
    assert(regs[0x3fd]==(1920u<<16) && regs[0x3fe]==(1080u<<16) && regs[0x271]==0x1700);
    assert(regs[0x363]==4 && regs[0x4ab]==0x1800 && !second.state->graphics[0x271]);
    assert(w[0x1200/4]==102 && !first.state->Set(0x674,0));
    puts("PASS: isolated C797 color targets, clip, clear state and reserved encodings");
    // Two updates to a 2x2 GOB layer. Nonzero x/y, padded source rows,
    // partial 16-byte lines, and a 64-byte boundary in each row.
    k=0;
    push({0x200181c2,0x33210,0x20088100,2,0x800,2,0x1000,88,128,19,10,
          0x200581c3,0x1010,32,16,1,0,0x200281d3,3,4,0x868680c0,
          0x20088100,2,0xc00,2,0x1000,8,128,2,2,
          0x200281d3,28,1,0x868680c0});
    auto tiled_words=k;
    push({0x200406c0,2,0x1800,77,0x1000f010,0x800003e0});
    uint32_t tiles[]={0,2|(tiled_words<<10)|0x200,tiled_words*4,2|(6<<10)|0x200};
    auto* in=reinterpret_cast<uint8_t*>(src);
    auto* out=reinterpret_cast<uint8_t*>(dst);
    for(unsigned i=0;i<2048;++i)in[i]=uint8_t(i%251);
    std::memset(out,0xad,2048);
    auto reject_tile=[&](unsigned idx,uint32_t value){
        unsigned saved=w[idx];w[idx]=value;
        auto before=w;
        assert(!queue.ExecuteReleases(m,tiles,2,&first));
        assert(before==w && !first.state->tiled.layout[0]);
        w[idx]=saved;
    };
    reject_tile(1,0x33211);
    reject_tile(1,0x133210);
    reject_tile(4,0x1000);
    reject_tile(6,0x1c00);
    reject_tile(7,75);
    reject_tile(7,UINT32_MAX);
    reject_tile(9,UINT32_MAX);
    reject_tile(12,0x1060);
    reject_tile(13,31);
    reject_tile(14,UINT32_MAX);
    reject_tile(15,2);
    reject_tile(16,1);
    reject_tile(18,14);
    reject_tile(19,7);
    reject_tile(20,0x868780c0);
    reject_tile(tiled_words+5,0x800003e1);
    assert(queue.ExecuteReleases(m,tiles,2,&first));
    // Independent GOB traversal order from Turing Color2D.
    const unsigned columns[]={0,16,0,16,32,48,32,48};
    for(unsigned i=0;i<2048;++i) {
        const unsigned j=i/64%8;
        const unsigned x=(i/1024)*64+columns[j]+i%16;
        const unsigned y=(i/512%2)*8+((j/2)&1)*4+(i/16)%4;
        uint8_t expected=0xad;
        if(x>=12 && x<88 && y>=4 && y<14)expected=in[(y-4)*88+x-12];
        if(x>=112 && x<120 && y>=1 && y<3)expected=in[1024+(y-1)*8+x-112];
        assert(out[i]==expected);
    }
    assert(w[0x1800/4]==77 && !second.state->tiled.layout[0]);
    assert(first.state->tiled.layout[0]==0x1010);
    // Byte mode ignores any stale component mapping.
    w[1]=0;w[13]=128;w[20]=w[tiled_words-1]=0x828680c0;
    assert(queue.ExecuteReleases(m,tiles,2,&first));
    assert(out[131]==in[0] && out[132]==in[1] && out[92]==in[1024]);
    puts("PASS: Turing 2D partial uploads, repeated destination, pitch, padding and rollback");
    // A 1080p attachment plus a UI atlas fits 16 MiB of destination
    // memory. Their transient input spans must not be charged twice.
    {
        struct Bulk {
            unsigned reads{},maxRead{},stores{},fail{},atlas{};
            bool ReadBlock(uint64_t at,void* out,size_t bytes) {
                if(at==4096 && bytes<=256) {
                    std::memcpy(out,commands,bytes);
                    return true;
                }
                if(at>=0x1100000) {
                    if(++reads==fail)return false;
                    if(bytes>maxRead)maxRead=bytes;
                    if(bytes>4096)return false;
                    std::memset(out,(at>=0x1a00000)?0x75:0x67,bytes);
                }else std::memset(out,0,bytes);
                return true;
            }
            bool WriteBlock(uint64_t at,const void* in,size_t size) {
                ++stores;
                const auto* p=static_cast<const uint8_t*>(in);
                if(at==0x10000)return size==1920u*1152*4 && p[0]==0x67;
                if(at==0x900000) {
                    ++atlas;
                    return size==1024u*1024*4 && p[0]==0x75 && p[size-1]==0x75;
                }
                return size==4 && at==0xe00000;
            }
            uint32_t commands[64]{};
        } big;
        TestSpace space;
        SplitQueue channel;
        assert(space.Map(va,4096,0x2000000,1));
        channel.selected[0]=true;
        unsigned used=0;
        auto transfer=[&](unsigned source,unsigned dest,unsigned width,unsigned height) {
            const uint32_t batch[]={0x200181c2,0x33210,0x20088100,2,source-4096,2,dest-4096,
                                     width*4,width*4,width,height,
                                     0x200581c3,0x1040,width,height,1,0,0x200281d3,0,0,0x868680c0};
            for(auto word:batch)big.commands[used++]=word;
        };
        transfer(0x1100000,0x10000,1920,1080);
        transfer(0x1a00000,0x900000,1024,1024);
        for(auto word:{0x200406c0u,2u,0xdff000u,17u,0x1000f010u})big.commands[used++]=word;
        const uint32_t job[]={0,2|(used<<10)|0x200};
        big.fail=2200;
        assert(!space.ExecuteReleases(big,job,1,&channel) && big.reads==big.fail && !big.stores);
        big.reads=big.fail=0;
        assert(space.ExecuteReleases(big,job,1,&channel));
        assert(big.maxRead==4096 && big.reads==1080*2+1024 && big.stores==3 && big.atlas==1);
        space.Close();
    }
    puts("PASS: 1080p surface and atlas in one batch, short final chunk and late read failure");
    // All legal GOB heights. Independently walk vertical GOBs first,
    // then columns and rows of blocks. A one-row tail still occupies
    // a complete group, which must fit the submission budget.
    for(unsigned level=0;level<=5;++level) {
        using Surface=SplitQueue::State::TiledDestination;
        Surface surface{};
        Surface::Rect rect{};
        const unsigned gobs=1u<<level,h=8*gobs+1;
        surface.layout={0x1000+16*level,192,h,1,0};
        const std::array<uint32_t,8> cmd={0,0,0,0,192,192,192,h};
        const unsigned allocation=2*3*gobs*512,charge=allocation+h*192;
        assert(!surface.Plan(cmd,false,charge-1,rect));
        assert(surface.Plan(cmd,false,charge,rect));
        assert(rect.dst_bytes==allocation && rect.src_bytes==192*h);
        unsigned offset=0;
        for(unsigned by=0;by<2;by++)
            for(unsigned bx=0;bx<3;bx++)
                for(unsigned gy=0;gy<gobs;gy++)
                    for(unsigned j=0;j<8;j++)
                        for(unsigned row=0;row<4;row++)
                            for(unsigned dx=0;dx<16;dx++,offset++){
                                unsigned x=64*bx+columns[j]+dx;
                                unsigned y=8*(by*gobs+gy)+(j&2)*2+row;
                                assert(rect.Offset(x,y)==offset);
                            }
        assert(offset==allocation);
    }
    puts("PASS: all six GOB heights, vertical groups, partial final rows and staging limits");
    // Execute a short loop and a merge, followed by a delayed end.
    SplitQueue::State ops{};
    auto encode=[&](unsigned op,unsigned d,unsigned a,unsigned b,unsigned imm,unsigned emit=0,bool end=false){
        __uint128_t u=__uint128_t(op)<<10|__uint128_t(d)<<15|__uint128_t(a)<<20|
            __uint128_t(b)<<25|__uint128_t(imm)<<30|__uint128_t(24)<<51|
            __uint128_t(24)<<56|__uint128_t(24)<<61|unsigned(end);
        if(emit)u|=__uint128_t(emit)<<66|__uint128_t(6)<<82|__uint128_t(1)<<85;
        unsigned i=ops.length[0]; ops.length[0]+=3;
        ops.code[i]=uint32_t(u>>64);ops.code[i+1]=uint32_t(u>>32);ops.code[i+2]=uint32_t(u);
    };
    encode(23,24,28,24,2);
    encode(0,1,1,25,2,0xd1c);
    encode(16,2,24,1,(5<<10)|(3<<5)|1,0xd1d);
    encode(10,3,2,25,5,0xd1e,true);
    encode(17,4,3,1,0,0xd1f);
    unsigned steps_left=16;uint32_t repeats=4;
    assert(ops.Run(0,&repeats,1,steps_left) && steps_left==8);
    assert(ops.graphics[0xd1c]==8 && ops.graphics[0xd1d]==128 &&
           ops.graphics[0xd1e]==4 && ops.graphics[0xd1f]==~0u);
    repeats=UINT32_MAX;
    assert(!ops.Run(0,&repeats,1,steps_left));
    assert(!ops.Emit(0x142,7) && !ops.Emit(0x141,0x8000ff00));
    assert(!ops.Emit(0x141,0xff03) && ops.Emit(0x141,0xfc03) && ops.Emit(0x142,123));
    assert(ops.roots[3][63]==123 && !ops.Emit(0x142,124));
    assert(ops.Emit(0x1d5,17) && !ops.Emit(0x1d5,64) && ops.Emit(0xabc,1) && !ops.Emit(0xabc,2));
    puts("PASS: bounded macro iteration, bitfield merge, indexed root limits and masks");
    // C797 clear through a guest macro. Clip against a smaller rectangle.
    // Staging must preserve pixels outside the requested region.
    k=0;
    push({0x20090200,2,0x1000,32,16,0xd5,0x10,1,0,0,
          0x200203fd,21u<<16|5,14u<<16|2,0x2002035b,18u<<16|3,15u<<16|4,
          0x20040360,0x3f800000,0x3f000000,0xbf800000,0x40000000,
          0x8010043e,0x80010651,0x80000574,0x80000653});
    push({0x20020047,2,32,0xa0070045,32});
    instruction(0x674,true);
    instruction(0,false);
    push({0xa0010e04,0x3c});
    unsigned clear_words=k;
    push({0x200406c0,2,0x1800,78,0x1000f010,0x800003e0});
    uint32_t clear[]={0,2|(clear_words<<10)|0x200,clear_words*4,2|(6<<10)|0x200};
    auto reject_clear=[&](unsigned idx,uint32_t value){
        unsigned saved=w[idx];w[idx]=value;
        auto before=w;
        assert(!queue.ExecuteReleases(m,clear,2,&first));
        assert(before==w && first.state->graphics[0x574]==1);
        w[idx]=saved;
    };
    reject_clear(2,0x1f80);
    reject_clear(3,UINT32_MAX);
    reject_clear(4,0x20000);
    reject_clear(5,0xd6);
    reject_clear(6,0x60);
    reject_clear(7,2);
    reject_clear(11,32u<<16|5);
    reject_clear(14,3u<<16|4);
    reject_clear(17,0x7fc00000);
    reject_clear(21,0x8110043e);
    reject_clear(22,0x80020651);
    reject_clear(23,0x80010574);
    reject_clear(clear_words-1,0x3f);
    reject_clear(clear_words+5,0x800003e1);
    std::memset(out,0x33,2048);
    assert(queue.ExecuteReleases(m,clear,2,&first));
    for(unsigned i=0;i<2048;i+=4) {
        const unsigned j=i/64%8;
        const unsigned x=((i/1024)*64+columns[j]+i%16)/4;
        const unsigned y=(i/512%2)*8+((j/2)&1)*4+(i/16)%4;
        const bool inside=x>=5 && x<18 && y>=4 && y<15;
        assert(dst[i/4]==(inside?0xff0080ffu:0x33333333u));
    }
    assert(w[0x1800/4]==78);
    w[3]=128;w[5]=0xcf;w[6]=0x1000;
    w[clear_words-2]=0x20010674;
    std::memset(out,0x44,2048);
    assert(queue.ExecuteReleases(m,clear,2,&first));
    for(unsigned row=0;row<16;++row)
        for(unsigned col=0;col<32;++col){
            const bool inside=col>=5 && col<18 && row>=4 && row<15;
            assert(dst[32*row+col]==(inside?0xffff8000u:0x44444444u));
        }
    puts("PASS: isolated color clears, macro and direct, clipping, BGRA, partial tiles and rollback");
    for(bool first_depth:{false,true}) {
        constexpr unsigned padded=1920*1152*4;
        SplitSpace::SnapshotBudget b;
        assert(b.Reserve(padded,first_depth));
        assert(!b.Reserve(UINT64_MAX,false));
        assert(b.Reserve(padded,!first_depth));
        assert(b.total==2*padded && b.color==padded);
        assert(b.Reserve((17u<<20)-2*padded,true));
        assert(!b.Reserve(1,false) && !b.Reserve(1,true));
        SplitSpace::SnapshotBudget c;
        assert(c.Reserve(16u<<20,false) && !c.Reserve(1,false));
        assert(c.Reserve(1u<<20,true) && !c.Reserve(1,true));
    }
    puts("PASS: padded Full HD color and stencil pair, capped auxiliary staging");
    {
        // D24S8 alongside color, matching the offline UI pass. Last 72
        // rows are tile padding. Both surfaces must keep those intact.
        constexpr unsigned padded=1920*1152*4;
        auto targets=std::make_unique<uint8_t[]>(2*padded);
        std::memset(targets.get(),0x33,2*padded);
        SplitSpace::SnapshotBudget snapshots;
        auto stage=[&](uint64_t address,unsigned bytes,bool depth=false) {
            assert(bytes==padded && address==(depth?0x201000000ull:0x202000000ull));
            assert(snapshots.Reserve(bytes,depth));
            return targets.get()+(depth?0:padded);
        };
        SplitQueue::State state{};
        auto& g=state.graphics;
        g[0x3fd]=g[0x35b]=1920u<<16;g[0x3fe]=g[0x35c]=1080u<<16;
        g[0x43e]=0x10;g[0x651]=1;g[0x54e]=1;
        g[0x3f8]=2;g[0x3f9]=0x1000000;g[0x3fa]=0x16;
        g[0x3fb]=0x40;g[0x3fc]=0x21c000;
        g[0x48a]=1920;g[0x48b]=1080;g[0x48c]=1;
        g[0x200]=2;g[0x201]=0x2000000;g[0x202]=1920;g[0x203]=1080;
        g[0x204]=0xd5;g[0x205]=0x40;g[0x206]=1;
        g[0x360]=g[0x361]=g[0x362]=0x3f6bebec;
        g[0x363]=g[0x364]=0x3f800000;
        std::atomic<bool> stop{};
        unsigned work=1920*1080*8;
        assert(state.Clear(0x3f,16u<<20,stage,work,stop));
        assert(!work && snapshots.total==2*padded);
        for(unsigned i=0;i<padded;i+=4) {
            const unsigned y=(i/(1920*4*128))*128+((i/512)%16)*8+
                             ((i/128)%2)*4+(i/16)%4;
            uint32_t z=0,c=0;
            std::memcpy(&z,&targets[i],4);
            std::memcpy(&c,&targets[padded+i],4);
            assert(z==(y<1080?0x00ffffffu:0x33333333u));
            assert(c==(y<1080?0xffebebebu:0x33333333u));
        }
    }
    // A real ZT packet, masked clears and an invalid tail after staging.
    k=0;
    push({0x200503f8,2,0x1000,0x16,0x10,512,0x2003048a,32,16,1,
          0x800005e7,0x80000673,0x80000482,0x8001054e,0x800001fe,
          0x20010364,0x3f000000,0x805a0368,0x80010674,0x8000054e});
    const unsigned zwords=k;
    push({0x200406c0,2,0x1800,80,0x1000f010,0x800003e0});
    uint32_t zsubmit[]={0,2|(zwords<<10)|0x200,zwords*4,2|(6<<10)|0x200};
    auto reject_z=[&](unsigned idx,uint32_t value) {
        unsigned saved=w[idx];w[idx]=value;
        auto before=w;
        assert(!queue.ExecuteReleases(m,zsubmit,2,&first));
        assert(before==w && !first.state->graphics[0x3fa]);
        w[idx]=saved;
    };
    reject_z(1,256);reject_z(2,0x1880);reject_z(3,0x1d);
    reject_z(4,0x100);reject_z(5,511);reject_z(7,UINT32_MAX);
    reject_z(8,0);reject_z(9,2);reject_z(10,0x800105e7);
    reject_z(11,0x80010673);reject_z(12,0x80010482);reject_z(13,0x8000054e);
    reject_z(14,0x800101fe);reject_z(16,0x7fc00000);reject_z(17,0x81000368);
    reject_z(18,0x84010674);reject_z(19,0x8002054e);
    std::memset(out,0x33,2048);
    auto zclear=[&](unsigned format,unsigned mask,unsigned expected) {
        w[3]=format;w[18]=0x80000674|(mask<<16);
        assert(queue.ExecuteReleases(m,zsubmit,2,&first));
        for(unsigned i=0;i<2048;i+=4) {
            const unsigned j=i/64%8;
            const unsigned x=((i/1024)*64+columns[j]+i%16)/4;
            const unsigned y=(i/512%2)*8+((j/2)&1)*4+(i/16)%4;
            const bool inside=x>=5 && x<18 && y>=4 && y<15;
            assert(dst[i/4]==(inside?expected:0x33333333u));
        }
    };
    zclear(0x16,1,0x33800000);
    zclear(0x16,2,0x5a800000);
    zclear(0x14,3,0x8000005a);
    zclear(0x0a,1,0x3f000000);
    {
        auto zs=*first.state;
        assert(zs.Set(0x54e,1) && zs.Set(0x3fb,0) && zs.Set(0x48b,8));
        assert(zs.Set(0x3fd,1u<<16) && zs.Set(0x3fe,1u<<16) &&
               zs.Set(0x35b,1u<<16) && zs.Set(0x35c,1u<<16));
        unsigned credit=4;
        std::atomic<bool> stop{};
        auto stage=[&](uint64_t va,unsigned bytes,bool depth=false) {
            assert(depth);
            assert(va==0x200001000ull && bytes==512);
            return out;
        };
        for(auto [format,width,mask,expected]:std::array<std::array<unsigned,4>,4>{{
                {0x13,32,1,0x33338000}, {0x17,64,2,0x3333335a},
                {0x19,8,3,0x3f000000}, {0x15,16,1,0x33800000}}}) {
            assert(zs.Set(0x3fa,format) && zs.Set(0x48a,width));
            std::memset(out,0x33,512);
            credit=4;
            assert(zs.Clear(mask,512,stage,credit,stop) && !credit);
            assert(dst[0]==expected && dst[1]==(format==0x19?0x3333335au:0x33333333u));
            assert(!zs.Clear(mask,512,stage,credit,stop));
        }
        credit=4;
        assert(!zs.Clear(2,512,stage,credit,stop));
        assert(!zs.Clear(1,511,stage,credit,stop));
        stop=true;
        assert(!zs.Clear(1,512,stage,credit,stop));
    }
    puts("PASS: virtual ZT clears, independent aspect masks, clipping, budgets and rollback");
    // Reject reserved holes and actual draw actions without a renderer.
    for(unsigned op:{0x1c3,0x383,0x787,0x811,0x812,0x818,0x585,0x586,0x5f8})
        assert(!ops.Set(op,0));
    for(unsigned op:{0x180,0x1be,0x701,0x77d,0x815,0x855}) {
        assert(ops.Set(op,255) && !ops.Set(op,256));
        assert(ops.graphics[op]==255);
    }
    assert(ops.Emit(0x680,0x1111) && !ops.Emit(0x680,0x2222));
    assert(ops.Emit(0x620,1) && !ops.Emit(0x620,2));
    for(unsigned op:{0x59b,0x5a0}) {
        const unsigned limit=op==0x5a0 ? 0xffffffu : 1u;
        assert(ops.Set(op,0) && ops.Set(op,limit) && !ops.Set(op,limit+1));
        assert(ops.graphics[op]==limit);
    }
    puts("PASS: per-channel vertex, blend and viewport state excludes draw actions");
    // A complete program pair. The vertex stage reads a stream and
    // stores clip coordinates. The pixel stage outputs an opaque color.
    SplitQueue render;
    k=0;
    push({0x20010000,0xc797,0x20090200,2,0x1000,128,16,0xd5,0x1000,1,0,0,
          0x200203fd,16<<16,16<<16,0x20020300,16<<16,16<<16,
          0x20070280,0x41000000,0x41000000,0x3f800000,0x41000000,0x41000000,0,0x6420,
          0x800100df,0x80010651,0x80010487,0x91110680,0x8004065c,
          0x20020098,0x200,1,0x20030458,0x38200000,0,0,
          0x20040700,0x1010,2,0x800,0,0x20020180,0,96,
          0x80110810,0x20030815,2,0xa00,1,0x80510850,0x20030855,2,0xc00,1});
    auto draw_words=k;
    push({0x2002009c,0,6,0x200406c0,2,0x1800,79,0x1000f010,0x800003e0});
    uint32_t tris[]={0,2|((k-6)<<10)|0x200,4*(k-6),2|(6<<10)|0x200};
    const float quad[6][4]={{-1,-1,0,1},{1,-1,0,1},{1,1,0,1},
                            {-1,-1,0,1},{1,1,0,1},{-1,1,0,1}};
    std::memcpy(src,quad,sizeof quad);
    const unsigned vs=0xa80/4,fs=0xc80/4;
    k=vs;
    push({0xff007321,0x80ff,0xc00,0,0xff007322,0x7000,0xcff,0,0x794d,0,0x03800000,0});
    k=fs;
    push({0x7802,0x3f800000,0xf00,0,0x17802,0x3e800000,0xf00,0,
          0x27802,0x3f000000,0xf00,0,0x37202,0,0xf00,0,0x794d,0,0x03800000,0});
    auto reject_draw=[&](unsigned idx,uint32_t value) {
        unsigned saved=w[idx];w[idx]=value;
        auto before=w;
        assert(!queue.ExecuteReleases(m,tris,2,&render));
        assert(before==w && !render.state);
        w[idx]=saved;
    };
    reject_draw(draw_words+2,3075);
    reject_draw(draw_words+1,UINT32_MAX);
    reject_draw(draw_words+1,1);
    reject_draw(draw_words+8,0x800003e1);
    reject_draw(vs,0xff007120);
    reject_draw(fs,0x7318);
    reject_draw(fs+16,0x7918);
    reject_draw(fs+2,0x100);
    reject_draw(0x800/4,0x7fc00000);
    std::memset(dst,0x44,2048);
    assert(queue.ExecuteReleases(m,tris,2,&render));
    for(unsigned row=0;row<16;++row)for(unsigned col=0;col<32;++col)
        assert(dst[row*32+col]==(col<16?0xff8040ffu:0x44444444u));
    assert(w[0x1800/4]==79 && !render.state->Set(0x9d,6));
    puts("PASS: CPU vertex array through two guest programs, invalid shaders and geometry bounds");
    for(uint32_t front:{0x900u,0x901u})for(uint32_t faces:{0x404u,0x405u,0x408u}) {
        auto& state=*render.state;
        assert(state.Set(0x646,1) && state.Set(0x647,front) && state.Set(0x648,faces));
        assert(!state.Set(0x646,2) && !state.Set(0x647,0x902) && !state.Set(0x648,0x406));
        std::memset(dst,0x44,2048);
        assert(queue.ExecuteReleases(m,tris,2,&render));
        bool kept=(front==0x900 && faces==0x405) || (front==0x901 && faces==0x404);
        assert(dst[0]==(kept?0xff8040ffu:0x44444444u));
    }
    assert(render.state->Set(0x646,0));
    puts("PASS: triangle winding before vertex sorting, front, back, both and reserved cull modes");
    {
        auto& g=render.state->graphics;
        auto saved=g;
        using Face=SplitQueue::State::StencilFace;
        for(unsigned mode=1;mode<=8;++mode)for(unsigned a=0;a<=255;++a)
            for(unsigned b=0;b<=255;++b) {
                Face f{1,1,uint8_t(mode),uint8_t(a),255,255};
                auto old=uint8_t(b);
                const bool table[]={false,false,a<b,a==b,a<=b,a>b,a!=b,a>=b,true};
                assert(f.Test(old)==table[mode] && old==b);
            }
        constexpr unsigned actions[]={0x1e00,0,0x1e01,0x1e02,0x1e03,0x150a,0x8507,0x8508};
        for(unsigned op=1;op<=8;++op)for(unsigned a=0;a<256;++a) {
            const unsigned table[]={0,a,0,123,a==255?255:a+1,a?a-1:0,~a,a+1,a-1};
            assert(Face::Action(actions[op-1])==op && Face::Action(op)==op);
            Face f{1,uint8_t(op),8,123,255,255};
            auto old=uint8_t(a);
            assert(f.Test(old) && old==uint8_t(table[op]));
        }
        g[0x3f8]=2;g[0x3f9]=0x1a00;g[0x3fa]=0x17;g[0x3fc]=256;
        g[0x48a]=64;g[0x48b]=16;g[0x48c]=1;g[0x54e]=1;
        g[0x4e0]=1;g[0x4e1]=0x1e01;g[0x4e3]=0x8507;g[0x4e4]=0x202;
        g[0x4e5]=5;g[0x4e6]=15;g[0x4e7]=15;
        g[0x565]=1;g[0x647]=0x900;
        g[0x566]=1;g[0x568]=6;g[0x569]=8;g[0x3d6]=0xf;
        auto* stencil=reinterpret_cast<uint8_t*>(w.data()+0x1a00/4);
        std::memset(stencil,0xa7,1024);
        std::memset(dst,0x44,2048);
        assert(queue.ExecuteReleases(m,tris,2,&render));
        assert(stencil[0]==0xa5 && dst[0]==0x44444444u);
        assert(queue.ExecuteReleases(m,tris,2,&render));
        assert(stencil[0]==0xa6 && dst[0]==0xff8040ffu);
        render.state->graphics[0x647]=0x901;
        assert(queue.ExecuteReleases(m,tris,2,&render));
        for(unsigned y=0;y<16;y++)for(unsigned x=0;x<64;x++) {
            const auto offset=(y/8)*512+((x&32)<<3)+((y&4)<<5)+((x&16)<<2)+((y&3)<<4)+(x&15);
            assert(stencil[offset]==(x<16?0xa9:0xa7));
        }
        for(auto [field,value]:std::array<std::array<unsigned,2>,6>{{
                {0x1fe,16},{0x4e3,0xff},{0x569,9},{0x3f9,0x1000},{0x4b3,1},{0x48b,8}}}) {
            auto before=w;
            auto& entry=render.state->graphics[field];
            unsigned old=entry;
            entry=value;
            assert(!queue.ExecuteReleases(m,tris,2,&render) && w==before);
            entry=old;
        }
        render.state->graphics=saved;
    }
    puts("PASS: stencil raster, compare modes, both windings, write masks, wrap and rollback");
    // Same geometry in a tiled target, with a scissor and arithmetic
    // in the fragment stage. Multiply 0.25 by 2 and accumulate 0.25.
    render.state->graphics[0x380]=1;
    render.state->graphics[0x381]=(11u<<16)|4;
    render.state->graphics[0x382]=(13u<<16)|2;
    w[5]=32;w[8]=0x10;
    k=fs+16;
    push({0x01017823,0x40000000,1,0,0x794d,0,0x03800000,0});
    std::memset(dst,0,2048);
    assert(queue.ExecuteReleases(m,tris,2,&render));
    for(unsigned i=0;i<2048;i+=4) {
        const unsigned j=i/64%8;
        const unsigned x=((i/1024)*64+columns[j]+i%16)/4;
        const unsigned y=(i/512%2)*8+((j/2)&1)*4+(i/16)%4;
        const bool inside=x>=4 && x<11 && y>=2 && y<13;
        assert(dst[i/4]==(inside?0xff80bfffu:0u));
    }
    for(auto field:{0x4d8,0x4b3,0x574,0x820,0x671}){
        auto& value=render.state->graphics[field];
        auto before=w;
        value=1;
        assert(!queue.ExecuteReleases(m,tris,2,&render) && w==before);
        value=0;
    }
    puts("PASS: tiled raster, scissor, fused color arithmetic and unsupported pipeline rejection");
    // The root-table selector is byte addressed. Patch the green
    // channel with a prior upload, and blue with the last root entry.
    render.state->graphics[0x380]=0;
    w[5]=128;w[8]=0x1000;
    k=fs;
    push({0x7a02,24u<<22|4u<<6,0xf00,0,0x17a02,4u<<6,0xf00,0,
          0x27a02,24u<<22|252u<<6,0xf00,0,0x37802,0x3f800000,0xf00,0,
          0x794d,0,0x03800000,0});
    k=draw_words;
    push({0x20010090,0x30000,0xa0020141,0x400,0x3f000000,
          0xa0020141,0xfc00,0x3f800000,0x200308e0,8,2,0xe00,0x80010924,
          0xa00208e3,4,0x3e800000,0x200108e2,0xf00});
    const auto many=k;
    for(unsigned i=0;i<65;i++)push({0x2002009c,0,6});
    push({0x200406c0,2,0x1800,80,0x1000f010,0x800003e0});
    tris[1]=2|((k-6)<<10)|0x200;tris[2]=4*(k-6);
    auto bad=[&](unsigned idx,uint32_t value) {
        auto before=w;
        w[idx]=value;
        assert(!queue.ExecuteReleases(m,tris,2,&render));
        w[idx]=before[idx];
        assert(w==before);
    };
    w[0xe04/4]=0;
    bad(draw_words+1,3); // Only visible to vertex programs.
    bad(draw_words+3,0x100); // Unaligned byte offset.
    bad(draw_words+9,7); // Upload outside the buffer.
    bad(draw_words+12,0x80000924);
    bad(fs+5,8u<<6);
    bad(fs+9,24u<<22|256u<<6);
    bad(fs+10,0x8000f00); // Unsupported bindless operand.
    bad(many+64*3+2,7);
    assert(queue.ExecuteReleases(m,tris,2,&render));
    assert(w[0xe04/4]==0x3e800000 && w[0x1800/4]==80);
    for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x)
        assert(dst[y*32+x]==0xffff4080u);
    puts("PASS: byte root offsets, binding snapshots, pending uploads, repeated surfaces and rollback");
    // NAK encodes a constant FADD as form 3 with an unused RZ.
    // Change green from .25 to .75 by adding the uploaded .5.
    k=fs+16;
    push({0x01017621,24u<<22|4u<<6,0xff,0,0x794d,0,0x03800000,0});
    bad(fs+18,1);
    assert(queue.ExecuteReleases(m,tris,2,&render));
    for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x)
        assert(dst[y*32+x]==0xffffbf80u);
    k=fs+16;push({0x794d,0,0x03800000,0});
    puts("PASS: FADD constant from source 2, RZ validation and rollback");
    // Use a constant reciprocal and a min/max pair, then discard the
    // fragment if green < .5. Killed fragments cannot modify any channel.
    k=fs+16;
    push({0x47b08,24u<<22|4u<<6,0x1000,0,
          0x04047809,0x3f800000,0x03810000,0,
          0x04027809,0x3e800000,0x07810000,0,
          0x01007a0b,24u<<22|4u<<6,0x03f11000,0,
          0x095b,0,0x03800000,0,0x794d,0,0x03800000,0});
    // Make room for all 10 instructions, including the terminal EXIT.
    unsigned pages=0;
    while(pages<draw_words && w[pages]!=0x20030855)++pages;
    assert(pages<draw_words);
    w[pages+3]=2;
    bad(fs+32,0x195b); // P1 was never set.
    bad(fs+32,0x0918); // Predicated NOP is outside the supported subset.
    bad(fs+18,0x1400); // RSQ is not RCP.
    bad(fs+30,0x03f1c00); // Reserved predicate-combine operation.
    std::memset(dst,0x55,2048);
    assert(queue.ExecuteReleases(m,tris,2,&render));
    for(unsigned i=0;i<512;++i)assert(dst[i]==0x55555555u);
    w[fs+32]=0x895b; // @!P0 KILL
    assert(queue.ExecuteReleases(m,tris,2,&render));
    for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x)
        assert(dst[y*32+x]==0xffff4080u);
    w[pages+3]=1;
    k=fs+16;push({0x794d,0,0x03800000,0});
    puts("PASS: reciprocal uniform, min/max, FSETP, inverse KILL and no writes on discard");
    // Read normalized packed coordinates. Scale X and Y by 2 and
    // translate by -1 with FFMA to recover the original screen quad.
    unsigned attr=0;
    while(attr<draw_words && w[attr]!=0x38200000)++attr;
    assert(attr<draw_words);
    w[attr]=0x11400000;
    for(unsigned i=0;i<6;++i)w[0x800/4+4*i]=0xff000000u|(quad[i][0]>0?255:0)|(quad[i][1]>0?65280:0);
    k=vs;
    push({0xff007321,0x80ff,0xc00,0,0x47802,0xbf800000,0xf00,0,
          0x7a23,24u<<22|8u<<6,4,0,0x01017a23,24u<<22|8u<<6,4,0,
          0xff007322,0x7000,0xcff,0,0x794d,0,0x03800000,0});
    render.state->roots[0][2]=0x40000000;
    w[draw_words+1]=0x30003;
    std::memset(dst,0,2048);
    assert(queue.ExecuteReleases(m,tris,2,&render));
    for(unsigned y=0;y<16;++y)for(unsigned x=0;x<32;++x)
        assert(dst[y*32+x]==(x<16?0xffff4080u:0u));
    puts("PASS: packed RGBA8 normalized attributes and uniform FFMA");
    // Vary RG across a screen quad. Feed a copy of the packed values
    // to fragment inputs before the clip-space transform.
    std::memmove(&w[vs+8],&w[vs+4],20*4);
    k=vs+4;
    push({0xff007322,0x8000,0xcff,0});
    k=fs;
    push({0x7326,255,0xe0020,0,0x17326,255,0xe0021,0,0x27326,255,0xe001f,0,
          0x27308,2,0x1000,0,0x7220,2,0x40c0ff,0,0x37802,0x3f800000,0xf00,0,
          0x794d,0,0x03800000,0});
    k=many+3;
    push({0x200406c0,2,0x1800,81,0x1000f010,0x800003e0});
    tris[1]=2|((k-6)<<10)|0x200;tris[2]=4*(k-6);
    bad(fs+2,0xe0024);
    bad(fs+2,0xe8020);
    bad(fs+12+2,0x1400);
    for(unsigned side=0;side<2;++side){
        std::memset(dst,0,2048);
        if(side)for(unsigned i:{0,3})
            std::swap(w[0x800/4+4*i+4],w[0x800/4+4*i+8]);
        assert(queue.ExecuteReleases(m,tris,2,&render));
        for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x) {
            const unsigned red=((2*x+1)*255+16)/32;
            const unsigned green=((2*y+1)*255+16)/32;
            assert(dst[y*32+x]==(0xffff0000u|green<<8|red));
        }
    }
    puts("PASS: interpolated RGBA, reciprocal W, both windings and absent varying rejection");
    w[pages+3]=2;
    k=fs+24;
    push({0x780b,0x3f000000,0x03f11000,0,
          0x095b,0,0x03800000,0,0x794d,0,0x03800000,0});
    for(unsigned flip=0;flip<2;++flip) {
        w[fs+28]=flip?0x895b:0x95b;
        std::memset(dst,0x66,2048);
        assert(queue.ExecuteReleases(m,tris,2,&render));
        for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x) {
            const auto color=0xffff0000u|(((2*y+1)*255+16)/32)<<8|(((2*x+1)*255+16)/32);
            assert(dst[y*32+x]==((x<8)!=bool(flip)?0x66666666u:color));
        }
    }
    w[pages+3]=1;
    k=fs+24;push({0x794d,0,0x03800000,0});
    puts("PASS: per-pixel discard preserves destination in both halves of a varying quad");
    using Shade=SplitQueue::State::Program;
    {
        std::array<Shade::Bits,260> shader{};
        uint32_t config[8]={0x51,0,0,0,0,0,0,18};
        auto instruction=[](unsigned op,unsigned src,unsigned ctrl){
            return Shade::Bits(op)|(Shade::Bits(src)<<32)|(Shade::Bits(ctrl)<<64);
        };
        auto read=[&](uint64_t address,void* dst,unsigned bytes){
            if(address<128 || (address&15) || bytes!=16 || (address-128)/16>=shader.size())return false;
            std::memcpy(dst,&shader[(address-128)/16],bytes);
            return true;
        };
        auto nop=instruction(0x7918,0,0), exit=instruction(0x794d,0,0x03800000);
        auto exec=[&](unsigned& work,Shade::Lane& out) {
            Shade program{};
            auto none=[](unsigned,uint32_t&){return false;};
            return program.Fetch(config,5,read,ops) && program.Execute(true,none,out,work,read);
        };
        shader.fill(nop);
        shader[0]=instruction(0x7802,0x3e800000,0xf00); // .25
        shader[1]=instruction(0x17308,0,0x2000); // sqrt(.25)
        shader[2]=instruction(0x27802,0x3f800000,0xf00);
        shader[3]=instruction(0x037202,2,0xf00);
        shader[4]=instruction(0x47905,0xbfcccccd,0x21d100); // -1.6 -> -1
        shader[5]=instruction(0x040073c2,0,0xe0000);
        shader[6]=instruction(0x788c,0,0x03f01270); // signed UR0 < 0
        shader[7]=instruction(0x7547,17,0x0b800000); // skip one instruction
        shader[8]=instruction(0x7802,0,0xf00);
        shader[90]=exit;
        unsigned work=91;
        Shade::Lane out{};
        assert(exec(work,out) && work==1 && out.word[0]==0x3e800000 && out.word[1]==0x3f000000);
        work=89;
        assert(!exec(work,out));
        work=90;
        assert(exec(work,out) && !work);
        // A 201-instruction program skips 192 operations. Exactly 9
        // instructions should retire, including branch and exit.
        shader[90]=nop;
        shader[200]=exit;
        shader[7]=instruction(0x7547,192*16+1,0x0b800000);
        work=9;
        assert(exec(work,out) && !work);
        work=8;
        assert(!exec(work,out));
        shader[7]=instruction(0x7547,192*16+1,0x0b800000)|(Shade::Bits(1)<<27);
        work=200;
        assert(!exec(work,out));
        work=201;
        assert(exec(work,out) && !work);
        shader[200]=nop;
        shader[90]=exit;
        shader[7]=instruction(0x7547,17,0x0b800000);
        puts("PASS: charge taken and untaken shader paths before executing each basic block");
        shader[7]|=Shade::Bits(1)<<27;
        work=91;
        assert(exec(work,out) && !out.word[0]);
        shader[7]=instruction(0x7547,5,0x0b800000); // unaligned displacement
        work=91;
        assert(!exec(work,out));
        shader[7]=instruction(0x7547,0xfffffff1,0x0b83ffff); // back edge
        assert(!exec(work,out));
        shader[7]=instruction(0x7547,17,0x0b800000);
        shader[4]=instruction(0x47905,0x4f000000,0x21d100);
        assert(!exec(work,out));
        shader[4]=instruction(0x47905,0xbfcccccd,0x21d100);
        shader[5]=nop;
        work=91;
        assert(!exec(work,out)); // uninitialized UR0
        shader[5]=instruction(0x040073c2,0,0xe0000);
        config[7]=4;
        assert(!exec(work,out));
        config[7]=18;
        shader[90]=nop;
        shader[256]=exit;
        assert(!exec(work,out)); // absolute instruction limit
        puts("PASS: long bounded fragment programs, uniform comparison and forward-only branches");

        // Read the uniform comparison in the third input of a PLOP3.
        // Evaluate both truth tables, including negated inputs and aliasing.
        shader[7]=nop;
        shader[8]=instruction(0x02007207,1,0);
        shader[9]=instruction(0x02017207,255,1u<<23);
        shader[10]=exit;
        for(unsigned v=0;v<8;++v) {
            constexpr unsigned table=0x96; // XOR
            unsigned ctrl=(table&7)|((table>>3)<<8)|(1u<<20)|8u;
            ctrl|=((v&4)?7u:15u)<<23;
            ctrl|=((v&2)?7u:15u)<<13;
            ctrl|=((v&1)?0u:8u)<<4;
            shader[7]=instruction(0x80781c,0,ctrl);
            work=11;
            assert(exec(work,out) && !work);
            assert(out.word[0]==((table>>v)&1?0x3f800000:0x3f000000));
            assert(out.word[1]==(v==7?0x3f800000:0));
        }
        shader[7]=nop;
        work=11;
        assert(!exec(work,out)); // undefined predicate cannot select
        shader[7]=instruction(0x80781c,0,0x0390ff7f);
        shader[8]=instruction(0x08007207,1,0);
        work=11;
        assert(!exec(work,out)); // selected source R8 is undefined
        puts("PASS: dual predicate truth tables, uniform inputs and register selection");

        const auto flag=1u<<27;
        shader[4]=instruction(0x27882,0x40000000,0); // uniform 2
        shader[5]=instruction(0x37c82,2,flag);
        shader[6]=instruction(0x47c02,3,flag|0xf00);
        shader[7]=instruction(0x04007220,1,0x4120ff); // 2 * .5
        shader[8]=instruction(0x04017223,4,0x12001); // 2 * 2 + .5
        shader[9]=instruction(0x02027221,4,0x12000); // 1 + 2
        shader[10]=instruction(0x04037820,0xc0000000,0x4120ff); // 2 * -2
        shader[11]=exit;
        work=12;
        assert(exec(work,out) && !work && out.word[0]==0x3f800000 &&
               out.word[1]==0x3f800000 && out.word[2]==0x3f800000 && !out.word[3]);
        shader[4]=instruction(0x27882,0x3f000000,0);
        work=12;
        assert(exec(work,out) && out.word[0]==0x3e800000 && out.word[1]==0x3f400000);
        shader[4]=instruction(0x27882,0x7f7fffff,0);
        work=12;
        assert(exec(work,out) && out.word[1]==0x3f800000 && !out.word[3]);
        shader[4]=instruction(0x27882,0x7f800000,0);
        work=12;
        assert(!exec(work,out)); // nonfinite input remains invalid
        shader[4]=nop;
        work=12;
        assert(!exec(work,out)); // undefined UR2
        shader[4]=instruction(0x3f7882,0,0);
        work=12;
        assert(!exec(work,out)); // cannot overwrite URZ
        shader[4]=instruction(0x27882,0x40000000,0);
        shader[6]=instruction(0x47c02,3,0xf00);
        work=12;
        assert(!exec(work,out)); // uniform encoding bit required
        puts("PASS: saturating FP32 operations, overflow, valid uniform moves and undefined register rejection");

        // Copy R1 to R0 before overwriting R1. A collapsed export must
        // still read the original R1 and reject any missing input.
        shader[4]=instruction(0x7202,1,0xf00);
        shader[5]=instruction(0x17202,2,0xf00);
        shader[6]=instruction(0x27202,0,0xf00);
        shader[7]=exit;
        work=4;
        assert(exec(work,out) && !work && out.word[0]==0x3f000000 &&
               out.word[1]==0x3f800000 && out.word[2]==0x3f000000);
        shader[6]=instruction(0x27202,8,0xf00);
        work=4;
        assert(!exec(work,out));
        puts("PASS: fragment export copy folding preserves aliases and undefined source rejection");
    }
    {
        uint32_t v=0;
        constexpr uint32_t a=0x40003800,b=0x3c003400; // (.5,2) and (.25,1)
        assert(Shade::PairMath(true,a,b,0,0,v) && v==0x40003000);
        assert(Shade::PairMath(true,a,b,8,3,v) && v==0x38003800);
        assert(Shade::PairMath(true,a,b,12,2,v) && v==0x38003800);
        assert(Shade::PairMath(true,a,b,0x20,0,v) && v==0x3c003000);
        assert(Shade::PairMath(true,a,b,1,0,v) && v==0xc000b000);
        assert(Shade::PairMath(true,a,b,0x81,0,v) && v==0);
        assert(Shade::PairMath(true,1,b,0x100,3,v) && v==0);
        assert(Shade::PairMath(false,0xbf800000,0x40000000,2,8,v) && v==0x3c00c000);
        assert(!Shade::PairMath(true,a,b,4,0,v) && !Shade::PairMath(true,a,b,0,1,v));
        assert(!Shade::PairMath(true,a,b,0x200,0,v) && v==0x3c00c000);
        puts("PASS: packed half lane selection, sign modifiers, saturation, denormals and reserved forms");
    }
    for(unsigned h=0;h<65536;++h) {
        uint32_t wide{},small{};
        if((h&0x7c00)==0x7c00)assert(!Shade::Widen(h,wide));
        else assert(Shade::Widen(h,wide) && Shade::Narrow(wide,small) && small==h);
    }
    uint32_t half{};
    assert(Shade::Narrow(Shade::BitsOf(0x1p-25f),half) && !half);
    assert(Shade::Narrow(Shade::BitsOf(0x1.8p-24f),half) && half==2);
    assert(!Shade::Narrow(0x7fc00000,half) && !Shade::Narrow(0x47800000,half));
    // Color 1,.25,0,.5 over opaque blue must blend once, including
    // the shared diagonal. A second pass darkens the seam.
    k=fs;
    push({0x7802,0x3f800000,0xf00,0,0x17802,0x3f000000,0xf00,0,
          0x27802,0,0xf00,0,0x37802,0x3f000000,0xf00,0,
          0x0104723e,0,255,0,0x04047232,4,0,0,0x7304,4,0x101000,0,
          0x17304,0x10000004,0x101000,0,0x794d,0,0x03800000,0});
    w[draw_words-1]=2;
    k=many;
    push({0x80000651,0x80010556,0x800104d8,0x800104b9,
          0x20070780,1,0x8006,0x4302,0x4303,0x8006,0x4001,0x4303,
          0x2002009c,0,6,0x200406c0,2,0x1800,82,0x1000f010,0x800003e0});
    tris[1]=2|((k-6)<<10)|0x200;tris[2]=4*(k-6);
    for(unsigned i=0;i<512;++i)dst[i]=0xffff0000u;
    bad(many+1,0x80020556);
    bad(many+3,0x800004b9);
    bad(many+7,0x4002);
    bad(many+5,2);
    bad(many+9,0x800a);
    bad(fs+6*4+2,0x201000);
    assert(queue.ExecuteReleases(m,tris,2,&render));
    for(unsigned y=0;y<16;++y)for(unsigned x=0;x<32;++x)
        assert(dst[y*32+x]==(x<16?0xff802080u:0xffff0000u));
    puts("PASS: all finite half round trips, packed multiplication, alpha edges and invalid blend modes");
    auto check_color=[&](unsigned expected) {
        for(unsigned i=0;i<512;++i)dst[i]=0xffff0000u;
        assert(queue.ExecuteReleases(m,tris,2,&render));
        for(unsigned y=0;y<16;++y)for(unsigned x=0;x<32;++x)
            assert(dst[y*32+x]==(x<16?expected:0xffff0000u));
    };
    w[many+7]=0x4001; // Premultiplied, keep destination alpha.
    check_color(0xff8040ffu);
    w[many+8]=0x4001; // Additive.
    check_color(0xffff40ffu);
    w[many+8]=0x4303;
    w[many+7]=0x4302;
    w[many+5]=0; // Both channels use SRC_ALPHA, ONE_MINUS_SRC_ALPHA.
    check_color(0xbf802080u);
    w[many+5]=1;
    w[many+11]=0x4000;
    check_color(0x80802080u);
    w[many+11]=0x4303;
    puts("PASS: premultiplied, additive, shared and independent alpha equations");
    // A 2x2 blocklinear guest image. Red varies in X, green in Y.
    // The shader writes RG/BA into separate pairs, aliasing its inputs.
    constexpr unsigned image=0x400/4,sampler=0x500/4,pixels=0x600/4;
    k=image;
    push({8u|2<<7|2<<10|2<<13|2<<16|2<<19|3<<22|4<<25|5<<28,0x600,2u|(3<<21),0,
          0xe8800001u,0x80000001,0,0});
    k=sampler;
    push({0x26012,0x291,0x40000,0,0,0,0,0});
    assert(w[image]==0x58d24908u);
    w[pixels]=0xff000000u;w[pixels+1]=0xff0000ffu;
    w[pixels+4]=0xff00ff00u;w[pixels+5]=0xff00ffffu;
    k=many;
    push({0x800004d8,0x2003055d,2,0x400,0,0x20030557,2,0x500,0,0xa0020141,0,0,
          0x2002009c,0,6,0x200406c0,2,0x1800,83,0x1000f010,0x800003e0});
    tris[1]=2|((k-6)<<10)|0x200;tris[2]=4*(k-6);
    k=fs;
    push({0x17326,255,0xe0020,0,0x27326,255,0xe0021,0,
          0x01007b60,0x36000002,0x041e0f02,0,0x794d,0,0x03800000,0});
    bad(image+1,0x1000); // sampling the active render target
    bad(image+1,0x2000); // outside the mapping
    bad(image+3,0x10000000);
    bad(sampler,0x13);
    bad(sampler+1,0x52);
    bad(many+11,1);
    bad(fs+10,0x041e0f01);
    bad(fs+9,0x26000002);
    for(unsigned mode=0;mode<2;++mode){
        w[sampler+1]=mode?0x62:0x51;
        assert(queue.ExecuteReleases(m,tris,2,&render));
        auto expected=[&](unsigned i) {
            if(!mode)return i<8?0u:255u;
            return i<4?0u:i>=12?255u:((2*i-7)*255+8)/16;
        };
        for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x)
            assert(dst[y*32+x]==(0xff000000u|(expected(y)<<8)|expected(x)));
    }
    // Two live samples use distinct destination pairs. A third TEX
    // points outside the binding table, but the forward branch skips it.
    k=fs+8;
    push({0x01047b60,0x36000002,0x041e0f06,0,
          0x7947,16,0x03800000,0,
          0x01087b60,0x360fff02,0x041e0f0a,0,
          0x01007b60,0x36000002,0x041e0f02,0,
          0x794d,0,0x03800000,0});
    assert(queue.ExecuteReleases(m,tris,2,&render));
    assert(dst[0]==0xff000000 && dst[15*32+15]==0xff00ffff);
    bad(fs+14,0x07800000); // !PT executes the invalid sample, transaction must roll back
    bad(fs+21,0x360fff02);
    k=fs+8;
    for(unsigned i=0;i<9;++i)push({0x01007b60,0x36000002,0x041e0f02,0});
    push({0x794d,0,0x03800000,0});
    assert(!queue.ExecuteReleases(m,tris,2,&render));
    k=fs+12;push({0x794d,0,0x03800000,0});
    puts("PASS: multiple samples, inactive unbound path, active invalid descriptor and slot limit");
    // A changed texel must be visible to the following draw.
    w[pixels]=0xffffffffu;
    assert(queue.ExecuteReleases(m,tris,2,&render) && dst[0]==0xffffffffu);
    puts("PASS: 2D texture sampler, interpolation, aliasing, descriptor bounds and draw-local cache");
    // All vertices now have the same UV. The fixed work budget fits
    // two fragment evaluations but not a call at every pixel.
    k=vs;
    push({0xff007321,0x80ff,0xc00,0,0xff007322,0x7000,0xcff,0,
          0x47802,0x3e800000,0xf00,0,0x57802,0x3e800000,0xf00,0,
          0xff007322,0x8004,0x4ff,0,0x794d,0,0x03800000,0});
    std::memcpy(src,quad,sizeof quad);
    auto& state=*render.state;
    state.graphics[0x458]=0x38200000;
    auto load=[&](uint64_t address,void* data,unsigned count) {
        return address>=va && address-va<8192 && m.ReadBlock(address-va+4096,data,count);
    };
    auto stage=[&](uint64_t address,unsigned length,bool depth=false)->uint8_t* {
        assert(!depth);
        return address==va+4096 && length==2048?reinterpret_cast<uint8_t*>(dst):nullptr;
    };
    unsigned credits=400;
    std::memset(dst,0,2048);
    assert(state.Draw(6,2048,credits,load,stage));
    for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x)assert(dst[y*32+x]==0xffffffffu);
    puts("PASS: repeated texture coordinates shaded once per triangle within bounded work");
    // The stream is larger than the earlier 3,072-vertex ceiling.
    // Supply a repeated test quad at a new VA, never overlapping the target.
    {
        const auto address=state.graphics[0x702],size=state.graphics[0x181];
        state.graphics[0x702]=0x20000;
        auto repeated=[&](uint64_t at,void* data,unsigned bytes){
            if(at<va+0x20000)return load(at,data,bytes);
            const auto off=at-va-0x20000;
            if(bytes!=4 || (off&3) || off+bytes>state.graphics[0x181])return false;
            std::memcpy(data,reinterpret_cast<const uint8_t*>(quad)+off%sizeof quad,bytes);
            return true;
        };
        for(unsigned count:{3540u,12288u}) {
            state.graphics[0x181]=count*16;
            credits=2000000;
            std::memset(dst,0,2048);
            assert(state.Draw(count,2048,credits,repeated,stage) && credits<2000000);
            assert(dst[0]==0xffffffff && dst[32*15+15]==0xffffffff);
            state.graphics[0x181]--;
            credits=2000000;
            assert(!state.Draw(count,2048,credits,repeated,stage));
        }
        state.graphics[0x181]=12291*16;
        credits=2000000;
        assert(!state.Draw(12291,2048,credits,repeated,stage));
        credits=12;
        assert(!state.Draw(3540,2048,credits,repeated,stage));
        state.graphics[0x702]=address;
        state.graphics[0x181]=size;
        puts("PASS: large validated vertex streams, truncated last word, vertex and work limits");
    }
    {
        for(unsigned fmt:{0xd5u,0xcfu})for(unsigned mask=0;mask<16;++mask) {
            state.graphics[0x204]=fmt;
            unsigned bits=0;
            for(unsigned j=0;j<4;++j)bits|=((mask>>j)&1)<<(4*j);
            assert(state.Set(0x680,bits));
            credits=400;
            std::memset(dst,0x22,2048);
            assert(state.Draw(6,2048,credits,load,stage));
            for(unsigned j=0;j<4;++j) {
                const auto physical=fmt==0xcf && !(j&1)?2-j:j;
                assert(reinterpret_cast<const uint8_t*>(dst)[physical]==((mask>>j)&1?255:0x22));
            }
        }
        state.graphics[0x204]=0xd5;
        assert(state.Set(0x680,0x1111));
        puts("PASS: RGBA and BGRA logical write masks preserve disabled channels");
    }
    // Two triangles with backface culling. The fan reuses vertex 0,
    // the strip reverses winding for triangle 1. Start at a nonzero index.
    assert(state.Set(0x646,1) && state.Set(0x647,0x900) && state.Set(0x648,0x405));
    state.graphics[0x9c]=1;
    for(unsigned shape:{5u,0x1013u,0x1015u}) {
        assert(state.Set(0x65c,shape));
        unsigned order[]={0,1,shape==0x1015?2u:5u,shape==0x1015?5u:2u};
        for(unsigned i=0;i<4;++i)std::memcpy(src+4*(i+1),quad[order[i]],16);
        credits=400;
        std::memset(dst,0,2048);
        assert(state.Draw(4,2048,credits,load,stage));
        for(unsigned y=0;y<16;++y)for(unsigned x=0;x<32;++x)
            assert(dst[y*32+x]==(x<16?0xffffffffu:0u));
        assert(!state.Draw(2,2048,credits,load,stage));
    }
    assert(state.Set(0x65c,4) && !state.Draw(4,2048,credits,load,stage));
    puts("PASS: triangle strips and fans with nonzero base and face culling");
    state.graphics[0x9c]=0;
    std::memcpy(src,quad,sizeof quad);
    std::atomic<bool> cancelled{};
    auto interrupt=[&](uint64_t address,unsigned length,bool depth=false){
        assert(!depth);
        cancelled.store(true);
        return stage(address,length);
    };
    credits=1024;
    auto snapshot=w;
    assert(!state.Draw(6,2048,credits,load,interrupt,&cancelled));
    assert(cancelled && w==snapshot);
    queue.CancelDraws();
    assert(!queue.ExecuteReleases(m,entry,1) && w==snapshot);
    puts("PASS: guest shutdown interrupts raster at row boundaries");
    queue.Close();
    assert(!queue.ExecuteReleases(m,entry,1));
    puts("PASS: C797 linear releases, malformed batches, high addresses and unmapped pages");
}

int main() {
    {
        using S=Ns1::SplitQueue::State;
        uint32_t seed=71;
        auto coordinate=[&]() {
            seed=1664525u*seed+1013904223u;
            return (int(seed%65)-16)*128;
        };
        for(int n=0;n<4096;n++) {
            S::Point v[3]{};
            for(auto& p:v)p={coordinate(),coordinate()};
            auto area=S::edge(v[0],v[1],v[2]);
            if(!area)continue;
            if(area<0)std::swap(v[1],v[2]);
            for(int y=0;y<16;y++) {
                int first=n%3,end=16-n%4;
                bool valid=S::Span(v,y,first,end);
                for(int x=n%3;x<16-n%4;x++) {
                    bool covered=true;
                    for(int i=0;i<3;i++) {
                        const auto a=v[i],b=v[(i+1)%3];
                        const auto value=S::edge(a,b,{x*256+128,y*256+128});
                        covered&=value>0 || (!value && (b.y<a.y || (b.y==a.y && b.x>a.x)));
                    }
                    assert(covered==(valid && x>=first && x<end));
                }
            }
        }
        puts("PASS: clipped scanline spans match independent top-left sample tests");
    }
    TestReleases();
    TestSegmentedTargets();
    TestDescriptorFifo();
    Ns1SplitMailbox left{},right{};
    ns1_split_initialize(&left);
    ns1_split_initialize(&right);
    PanePixels out{}, gpu{};
    for (size_t y=0;y<NS1_SPLIT_HEIGHT;++y)
        std::memset(gpu.data()+y*NS1_SPLIT_STRIDE, y, NS1_SPLIT_STRIDE);
    SplitDisplay a(&left), b(&right);
    // Device numbers can be identical on two different guest displays.
    using D=SplitDisplay;
    assert(D::OpenChannel(&left, 3, 20) && D::OpenChannel(&right, 3, 20));
    assert(!D::OpenChannel(&left, 3, 21));
    assert(!D::AllocateChannel(&left, 3, 1));
    assert(D::AllocateChannel(&left, 3, 0));
    assert(!D::AllocateChannel(&left, 3, 0));
    assert(!D::JoinGroup(&left, 3, 5, 20));
    assert(!D::MapChannel(&left, 3, 21));
    assert(D::MapChannel(&left, 3, 20));
    assert(!D::JoinGroup(&left, 3, 5, 21));
    assert(!D::JoinGroup(&right, 3, 5, 20));
    assert(D::JoinGroup(&left, 3, 5, 20));
    assert(!D::JoinGroup(&left, 3, 6, 20));
    D::CloseGroup(&right, 5);
    assert(!D::JoinGroup(&left, 3, 6, 20));
    D::CloseGroup(&left, 5);
    assert(D::JoinGroup(&left, 3, 6, 20));
    D::CloseChannel(&left, 3);
    D::CloseChannel(&right, 3);
    assert(!D::JoinGroup(&left, 3, 6, 20));
    for(int round=0;round<200;round++) {
        for(int i=0;i<32;i++)assert(D::OpenChannel(&left, i, 99));
        assert(!D::OpenChannel(&left, 32, 99));
        for(int i=0;i<32;i++)D::CloseChannel(&left, i);
    }
    puts("PASS: group ownership, matching channel IDs, release, capacity and 200 reopens");
    {
        constexpr auto info=D::Characteristics();
        constexpr auto ids=D::Topology();
        static_assert(sizeof(info)==0xd8 && info[23]==0xc797 && info[24]==0xc7c0);
        static_assert(info[3]==info[38] && info[30]==19 && info[18]==40 && info[8]==D::tpcs);
        static_assert((info[21]&0xf00)==0x600 && D::tpc_mask==63);
        for(unsigned i=0;i<12;++i) {
            assert(ids[2*i]==(i<6?0:0xc0));
            assert(ids[2*i+1]==(i<6?i:0xc0));
        }
        using Mode=D::Profile;
        assert(!D::Extended(&left,0) && !D::Extended(&left,-1,Mode::Select));
        for(int fd=0;fd<32;++fd)assert(D::Extended(&left,fd,Mode::Select));
        assert(!D::Extended(&left,32,Mode::Select) && D::Extended(&left,0));
        assert(!D::Extended(&right,0) && D::Extended(&right,0,Mode::Select));
        assert(D::Extended(&left,0,Mode::Release) && !D::Extended(&left,0));
        assert(D::Extended(&right,0) && D::Extended(&left,32,Mode::Select));
        for(int fd=1;fd<=32;++fd)assert(D::Extended(&left,fd,Mode::Release));
        assert(D::Extended(&right,0,Mode::Release));
        puts("PASS: extended GSV query scope, topology, legacy handles and descriptor reuse");
    }
    auto left_vm=SplitDisplay::CreateVm(&left);
    auto right_vm=SplitDisplay::CreateVm(&right);
    assert(left_vm && right_vm && !SplitDisplay::CreateVm(&left));
    assert(!SplitDisplay::MatchesVm(&left,left_vm));
    assert(!SplitDisplay::RegisterVm(&left,0));
    assert(SplitDisplay::RegisterVm(&left,left_vm));
    assert(!SplitDisplay::MatchesVm(&right,right_vm));
    assert(SplitDisplay::RegisterVm(&right,right_vm));
    {
        // A full set of distinct GSV registrations must fit even with two
        // live VMs. Releasing one entry only makes that owner's slot reusable.
        constexpr uint64_t base=0x300000;
        for(unsigned i=0;i<SplitSpace::max_ranges;++i) {
            assert(D::SetBacking(&left,base+i*4096,4096,true));
            assert(D::SetBacking(&right,base+i*4096,4096,true));
        }
        const uint64_t extra=base+SplitSpace::max_ranges*4096;
        for(auto* pane:{&left,&right})assert(!D::SetBacking(pane,extra,4096,true));
        assert(D::SetBacking(&left,base,4096,false));
        assert(D::SetBacking(&left,extra,4096,true));
        assert(!D::HasBacking(&left,base,4096) && D::HasBacking(&right,base,4096));
        assert(!D::SetBacking(&right,extra,4096,true));
        assert(D::SetBacking(&left,extra,4096,false));
        assert(D::SetBacking(&right,base,4096,false));
        for(unsigned i=1;i<SplitSpace::max_ranges;++i) {
            for(auto* pane:{&left,&right})assert(D::SetBacking(pane,base+i*4096,4096,false));
        }
        puts("PASS: 128 simultaneous GSV registrations per pane, exhaustion, independent reuse and cleanup");
    }
    assert(!SplitDisplay::SetBacking(&left,4097,4096,true));
    assert(!SplitDisplay::SetBacking(&left,UINT64_MAX-4095,4096,true));
    assert(SplitDisplay::SetBacking(&left,4096,8192,true));
    assert(SplitDisplay::HasBacking(&left,8192,4096));
    assert(!SplitDisplay::HasBacking(&left,8192,4097));
    assert(!SplitDisplay::HasBacking(&right,8192,4096));
    assert(!SplitDisplay::SetBacking(&left,8192,8192,true));
    assert(SplitDisplay::SetBacking(&left,4096,8192,false));
    assert(!SplitDisplay::HasBacking(&left,4096,8192));
    assert(SplitDisplay::SetBacking(&left,4096,8192,true));
    auto left_as=std::make_shared<TestSpace>(), right_as=std::make_shared<TestSpace>();
    assert(D::Import(&left,left_vm,left_as,&left) && D::Import(&right,right_vm,right_as,&right));
    uint32_t sample=0, sequence=5;
    const auto read=[&](uint32_t id){assert(id==12);return sequence;};
    for(auto* pane:{&left,&right}) {
        assert(D::OpenChannel(pane,4,99));
        assert(D::AllocateChannel(pane,4,0));
        assert(D::MapChannel(pane,4,99,pane));
        assert(!D::SignalAddress(pane,4,pane,12));
        assert(D::JoinGroup(pane,4,8,99));
        assert(!D::SignalAddress(pane,4,pane,192));
        assert(!D::SignalAddress(pane,4,pane,0));
        assert(D::SignalAddress(pane,4,pane,12)==SplitSpace::base+12*SplitSpace::stride);
        assert(!D::SignalAddress(pane,4,pane,13));
        assert(D::Counter(pane,pane,12,read,sample) && sample==sequence);
        ++sequence;
    }
    assert(!D::Counter(&left,&right,12,read,sample));
    assert(!D::Counter(&right,&left,12,read,sample));
    assert(D::Counter(&left,nullptr,12,read,sample) && sample==7);
    assert(!D::Counter(&right,nullptr,13,read,sample));
    // Distinct guests may have the same channel ID and different progress.
    const auto behind=[](uint32_t id){assert(id==12);return 6u;};
    assert(D::FrameReady(&left,~12u,0,7,read));
    assert(!D::FrameReady(&right,~12u,0,7,behind));
    assert(!D::FrameReady(&left,~12u,0,8,read));
    assert(D::FrameReady(&left,~12u,0,UINT32_MAX,read));
    assert(!D::FrameReady(&left,~12u,0,0x80000007u,read));
    assert(D::FrameReady(&left,~12u,1,7,read));
    assert(!D::FrameReady(&left,~12u,1,0x100000007ull,read));
    assert(!D::FrameReady(&left,~12u,2,1,read));
    assert(!D::FrameReady(&left,~13u,1,1,read));
    assert(!D::FrameReady(&left,~0u,0,0,read));
    assert(!D::FrameReady(&left,0,0,0,read));
    puts("PASS: VI2 waits for the presenting guest GPU channel, including wraparound and full targets");

    assert(!D::Import(&left,left_vm,right_as) && !D::Imported(&right,right_vm+1));
    constexpr uint64_t va=D::user_first;
    assert(!left_as->Map(va,0xbad000,8192,1));
    assert(left_as->Map(va,4096,8192,1) && right_as->Map(va,4096,8192,1));
    assert(!left_as->Map(va+4096,4096,4096,1) && !left_as->Map(va-4096,4096,4096,1));
    assert(!left_as->Map(va+1,4096,4096,1) && !left_as->Map(va,UINT64_MAX-4095,8192,1));
    assert(!left_as->Map(SplitSpace::base,4096,4096,1));
    assert(left_as->Holds(1) && !left_as->Holds(2) && !left_as->Exact(va,4096,true));
    assert(!D::SetBacking(&left,4096,8192,false));
    assert(left_as->Exact(va,8192,true) && !left_as->Holds(1) && left_as->live==0);
    for(unsigned i=0;i<128;++i)assert(left_as->Map(va+i*4096,4096,4096,1));
    assert(!left_as->Map(va+128*4096,4096,4096,1));
    SplitDisplay::CloseVm(&left,left_vm);
    assert(!left_as->live && !left_as->Map(va,4096,8192,1));
    assert(right_as->live==1 && right_as->Exact(va,8192,false));
    assert(!D::FrameReady(&left,~12u,0,1,read));
    assert(!D::Counter(&left,&left,12,read,sample));
    assert(D::Counter(&right,&right,12,read,sample));
    D::CloseGroup(&right,8);
    assert(!D::Counter(&right,&right,12,read,sample));
    D::CloseChannel(&right,4);
    D::CloseChannel(&left,4);
    puts("PASS: concurrent channel counters, isolated GPUs, group and VM release");
    D::Release(&right,right_as);
    assert(!right_as->live && !D::Imported(&right,right_vm));
    puts("PASS: mapped page lifetimes, overlap, same VA in two panes and independent teardown");
    assert(!SplitDisplay::HasBacking(&left,4096,8192));
    assert(!SplitDisplay::MatchesVm(&left,left_vm));
    assert(SplitDisplay::MatchesVm(&right,right_vm));
    assert(SplitDisplay::CreateVm(&left)!=left_vm);
    assert(!SplitDisplay::RegisterVm(&left,left_vm));
    SplitDisplay::CloseVm(&right,right_vm);
    auto cpu=std::make_unique<PanePixels>();
    cpu->fill(177);
    assert(SplitDisplay::Queue(&left,cpu));
    assert(ns1_split_begin_frame(&left));
    a.Publish(left);
    a.Publish(left,&gpu);
    assert(!left.frame_number);
    ns1_split_cancel_frame(&left);
    a.Publish(left);
    a.Publish(left,&gpu);
    b.Publish(right,&gpu,true);
    assert(ns1_split_take(&left,out.data(),out.size())==1 && out.front()==177);
    assert(ns1_split_take(&right,out.data(),out.size())==1);
    for (size_t y=0;y<NS1_SPLIT_HEIGHT;++y)
        assert(!std::memcmp(out.data()+y*NS1_SPLIT_STRIDE,
            gpu.data()+(NS1_SPLIT_HEIGHT-1-y)*NS1_SPLIT_STRIDE,NS1_SPLIT_STRIDE));
    for (int i=0;i<100;++i) {
        auto next=std::make_unique<PanePixels>();
        next->fill(231);
        assert(SplitDisplay::Queue(&left,next));
        std::thread callback([&]{ a.Publish(left,&gpu); });
        a.Publish(left);
        callback.join();
        assert(ns1_split_take(&left,out.data(),out.size()));
        if(out==gpu) {
            a.Publish(left);
            assert(ns1_split_take(&left,out.data(),out.size()));
        }
        for(auto pixel:out) assert(pixel==231);
    }
    ns1_split_request_stop(&left);
    a.Publish(left,&gpu);
    b.Publish(right,&gpu);
    assert(!ns1_split_take(&left,out.data(),out.size()));
    assert(ns1_split_take(&right,out.data(),out.size())==2 && out==gpu);
    puts("PASS: CPU and GPU race, flipped rows, delayed readback, isolated stop");
}
