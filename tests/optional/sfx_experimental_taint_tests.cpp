/* SPDX-License-Identifier: MIT */
#include "cellseed/cpu.hpp"
#include "cellseed/lv2.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
using namespace cellseed;using W=std::uint32_t;using U=std::uint64_t;
U checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<__LINE__<<": " #x "\n";std::abort();}}while(false)
W oracle(W a,W b,W carry){bool borrow=!(carry&1u);W out=0;for(unsigned bit=0;bit<32;++bit){const bool x=(a>>bit)&1u,y=(b>>bit)&1u;if(x^y^borrow)out|=1u<<bit;borrow=(!y&&(x||borrow))||(x&&borrow);}return out;}
int main(){U cases=0;for(bool experiment:{false,true})for(unsigned alias=0;alias<4;++alias)for(unsigned lane=0;lane<4;++lane)for(unsigned bit=1;bit<32;++bit)for(unsigned low=0;low<2;++low){
  Spu p(experiment?SpuSfxCarryProfile::low_bit_only_experimental:SpuSfxCarryProfile::strict_reserved);const unsigned rt=7,ra=alias&1?rt:8,rb=alias&2?rt:9;
  p.gpr[ra]={0xffffffff,0,0x80000000,0x7fffffff};p.gpr[rb]={0,0xffffffff,0,0x80000000};p.gpr[rt]={low,low,low,low};p.gpr[rt][lane]|=1u<<bit;
  p.local.write(0,4,(0x341u<<21)|(rb<<14)|(ra<<7)|rt);p.local.write(4,4,(0x341u<<21)|(5u<<14)|(4u<<7)|3u);p.local.write(8,4,(0x340u<<21)|(5u<<14)|(4u<<7)|3u);p.gpr[3]={0,1,0,1};p.gpr[4]={1,2,3,4};p.gpr[5]={4,3,2,1};
  auto wanted=p.gpr,old=wanted;auto ls=p.local;for(unsigned i=0;i<4;++i)wanted[rt][i]=oracle(old[ra][i],old[rb][i],old[rt][i]);
  CHECK(!p.sfx_reserved_input_experimental_used());auto r=p.step();CHECK(r.retired==unsigned(experiment)&&r.reason==(experiment?Stop::running:Stop::unsupported)&&p.gpr==(experiment?wanted:old)&&p.pc==(experiment?4u:0u)&&p.sfx_reserved_input_experimental_used()==experiment&&p.local.flat_bytes_equal(ls));
  p.pc=4;r=p.step();CHECK(r.reason==Stop::running&&r.retired==1&&p.sfx_reserved_input_experimental_used()==experiment);p.gpr[3]={2,2,2,2};old=p.gpr;r=p.step();CHECK(r.reason==Stop::unsupported&&!r.retired&&p.gpr==old&&p.sfx_reserved_input_experimental_used()==experiment);++cases;
}
Lv2Process proc;CHECK(!proc.enable_spu_sfx_reserved_input_experimental()&&!proc.spu_sfx_reserved_input_experimental_used());std::cout<<"SFX sticky experimental taint tests cases="<<cases<<" checks="<<checks<<" PASS; strict/default and ADDX independent, every reserved bit/lane/alias, taint persists after valid instruction\n";}
