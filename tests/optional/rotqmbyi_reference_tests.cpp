/* SPDX-License-Identifier: MIT
  IBM SPU ISA1.2 p141, exhaustive I7 byte-shift control and aliases. */
#include "cellseed/cpu.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
using namespace cellseed;using U=std::uint64_t;using W=std::uint32_t;
U checks=0,cases=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<__LINE__<<": " #x "\n";std::abort();}}while(false)
Spu::Quad expected(Spu::Quad src,unsigned imm){
    // Independent byte array with repeated one-byte logical shifts.
    std::array<std::uint8_t,16> b{};for(unsigned i=0;i<16;++i)b[i]=std::uint8_t(src[i/4]>>(24-8*(i%4)));
    const int signed_imm=imm<64?int(imm):int(imm)-128;unsigned count=unsigned(((-signed_imm%32)+32)%32);
    while(count--){for(unsigned i=15;i>0;--i)b[i]=b[i-1];b[0]=0;}
    Spu::Quad out{};for(unsigned i=0;i<16;++i)out[i/4]=(out[i/4]<<8)|b[i];return out;
}
void run(Spu& p,Spu::Quad in,unsigned imm,unsigned ra,unsigned rt){for(unsigned i=0;i<128;++i)p.gpr[i]={0x12345678u+i,0xaabbccddu-i,0x87654321u^i,0xdeadbeefu+i};p.gpr[ra]=in;p.pc=0;const W op=(0x1fdu<<21)|(imm<<14)|(ra<<7)|rt;p.local.write(0,4,op);auto want=p.gpr;want[rt]=expected(in,imm);auto fps=p.floating_status();auto r=p.step();CHECK(r.reason==Stop::running&&r.retired==1&&r.pc==0&&r.opcode==op&&p.pc==4&&p.gpr==want&&p.floating_status()==fps&&p.local.read(0,4)==op);++cases;}
int main(){Spu p;U seed=0x9e3779b97f4a7c15ull;auto rng=[&](){seed^=seed<<13;seed^=seed>>7;seed^=seed<<17;return W(seed);};for(unsigned imm=0;imm<128;++imm){for(unsigned ra=0;ra<128;++ra){Spu::Quad v{rng(),rng(),rng(),rng()};run(p,v,imm,ra,ra);run(p,v,imm,ra,(ra+1)%128);}for(unsigned bit=0;bit<128;++bit){Spu::Quad in{};in[bit/32]=1u<<(bit%32);run(p,in,imm,7,9);run(p,in,imm,7,7);}for(auto in:{Spu::Quad{},Spu::Quad{UINT32_MAX,UINT32_MAX,UINT32_MAX,UINT32_MAX},Spu::Quad{0x00010203,0x04050607,0x08090a0b,0x0c0d0e0f}}){run(p,in,imm,0,127);run(p,in,imm,127,127);}}
  p.pc=0;p.local.write(0,4,(0x1feu<<21)|(127u<<14)|(3u<<7)|5u);auto regs=p.gpr;auto r=p.step();CHECK(r.reason==Stop::unsupported&&!r.retired&&!p.pc&&p.gpr==regs);++cases;
  p.pc=2;r=p.step();CHECK(r.reason==Stop::alignment&&!r.retired&&p.pc==2&&p.gpr==regs);++cases;
  std::cout<<"ROTQMBYI all I7, all source registers, aliases, one-hot bits and edges cases="<<cases<<" full-state checks="<<checks<<" PASS; independent byte-shift oracle\n";
}
