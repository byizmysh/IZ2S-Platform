// SPDX-License-Identifier: GPL-2.0-or-later
#include "split_half.hpp"
#include <array>
#include <cassert>
#include <cstdio>

using namespace Ns1::Fp;
using Reg = std::array<uint64_t,2>;

// Independent integer model of widening, including signed zero and NaN payloads.
static uint64_t expand(unsigned h, unsigned e, unsigned f) {
    uint64_t sign = uint64_t(h >> 15) << (e+f);
    int power = (h >> 10) & 31;
    uint64_t mant = h & 1023;
    if (power == 31) {
        power = (1 << e) - 1;
        if (mant) mant |= 512;
    } else {
        if (!power) {
            if (!mant) return sign;
            power = 1;
            while (!(mant & 1024)) { mant <<= 1; --power; }
            mant &= 1023;
        }
        power += (1 << (e-1)) - 16;
    }
    return sign | (uint64_t(power)<<f) | (mant<<(f-10));
}

int main() {
    uint64_t oldcr, oldfs, cr, fs;
    asm volatile("mrs %0,fpcr\n mrs %1,fpsr":"=r"(oldcr),"=r"(oldfs));
    asm volatile("msr fpcr,%0\n msr fpsr,%1"::"r"(0x02800000ull),"r"(0x08000002ull):"memory");
    for (auto op : {0x1ee24000u,0x1ee2c000u,0x1e23c000u,0x1e63c000u,
                    0x0e217800u,0x4e217800u,0x0e216800u,0x4e216800u}) {
        for (unsigned regs=0;regs<1024;regs++) assert(IsHalfConversion(op|regs));
        assert(!IsHalfConversion(op^0x400u));
    }
    for (unsigned h=0;h<65536;h++) {
        bool nan=(h&0x7fff)>0x7c00;
        for (bool wide : {false,true}) {
            Reg r{0xffffffffffff0000ull|h,~0ull};
            uint32_t flags=2;
            ConvertHalf(wide?0x1ee2c000:0x1ee24000,&r,&r,&r,0,flags);
            assert(r[0]==(wide?expand(h,11,52):expand(h,8,23)) && !r[1]);
            assert(flags==(2u | (nan && !(h&512))));
            ConvertHalf(wide?0x1e63c000:0x1e23c000,&r,&r,&r,0,flags);
            assert(r[0]==(nan?(h|512):h) && !r[1]);
            assert(flags==(2u | (nan && !(h&512))));
        }
    }
    uint32_t flags=0;
    Reg src{0x40003c0080000000ull,0x7c00bc0000017e00ull},r{};
    ConvertHalf(0x0e217800,&src,&r,&r,0,flags);
    assert(r[0]==0x8000000000000000ull && r[1]==0x400000003f800000ull);
    ConvertHalf(0x0e216800,&r,&r,&r,0,flags);
    assert(r[0]==src[0] && !r[1]);
    Reg high{};
    ConvertHalf(0x4e217800,&src,&high,&high,0,flags);
    assert(high[0]==0x338000007fc00000ull && high[1]==0x7f800000bf800000ull);
    ConvertHalf(0x4e216800,&high,&r,&r,0,flags);
    assert(r==src && !flags);
    const auto keep=high[0];
    ConvertHalf(0x4e216800,&high,&high,&high,0,flags);
    assert(high[0]==keep && high[1]==src[1] && !flags);
    for (unsigned mode=0;mode<4;mode++) {
        for (unsigned neg=0;neg<2;neg++) {
            flags=0;
            r={0x3ff0020000000000ull|(uint64_t(neg)<<63),0}; // midpoint
            ConvertHalf(0x1e63c000,&r,&r,&r,mode<<22,flags);
            assert(r[0]==(0x3c00u+(mode==1+neg)+(neg<<15)) && flags==16);
        }
    }
    r={0x3ff0020000000001ull,0}; // would round down via an intermediate float
    ConvertHalf(0x1e63c000,&r,&r,&r,0,flags);
    assert(r[0]==0x3c01 && flags==16);
    r={0x7f7fffffu,0};
    ConvertHalf(0x1e23c000,&r,&r,&r,0,flags);
    assert(r[0]==0x7c00 && flags==20);
    r={0xff11,0};
    ConvertHalf(0x1ee24000,&r,&r,&r,1u<<25,flags);
    assert(r[0]==0x7fc00000 && flags==20);
    const Reg saved=r;
    for(auto op:{0x1ee24400u,0x0e617800u,0x4e616800u,0x0ea16800u,0xffffffffu}) {
        assert(!IsHalfConversion(op));
        try {ConvertHalf(op,&r,&r,&r,0,flags);assert(false);}
        catch(const std::invalid_argument&) {assert(r==saved && flags==20);}
    }
    asm volatile("mrs %0,fpcr\n mrs %1,fpsr":"=r"(cr),"=r"(fs)::"memory");
    asm volatile("msr fpcr,%0\n msr fpsr,%1"::"r"(oldcr),"r"(oldfs):"memory");
    assert(cr==0x02800000 && fs==0x08000002);
    puts("PASS: all 65536 half encodings, scalar and packed conversion, rounding, aliasing and FP state");
}
