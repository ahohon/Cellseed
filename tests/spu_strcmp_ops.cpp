#include "cellseed/cpu.hpp"
#include <cstdint>
#include <cstdlib>
#include <iostream>

using namespace cellseed;
using Q=Spu::Quad;
#define CHECK(e) do{if(!(e)){std::cerr<<"SPU strcmp ISA check failed at "<<__LINE__<<'\n';std::exit(1);}}while(false)
namespace {
constexpr auto op(unsigned code,unsigned d,unsigned a,unsigned b){return code<<21|b<<14|a<<7|d;}
void execute(Spu& s,std::uint32_t w){
    s.pc=0;s.local.write(0,4,w);auto r=s.step();
    CHECK(r.reason==Stop::running && r.retired==1 && r.pc==0 && r.opcode==w && s.pc==4);
}
void byte_pairs(Spu& s){
    for(unsigned x=0;x<256;++x)for(unsigned y=0;y<256;++y){
        Q a{},b{},want{};
        for(unsigned j=0;j<16;++j){
            const auto v=(x+17*j)%256,w=(y+31*j)%256;
            a[j/4]=(a[j/4]<<8)|v;b[j/4]=(b[j/4]<<8)|w;
            // Each lane sweeps every ordered byte pair, with independent neighbours.
            want[j/4]=(want[j/4]<<8)|(static_cast<int>(v)-static_cast<int>(w)>0?255u:0u);
        }
        for(unsigned d:{3u,76u,77u}){
            s.gpr[76]=a;s.gpr[77]=b;execute(s,op(0x2d0,d,76,77));CHECK(s.gpr[d]==want);
        }
    }
    s.gpr[76].fill(0x80ff7f01);execute(s,op(0x2d0,76,76,76));CHECK(s.gpr[76]==Q{});
}
std::uint32_t rotm(std::uint32_t x,std::uint32_t c){
    // Bit-position oracle: an output with no corresponding source bit stays zero.
    const auto n=(64u-c%64u)%64u;
    std::uint32_t out=0;
    for(unsigned j=0;j<32;++j)if(j+n<32 && (x&(1u<<(j+n))))out|=1u<<j;
    return out;
}
}
int main(){
    Spu s;byte_pairs(s);
    for(unsigned raw=0;raw<64;++raw)for(unsigned bit=0;bit<32;++bit)
        for(unsigned b:{76u,77u})for(unsigned d:{3u,76u,77u})for(unsigned code:{0x049u,0x059u,0x2c1u}){
            const auto v=1u<<bit;
            s.gpr[76]={v,~v,0x80000000u|v,0x76767676u^v};
            s.gpr[77]={0x40000000u|raw,0xffffffc0u|((raw+1)%64),((raw+31)%64),0x80000000u|((raw+47)%64)};
            const auto a=s.gpr[76],other=s.gpr[b];
            execute(s,op(code,d,76,b));
            for(unsigned i=0;i<4;++i){
                auto expected=code==0x059u?rotm(a[i],other[i]):
                    code==0x049u?(~a[i]&~other[i]):(a[i]^(a[i]&other[i]));
                CHECK(s.gpr[d][i]==expected);
            }
        }
    // CLGTBI is now independently verified: unsigned bytes compare against I10 low8=0.
    // The destination aliases the source; all four words and all other GPRs are checked.
    s.gpr[0]={0x00010200u,0xff80007fu,0u,0x010000feu};
    auto expected=s.gpr;expected[0]={0x00ffff00u,0xffff00ffu,0u,0xff0000ffu};
    s.pc=0;s.local.write(0,4,0x5e000000);auto r=s.step();
    CHECK(r.reason==Stop::running && r.retired==1 && s.pc==4 && s.gpr==expected);
    std::cout<<"SPU strcmp ISA: every unsigned byte pair, independent word counts, NOR/ANDC logic and aliases passed\n";
}
