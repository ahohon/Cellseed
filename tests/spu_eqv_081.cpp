#include "cellseed/cpu.hpp"
#include <iostream>
#include <stdexcept>
using namespace cellseed;
using U=std::uint32_t;
using Q=Spu::Quad;
#define CHECK(e) do{if(!(e)){std::cerr<<"EQV mismatch line "<<__LINE__<<'\n';throw std::runtime_error(#e);}}while(false)
constexpr U encode(unsigned rt,unsigned ra,unsigned rb){return (0x249u<<21)|(rb<<14)|(ra<<7)|rt;}
constexpr Q oracle(Q a,Q b){
    Q result{};
    for(unsigned lane=0;lane<4;++lane)for(unsigned bit=0;bit<32;++bit){
        const auto power=std::uint64_t{1}<<bit;
        const auto first=(a[lane]/power)%2, second=(b[lane]/power)%2;
        if(first==second)result[lane]+=static_cast<U>(power);
    }
    return result;
}
static_assert(encode(2,3,2)==0x49208182);
static_assert(oracle({0,0xffffffffu,0x0f0f0f0fu,0x80000000u},{0xffffffffu,0xffffffffu,0x03030303u,0x80000000u})==Q{0,0xffffffffu,0xf3f3f3f3u,0xffffffffu});
int main()try{
    Spu seed;seed.local=Memory(128);
    for(unsigned i=0;i<128;i+=4)seed.local.write(i,4,0xdeadbeefu+i);
    for(unsigned n=0;n<128;++n)seed.gpr[n]={0x7124d340u^n,n*0x103fu,~n,n+999u};
    seed.gpr[17]={0x0f07,0x3f07,0x2d05,0x603};
    seed.local.write(0,4,(0x3bau<<21)|(17<<7)|9);
    CHECK(seed.step().reason==Stop::running&&seed.floating_status()==seed.gpr[17]);
    std::size_t accepted=0;
    auto check=[&](unsigned rt,unsigned ra,unsigned rb,Q a,Q b){
        auto initial=seed;initial.gpr[ra]=a;initial.gpr[rb]=b;
        const auto old=initial.gpr;auto expect=old;expect[rt]=oracle(old[ra],old[rb]);
        const auto code=encode(rt,ra,rb);initial.pc=4;initial.local.write(4,4,code);
        for(bool single:{false,true}){
            auto s=initial;
            const auto zero=s.run(0);
            CHECK(zero.reason==Stop::budget&&!zero.retired&&s.pc==4&&s.gpr==old&&
                  s.floating_status()==initial.floating_status()&&s.local.flat_bytes_equal(initial.local));
            const auto r=single?s.step():s.run(1);
            CHECK(r.reason==(single?Stop::running:Stop::budget)&&r.retired==1&&r.pc==(single?4u:8u)&&r.opcode==(single?code:0u)&&s.pc==8);
            CHECK(s.gpr==expect&&s.floating_status()==initial.floating_status()&&s.local.flat_bytes_equal(initial.local));
        }
        ++accepted;
    };
    // Per-bit truth tables, each of four architectural words, distinct and destination-source aliases.
    for(unsigned lane=0;lane<4;++lane)for(unsigned bit=0;bit<32;++bit)for(unsigned mask=0;mask<4;++mask){
        Q a{0xaaaaaaaau,0xccccccccu,0xf0f0f0f0u,0xff00ff00u};
        Q b{0x55555555u,0x33333333u,0x0f0f0f0fu,0x00ff00ffu};
        a[lane]=(mask&1u)?1u<<bit:0u;b[lane]=(mask&2u)?1u<<bit:0u;
        for(unsigned rt:{1u,2u,3u})check(rt,1,2,a,b);
    }
    // All register identity pairs, all five alias partitions, mixed word patterns.
    for(unsigned ra=0;ra<128;++ra)for(unsigned rb=0;rb<128;++rb){
        Q a{0x12345678u*ra,0x87654321u*rb,~(ra*127u+rb),0x11111111u*(ra+rb)};
        Q b{~a[3],a[2]^0xffffffffu,(a[1]+a[3]),a[0]^0xffff0000u};
        unsigned rt=(ra+rb+1)%128;while(rt==ra||rt==rb)rt=(rt+1)%128;
        check(rt,ra,rb,a,b);check(ra,ra,rb,a,b);
        if(ra!=rb)check(rb,ra,rb,a,b);
    }
    for(unsigned t=0;t<65536;++t){
        const Q a{t,t<<16, (65535u-t)<<16, (t*0x1237u)%65536u};
        const Q b{(t*7u)%65536u, (t*9u)%65536u<<16, t<<16, 0x80000000u^t};
        check((t+2)%128,t%128,(t+1)%128,a,b);
    }
    std::cout<<"SPU EQV: "<<accepted<<" independent accepted four-word truth-table vectors; all 128 bits, all five alias partitions, all register identity pairs; complete GPR/FPSCR/PC/LS step/run/zero-budget\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
