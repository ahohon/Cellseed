#include "cellseed/cpu.hpp"
#include <cstdint>
#include <cstdlib>
#include <iostream>

using namespace cellseed;using Q=Spu::Quad;
#define CHECK(e) do{if(!(e)){std::cerr<<"SPU widening shift check failed at "<<__LINE__<<'\n';std::exit(1);}}while(false)
namespace {
constexpr auto enc(unsigned code,unsigned d,unsigned a,unsigned b){return code<<21|b<<14|a<<7|d;}
void execute(Spu& s,std::uint32_t w){
    s.pc=0;s.local.write(0,4,w);auto r=s.step();
    CHECK(r.reason==Stop::running && r.retired==1 && r.pc==0 && r.opcode==w && s.pc==4);
}
void setbit(Q& q,unsigned pos){q[pos/32]|=1u<<(31-(pos%32));}
bool getbit(const Q& q,unsigned pos){return (q[pos/32]&(1u<<(31-(pos%32))))!=0;}
Q shifted(const Q& q,unsigned n){
    Q out{};for(unsigned i=0;i+n<128;++i)if(getbit(q,i+n))setbit(out,i);return out;
}
std::uint32_t scalar(std::uint32_t x,unsigned n){
    std::uint32_t out=0;
    for(unsigned src=0;src+n<32;++src)if(x&(1u<<src))out|=1u<<(src+n);
    return out;
}
}
int main(){
    Spu s;
    for(unsigned imm=0;imm<128;++imm)for(unsigned bit=0;bit<128;++bit)for(unsigned d:{3u,76u}){
        Q one{};setbit(one,bit);
        for(unsigned invert=0;invert<2;++invert){
            Q a=one;if(invert)for(auto& x:a)x=~x;s.gpr[76]=a;
            execute(s,enc(0x1fb,d,76,imm));CHECK(s.gpr[d]==shifted(a,imm%8));
        }
    }
    for(unsigned raw=0;raw<64;++raw)for(unsigned bit=0;bit<32;++bit)
        for(unsigned b:{76u,77u})for(unsigned d:{3u,76u,77u}){
            const auto v=1u<<bit;
            s.gpr[76]={v,~v,0x80000000u|v,0xb87f6930u^v};
            s.gpr[77]={0x40000000u|raw,0xffffffc0u|((raw+1)%64),((raw+31)%64),0x80000000u|((raw+47)%64)};
            const auto a=s.gpr[76],other=s.gpr[b];
            execute(s,enc(0x05b,d,76,b));
            for(unsigned i=0;i<4;++i)CHECK(s.gpr[d][i]==scalar(a[i],other[i]%64));
        }
    // A different quadword register shift and double floating multiply-add remain unsupported.
    for(unsigned code:{0x1dbu,0x35cu}){
        const auto w=enc(code,3,3,5);const auto regs=s.gpr;s.pc=0;s.local.write(0,4,w);auto r=s.step();
        CHECK(r.reason==Stop::unsupported && !r.retired && r.opcode==w && s.pc==0 && s.gpr==regs);
    }
    std::cout<<"SHL per-lane counts/aliases; SHLQBII all 128 source bits and I7 encodings; DFMA remains unsupported\n";
}
