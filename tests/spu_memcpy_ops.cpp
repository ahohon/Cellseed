#include "cellseed/cpu.hpp"
#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>

using namespace cellseed;
using Q=Spu::Quad;
#define CHECK(e) do{if(!(e)){std::cerr<<"SPU byte-copy instruction check failed at "<<__LINE__<<'\n';std::exit(1);}}while(false)
namespace {
void execute(Spu& s,std::uint32_t w){
    s.pc=0x100;s.local.write(s.pc,4,w);auto r=s.step();
    CHECK(r.reason==Stop::running && r.retired==1 && r.pc==0x100 && r.opcode==w && s.pc==0x104);
}
bool higher(std::uint32_t a,std::uint32_t b){
    // Reference: unsigned order is the lexicographic order of big-endian bytes.
    for(int k=24;k>=0;k-=8){const auto x=(a>>k)&255u,y=(b>>k)&255u;if(x!=y)return x>y;}
    return false;
}
}
int main(){
    Spu s;
    constexpr std::array<std::uint32_t,12> vals={0,1,511,512,0x7fff,0x7fff0000,0x7fffffff,
        0x80000000,0x8000ffff,0xfffffe00,0xfffffffe,0xffffffff};
    for(unsigned raw=0;raw<1024;++raw)for(unsigned d:{3u,76u})for(auto v:vals){
        const auto sign=static_cast<int>(raw)-(raw>=512?1024:0);
        const auto imm=static_cast<std::uint32_t>(sign);
        s.gpr[76]={v,imm-1,imm,imm+1};const auto a=s.gpr[76];
        execute(s,0x5c000000u|raw<<14|76u<<7|d);
        for(unsigned i=0;i<4;++i)CHECK(s.gpr[d][i]==(higher(a[i],imm)?0xffffffffu:0u));
    }
    for(auto x:vals)for(auto y:vals)for(unsigned bit=0;bit<32;++bit)
        for(unsigned b:{76u,77u})for(unsigned d:{3u,76u,77u})for(unsigned op:{0x2c0u,0x041u,0x2c9u}){
            const auto one=1u<<bit;
            s.gpr[76]={x,x^one,~x,0};s.gpr[77]={y,y^~one,~y,one};
            const Q a=s.gpr[76],other=s.gpr[b];
            execute(s,(op<<21)|(b<<14)|(76u<<7)|d);
            for(unsigned i=0;i<4;++i){
                // ORC is asymmetric: it complements RB, not RA. Implication truth table
                // per bit is false only when RA is zero and RB is one.
                const auto ref=op==0x2c9u?~(~a[i]&other[i]):op==0x041u?~(~a[i]&~other[i]):
                               higher(a[i],other[i])?0xffffffffu:0u;
                CHECK(s.gpr[d][i]==ref);
            }
        }
    // CLGTBI is now independently verified: unsigned bytes compare against I10 low8=0.
    // The destination aliases the source; all four words and all other GPRs are checked.
    s.gpr[0]={0x00010200u,0xff80007fu,0u,0x010000feu};
    auto expected=s.gpr;expected[0]={0x00ffff00u,0xffff00ffu,0u,0xff0000ffu};
    s.pc=0;s.local.write(0,4,0x5e000000);auto r=s.step();
    CHECK(r.reason==Stop::running && r.retired==1 && s.pc==4 && s.gpr==expected);
    std::cout<<"SPU copy ISA: CLGT/CLGTI unsigned order and signed I10, bitwise OR/ORC, lane/alias boundaries passed\n";
}
