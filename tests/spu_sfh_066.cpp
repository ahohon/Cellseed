#include "cellseed/cpu.hpp"
#include <iostream>
#include <stdexcept>
using namespace cellseed;
using U=std::uint32_t;
using Q=Spu::Quad;
#define CHECK(e) do{if(!(e)){std::cerr<<"SFH mismatch line "<<__LINE__<<'\n';throw std::runtime_error(#e);}}while(false)
constexpr U encode(unsigned rt,unsigned ra,unsigned rb){return (0x048u<<21)|(rb<<14)|(ra<<7)|rt;}
int main()try{
    Spu seed;seed.local=Memory(128);
    for(unsigned i=0;i<128;i+=4)seed.local.write(i,4,0xdeadbeefu+i);
    for(unsigned n=0;n<128;++n)seed.gpr[n]={0x7124d340u^n,n*0x103fu,~n,n+999u};
    seed.gpr[17]={0x0f07,0x3f07,0x2d05,0x603};
    seed.local.write(0,4,(0x3bau<<21)|(17<<7)|9);
    CHECK(seed.step().reason==Stop::running&&seed.floating_status()==seed.gpr[17]);
    std::size_t cases=0;
    auto check=[&](unsigned rt,unsigned ra,unsigned rb,Q a,Q b){
        auto initial=seed;
        initial.gpr[ra]=a;initial.gpr[rb]=b;
        const auto old=initial.gpr;
        auto expected=old;
        for(unsigned lane=0;lane<4;++lane){
            U word=0;
            // Direct independently signed arithmetic in two 16-bit slots,
            // not a word subtraction whose carry may leak across halves.
            for(unsigned half=0;half<2;++half){
                const auto x=(old[ra][lane]>>(half*16))%65536u;
                const auto y=(old[rb][lane]>>(half*16))%65536u;
                const auto diff=(std::int64_t{y}-std::int64_t{x}+65536)%65536;
                word|=static_cast<U>(diff)<<(half*16);
            }
            expected[rt][lane]=word;
        }
        const auto code=encode(rt,ra,rb);initial.pc=4;initial.local.write(4,4,code);
        for(bool single:{false,true}){
            auto s=initial;
            auto zero=s.run(0);
            CHECK(zero.reason==Stop::budget&&!zero.retired&&s.pc==4&&s.gpr==old&&s.floating_status()==initial.floating_status());
            auto r=single?s.step():s.run(1);
            const auto reason=single?Stop::running:Stop::budget;
            CHECK(r.reason==reason&&r.retired==1&&r.pc==(single?4u:8u)&&r.opcode==(single?code:0u)&&
                  s.pc==8&&s.gpr==expected&&s.floating_status()==initial.floating_status());
            CHECK(s.local.flat_bytes_equal(initial.local));
        }
        ++cases;
    };
    constexpr U edge[]={0,1,2,0xffff,0xfffe,0x7fff,0x8000,0x1234};
    // Every halfword bit pattern appears in both source roles in each
    // slot, with independent halfword neighboring values and edge pairs.
    for(unsigned x=0;x<65536;++x)for(bool reverse:{false,true}){
        Q a{},b{};
        for(unsigned lane=0;lane<4;++lane){
            for(unsigned half=0;half<2;++half){
                const unsigned k=2*lane+half;
                const auto v=(x+k*0x1235u)&0xffffu;
                const auto e=edge[(x+k*3)%8];
                a[lane]|=(reverse?e:v)<<(half*16);b[lane]|=(reverse?v:e)<<(half*16);
            }
        }
        const unsigned r=x%128;
        check((r+2)%128,r,(r+1)%128,a,b);
    }
    for(unsigned r=0;r<128;++r){
        const unsigned x=(r+1)%128,y=(r+127)%128;
        const std::array<std::array<unsigned,3>,5> aliases{{{r,x,y},{r,r,y},{r,x,r},{r,x,x},{r,r,r}}};
        for(auto regs:aliases)for(unsigned t=0;t<16;++t){
            Q a{},b{};
            for(unsigned lane=0;lane<4;++lane){
                a[lane]=(edge[(r+t+lane)%8]<<16)|edge[(r+t+lane+3)%8];
                b[lane]=(edge[(r*3+t+lane+2)%8]<<16)|edge[(r*3+t+lane+5)%8];
            }
            check(regs[0],regs[1],regs[2],a,b);
        }
    }
    U rng=0x5f0066u;
    auto random=[&](){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;};
    for(unsigned n=0;n<20000;++n){
        Q a{},b{};for(unsigned i=0;i<4;++i){a[i]=random();b[i]=random();}
        check(random()%128,random()%128,random()%128,a,b);
    }
    std::cout<<"SPU SFH: "<<cases<<" independent eight-halfword vectors, all accepted; exhaustive 16-bit source patterns, no cross-half borrow, all register identities/aliases, complete GPR/FPSCR/PC/LS step/run\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
