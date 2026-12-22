#include "cellseed/cpu.hpp"
#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>

using namespace cellseed;
using Q=Spu::Quad;
#define CHECK(e) do{if(!(e)){std::cerr<<"SPU strlen ISA check failed at "<<__LINE__<<'\n';std::exit(1);}}while(false)
namespace {
constexpr auto op(unsigned code,unsigned d,unsigned a,unsigned b=0){return code<<21|b<<14|a<<7|d;}
void execute(Spu& s,std::uint32_t w){
    s.pc=0;s.local.write(0,4,w);auto r=s.step();
    CHECK(r.reason==Stop::running && r.retired==1 && r.pc==0 && r.opcode==w && s.pc==4);
}
void gather(Spu& s){
    // Construct all 65,536 low-bit patterns, with unrelated high bits in every byte.
    for(unsigned pat=0;pat<=0xffff;++pat)for(unsigned d:{3u,76u}){
        Q a{};
        for(unsigned j=0;j<16;++j){
            const auto v=((pat+78*j+19*(pat>>5))&254u)|((pat>>(15-j))&1u);
            a[j/4]=(a[j/4]<<8)|v;
        }
        s.gpr[76]=a;execute(s,op(0x1b2,d,76));
        CHECK(s.gpr[d]==(Q{pat,0,0,0}));
    }
}
unsigned ref_clz(std::uint32_t x){
    unsigned n=0;for(int bit=31;bit>=0;--bit){if(x&(1u<<bit))break;++n;}return n;
}
std::uint32_t ref_rotma(std::uint32_t x,std::uint32_t count){
    // Map each result bit to the source bit or the sign. No host arithmetic shift.
    const auto n=(64u-count%64u)%64u;
    std::uint32_t v=0;
    for(unsigned j=0;j<32;++j){
        const auto src=j+n<32?j+n:31u;
        if(x&(1u<<src))v|=1u<<j;
    }
    return v;
}
}
int main(){
    Spu s;gather(s);
    for(unsigned bit=0;bit<32;++bit)for(unsigned d:{3u,76u}){
        Q a={0,1u<<bit,~(1u<<bit),0xffffffffu>>bit};
        s.gpr[76]=a;execute(s,op(0x2a5,d,76));
        for(unsigned i=0;i<4;++i)CHECK(s.gpr[d][i]==ref_clz(a[i]));
    }
    for(unsigned raw=0;raw<64;++raw)for(unsigned bit=0;bit<32;++bit)
        for(unsigned b:{76u,77u})for(unsigned d:{3u,76u,77u}){
            const auto one=1u<<bit;
            s.gpr[76]={one,~one,0x80000000u|one,0x12345678u^one};
            s.gpr[77]={raw,0xffffffc0u|((raw+1)%64),0x80000000u|((raw+31)%64),0x34567200u|((raw+47)%64)};
            const auto a=s.gpr[76],counts=s.gpr[b];
            execute(s,op(0x05a,d,76,b));
            for(unsigned i=0;i<4;++i)CHECK(s.gpr[d][i]==ref_rotma(a[i],counts[i]));
        }
    for(unsigned code:{0x1b2u,0x2a5u})for(unsigned reserved=1;reserved<128;++reserved){
        const auto regs=s.gpr;const auto w=op(code,3,3,reserved);s.pc=0;s.local.write(0,4,w);auto r=s.step();
        CHECK(r.reason==Stop::unsupported && !r.retired && r.opcode==w && s.pc==0 && s.gpr==regs);
    }
    std::cout<<"SPU strlen ISA: exhaustive GBB patterns, CLZ zero/single bits, ROTMA sign/lanes/aliases and reserved forms passed\n";
}
