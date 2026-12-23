#include "cellseed/cpu.hpp"
#include <iostream>
#include <stdexcept>
using namespace cellseed;
using U=std::uint32_t;
using Q=Spu::Quad;
#define CHECK(e) do{if(!(e)){std::cerr<<"ORX mismatch line "<<__LINE__<<'\n';throw std::runtime_error(#e);}}while(false)
constexpr U encode(unsigned rt,unsigned ra,unsigned reserved=0){return (0x1f0u<<21)|(reserved<<14)|(ra<<7)|rt;}
constexpr Q oracle(Q a){
    U result=0;
    for(unsigned bit=0;bit<32;++bit){
        const std::uint64_t power=std::uint64_t{1}<<bit;
        unsigned present=0;
        for(auto lane:a)present+=static_cast<unsigned>((lane/power)%2);
        if(present)result+=static_cast<U>(power);
    }
    return {result,0,0,0};
}
static_assert(encode(2,2)==0x3e000102);
static_assert(oracle({1,2,4,0x80000000u})==Q{0x80000007u,0,0,0});
static_assert(oracle({0xffffffffu,0xffffffffu,0xffffffffu,0xffffffffu})==Q{0xffffffffu,0,0,0});
int main()try{
    Spu seed;seed.local=Memory(128);
    for(unsigned i=0;i<128;i+=4)seed.local.write(i,4,0xdeadbeefu+i);
    for(unsigned n=0;n<128;++n)seed.gpr[n]={0x7124d340u^n,n*0x103fu,~n,n+999u};
    seed.gpr[17]={0x0f07,0x3f07,0x2d05,0x603};
    seed.local.write(0,4,(0x3bau<<21)|(17<<7)|9);
    CHECK(seed.step().reason==Stop::running&&seed.floating_status()==seed.gpr[17]);
    std::size_t accepted=0,rejected=0;
    auto check=[&](unsigned rt,unsigned ra,unsigned reserved,Q a){
        auto initial=seed;initial.gpr[ra]=a;
        const auto old=initial.gpr;auto expect=old;
        if(!reserved)expect[rt]=oracle(old[ra]);
        const auto code=encode(rt,ra,reserved);initial.pc=4;initial.local.write(4,4,code);
        for(bool single:{false,true}){
            auto s=initial;
            auto zero=s.run(0);
            CHECK(zero.reason==Stop::budget&&!zero.retired&&s.pc==4&&s.gpr==old&&
                  s.floating_status()==initial.floating_status()&&s.local.flat_bytes_equal(initial.local));
            const auto r=single?s.step():s.run(1);
            if(reserved){
                CHECK(r.reason==Stop::unsupported&&!r.retired&&r.pc==4&&r.opcode==code&&s.pc==4);
            }else{
                CHECK(r.reason==(single?Stop::running:Stop::budget)&&r.retired==1&&r.pc==(single?4u:8u)&&r.opcode==(single?code:0u)&&s.pc==8);
            }
            CHECK(s.gpr==expect&&s.floating_status()==initial.floating_status()&&s.local.flat_bytes_equal(initial.local));
        }
        if(reserved)++rejected;else ++accepted;
    };
    // Exhaustive per-bit lane-presence partitions, including collisions, high bit, alias cases.
    for(unsigned bit=0;bit<32;++bit)for(unsigned mask=0;mask<16;++mask){
        Q a{};for(unsigned lane=0;lane<4;++lane)if(mask&(1u<<lane))a[lane]=1u<<bit;
        check((bit+mask)%128,(bit+mask)%128,0,a);
        check((bit+mask+1)%128,(bit+mask)%128,0,a);
    }
    // Every source/target register identity pair independently, deterministic mixed masks.
    for(unsigned ra=0;ra<128;++ra)for(unsigned rt=0;rt<128;++rt){
        Q a{0x12345678u*ra,0x87654321u*rt,~(ra*127u+rt),0x11111111u*(ra+rt)};
        check(rt,ra,0,a);
    }
    // All halfword patterns spread across lanes in both halves.
    for(unsigned t=0;t<65536;++t){
        Q a{t, t<<16, (65535u-t)<<16, (t*0x1237u)%65536u};
        check((t+1)%128,t%128,0,a);
    }
    // All reserved encodings, all source register identities, both alias partitions.
    for(unsigned reserved=1;reserved<128;++reserved)for(unsigned ra=0;ra<128;++ra){
        Q a{0x80000000u,1,0x0000ffffu,0xabcdef00u};
        check(ra,ra,reserved,a);check((ra+1)%128,ra,reserved,a);
    }
    std::cout<<"SPU ORX: "<<accepted<<" accepted independent four-word vectors; "<<rejected<<" reserved nonzero field atomic refusals; complete GPR/FPSCR/PC/LS step/run/zero-budget, all register identities and aliases\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
