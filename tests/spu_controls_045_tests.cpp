#include "cellseed/cpu.hpp"
#include <array>
#include <cstdint>
#include <iostream>
#include <random>
#include <stdexcept>
using namespace cellseed;
using U=std::uint32_t;
using Q=Spu::Quad;
using Bytes=std::array<std::uint8_t,16>;
static unsigned cases=0;
static Q pack(const Bytes& b){
    Q q{};
    for(unsigned i=0;i<16;++i)q[i/4]=q[i/4]*256u+b[i];
    return q;
}
static constexpr U rr(U op,U rd,U ra,U rb){return (op<<21)|(rb<<14)|(ra<<7)|rd;}
static void check(Spu seed,U op,U dst,const Q& expect,bool rejection=false){
    seed.pc=0;seed.local.write(0,4,op);
    const auto flags=seed.floating_status();
    auto want=seed.gpr;
    if(!rejection)want[dst]=expect;
    for(bool single:{false,true}){
        auto s=seed;
        const auto res=single?s.step():s.run(1);
        const auto why=rejection?Stop::unsupported:single?Stop::running:Stop::budget;
        const unsigned n=rejection?0:1,pc=rejection?0:4;
        if(res.reason!=why||res.retired!=n||s.pc!=pc||s.gpr!=want||s.floating_status()!=flags||
           res.pc!=(why==Stop::budget?4u:0u)||res.opcode!=(why==Stop::budget?0u:op))
            throw std::runtime_error("SPU generate controls full-state mismatch");
        for(unsigned j=0;j<s.local.size();++j)
            if(s.local.read(j,1)!=seed.local.read(j,1))throw std::runtime_error("SPU generate controls modified local store");
    }
    ++cases;
}
static Q oracle(unsigned width,unsigned addr){
    constexpr Bytes defaults{16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31};
    constexpr std::array<unsigned,4> lengths{1,2,4,8};
    constexpr Bytes source{3,2,3,0,1,2,3,0,1,2,3,4,5,6,7,0};
    constexpr unsigned offsets[]{0,1,3,7};
    Bytes b=defaults;
    const unsigned size=lengths[width],idx=(addr%16)/size*size;
    for(unsigned j=0;j<size;++j)b[idx+j]=source[offsets[width]+j];
    return pack(b);
}
int main()try{
    std::mt19937 rng(45017);
    Spu seed;seed.local=Memory(64);
    for(unsigned i=0;i<64;i+=4)seed.local.write(i,4,0xdeadbeefu+i);
    for(auto& q:seed.gpr)for(auto& x:q)x=static_cast<U>(rng());
    seed.gpr[7]={0x0f07,0x3f07,0x3f07,0x0f07};
    seed.pc=4;seed.local.write(4,4,0x77400380u);
    if(seed.step().reason!=Stop::running||seed.floating_status()!=seed.gpr[7])throw std::runtime_error("status setup");
    for(unsigned width=0;width<4;++width){
        for(unsigned imm=0;imm<128;++imm)for(unsigned low=0;low<16;++low)for(unsigned alias=0;alias<3;++alias){
            const unsigned a=(imm+low*3)%128,dst=alias==0?a:alias==1?imm:(a+17)%128;
            auto p=seed;
            p.gpr[a][0]=(low%2==0?0xfffffff0u:static_cast<U>(rng())&~15u)|low;
            // Independent low-nibble arithmetic; signed immediate changes no low 4 bits.
            const unsigned addr=(low+imm)%16u;
            check(p,rr(0x1f4u+width,dst,a,imm),dst,oracle(width,addr));
        }
        for(unsigned x=0;x<16;++x)for(unsigned y=0;y<16;++y)for(unsigned alias=0;alias<3;++alias){
            const unsigned a=(x+17)%128,b=(y+65)%128,dst=alias==0?a:alias==1?b:(a+b)%128;
            auto p=seed;
            p.gpr[a][0]=0xfffffff0u|x;p.gpr[b][0]=0x12345000u|y;
            const unsigned addr=(x+y)%16;
            check(p,rr(0x1d4u+width,dst,a,b),dst,oracle(width,addr));
        }
        // Also exercise RA==RB in indexed form and all three overlapping registers.
        for(unsigned x=0;x<16;++x){
            auto p=seed;p.gpr[127][0]=0xfffffff0u|x;
            check(p,rr(0x1d4u+width,127,127,127),127,oracle(width,(2*x)%16));
        }
    }
    // Still-unsupported neighbour 0x1cc (ROTQBYBI) is not accepted.
    check(seed,rr(0x1cc,3,4,5),3,seed.gpr[3],true);
    std::cout<<"SPU insertion controls: "<<cases<<" cases passed (all I7, addresses, aliases, full state)\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
