// SPDX-License-Identifier: GPL-3.0-or-later
#include "split_branch.hpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <random>
using namespace Ns1::SplitBranch;
struct Reg {
    std::array<Wide,31> values{};
    Word flags{};
    Word GetRawValue() const {return flags;}
    void SetRawValue(Word v) {flags=v;}
    Reg& ReadNzcv(){return *this;}
    Wide ReadXRegister(unsigned i) const {return values.at(i);}
    void WriteXRegister(unsigned i,Wide x) {values.at(i)=x;}
};

struct Vec {
    std::array<unsigned char,16> raw;
    const auto* GetBytes() const {return raw.data();}
    bool operator==(const Vec&) const = default;
};
struct Sim {
    std::array<Vec,32> v{};
    const Vec& ReadVRegister(unsigned i) const {return v.at(i);}
    void WriteVRegister(unsigned i,Vec x){v.at(i)=x;}
};
static void check_lane() {
    Sim sim;
    auto copy=[&](Word op){return Ns1::SplitLane::copy<Sim,Vec>(sim,op);};
    for(unsigned i=0;i<16;i++)sim.v[31].raw[i]=i+1;
    for(unsigned size:{1u,2u,4u,8u}){
        for(unsigned i=0;i<16/size;i++){
            auto op=0x5e0007feu|((2*i+1)*size<<16);
            assert(copy(op));
            Vec expected{};
            for(unsigned j=0;j<size;j++)expected.raw[j]=1+i*size+j;
            assert(sim.v[30]==expected);
            sim.v[30]=sim.v[31];
            assert(copy(op&~32u) && sim.v[30]==expected);
        }
    }
    assert(copy(0x5e0c07fe));
#ifdef __aarch64__
    Vec reference;
    asm volatile("ldr q31,[%1]\n\tmov s30,v31.s[1]\n\tstr q30,[%0]"
            :: "r"(&reference),"r"(&sim.v[31]) : "v30","v31","memory");
    assert(reference==sim.v[30]);
#endif
    auto before=sim.v;
    for(auto op:{0x5e0007feu,0x5e1007feu,0x4e0c07feu,0x5e0c0ffeu})
        assert(!copy(op) && before==sim.v);
    puts("PASS: scalar lane copies, register alias, upper bits and reserved encodings");
    for(unsigned i=0;i<32;++i)for(unsigned j=0;j<16;++j)sim.v[i].raw[j]=i*13+j;
    sim.v[29].raw={0,15,16,31,32,47,48,63,64,100,128,255,2,20,13,14};
#ifdef __aarch64__
    asm volatile("ldr q30,[%1]\n\tldr q31,[%2]\n\tldr q29,[%3]\n\t"
                 "tbl v30.16b,{v30.16b,v31.16b},v29.16b\n\tstr q30,[%0]"
                 :: "r"(&reference),"r"(&sim.v[30]),"r"(&sim.v[31]),"r"(&sim.v[29])
                 : "v29","v30","v31","memory");
    assert(copy(0x4e1d23de) && sim.v[30]==reference);
#endif
    const Sim base=sim;
    for(unsigned q:{0u,1u})for(unsigned extend:{0u,1u})for(unsigned len=1;len<=4;++len)
        for(unsigned d:{0u,29u,30u,31u}) {
            sim=base;
            const auto inst=0x0e000000u|(q<<30)|(29<<16)|((len-1)<<13)|(extend<<12)|(30<<5)|d;
            Vec want{};
            for(unsigned i=0;i<(q?16:8);++i) {
                unsigned idx=base.v[29].raw[i];
                want.raw[i]=idx<16*len ? base.v[(30+idx/16)%32].raw[idx%16] :
                            extend ? base.v[d].raw[i] : 0;
            }
            auto expected=base.v;
            expected[d]=want;
            assert(copy(inst) && sim.v==expected);
        }
    puts("PASS: TBL and TBX, wrapped tables, out-of-range indices and overlapping registers");
    for(unsigned q:{0u,1u})for(unsigned rev:{0u,1u})for(unsigned alias:{0u,1u}) {
        const unsigned d=alias?30:31;
        for(unsigned batch=0;batch<32;++batch){
            sim=base;
            Vec want{};
            for(unsigned i=0;i<16;++i) {
                unsigned value=(batch*8+i)&255;
                sim.v[30].raw[i]=value;
                if(!q && i>=8)continue;
                if(!rev)want.raw[i]=static_cast<unsigned char>(~value);
                else for(unsigned j=0;j<8;++j)want.raw[i]|=((value>>j)&1)<<(7-j);
            }
#ifdef __aarch64__
            asm volatile("ldr q30,[%2]\n\tmvn v31.8b,v30.8b\n\tstr q31,[%0]\n\t"
                         "rbit v31.16b,v30.16b\n\tstr q31,[%1]"
                         :: "r"(&reference),"r"(&sim.v[0]),"r"(&sim.v[30])
                         : "v30","v31","memory");
            if(!q && !rev)assert(reference==want);
            if(q && rev)assert(sim.v[0]==want);
#endif
            assert(copy(0x2e205800u|(q<<30)|(rev<<22)|(30<<5)|d));
            assert(sim.v[d]==want);
        }
    }
    puts("PASS: byte inversion, bit reversal, all byte inputs and upper lane clearing");
}

// A register-only loop, followed by a memory operation. Check every
// quantum cut and interrupt against one instruction per dispatch.
static void check_blocks() {
    constexpr Word code[] = {
        0x11000421, // add w1,w1,#1
        0x7100243f, // cmp w1,#9
        0x54ffffc1, // b.ne -8
        0xd503201f, // nop
        0x14000002, // b +8
        0xd4000001, // svc, skipped
        0xb9400004  // ldr, stop before access
    };
    for (unsigned limit=0;limit<=64;limit++) {
        Reg r, reference;
        Wide pc=0x1000, last=0,expected=pc, refLast=0;
        Word op=0, refOp=0;
        auto count=follow(r,code,7,pc,limit,[]{return false;},pc,last,op);
        unsigned n=0;
        while(n<limit && expected<0x1018){
            refLast=expected;refOp=code[(expected-0x1000)/4];
            assert(step(reference,refOp,expected));
            ++n;
        }
        assert(n==count && r.flags==reference.flags && r.values==reference.values);
        assert(last==refLast && refOp==op && pc==expected);
        if(limit>=29) assert(r.values[1]==9 && count==29 && pc==0x1018);
        unsigned polls=0;
        Reg interrupted;
        pc=0x1000;
        auto done=follow(interrupted,code,7,pc,64,[&]{return polls++==limit;},pc,last,op);
        assert(done==count && interrupted.values==r.values && interrupted.flags==r.flags && pc==expected);
    }
    Reg r;
    Wide pc=0x1ffc,last=0;
    Word op=0;
    auto ok=[] {return false;};
    assert(!follow(r,code,2,pc,64,ok,pc,last,op));
    assert(!follow(r,code,65,0x1000,64,ok,pc,last,op));
    assert(follow(r,code,1,pc,64,ok,pc,last,op)==1 && pc==0x2000);
    const Word loop=0x14000000;
    assert(follow(r,&loop,1,pc,64,ok,pc,last,op)==64 && pc==0x2000);
    for (auto value:{0ull,1ull,1ull<<31,1ull<<32,1ull<<63,~0ull}) {
        r.values[2]=value;
        for (unsigned inv:{0u,1u}) {
            for (unsigned bit=0;bit<64;bit++) {
                const Word test=0x36000002u|(inv<<24)|((bit&31)<<19)|((bit>>5)<<31)|(0x3fffu<<5);
                pc=0x1000;
                assert(step(r,test,pc) && pc==(((value>>bit)&1u)==inv?0xffc:0x1004));
            }
            for (unsigned wide:{0u,1u}) {
                pc=0x1000;
                assert(step(r,0x34000042u|(inv<<24)|(wide<<31),pc));
                assert(pc==(bool(wide?value:Word(value))==inv?0x1008:0x1004));
            }
        }
    }
    pc=0x1000;
    assert(step(r,0x17ffffff,pc) && pc==0xffc);
    for(unsigned off=0;off<4096;off+=4){
        Wide address=0x700000000ull+off;
        auto one=fetchWindow(address,false);
        assert(one.first==address && one.index==0 && one.words==1);
        auto group=fetchWindow(address,true);
        assert(group.index<group.words && group.words<=32 && group.index<=8);
        assert(group.first+4*group.index==address);
        assert((group.first>>12)==(address>>12));
        assert(((group.first+4*group.words-1)>>12)==(address>>12));
    }
    assert(step(r,0x94000001,pc) && pc==0x1000 && r.values[30]==0x1000);
    assert(step(r,0x97ffffff,pc) && pc==0xffc && r.values[30]==0x1004);
    auto here=Wide{0x345678};
    assert(step(r,0x70ffffe3,here) && r.values[3]==0x345677);
    assert(step(r,0xf0ffffe3,here) && r.values[3]==0x344000);
    assert(step(r,0xb0000003,here) && r.values[3]==0x346000);
    assert(step(r,0x92800003,here) && r.values[3]==~Wide(0));
    assert(step(r,0xf2c24683,here) && r.values[3]==0xffff1234ffffffffull);
    assert(step(r,0x72a00003,here) && r.values[3]==0xffff);
    assert(step(r,0x12800003,here) && r.values[3]==0xffffffff);
    assert(!step(r,0x32800003,here) && !step(r,0x72c00003,here));
    puts("PASS: single-fetch windows at every page offset, direct calls, PC-relative and wide constants");
    assert(!step(r,0xd503203f,pc) && pc==0xffc);
    assert(step(r,0x3400005f,pc) && pc==0x1004);
    {
        Reg extended{};
        extended.values[2]=0x123456780ull;
        extended.values[3]=0xabcdef12ffffffffull;
        Wide p=0x4000;
        assert(step(extended,0x8b234041u,p) && extended.values[1]==0x22345677full);
        assert(step(extended,0xcb23d041u,p) && extended.values[1]==0x123456790ull);
        assert(!step(extended,0xcb23d441u,p)); // reserved shift 5
        assert(!step(extended,0x8b2343e1u,p) && !step(extended,0x8b23405fu,p)); // SP
        extended.values[30]=0x5111;
        assert(!step(extended,0xd65f03c0u,p) && p==0x4008);
        extended.values[30]=0x5110;
        assert(step(extended,0xd65f03c0u,p) && p==0x5110);
        assert(!step(extended,0xd65f0bffu,p));
        puts("PASS: extended addressing and ordinary return with guest target checks");
    }
    const auto& zero=Ns1::SplitZero::loop;
    pc=0x100c;last=0x1008;r.flags=0x20000000;r.values[3]=0x8000;
    assert(follow(r,zero.data(),4,0x1000,32,ok,pc,last,op)==1);
    assert(pc==0x1000 && last==0x100c && op==zero[3] && r.values[3]==0x8000);
    assert(!follow(r,zero.data(),2,pc,32,ok,pc,last,op));
    const Word single=zero[0];
    assert(follow(r,&single,1,pc,32,ok,pc,last,op)==1);
    assert(pc==0x1004 && r.values[3]==0x8040);
    for (Word entry:{0x0b020021u,0xd37e7c41u,0x1b020041u}) {
        const Word pixels[]={entry,0x17ffffff};
        pc=0x1004;last=0x1000;
        assert(follow(r,pixels,2,0x1000,32,ok,pc,last,op)==1);
        assert(last==0x1004 && op==pixels[1] && pc==0x1000);
    }
    puts("PASS: short branch blocks, page ends, interrupts, backward branches and zero registers");
}

static void checkLookupTail() {
    std::array<Word,23> code{};
    std::copy(lookupWords.begin(),lookupWords.end(),code.begin());
    std::copy(lookupTail.begin(),lookupTail.end(),code.begin()+11);
    code[3]|=0x8e0;code[5]|=0x8a0;
    assert(lookupTailShape(code.data(),code.size()) && !lookupTailShape(code.data(),22));
    for(unsigned n=11;n<23;++n){
        auto changed=code;
        changed[n]^=1;
        assert(!lookupTailShape(changed.data(),23));
    }
    std::mt19937_64 random(720851);
    unsigned full=0,partial=0,miss=0;
    for(unsigned i=0;i<24000;++i) {
        const Wide pc=(i%7==0)?0x1fc0:0x1f78;
        Reg r{};
        for(auto& x:r.values)x=random();
        r.flags=i<<28;
        r.values[1]=0;r.values[5]=20;r.values[6]=i%2?9:Word(-9);
        r.values[7]=0x20000;r.values[8]=0;r.values[9]=77;
        r.values[10]=0x30000;r.values[11]=0xffff;
        r.values[12]=i%31?0x40000:pc;r.values[13]=77;
        auto ref=r;
        const unsigned stop=(i/4)%16, budget=i%65;
        unsigned calls=0;
        auto read=[&](Wide at,void* dst,unsigned bytes) {
            ++calls;
            if(calls==stop)return false;
            if(bytes==2){
                assert(at>=0x30000 && at<0x40000);
                const std::uint16_t index=unsigned(at-0x30000)/2+128;
                std::memcpy(dst,&index,sizeof index);
            } else {
                assert(bytes==1 && at>=0x20000 && at<=0x40001);
                const unsigned mismatch=i%4;
                bool differs=(mismatch==1 && (at%128==8 || at%128==118)) ||
                    (mismatch==2 && at==0x40000) || (mismatch==3 && at==0x40001);
                *static_cast<std::uint8_t*>(dst)=differs?76:77;
            }
            return true;
        };
        Wide next=pc,last=pc;
        Word op=code[0];
        const auto done=lookup(r,pc,budget,read,[&]{return !(i%11) && calls>=4;},
                               next,last,op,true);
        assert(done<=budget && ((pc&4095)<=4096-92 || done<=11));
        const auto saved=calls;
        calls=0;
        Wide expected=pc,prior=pc;
        Word final=code[0];
        for(unsigned j=0;j<done;++j) {
            prior=expected;
            final=code.at((expected-pc)/4);
            if(step(ref,final,expected))continue;
            assert(load(ref,final,[&](Wide at,void* out,unsigned bytes){assert(read(at,out,bytes));}));
            expected+=4;
        }
        assert(next==expected && last==prior && final==op && r.flags==ref.flags && r.values==ref.values);
        assert(saved==calls || (saved==calls+1 && saved==stop));
        full+=next==pc+92;partial+=next==pc+64 || next==pc+80;
        miss+=next==pc && done>=15;
    }
    assert(full && partial && miss);
    puts("PASS: match suffix, three back edges, changed code, short budgets and partial reads");
}

static void checkLookup() {
    auto loop=lookupWords;
    loop[3]|=0x8e0;loop[5]|=0x8a0;
    assert(lookupShape(loop.data(),11) && !lookupShape(loop.data(),10));
    for(unsigned j=0;j<11;++j) {
        auto invalid=loop;
        invalid[j]^=1;
        assert(!lookupShape(invalid.data(),11));
    }
    std::mt19937_64 random(483758);
    constexpr Wide pc=0x1f00;
    for(unsigned i=0;i<12000;++i) {
        Reg r{};
        for(auto& x:r.values)x=random();
        r.values[5]=i%9;r.values[6]=i%19-9;
        r.values[7]=0x22000;r.values[8]=i%23==0?65535:0;
        r.values[9]=i%11==0?i%128:256;
        r.values[10]=0x30000;r.values[11]=65535;
        r.flags=i<<28;
        const unsigned stop=i%14,budget=i%65;
        auto expected=r;
        unsigned n=0;
        auto read=[&](Wide address,void* buf,unsigned bytes){
            ++n;
            if(n==stop)return false;
            if(bytes==1)*static_cast<std::uint8_t*>(buf)=i%128;
            else {
                const std::uint16_t value=1+((address/2+i)%65535);
                std::memcpy(buf,&value,2);
            }
            return true;
        };
        Wide next=pc,last=pc;Word op=loop[0];
        const auto count=lookup(r,pc,budget,read,[]{return false;},next,last,op);
        assert(count<=budget && count<=55 && (count%11==2 || count%11==0));
        const auto reads=n;
        Wide ref=pc,prev=pc;
        Word final=loop[0];n=0;
        for(unsigned j=0;j<count;++j) {
            prev=ref;final=loop.at((ref-pc)/4);
            if(step(expected,final,ref))continue;
            assert(load(expected,final,[&](Wide addr,void* out,unsigned bytes){
                assert(read(addr,out,bytes));
            }));
            ref+=4;
        }
        assert(next==ref && last==prev && op==final && r.values==expected.values &&
               r.flags==expected.flags && (reads==n || (reads==n+1 && reads==stop)));
    }
    Reg r{};
    r.values[10]=0x2000;r.values[5]=12;r.values[7]=0x4000;
    Wide next=pc,last=pc;Word op=loop[0];unsigned calls=0;
    auto interrupted=[&] {return calls>0;};
    auto read=[&](Wide,void* out,unsigned bytes){
        ++calls;assert(bytes==2);std::memset(out,1,2);return true;
    };
    assert(!lookup(r,0x1fe0,64,read,interrupted,next,last,op));
    assert(!lookup(r,pc,65,read,interrupted,next,last,op));
    assert(!lookup(r,pc,10,read,interrupted,next,last,op));
    assert(lookup(r,pc,64,read,interrupted,next,last,op)==2 && calls==1 && next==pc+8);
    puts("PASS: bounded halfword lookup, 12000 differential runs, partial reads and cancellation");
}

static void checkScalarTail() {
    auto ready=[] { return false; };
    const auto never=[](auto...){assert(false);};
    for(unsigned scale=0;scale<4;++scale)for(unsigned opt=0;opt<8;++opt)
    for(unsigned shift:{0u,1u})for(unsigned source:{0u,1u,2u,31u})
    for(unsigned rm:{2u,31u}) {
        Reg r{};
        r.flags=0xb0000000u;r.values[0]=0x10406080;
        r.values[1]=0x4000000000ull;
        r.values[2]=0xfffffffffffffff8ull;
        const Word ins=0x38200820u|(scale<<30)|(rm<<16)|(opt<<13)|(shift<<12)|source;
        const unsigned size=1u<<scale;
        const Wide index=rm==31?0:opt==2?0xfffffff8ull:Wide(-8);
        const auto address=r.values[1]+index*(shift?size:1u);
        const Wide expected=source==31?0:r.values[source];
        auto before=r.values;
        Wide pc=0x1ffcu,last=7;
        Word op=0;unsigned calls=0;
        auto success=trailingStore(r,&ins,1,pc,1,ready,pc,last,op,
          [&](Wide at,const void* value,unsigned bytes){
            assert(at==address && bytes==size && !std::memcmp(value,&expected,size));
            assert(last==pc && op==ins);
            ++calls;
          });
        assert(success==bool(opt&2) && calls==unsigned(success));
        assert(before==r.values && r.flags==0xb0000000u);
        assert(pc==0x1ffcu+4*calls);
        if(!success)assert(last==7 && !op);
    }
    for(unsigned scale=0;scale<4;++scale)for(unsigned pre=0;pre<2;++pre)
    for(unsigned off=0;off<512;++off) {
        Reg r{};
        r.values[1]=~Wide(0);r.values[2]=0x5000;
        auto ref=r;
        Word ins=(scale<<30)|0x38400441u|(off<<12)|(pre<<11);
        const auto original=r.values;
        auto reader=[&](Wide at,void* to,unsigned bytes){
            assert(bytes==(1u<<scale) && at==0x5000+(pre?((int(off)^256)-256):0));
            std::memset(to,0xa5,bytes);return true;
        };
        assert(!groupLoad(r,ins,[](auto...){return false;}));
        assert(r.values==original);
        const bool handled=groupLoad(r,ins,reader);
        assert(indexed(ref,ins,reader,never)==handled && ref.values==r.values);
        assert(handled==(!pre || (off%(1u<<scale))==0));
    }
    Reg r{};
    for(Word bad:{0xf8408421u,0x3840145fu,0x384017e1u,0x38c01441u,0xf8008441u,0xbd000041u})
        assert(!groupLoad(r,bad,[](auto...){assert(false);return false;}));
    // post-index load, add, unscaled store, then an unrelated instruction.
    constexpr Wide start=0x1040;
    constexpr Word load1=0xb8404441u,add=0x11000421u,store=0xb81fc061u;
    for(unsigned budget=0;budget<=64;++budget)for(unsigned mode=0;mode<5;++mode) {
        r={};r.values[2]=0x5000;r.values[3]=0x6004;
        Wide next=start,last=0;Word op{},tail=0xffffffffu;
        unsigned calls=0;
        const auto steps=series(r,load1,budget,[&](Wide at,void* dst,unsigned size,bool code) {
            ++calls;
            if(!code) {
                assert(at==0x5000 && size==4 && calls==1);
                Word value=41;
                std::memcpy(dst,&value,4);
                return mode!=1;
            }
            assert(calls==2 && size==128 && at<=start+4);
            Word fresh[]{add,mode==3?0xb8227885u:store,add};
            std::memset(dst,0,size);
            std::memcpy(static_cast<char*>(dst)+start+4-at,fresh,sizeof(fresh));
            return mode!=2;
        },[&]{return mode==4 && calls>0;},next,last,op,&tail);
        const unsigned done=(!budget || mode==1)?0:(budget==1 || mode==2 || mode==4)?1:2;
        assert(steps==done && next==start+4*steps && r.values[2]==0x5000+4*bool(done));
        assert(op==(done==0?0:done==1?load1:add));
        assert(tail==((budget>=3 && !mode)?store:0u));
        if(!tail)continue;
        assert(!trailingStore(r,&tail,1,next,1,[]{return true;},next,last,op,never));
        try {
            trailingStore(r,&tail,1,next,1,ready,next,last,op,[](auto...){throw 1;});
            assert(false);
        } catch(int) {assert(next==start+8 && last==next && op==store);}
        assert(trailingStore(r,&tail,1,next,1,ready,next,last,op,
               [&](Wide at,const void* src,unsigned bytes) {
                  assert(at==0x6000 && bytes==4 && *static_cast<const Wide*>(src)==42);
               }));
        assert(next==start+12 && r.values[1]==42);
    }
    puts("PASS: scalar tail register offsets, 4096 indexed load comparisons, exact failure PC, cancelled stores and fill priority");
}

static void checkReadSeries() {
    constexpr Wide begin=0x1840;
    constexpr Word first=0xb9400041u; // ldr w1,[x2]
    // ldr w1,[x2]; add w3,w3,#1; ldr w4,[x2,#4]; b .-12
    std::array<Word,4> loop={first,0x11000463u,0xb9400444u,0x17fffffdu};
    for(unsigned failAt=0;failAt<40;++failAt)for(unsigned budget=0;budget<=64;budget++) {
        Reg r{};r.values[2]=0x3000;r.flags=0xa0000000;
        Wide next=begin,last=0;Word op=0;
        unsigned attempts=0,reads=0;
        auto read=[&](Wide addr,void* dst,unsigned size,bool fetch) {
            if(++attempts==failAt)return false;
            if(fetch) {
                assert(addr<=begin && addr+size>=begin+16 && size==128);
                std::memset(dst,0,size);
                std::memcpy(static_cast<char*>(dst)+(begin-addr),loop.data(),16);
            } else {
                assert(size==4 && addr==0x3000+4*(reads%2));
                Word value=++reads;
                std::memcpy(dst,&value,4);
            }
            return true;
        };
        const auto n=series(r,first,budget,read,[]{return false;},next,last,op);
        assert(n<=budget && r.flags==0xa0000000 && reads==(n+1)/2);
        assert(n==budget || attempts==failAt);
        assert(next==begin+4*(n%4));
        if(n)assert(last==begin+4*((n-1)%4) && op==loop[(n-1)%4]);
        assert(r.values[1]==(reads ? (reads-1)/2*2+1:0) && r.values[3]==(n+2)/4 && r.values[4]==reads/2*2);
    }
    for(unsigned mode=0;mode<4;++mode) {
        Reg r{};r.values[2]=0x3000;
        Wide next=mode==1?0x1ffc:begin,last=0;Word op=0;
        unsigned calls=0;
        const auto read=[&](Wide addr,void* dst,unsigned size,bool fetch){
            ++calls;
            if(fetch) {
                assert(mode==0 && calls==2);
                std::memset(dst,0,size);
                Word stop=0xb9000041u; // a newly observed store ends the group
                std::memcpy(static_cast<char*>(dst)+(next-addr),&stop,4);
            } else {
                Word v=0xff;
                std::memcpy(dst,&v,4);
            }
            return true;
        };
        const auto steps=series(r,first,64,read,[&]{return mode==3 || (mode==2 && calls);},next,last,op);
        assert(steps==(mode==3?0:1) && calls==(mode==3?0:mode==0?2:1));
        assert(!r.values[3] && !r.values[4] && r.values[1]==(mode==3?0:0xff));
    }
    puts("PASS: bounded read groups, refetch after load, exact failure PC, cancellation and page end");
}

static void indexed_access() {
    struct Stack: Reg {
        Wide sp=0x5800;
        Wide SplitStackPointer() const {return sp;}
        void SplitSetStackPointer(Wide x){sp=x;}
    };
    auto never=[](auto...){assert(false);};
    unsigned cases=0;
    for(bool pair:{false,true})for(bool pre:{false,true})for(bool read:{false,true})
    for(bool stack:{false,true})for(unsigned shift=pair?2:0;shift<4;++shift) {
        unsigned size=1u<<shift, n=stack?31:11;
        int limit=pair?64:256;
        for(int imm=-limit;imm<limit;imm++) {
            Stack r{};
            const Wide delta=Wide(imm)*(pair?size:1);
            r.values[n==31?3:n]=0x5800;
            r.values[1]=0xfeedabcd14567890ull;r.values[2]=0x432156780abcddefull;
            auto original=r;
            const Wide target=0x5800+delta, address=pre?target:0x5800;
            const Word w=(pair ?
                 (0x28800000u|((shift-2)<<31)|(Word(pre)<<24)|((Word(imm)&127)<<15)|(2<<10)) :
                 (0x38000400u|(shift<<30)|(Word(pre)<<11)|((Word(imm)&511)<<12))) |
                 (Word(read)<<22)|(n<<5)|1;
            if((address&(size-1)) || (stack && (target&15))) {
                assert(!indexed(r,w,never,never));continue;
            }
            const unsigned parts=pair?2:1;
            const Wide mask=UINT64_MAX>>(64-8*size);
            for(unsigned fault=0;fault<=parts;++fault) {
                unsigned calls=0,stores=0;
                r=original;
                auto check=[&](Wide a,unsigned bytes){
                    assert(bytes==size && a==address+size*calls && calls<parts);
                    if(calls++==fault)throw 42;
                };
                try {
                    assert(indexed(r,w,[&](Wide a,void* p,unsigned bytes){
                        assert(read);check(a,bytes);
                        Wide data=original.values[calls]+1;
                        std::memcpy(p,&data,bytes);
                    },[&](Wide a,const void* p,unsigned bytes){
                        assert(!read);check(a,bytes);
                        assert(!std::memcmp(p,&original.values[calls],bytes));
                        ++stores;
                    }));
                    assert(fault==parts && calls==parts);
                    auto expected=original;
                    if(stack)expected.sp=target;else expected.values[n]=target;
                    if(read)for(unsigned i=1;i<=parts;++i)
                        expected.values[i]=(original.values[i]+1)&mask;
                    assert(expected.sp==r.sp && expected.values==r.values);
                    ++cases;
                } catch(int reason) {
                    assert(reason==42 && calls==fault+1 && stores==(read?0:fault));
                    assert(r.values==original.values && r.sp==original.sp);
                }
            }
        }
    }
    Stack a{};
    for(Word bad:{0xa94007e0u,0xa9bf7800u,0xa8c103e0u,0xa8c1781eu,
                  0xf8408400u,0xf8008c00u,0xa9bf7bfdu^(1u<<26),
                  0x694007e0u,0x68c107e0u,0x38c01420u,0x3c401420u,0xf8608420u})
        assert(!indexed(a,bad,never,never));
    a.sp=0x5008;
    assert(!indexed(a,0xa9bf7bfdu,never,never));
    a.values[11]=0x5ff8;
    assert(!indexed(a,0xa8c10961u,never,never));
    Wide pc=0x8000;
    a.sp=0x138001000ull;
    a.flags=0xf0000000;
    assert(step(a,0x910003fdu,pc) && a.values[29]==a.sp);
    assert(step(a,0xd10083ffu,pc) && a.sp==0x138000fe0ull);
    assert(step(a,0x910083ffu,pc) && a.sp==a.values[29]);
    assert(step(a,0x114007ffu,pc) && a.sp==0x38002000);
    assert(a.flags==0xf0000000 && pc==0x8010);
    printf("PASS: %u pre/post-index operations, signed offsets, stack updates and fault ordering\n",cases);
}

static void stack_access() {
    struct StackReg: Reg {
        Wide sp{0x8800};
        Wide SplitStackPointer() const {return sp;}
    } r;
    r.flags=0x60000000;
    constexpr Wide v=0xaaaabbbbccccddddull;
    unsigned calls=0;
    auto never=[](auto...){assert(false);};
    for(unsigned size:{4u,8u})for(int off=-64;off<64;off++){
        Word op=(size==4?0x29000000u:0xa9000000u)|((Word(off)&127)<<15)|(20u<<10)|(31u<<5)|19;
        const Wide addr=Wide(0x8800+off*int(size));
        const Wide mask=size==4?UINT32_MAX:UINT64_MAX;
        auto read=[&](Wide a,void* dst,unsigned n){
            assert(n==size && a==addr+size*calls && calls<2);
            Wide d=v+calls++;
            __builtin_memcpy(dst,&d,n);
        };
        calls=0;
        assert(offsetPair(r,op|0x400000,read,never));
        assert(calls==2 && r.values[19]==(v&mask) && r.values[20]==((v+1)&mask));
        calls=0;
        assert(offsetPair(r,op,never,[&](Wide a,const void* src,unsigned n){
            Wide d{};
            assert(n==size && a==addr+size*calls && calls<2);
            __builtin_memcpy(&d,src,n);
            assert(d==((v+calls)&mask));++calls;
        }));
        assert(calls==2 && r.sp==0x8800 && r.flags==0x60000000);
    }
    // Destination aliases the base. The second address still uses old x0.
    r.values[0]=0x8880;
    calls=0;
    assert(offsetPair(r,0xa9400400,[&](Wide addr,void* dst,unsigned size){
        assert(addr==0x8880+8*calls && size==8);
        Wide d=++calls;
        __builtin_memcpy(dst,&d,size);
    },never));
    assert(calls==2 && r.values[0]==1 && r.values[1]==2);
    // A fault in the second LDP element leaves both registers intact.
    auto before=r.values;
    calls=0;
    try {
        offsetPair(r,0xa94007e0,[&](Wide addr,void* dst,unsigned size){
            assert(size==8 && addr==r.sp+calls*8);
            if(calls++)throw 42;
            __builtin_memcpy(dst,&v,size);
        },never);
        assert(false);
    } catch(int x){assert(x==42);}
    assert(calls==2 && r.values==before);
    // The first STP store precedes the second store fault. XZR is zero.
    calls=0;
    try {
        offsetPair(r,0xa9007fff,never,[&](Wide addr,const void* src,unsigned size){
            assert(addr==r.sp+calls*8 && size==8);
            if(calls++)throw 43;
            Wide stored=1;
            __builtin_memcpy(&stored,src,size);
            assert(!stored);
        });
        assert(false);
    } catch(int x){assert(x==43);}
    assert(calls==2 && r.values==before);
    for(Word bad:{0xa9bf7bfdu,0xa8c17bfdu,0x694007e0u,0xad4007e0u,
                  0xa84007e0u,0xa94003e0u,0xa94007ffu})
        assert(!offsetPair(r,bad,never,never));
    r.sp=0x8000;
    assert(!offsetPair(r,0xa97f87e0,never,never)); // [sp,#-8] crosses page
    r.sp=0x8008;
    assert(!offsetPair(r,0xa94087e0,never,never));
    assert(!load(r,0xf94007e0,never));
    Wide pc=0x1000,last{};
    Word current{},store=0xf90007e0;
    auto ready=[](){return false;};
    assert(!trailingStore(r,&store,1,pc,1,ready,pc,last,current,never));
    r.sp=0x8000;
    assert(load(r,0xf94007e0,[&](Wide a,void* data,unsigned bytes){
        assert(a==0x8008 && bytes==8);
        __builtin_memcpy(data,&v,bytes);
    }));
    assert(r.values[0]==v);
    assert(trailingStore(r,&store,1,0x1000,1,ready,pc,last,current,
        [&](Wide a,const void* data,unsigned bytes){
            assert(a==0x8008 && bytes==8);
            Wide d{};
            __builtin_memcpy(&d,data,bytes);
            assert(d==v);
        }));
    assert(pc==0x1004 && last==0x1000 && current==store);
    puts("PASS: all signed offset pairs, aligned SP, fault order, aliases and invalid encodings");
}

static void checkFrames() {
    struct Frame: Reg {
        Wide sp{};
        Wide SplitStackPointer() const { return sp; }
        void SplitSetStackPointer(Wide value) {sp=value;}
    };
    std::mt19937_64 random(2871302);
    unsigned checked=0;
    for(unsigned push=0;push<2;++push)for(unsigned fp=0;fp<=push;++fp)
    for(unsigned pairs=1;pairs<=6;++pairs)for(unsigned frame=16*pairs;frame<=(push?512u:496u);frame+=16)
    for(unsigned test=0;test<14;++test) {
        Frame r{};
        r.sp=push?0x21000:0x20000;
        r.flags=Word(random())&0xf0000000u;
        for(auto& v:r.values)v=random();
        std::array<Word,8> pattern{};
        unsigned len=0;
        if(push) {
            pattern[len++]=0xa9807bfdu|((128-frame/8)<<15);
            if(fp)pattern[len++]=0x910003fdu;
        }
        for(unsigned j=1;j<pairs;++j)
            pattern[len++]=(push?0xa90153f3u:0xa94153f3u)+0x10802u*(j-1);
        if(!push)pattern[len++]=0xa8c07bfdu|((frame/8)<<15);
        pattern[len]=0xd65f03c0u;
        const Wide pc=test==9?0x1ffc:0x1200;
        const unsigned budget=test%7==0?0:test<8?test:64;
        const bool deny=test==10;
        if(test==11)r.sp+=8;
        if(test==12)r.sp=push?0x1000+frame:0x1000;
        std::array<Wide,12> data{},expected{};
        for(auto& d:data)d=random();
        expected=data;
        auto ref=r;
        unsigned reads=0,writes=0;
        const Wide base=push?r.sp-frame:r.sp;
        const auto done=stackFrame(r,pc,pattern.data(),len+1,budget,
            [&](Wide a,void* p,unsigned n){
                assert(!push && a==base && n<=16*pairs && !(n%16));++reads;
                if(deny)return false;
                std::memcpy(p,data.data(),n);return true;
            },[&](Wide a,const void* p,unsigned n){
                assert(push && a==base && n<=16*pairs && !(n%16));++writes;
                if(deny)return false;
                std::memcpy(data.data(),p,n);return true;
            },[&]{return test==13;});
        assert(done<=len && done<=budget && reads+writes<=1);
        if(test==8)assert(done==len);
        if(test>=10 || !budget)assert(!done);
        if(test==9)assert(done<=1);
        if(!done)assert((test==10)==(reads+writes==1));
        auto rd=[&](Wide a,void* p,unsigned n){
            assert(a>=base && a-base<=sizeof expected-n && n==8);
            std::memcpy(p,&expected.at((a-base)/8),n);
        };
        auto wr=[&](Wide a,const void* p,unsigned n){
            assert(a>=base && a-base<=sizeof expected-n && n==8);
            std::memcpy(&expected.at((a-base)/8),p,n);
        };
        for(unsigned j=0;j<done;++j){
            Wide next=pc+j*4;
            assert(indexed(ref,pattern[j],rd,wr) || offsetPair(ref,pattern[j],rd,wr) ||
                   step(ref,pattern[j],next));
        }
        assert(ref.sp==r.sp && r.values==ref.values && r.flags==ref.flags && expected==data);
        ++checked;
    }
    auto fail=[](auto...){assert(false);return false;};
    Frame f{};
    for(auto w:{0xa9807bfdu,0xa9bf7bfdu,0xa9be7bfdu,0xa8c17bfdu,0xa8c27bfdu,
                0xa9bc7bfcu,0x29bc7bfdu,0xa8c07bfdu,0xa94153f3u}) {
        f.sp=(w&0x1000000u)?0:UINT64_MAX-15;
        assert(!stackFrame(f,0x1000,&w,1,64,fail,fail,[]{return false;}));
    }
    std::array<Word,2> tail{0xa94153f3u,0xa8c27bfdu};
    f.sp=0x3ff0;
    assert(!stackFrame(f,0x1000,tail.data(),2,64,fail,fail,[]{return false;}));
    f.sp=0x3000;
    for(unsigned bad:{0xa8c17bfdu,0xa8c47bfcu,0xa8c27ffdu,0xa8c27bbdu}){
        tail[1]=bad;
        assert(!stackFrame(f,0x1000,tail.data(),2,64,fail,fail,[]{return false;}));
    }
    printf("PASS: %u callee-save frame checks, stack bounds, failed transfers and cancellation\n",checked);
}

static void checkTiles(){
    std::mt19937_64 gen(77364);
    constexpr Wide pc=0x1fb4;
    auto ok=[] { return false; };
    for(unsigned i=0;i<32768;++i) {
        Reg r{};
        for(auto& x:r.values)x=gen();
        r.values[30]&=~Wide(3);
        r.flags=Word(gen())&0xf0000000u;
        if(i<16384){
            r.values[0]=i%3==0?1920:1280;
            r.values[1]=i%64;
            r.values[2]=i/64;
        }
#ifdef __aarch64__
        // Check the native integer datapath separately from step().
        const auto x0=r.values[0], x1=r.values[1], x2=r.values[2];
        Wide a0{},a1{},a2{},a3{},a4{};
        asm volatile(
            "mov x0,%5\n\tmov x1,%6\n\tmov x2,%7\n\t"
            "lsl w3,w0,#2\n\tlsr w4,w2,#7\n\tadd w3,w3,#63\n\t"
            "ubfx x0,x1,#4,#26\n\tlsr w3,w3,#6\n\tmadd w3,w3,w4,w0\n\t"
            "ubfx x0,x2,#3,#4\n\tadd w3,w0,w3,lsl #4\n\t"
            "ubfx x0,x1,#3,#1\n\tadd w3,w0,w3,lsl #1\n\t"
            "ubfx x0,x2,#2,#1\n\tand w2,w2,#3\n\tadd w3,w0,w3,lsl #1\n\t"
            "ubfx x0,x1,#2,#1\n\tadd w3,w0,w3,lsl #1\n\t"
            "ubfiz w0,w1,#2,#2\n\tadd w3,w2,w3,lsl #2\n\tadd w0,w0,w3,lsl #4\n\t"
            "mov %0,x0\n\tmov %1,x1\n\tmov %2,x2\n\tmov %3,x3\n\tmov %4,x4"
            : "=r"(a0),"=r"(a1),"=r"(a2),"=r"(a3),"=r"(a4)
            : "r"(x0),"r"(x1),"r"(x2)
            : "x0","x1","x2","x3","x4");
#endif
        auto ref=r;
        Wide target{},next=pc;
        assert(tileOffset(r,pc,tileCode.data(),19,19,ok,target));
#ifdef __aarch64__
        assert(r.values[0]==a0 && r.values[1]==a1 && r.values[2]==a2 &&
               r.values[3]==a3 && r.values[4]==a4);
#endif
        for(Word w:tileCode)assert(step(ref,w,next));
        assert(ref.values==r.values && r.flags==ref.flags && next==target);
    }
    Reg r{};
    r.values[30]=0x1200;
    Wide to=0x4000;
    auto reject=[&](auto code,Wide addr,unsigned words,unsigned budget,bool pending) {
        auto old=r;
        assert(!tileOffset(r,addr,code.data(),words,budget,[&]{return pending;},to));
        assert(to==0x4000 && r.values==old.values && r.flags==old.flags);
    };
    for(unsigned i=0;i<19*32;++i){
        auto code=tileCode;
        code[i/32]^=1u<<(i%32);
        reject(code,pc,19,19,false);
    }
    reject(tileCode,pc+4,19,19,false);
    reject(tileCode,pc-1,19,19,false);
    reject(tileCode,pc,18,19,false);
    reject(tileCode,pc,19,18,false);
    reject(tileCode,pc,19,19,true);
    r.values[30]++;
    reject(tileCode,pc,19,19,false);
    puts("PASS: 32768 tile offsets vs scalar registers, 608 instruction mutations, budget and cancellation");
}

int main() {
    checkFrames();checkTiles();
    {
        Reg v{};
        Wide at=0;
        for (unsigned width : {32u,64u}) for (unsigned n=0;n<2;++n)
        for (unsigned s=0;s<64;++s) for (unsigned rot=0;rot<64;++rot) {
            const Word ins=(width==64?0x92000023u:0x12000023u)|(n<<22)|(rot<<16)|(s<<10);
            unsigned bits=n?64:32;
            // The highest zero of S gives the repeated element width.
            if (!n) {
                while(bits>1 && (s&bits))bits/=2;
            }
            bool valid=bits>=2 && bits<=width && (s&(bits-1))!=bits-1;
            Wide expected=0;
            if(valid)for(unsigned b=0;b<width;++b)
                if((b+rot)%bits<=s%bits)expected|=Wide(1)<<b;
            v.values[1]=UINT64_MAX;
            v.values[3]=23;
            v.flags=0xf0000000u;
            const auto before=at;
            assert(step(v,ins,at)==valid);
            assert(at==before+(valid?4:0) && v.flags==0xf0000000u);
            assert(v.values[3]==(valid?expected:23));
        }
        v.values[1]=0;
        assert(step(v,0xdac01023u,at) && v.values[3]==64);
        assert(step(v,0x5ac01023u,at) && v.values[3]==32);
        v.values[1]=1;
        assert(step(v,0xdac00023u,at) && v.values[3]==(Wide(1)<<63));
        v.values[1]=0xffffffff00000001ull;
        assert(step(v,0x5ac00021u,at) && v.values[1]==0x80000000);
        for (Word bad:{0x0b428023u,0x5ac00c23u,0x6a028023u,0x9240083fu}) {
            auto before=at;
            assert(!step(v,bad,at) && at==before);
        }
        puts("PASS: exhaustive logical masks, zero counts, in-place bits and reserved encodings");
    }
    indexed_access();
    stack_access();
    checkScalarTail();
    checkReadSeries();
    checkLookup();
    checkLookupTail();
    {
        Reg sim{};
        sim.values[2]=0x3000;
        sim.values[1]=0x0102030405060708ull;
        Wide pc=0x1000,last=0; Word op=0;
        auto ready=[]{return false;};
        unsigned calls=0;
        for(unsigned scale=0;scale<4;++scale)for(unsigned type=0;type<2;++type) {
            const Word ins=(scale<<30)|(type?0x381f8041u:0x39000c41u);
            const auto bytes=1u<<scale;
            pc=0x1000;
            assert(trailingStore(sim,&ins,1,pc,1,ready,pc,last,op,
              [&](Wide at,const void* src,unsigned size) {
                assert(at==(type?0x2ff8:0x3000+3*bytes) && size==bytes);
                assert(pc==last && op==ins && !std::memcmp(src,&sim.values[1],bytes));
                ++calls;
              }));
            assert(pc==0x1004 && last==0x1000 && sim.values[2]==0x3000);
        }
        pc=0x1000;
        const Word zero=0xf900005fu;
        auto writer=[&](Wide addr,const void* src,unsigned bytes){
            assert(addr==0x3000 && bytes==8 && !*static_cast<const Wide*>(src));
            ++calls;
        };
        for(Word bad:{0x39000041u|0x400000u,0xf90003e1u,0xb8004441u,0xbd000041u,0xb8201841u})
            assert(!trailingStore(sim,&bad,1,pc,1,ready,pc,last,op,writer));
        assert(!trailingStore(sim,&zero,1,pc,1,[]{return true;},pc,last,op,writer));
        assert(!trailingStore(sim,&zero,1,pc,0,ready,pc,last,op,writer));
        assert(!trailingStore(sim,&zero,2,0xffc,1,ready,pc,last,op,writer));
        sim.values[2]++;
        assert(!trailingStore(sim,&zero,1,pc,1,ready,pc,last,op,writer));
        sim.values[2]--;
        try {
            trailingStore(sim,&zero,1,pc,1,ready,pc,last,op,[](auto...){throw 1;});
            assert(false);
        } catch(int error) {
            assert(error==1 && pc==last && op==zero && pc==0x1000 && calls==8);
        }
        assert(trailingStore(sim,&zero,1,pc,1,ready,pc,last,op,writer) && calls==9);
        puts("PASS: trailing scalar stores, zero, fault PC, pending interrupt and bounds");
    }
    {
        constexpr Word code[]={0x91002042,0xf9400041,0x91000421};
        Reg sim{};
        sim.values[2]=0x3000;
        Wide pc=0x1000,last=0; Word op=0;
        auto ready=[]{return false;};
        unsigned count=follow(sim,code,3,0x1000,64,ready,pc,last,op);
        assert(count==1 && pc==0x1004 && last==0x1000 && sim.values[2]==0x3008);
        unsigned calls=0;
        auto read=[&](Wide at,void* out,unsigned bytes) {
            assert(at==0x3008 && bytes==8 && pc==last && op==code[1]);
            Wide value=99;
            std::memcpy(out,&value,8);
            ++calls;
        };
        for(Wide base:{0x1004ull,0x1000ull,0x1001ull,0xffcull,0x2000ull})
            assert(!trailingLoad(sim,code,3,base,0,ready,pc,last,op,read));
        assert(!trailingLoad(sim,code,3,0x1000,1,[]{return true;},pc,last,op,read));
        assert(!trailingLoad(sim,code,3,0xffc,1,ready,pc,last,op,read));
        assert(!trailingLoad(sim,code,1,0x1000,1,ready,pc,last,op,read));
        assert(!calls && last==0x1000 && op==code[0]);
        try {
            trailingLoad(sim,code,3,0x1000,1,ready,pc,last,op,[](Wide,void*,unsigned){throw 1;});
            assert(false);
        } catch(int reason) {
            assert(reason==1 && last==pc && pc==0x1004 && op==code[1] && !sim.values[1]);
        }
        assert(trailingLoad(sim,code,3,0x1000,1,ready,pc,last,op,read));
        assert(calls==1 && pc==0x1008 && last==0x1004 && sim.values[1]==99);
        assert(!trailingLoad(sim,code,3,0x1000,1,ready,pc,last,op,read));
        assert(calls==1 && pc==0x1008 && sim.values[1]==99);
        puts("PASS: trailing load, exact faulting PC, interrupt, page, quantum and end after read");
    }
    {
        Reg lr{};
        Wide p=0x1000;
        lr.values[1]=0x8000;lr.values[2]=0x1000;lr.values[10]=0x2000;
        lr.values[6]=0xaaaaaaaaffffffffull;
        lr.flags=0x30000000u;
        unsigned calls=0;
        const auto check=[&](Word cmd,Wide addr,unsigned length){
            const Wide value=0xfedcba9876543210ull;
            assert(load(lr,cmd,[&](Wide at,void* out,unsigned bytes) {
                assert(addr==at && bytes==length);
                std::memcpy(out,&value,bytes);++calls;
            }));
            assert(lr.values[cmd&31]==(value&(~Wide(0)>>(64-8*length))));
            assert(lr.flags==0x30000000u);
        };
        check(0x3866c844,0xfff,1); // signed W index
        check(0x78617941,0x12000,2); // scaled X with result alias
        lr.values[1]=0x8000;
        check(0xb85fc022,0x7ffc,4); // LDUR
        lr.values[2]=0x1000;
        check(0xf9403c41,0x1078,8);
        auto before=lr.values;
        for(Word bad:{0xf9003c41u,0xf9403fe1u,0xf9403c5fu,0x38668844u,
                      0x3dc00001u,0x38401441u,0x38401c41u,0xf8401041u})
            assert(!load(lr,bad,[&](Wide,void*,unsigned){++calls;}));
        try {
            load(lr,0xf9403c41u,[](Wide,void*,unsigned){throw 2;});
            assert(false);
        } catch(int v) {assert(v==2);}
        assert(calls==4 && lr.values==before);
        assert(step(lr,0x93407cc3u,p) && lr.values[3]==UINT64_MAX);
        lr.values[5]=0;
        assert(step(lr,0x710004a5u,p) && lr.values[5]==UINT32_MAX && lr.flags==0x80000000u);
        lr.values[5]=1;
        assert(step(lr,0x710004a5u,p) && !lr.values[5] && lr.flags==0x60000000u);
        puts("PASS: checked narrow and wide reads, aliases, exceptions and loop flags");
    }
    check_blocks();
    check_lane();
    Reg r;
    Wide pc=0x1000;
    static_assert(compare(0u,0u)==0x60000000u);
    static_assert(compare(0x80000000u,1u)==0x30000000u);
    static_assert(compare(0x7fffffffu,0xffffffffu)==0x90000000u);
    static_assert(compare(0u,1u)==0x80000000u);
    std::mt19937_64 gen{331};
    for(unsigned flags=0;flags<16;flags++) {
        for(unsigned i=0;i<256;i++) {
            const Wide a=gen(), b=gen(), nzcv=Wide(flags)<<28;
            r.values[1]=a;r.values[2]=b;
#ifdef __aarch64__
#define SELECT(OP, ASM) do { \
    Wide result; \
    asm volatile("msr nzcv,%3\n\t" ASM : "=r"(result) : "r"(a),"r"(b),"r"(nzcv) : "cc"); \
    r.flags=nzcv; auto at=pc; \
    assert(step(r,OP,at) && at==pc+4 && r.flags==nzcv && r.values[3]==result); \
} while(0)
            SELECT(0x9a820023,"csel %0,%1,%2,eq");
            SELECT(0x1a828423,"csinc %w0,%w1,%w2,hi");
            SELECT(0xda821023,"csinv %0,%1,%2,ne");
            SELECT(0x5a82b423,"csneg %w0,%w1,%w2,lt");
            SELECT(0xdac00023,"rbit %0,%1");
            SELECT(0x5ac00023,"rbit %w0,%w1");
            SELECT(0xdac01023,"clz %0,%1");
            SELECT(0x5ac01023,"clz %w0,%w1");
            SELECT(0xdac00c23,"rev %0,%1");
            SELECT(0x5ac00823,"rev %w0,%w1");
            SELECT(0x9ac22023,"lsl %0,%1,%2");
            SELECT(0x1ac22023,"lsl %w0,%w1,%w2");
            SELECT(0x9ac22423,"lsr %0,%1,%2");
            SELECT(0x1ac22423,"lsr %w0,%w1,%w2");
            SELECT(0xcb42e023,"sub %0,%1,%2,lsr #56");
            SELECT(0x0b424423,"add %w0,%w1,%w2,lsr #17");
            SELECT(0xd200c023,"eor %0,%1,#0x0101010101010101");
            SELECT(0xb200d823,"orr %0,%1,#0x7f7f7f7f7f7f7f7f");
            SELECT(0x927df023,"and %0,%1,#0xfffffffffffffff8");
#undef SELECT
#endif
            for(unsigned kind=0;kind<4;++kind)for(unsigned wide=0;wide<=1;++wide){
                r.flags=nzcv;
                Wide expected=(flags&4)?a:(kind&2?~b:b)+(kind&1);
                Word select=0x1a820023u|(wide<<31)|((kind>>1)<<30)|((kind&1)<<10);
                auto at=pc;
                assert(step(r,select,at) && at==pc+4 && r.flags==nzcv);
                assert(r.values[3]==(wide?expected:Word(expected)));
            }
            r.values[1]=a;r.values[2]=b;
#ifdef __aarch64__
#define TEST(OP, ASSEMBLY) do { \
    Wide result; \
    asm volatile("msr nzcv,%3\n\t" ASSEMBLY "\n\tmrs %0,nzcv" \
                 : "=&r"(result) : "r"(a),"r"(b),"r"(nzcv) : "cc"); \
    r.flags=nzcv;auto start=pc; \
    assert(step(r,OP,pc) && pc==start+4 && r.flags==result); \
} while(0)
            TEST(0x6b02003f,"cmp %w1,%w2");
            TEST(0xeb02003f,"cmp %1,%2");
            TEST(0x7113fc3f,"cmp %w1,#1279");
            TEST(0xf140043f,"cmp %1,#1,lsl #12");
            TEST(0x7a40d824,"ccmp %w1,#0,#4,le");
            TEST(0xfa429022,"ccmp %1,%2,#2,ls");
            TEST(0xf240083f,"tst %1,#7");
            TEST(0xea220023,"bics xzr,%1,%2");
            assert(r.values[3]==(a&~b));
            TEST(0x6a223023,"bics wzr,%w1,%w2,lsl #12");
            assert(r.values[3]==Word(a&~(b<<12)));
#undef TEST
#define COND(ID, NAME) do { \
    Wide result; \
    asm volatile("msr nzcv,%1\n\tcset %0," NAME : "=r"(result) : "r"(nzcv) : "cc"); \
    assert(passed(nzcv,ID)==bool(result)); \
} while(0)
            COND(0,"eq");COND(1,"ne");COND(2,"cs");COND(3,"cc");
            COND(4,"mi");COND(5,"pl");COND(6,"vs");COND(7,"vc");
            COND(8,"hi");COND(9,"ls");COND(10,"ge");COND(11,"lt");
            COND(12,"gt");COND(13,"le");
#undef COND
#endif
            r.flags=nzcv;
            pc=0x1000;
            assert(step(r,0x54ffffa1u,pc) && pc==((flags&4)?0x1004:0xff4));
            assert(step(r,0x528059e4,pc) && r.values[4]==719);
            assert(step(r,0x7a40d824,pc));
            assert(r.flags==(passed(nzcv,13)?compare(Word(a),0u):0x40000000u));
            for(auto op:{0x710003ffu,0xb9400004u,0xb9000004u,0x54ffffb0u,
                         0x5400000fu,0xd4000001u,0x52c00001u,0x7a40d834u}){
                auto before=r;auto start=pc;
                assert(!step(r,op,pc) && pc==start && r.flags==before.flags &&
                       r.values==before.values);
            }
        }
    }
    puts("PASS: signed and unsigned comparisons, conditional flags and branch boundaries");
}
