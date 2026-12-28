// SPDX-License-Identifier: GPL-2.0-or-later
#include "split_fill.hpp"
#include <cassert>
#include <cstdio>
using namespace Ns1::SplitFill;
struct Registers {
 std::array<Wide,31> x{};
 Word flags{};
 Registers& ReadNzcv(){return *this;}
 void SetRawValue(Word f){flags=f;}
 Wide ReadXRegister(unsigned i) const{return x.at(i);}
 void WriteXRegister(unsigned i,Wide v){x.at(i)=v;}
};
int main(){
 std::array<Word,4> code{0xb947cc61,0xb8004401,0xeb02001f,0x54ffffa1};
 Registers r{};
 for(unsigned n=2;n<=16;n++)for(unsigned remain=n;remain<=22;remain++){
  r.x[0]=0x5100;r.x[1]=UINT64_MAX;r.x[2]=r.x[0]+4*remain;r.x[3]=0x7000;
  unsigned reads=0,writes=0;
  Wide next=0;
  auto before=r;
  auto attempt=[&](auto& ops,auto stop,bool ok){
   reads=writes=0;
   return words(r,0x2000,ops.data(),4,4*n,
    [&](Wide addr,Word* p,unsigned bytes){assert(addr==0x77cc && bytes==4);*p=0x12120000+reads++;return true;},
    [&](Wide addr,const Word* data,unsigned bytes){
      assert(addr==0x5100 && bytes==4*n);
      for(unsigned i=0;i<n;++i)assert(data[i]==0x12120000+i);
      if(!ok)return false;
      ++writes;return true;
    },stop,next);
  };
  for(unsigned j=0;j<4;j++){
    auto bad=code;bad[j]^=1u<<31;
    assert(!attempt(bad,[]{return false;},true) && !writes);
  }
  for(unsigned i=0;i<=n;++i)
    assert(!attempt(code,[&]{return reads==i;},true) && !writes);
  assert(!attempt(code,[]{return false;},false));
  assert(!writes && before.x==r.x && !next && before.flags==r.flags);
  assert(attempt(code,[]{return false;},true)==4*n && writes==1 && reads==n);
  before.x[0]+=4*n;before.x[1]=0x12120000+n-1;
  assert(before.x==r.x && next==(remain==n?0x2010:0x2000));
  assert(r.flags==(remain==n?0x60000000u:0x80000000u));
 }
 // A denied read cannot commit an earlier part of the row.
 for(unsigned k=0;k<16;++k) {
   r.x[0]=0x5100;r.x[2]=0x5140;r.x[3]=0x7000;
   auto before=r;
   unsigned reads=0;
   Wide next=42;
   assert(!words(r,0x2000,code.data(),4,64,
     [&](Wide,Word* p,unsigned){*p=123;return reads++!=k;},
     [](Wide,const Word*,unsigned){assert(false);return false;},
     []{return false;},next));
   assert(reads==k+1 && r.x==before.x && r.flags==before.flags && next==42);
 }
 auto skip=[&](Wide start,Wide base,Wide pc){
   r.x[0]=start;r.x[2]=start+64;r.x[3]=base;
   Wide next=33;
   assert(!words(r,pc,code.data(),4,64,
    [](Wide,Word*,unsigned){assert(false);return false;},
    [](Wide,const Word*,unsigned){assert(false);return false;},
    []{return false;},next) && next==33);
 };
 skip(0x57c0,0x5000,0x2000); // actual overlap
 skip(0x57c0,0x7000,0x2000); // possible page alias
 skip(0x5100,0x7000,0x20fc); // possible code alias
 skip(0x5ffc,0x7000,0x2000); // only one store fits
 skip(0x5100,0x7000,0x2ff4); // decoder would cross a page
 skip(0x5100,UINT64_MAX-3,0x2000);
 skip(UINT64_MAX-31,0x7000,0x2000);
 skip(0x5102,0x7000,0x2000);
 puts("PASS: denied reads, aliases, page boundaries and overflow");
 puts("PASS: live word reads, exact stores, branch, flags, mutation and cancellation");
}
