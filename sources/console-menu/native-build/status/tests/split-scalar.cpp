// Test the portable guest decoder against ordinary AArch64 instructions.
#include "split_scalar.hpp"
#include "split_fill.hpp"
#include "split_zero.hpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <random>

struct Registers {
    std::array<std::uint64_t,32> values{};
    std::uint32_t flags{};
    Registers& ReadNzcv() {return *this;}
    void SetRawValue(std::uint32_t bits){flags=bits;}
    std::uint64_t ReadXRegister(unsigned i) { return values[i]; }
    void WriteXRegister(unsigned i,std::int64_t v) { values[i]=v; }
};

static void check_rgb() {
    using namespace Ns1::SplitFill;
    std::array<Word,20> ramp{
        0x9bb07c4e,0x1103fc42,0xd36afdce,0x4b0e0141,0x1b077dcd,
        0x1b0b7dc0,0x1b047dce,0x1b09342d,0x1b0c0020,0x1b063821,
        0x9ba57dad,0x9ba57c00,0x9ba57c21,0xd367fdad,0xd367fc00,
        0x53103dad,0x2a0021a0,0xd367fc21,0x32081c21,0x2a010000};
    std::array<Word,16> tint{
        0xd3505c02,0xd3483c01,0x12001c00,0x1b041842,0x1b042421,
        0x1b041800,0x9ba37c42,0x9ba37c21,0x9ba37c00,0xd367fc42,
        0xd367fc21,0x53103c42,0x2a012041,0xd367fc00,0x32081c00,0x2a000020};
    std::mt19937_64 rng(111);
    unsigned total=0;
    auto compare=[&](const auto& code,bool gradient,bool required) {
        Scratch ref{};
        for(auto& v:ref.x)v=rng();
        Scratch fast=ref;
        RgbProgram program;
        bool matched=gradient ? program.gradient(ref,code.data(),code.size(),3,27)
                              : program.filter(ref,code.data(),code.size(),5,27,8,0);
        assert(!required || matched);
        if(!matched)return;
        for(unsigned j=0;j<64;j++){
            if(!gradient){
                ref.x[0]=fast.x[0]=Word(rng());
                ref.x[8]=fast.x[8]=4ull*j;
                ref.x[5]=fast.x[5]=j+1;
            }else ref.x[3]=fast.x[3]=j;
            for(auto w:code)assert(Ns1::SplitScalar::execute(ref,w));
            if(gradient)program.shade(fast);
            else program.tint(fast);
            assert(fast.dirty==ref.dirty);
            for(unsigned k=0;k<31;k++)assert(fast.x[k]==ref.x[k]);
            ++total;
        }
    };
    auto mutate=[&](auto code,bool gradient){
        for(auto& w:code)for(unsigned bit=0;bit<32;bit++){
            w^=1u<<bit;
            compare(code,gradient,false);
            w^=1u<<bit;
        }
    };
    mutate(ramp,true);
    mutate(tint,false);
    for(unsigned i=0;i<1024;i++) {
        ramp[1]=0x11000042 | (Word(rng()&4095)<<10);
        ramp[2]=0xd340fdce | (Word(i&63)<<16);
        compare(ramp,true,true);
        compare(tint,false,true);
    }
    Scratch scratch{};
    RgbProgram p,q;
    ramp[0]=(ramp[0]&~0x1f0000u)|(3u<<16);
    tint[3]=(tint[3]&~0x1f0000u)|(8u<<16);
    assert(!p.gradient(scratch,ramp.data(),20,3,27));
    assert(!q.filter(scratch,tint.data(),16,5,27,8,0));
    printf("PASS: %u RGB iterations, scalar equivalence, instruction mutations and alias rejection\n",total);
}

int main() {
    check_rgb();
    using Ns1::SplitZero::span;
    using Ns1::SplitScalar::execute;
    static_assert(span(0x1000, 129, 0x2000, 8) == 128);
    static_assert(span(0x1000, 128, 0x2000, 8) == 0);
    static_assert(span(0x1000, 65536, 0x2000, 256) == 4032);
    static_assert(span(0x1000, 65536, 0x2fc0, 256) == 4096);
    static_assert(span(0x1000, 65536, 0x2fc0, 255) == 4032);
    static_assert(span(0x1000, 4096, 0x2fc0, 256) == 4032);
    static_assert(span(0x1000, 4097, 0x2fc0, 1024) == 4096);
    for(unsigned line=0;line<64;++line)for(unsigned credit=0;credit<=256;credit++) {
        const auto address=0x3000u+line*64;
        const auto size=span(0x1000,12000,address-64,credit);
        const auto count=std::min(64-line,credit/4);
        assert(size==(count>=2?count*64:0));
    }
    puts("PASS: zero stores stop at page end, instruction budget and final subtraction");
    static_assert(span(0x1000, 65536, 0x2f40, 256) == 128);
    static_assert(span(0x1ffc, 65536, 0x2000, 256) == 0);
    static_assert(span(0x1000, 65536, 0x1000, 256) == 0);
    static_assert(span(0x1000, 65536, UINT64_MAX-63, 256) == 0);
    static_assert(span(0x1000, 65536, 0x2001, 256) == 0);
    static_assert(span(0x1000, 65536, 0x2000, 7) == 0);
    std::mt19937_64 rnd(52);
    Registers r;
    Ns1::SplitFill::Fill fill;
    std::uint32_t a[]={0xb82078a1,0x91000400,0x6b0000df,0x54ffffac};
    std::uint32_t b[]={0xb8205b63,0x11000400,0x6b02001f,0x54ffffa1};
    for(auto block:{a,b}){
        assert(fill.decode(block));
        r.values[0]=20;
        r.values[fill.value]=0x4567aaff;
        r.values[fill.limit]=100;
        r.values[fill.base]=0x2000;
        auto write=[](auto address,auto data,auto bytes){
            assert(address==0x2050 && bytes==64);
            for(unsigned i=0;i<16;i++)assert(data[i]==0x4567aaff);
            return true;
        };
        assert(!fill.run(r,0x2000,64,write));
        assert(!fill.run(r,0x1000,64,[](auto...){return false;}));
        assert(r.values[0]==20);
        assert(fill.run(r,0x1000,64,write)==64 && r.values[0]==36);
        assert(r.flags==(block==b?0x80000000u:0x20000000u));
        r.values[fill.limit]=1024;
        assert(fill.run(r,0x1000,256,[](auto address,auto data,auto bytes){
            assert(address==0x2090 && bytes==256);
            for(unsigned j=0;j<64;j++)assert(data[j]==0x4567aaff);
            return true;
        })==256 && r.values[0]==100);
        r.values[0]=36;
        r.values[fill.limit]=37;
        assert(!fill.run(r,0x1000,64,write));
        block[0]&=~31u;
        assert(!fill.decode(block));
    }
    // MADD, STR indexed, ADD index, CMP, B.NE to MADD.
    std::uint32_t loop[]={0x1b020c20,0xb82458a0,0x11000484,0x6b06009f,0x54ffff81};
    r.values[1]=6;r.values[2]=7;r.values[3]=5;r.values[4]=10;r.values[5]=0x4000;r.values[6]=100;
    const auto before=r.values;
    auto accept=[](auto addr,auto words,auto len) {
        assert(addr==0x4028 && len==48);
        for(int i=0;i<12;i++)assert(words[i]==47);
        return true;
    };
    auto cancel=[](){return false;};
    using Ns1::SplitFill::pixels;
    assert(!pixels(r,0x1000,loop,5,64,accept,[](){return true;}));
    assert(!pixels(r,0x1000,loop,5,64,[](auto...){return false;},cancel));
    assert(r.values==before);
    assert(pixels(r,0x1000,loop,5,64,accept,cancel)==60);
    assert(r.values[0]==47 && r.values[4]==22 && r.flags==0x80000000u);
    std::uint64_t after=0;
    r.values[6]=53;
    const auto checkTail=[](auto addr,auto w,auto len) {
        assert(addr==0x4058 && len==31*4);
        for(unsigned i=0;i<31;++i)assert(w[i]==47);
        return true;
    };
    const auto snapshot=r.values;
    unsigned attempts=0;
    assert(!pixels(r,0x1000,loop,5,640,checkTail,[&](){return ++attempts==20;},&after));
    assert(!after && r.values==snapshot);
    assert(pixels(r,0x1000,loop,5,640,checkTail,cancel,&after)==155);
    assert(after==0x1014 && r.values[4]==53 && r.flags==0x60000000u);
    loop[0]=0xd40000e1; // no system calls in arithmetic prefix
    assert(!pixels(r,0x1000,loop,5,64,accept,cancel));
    // 32-bit pixel transform with indexed memory. Exercise a taken edge,
    // premature fall-through, rejected memory, and an invalid branch.
    std::uint32_t rgb[]={0xd37e7ca8,0x110004a5,0xb8686b60,0x12001c00,
                         0x32081c00,0xb8286b60,0x6b0700bf,0x54ffff21};
    r.values[5]=1;r.values[7]=24;r.values[27]=0x8000;
    auto fetch=[](auto a,auto* w,auto bytes){
        assert(a==0x8004 && bytes==64);
        for(unsigned i=0;i<16;++i)w[i]=0x10203040u+i;
        return true;
    };
    auto commit=[](auto a,auto* w,auto bytes){
        assert(a==0x8004 && bytes==64);
        for(unsigned i=0;i<16;++i)assert(w[i]==0xff000040u+i);
        return true;
    };
    using Ns1::SplitFill::transform;
    const auto previous=r.values;
    assert(!transform(r,0x1000,rgb,8,128,fetch,[](auto...){return false;},cancel));
    assert(!transform(r,0x1000,rgb,8,128,[](auto...){return false;},commit,cancel));
    assert(r.values==previous);
    r.values[7]=11;
    assert(!transform(r,0x1000,rgb,8,128,fetch,commit,cancel));
    r.values[7]=24;
    assert(transform(r,0x1000,rgb,8,128,fetch,commit,cancel)==128);
    assert(r.values[5]==17 && r.values[8]==64 && r.values[0]==0xff00004fu);
    for(unsigned len=2;len<=64;++len) {
        r.values[5]=0;
        r.values[7]=len;
        after=0;
        auto reader=[&](auto a,auto* w,auto n) {
            assert(a==0x8000 && n==4*len);
            for(unsigned i=0;i<len;++i)w[i]=0x11112200u+i;
            return true;
        };
        auto writer=[&](auto a,auto* w,auto n) {
            assert(a==0x8000 && n==4*len);
            for(unsigned i=0;i<len;++i)assert(w[i]==0xff000000u+i);
            return true;
        };
        const auto prev=r.values;
        assert(!transform(r,0x1000,rgb,8,512,reader,[](auto...){return false;},cancel,&after));
        assert(!after && r.values==prev);
        assert(transform(r,0x1000,rgb,8,512,reader,writer,cancel,&after)==8*len);
        assert(after==0x1020 && r.flags==0x60000000u && r.values[5]==len);
    }
    puts("PASS: partial pixel bursts, exact exit PC and flags, no read beyond final pixel");
    rgb[7]^=0x20;
    assert(!transform(r,0x1000,rgb,8,128,fetch,commit,cancel));
    for(auto& x:r.values)x=rnd();
    for (auto op : {0xd40000e1u,0x54000001u,0x110003e1u,0x9100043fu,0x71000420u,
                    0x531ff820u,0x8b220020u,0x9bc27c20u,0x9b228020u,0xb9000020u}) {
        auto old=r.values;
        assert(!execute(r,op) && r.values==old);
    }
    for (int i=0;i<4096;++i) {
        auto x=r.values[1]=rnd(), y=r.values[2]=rnd(), z=r.values[3]=rnd();
#ifdef __aarch64__
#define CHECK(word, inst) do { \
    std::uint64_t expected; \
    asm volatile (inst : "=r"(expected) : "r"(x), "r"(y), "r"(z)); \
    assert(execute(r,word) && r.values[0]==expected); \
} while (0)
        CHECK(0x9ba27c20,"umull %0, %w1, %w2");
        CHECK(0x9ba20c20,"umaddl %0, %w1, %w2, %3");
        CHECK(0x1b020c20,"madd %w0, %w1, %w2, %w3");
        CHECK(0x9b020c20,"madd %0, %1, %2, %3");
        CHECK(0x53103c20,"lsl %w0, %w1, #16");
        CHECK(0xd36afc20,"lsr %0, %1, #42");
        CHECK(0xd3483c20,"ubfx %0, %1, #8, #8");
        CHECK(0x1103fc20,"add %w0, %w1, #255");
        CHECK(0xd1400420,"sub %0, %1, #1, lsl #12");
        CHECK(0x2a022020,"orr %w0, %w1, %w2, lsl #8");
        CHECK(0x12001c20,"and %w0, %w1, #255");
        CHECK(0x32081c20,"orr %w0, %w1, #0xff000000");
        CHECK(0x4b020020,"sub %w0, %w1, %w2");
        CHECK(0x8b020020,"add %0, %1, %2");
        CHECK(0xca020020,"eor %0, %1, %2");
        CHECK(0x0a020020,"and %w0, %w1, %w2");
#undef CHECK
#endif
        assert(execute(r,0x9ba20c20) && r.values[0]==std::uint64_t(std::uint32_t(x))*std::uint32_t(y)+z);
        assert(execute(r,0x32081c20) && r.values[0]==(std::uint32_t(x)|0xff000000u));
        assert(execute(r,0x2a0203e0) && r.values[0]==std::uint32_t(y));
        assert(execute(r,0xd36afc20) && r.values[0]==x>>42);
    }
    puts("PASS: zero loop bounds, integer operations and unsupported instruction fallback");
}
