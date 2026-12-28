// SPDX-License-Identifier: GPL-3.0-or-later
#include "split_copy.hpp"
#include <cassert>
#include <cstdio>
using namespace Ns1::SplitCopy;
struct Registers {
    std::array<Wide,31> values{};
    Word flags{};
    Registers& ReadNzcv(){return *this;}
    void SetRawValue(Word bits) {flags=bits;}
    Wide ReadXRegister(unsigned i) const {return values.at(i);}
    void WriteXRegister(unsigned i,Wide value){values.at(i)=value;}
};
static void testRows(){
    for(unsigned bytes=16;bytes<=32;bytes+=4) {
        Registers before{};
        before.flags=0x20000000;
        auto& x=before.values;
        x[0]=0x4000-bytes;x[1]=0x2000;x[2]=bytes;
        x[4]=x[1]+bytes;x[5]=x[0]+bytes;
        std::array<Word,10> from{},to{};
        for(unsigned i=0;i<from.size();i++)from[i]=0x98760000u+i;
        bool readable=true,writable=true;
        unsigned polls=0,stop=0;
        auto trial=[&](Registers& r,const Word* code,unsigned count=4,unsigned budget=4,bool full=false){
            polls=0;
            return row(r,full?0x1f80:0x1ff0,code,count,budget,[&](Wide address,Word* data,unsigned length){
                if(!readable)return false;
                assert(address==x[1] && length==bytes);
                std::memcpy(data,from.data()+1,length);
                return true;
            },[&](Wide address,const Word* data,unsigned length){
                if(!writable)return false;
                assert(address==x[0] && length==bytes);
                std::memcpy(to.data()+1,data,length);
                return true;
            },[&]{return ++polls==stop;},full);
        };
        Registers r=before;
        for(unsigned i=0;i<4;i++){
            auto altered=pairs;altered[i]^=1;
            assert(!trial(r,altered.data()));
        }
        assert(!trial(r,pairs.data(),3) && !trial(r,pairs.data(),4,3));
        readable=false;assert(!trial(r,pairs.data()));readable=true;
        writable=false;assert(!trial(r,pairs.data()));writable=true;
        stop=2;assert(!trial(r,pairs.data()));stop=0;
        assert(r.values==before.values && r.flags==before.flags);
        for(Wide dest:{x[0]+4,x[1]+4,Wide(0x1000),UINT64_MAX-3}){
            r.values[0]=dest;r.values[5]=dest+bytes;
            assert(!trial(r,pairs.data()));
        }
        for(auto v:to)assert(!v);
        r=before;
        assert(trial(r,pairs.data()));
        auto pair=[&](unsigned i){return Wide(from[i+1])|(Wide(from[i+2])<<32);};
        x[6]=pair(0);x[7]=pair(2);x[12]=pair(bytes/4-4);x[13]=pair(bytes/4-2);
        assert(r.values==x && r.flags==before.flags);
        std::array<Word,13> call{};
        std::copy(prefix.begin(),prefix.end(),call.begin());
        std::copy(pairs.begin(),pairs.end(),call.begin()+8);
        call[12]=0xd65f03c0u;
        Registers entry{};
        entry.values[30]=0x7004;
        std::copy_n(x.begin(),3,entry.values.begin());
        r=entry;
        to.fill(0);
        for(unsigned i=0;i<13;++i) {
            auto changed=call;changed[i]^=1;
            assert(!trial(r,changed.data(),13,13,true));
        }
        assert(!trial(r,call.data(),12,13,true));
        assert(!trial(r,call.data(),13,12,true));
        stop=2;assert(!trial(r,call.data(),13,13,true));stop=0;
        assert(r.values==entry.values && r.flags==0);
        for(auto a:to)assert(!a);
        assert(trial(r,call.data(),13,13,true));
        x[30]=0x7004;
        assert(r.values==x && r.flags==(bytes==16?0x60000000u:0x20000000u));
        assert(!to[0] && !to[bytes/4+1] && std::memcmp(to.data()+1,from.data()+1,bytes)==0);
    }
    puts("PASS: short row copies, both loaded pairs, guards, overlap and interrupted reads");
}
static void peeledPixels(){
    using namespace Ns1::SplitCopy;
    std::array<Word,17> plain{
        0xb9400000,0x8b010b0b,0x91000421,0xb81fc160,0xeb01005f,0x54fffa20,
        0x0b1a014a,0x8b2a42a0,0x8b000320,0xb9400000,0x8b010b0b,0x91000421,
        0xb81fc160,0xeb01005f,0x54ffff01};
    std::array<Word,17> opaque{
        0xb9400000,0x8b010b0b,0x91000421,0x32081c00,0xb81fc160,0xeb02003f,0x54000180,
        0x0b1a014a,0x8b2a42a0,0x8b000320,0xb9400000,0x8b010b0b,0x91000421,
        0x32081c00,0xb81fc160,0xeb02003f,0x54fffee1};
    for(bool alpha:{false,true}) {
        const auto& ops=alpha?opaque:plain;
        const unsigned first=alpha?7:6, body=first+3, size=first+body;
        Registers initial{};
        auto& x=initial.values;
        x[1]=1;x[2]=5;x[10]=28;x[21]=256;x[24]=0x5000;x[25]=0x3000;x[26]=4;
        x[0]=0x311c;
        bool failRead=false,failWrite=false,cancel=false;
        unsigned copied=0;
        Wide next=0;
        auto attempt=[&](Registers& regs,const Word* code,unsigned count,unsigned budget){
            return run(regs,0x2100,code,count,budget,
                [&](Wide from,Word* dst,unsigned n){
                    assert(from==0x311c && n<=256);
                    for(unsigned i=0;i<n/4;i++)dst[i]=i+0x01234567;
                    return !failRead;
                },[&](Wide to,const Word* src,unsigned n){
                    assert(to==0x5000 && n<=256);
                    for(unsigned i=0;i<n/4;i++)
                        assert(src[i]==(i+(alpha?0xff234567u:0x01234567u)));
                    if(failWrite)return false;
                    copied=n/4;
                    return true;
                },[&]{return cancel;},next,first);
        };
        for(unsigned length=2;length<=64;length++)for(unsigned k=2;k<=length;k++){
            auto regs=initial;
            regs.values[2]=1+length;
            const unsigned budget=k*body-3;
            assert(attempt(regs,ops.data(),size,budget)==budget);
            auto expected=initial.values;
            expected[2]=1+length;
            expected[0]=(k-1)+(alpha?0xff234567u:0x01234567u);
            expected[1]=1+k;
            expected[10]=28+4*(k-1);
            expected[11]=0x5000+4*k;
            assert(copied==k && expected==regs.values);
            assert(next==0x2100+4*(k<length?first:size));
            assert(regs.flags==(k==length?0x60000000u:alpha?0x80000000u:0x20000000u));
        }
        auto regs=initial;copied=0;next=0;
        for(unsigned i=0;i<size;i++){
            auto bad=ops;bad[i]^=0x80000000u;
            assert(!attempt(regs,bad.data(),size,64));
        }
        for(auto f:{&failRead,&failWrite,&cancel}){
            *f=true;
            assert(!attempt(regs,ops.data(),size,64));*f=false;
        }
        assert(!attempt(regs,ops.data(),size-1,64));
        assert(!attempt(regs,ops.data(),size,size-1));
        assert(!attempt(regs,ops.data(),size,UINT32_MAX));
        assert(regs.values==x && !regs.flags);
        regs.values[0]+=4;
        assert(!attempt(regs,ops.data(),size,64));
        regs=initial;regs.values[2]=2;
        assert(!attempt(regs,ops.data(),size,64));
        assert(!copied && !next);
    }
    puts("PASS: peeled pixel loops, byte counts, flags, register state, mutation, partial blocks and fallback");
}
int main(){
    peeledPixels();
    testRows();
    std::array<Word,10> loop={0x0b1a014a,0x8b2a42a0,0x8b000320,0xb9400000,0x8b010b0b,
        0x91000421,0xb81fc160,0xeb01005f,0x54ffff01,0};
    Registers init{};
    auto& x=init.values;
    x[1]=2; x[2]=5; x[10]=4; x[21]=256; x[24]=0x5000; x[25]=0x3000; x[26]=4;
    auto r=init;
    bool alpha=false, failRead=false, failWrite=false, cancel=false;
    unsigned writes=0;
    auto load=[&](Wide addr,Word* data,unsigned bytes){
        assert(addr==0x3108 && bytes==12);
        for(unsigned i=0;i<3;i++)data[i]=0x12123456+i;
        return !failRead;
    };
    auto save=[&](Wide addr,const Word* data,unsigned bytes){
        assert(addr==0x5004 && bytes==12);
        if(failWrite)return false;
        for(unsigned i=0;i<3;i++)assert(data[i]==((alpha?0xff123456u:0x12123456u)+i));
        ++writes;
        return true;
    };
    Wide next=0;
    auto step=[&](unsigned budget=64){return run(r,0x2000,loop.data(),10,budget,
                           load,save,[&]{return cancel;},next);};
    for(auto pair:std::array<std::pair<unsigned,Wide>,7>{{{25,0x3ef0},{24,0x5ff4},
                        {24,0x3100},{10,0xfffffffc},{26,8},{24,0x2000},{1,6}}}) {
        r=init;r.values[pair.first]=pair.second;auto before=r.values;
        assert(!step() && before==r.values);
    }
    r=init; assert(!step(17));
    for(auto* stop:{&failRead,&failWrite,&cancel}){
        *stop=true;assert(!step() && r.values==init.values && r.flags==0);*stop=false;
    }
    for(unsigned i=0;i<9;i++){
        loop[i]^=0x80000000u;assert(!step());loop[i]^=0x80000000u;
    }
    assert(!writes && !next);
    assert(step()==27 && next==0x2024 && r.flags==0x60000000u);
    assert(r.values[1]==5 && r.values[0]==0x12123458 && r.values[10]==16 && r.values[11]==0x5010);
    r=init; r.values[2]=9;
    assert(step(27)==27 && next==0x2000 && r.flags==0x20000000u);
    alpha=true; r=init;
    loop[6]=0x32081c00;loop[7]=0xb81fc160;loop[8]=0xeb02003f;loop[9]=0x54fffee1;
    assert(step()==30 && next==0x2028 && r.values[0]==0xff123458 && r.flags==0x60000000u);
    r=init;r.values[2]=9;assert(step(30)==30 && next==0x2000 && r.flags==0x80000000u);
    assert(writes==4);
    // The source and two surrounding sentinels must survive unchanged.
    // Derive the reference with an actual signed-offset store on AArch64.
    for(unsigned length=2;length<=64;length++) {
        std::array<Word,66> actual{},expected{},src{};
        actual.fill(0x55443322u);expected=actual;
        for(unsigned j=0;j<src.size();j++)src[j]=0x00112233u+j;
        r=init;r.values[2]=length+2;
        Wide referenceTmp=0;
        for(unsigned j=0;j<length;j++){
            const Word color=src[j]|0xff000000u;
#ifdef __aarch64__
            Word* tmp{};
            asm volatile("add %0,%1,%2,lsl #2\n\tstur %w3,[%0,#-4]"
                         : "=&r"(tmp) : "r"(expected.data()),"r"(Wide(2+j)),"r"(color) : "memory");
            referenceTmp=0x5000+4*(tmp-expected.data());
#else
            expected[j+1]=color;
            referenceTmp=0x5000+4*(j+2);
#endif
        }
        auto fetch=[&](Wide addr,Word* ptr,unsigned n) {
            assert(addr==0x3108 && n==4*length);
            std::copy_n(src.data(),n/4,ptr);
            return true;
        };
        auto commit=[&](Wide addr,const Word* ptr,unsigned n) {
            assert(addr>=0x5000 && addr+n<=0x5000+sizeof(actual));
            std::copy_n(ptr,n/4,actual.data()+(addr-0x5000)/4);
            return true;
        };
        assert(run(r,0x2000,loop.data(),10,640,fetch,commit,[]{return false;},next)==10*length);
        assert(actual==expected && r.values[11]==referenceTmp && next==0x2028);
    }
    r=init;r.values[1]=0;r.values[24]=0;
    assert(!step());
    puts("PASS: signed STUR offset and surrounding pixels for every burst length");
    puts("PASS: contiguous pixel copies, alpha, overlap, boundaries, counter flags, cancellation and fallback");
}
