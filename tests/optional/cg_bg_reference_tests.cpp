/* SPDX-License-Identifier: MIT
  IBM SPU ISA1.2 pp67/70 carry and no-borrow generation, per-word. */
#include "cellseed/cpu.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
using namespace cellseed;using U=std::uint64_t;using W=std::uint32_t;
U checks=0,cases=0,bytes=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<__LINE__<<": " #x "\n";std::abort();}}while(false)
W oracle(W a,W b,bool carry){
    if(carry){bool c=false;for(unsigned bit=0;bit<32;++bit){const bool x=(a>>bit)&1u,y=(b>>bit)&1u;c=(x&&y)||(c&&(x||y));}return c?1u:0u;}
    for(int bit=31;bit>=0;--bit){const bool x=(a>>unsigned(bit))&1u,y=(b>>unsigned(bit))&1u;if(x!=y)return y?1u:0u;}
    return 1;
}
void run(Spu& p,Spu::Quad a,Spu::Quad b,unsigned ra,unsigned rb,unsigned rt,bool carry,bool memory=false){
    for(unsigned i=0;i<128;++i)p.gpr[i]={0x12345678u+i,0xaabbccddu-i,0x87654321u^i,0xdeadbeefu+i};
    p.gpr[ra]=a;p.gpr[rb]=b;p.pc=0;const W op=((carry?0x0c2u:0x042u)<<21)|(rb<<14)|(ra<<7)|rt;p.local.write(0,4,op);auto want=p.gpr;
    for(unsigned i=0;i<4;++i)want[rt][i]=oracle(p.gpr[ra][i],p.gpr[rb][i],carry);
    const auto fps=p.floating_status();std::optional<Memory> before;if(memory)before=p.local;
    auto r=p.step();CHECK(r.reason==Stop::running&&r.retired==1&&r.pc==0&&r.opcode==op&&p.pc==4&&p.gpr==want&&p.floating_status()==fps&&p.local.read(0,4)==op);
    if(before){CHECK(p.local.flat_bytes_equal(*before));bytes+=p.local.size();}++cases;
}
int main(){Spu p;U seed=0x9e3779b97f4a7c15ull;auto rng=[&](){seed^=seed<<13;seed^=seed>>7;seed^=seed<<17;return W(seed);};auto quad=[&](){return Spu::Quad{rng(),rng(),rng(),rng()};};
    constexpr std::array<W,14> edge{0,1,2,0xffff,0x10000,0x7ffffffd,0x7ffffffe,0x7fffffff,0x80000000,0x80000001,0xefffffff,0xfffffffd,0xfffffffe,0xffffffff};
    for(bool cg:{true,false}){
      for(unsigned r=0;r<128;++r)for(unsigned j=0;j<128;++j){auto a=quad(),b=quad();run(p,a,b,r,j,(r+j+1)%128,cg);run(p,a,b,r,j,r,cg);run(p,a,b,r,j,j,cg);run(p,a,b,r,r,j,cg);}
      for(auto a:edge)for(auto b:edge){run(p,{a,b,a,b},{b,a,b,a},7,9,11,cg,true);run(p,{a,b,a,b},{b,a,b,a},7,9,7,cg);run(p,{a,b,a,b},{b,a,b,a},7,9,9,cg);}
      for(unsigned i=0;i<32;++i){const auto a=1u<<i;run(p,{a,a,~a,~a},{~a+1,~a,a,a+1},0,127,0,cg,true);}
    }
    for(W op:{0x342u,0x343u}){p.pc=0;p.local.write(0,4,(op<<21)|(6u<<14)|(3u<<7)|5u);auto regs=p.gpr;auto ls=p.local;auto fps=p.floating_status();auto r=p.step();CHECK(r.reason==Stop::unsupported&&!r.retired&&!p.pc&&p.gpr==regs&&p.floating_status()==fps&&p.local.flat_bytes_equal(ls));++cases;bytes+=p.local.size();}
    p.pc=2;auto regs=p.gpr;auto r=p.step();CHECK(r.reason==Stop::alignment&&!r.retired&&p.pc==2&&p.gpr==regs);++cases;
    std::cout<<"CG/BG exact independent bit oracle: full-state cases="<<cases<<" checks="<<checks<<" full LS bytes="<<bytes<<" PASS; all RA/RB register pairs and alias classes, flags unchanged\n";
}
