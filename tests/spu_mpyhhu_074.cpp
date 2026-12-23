#include "cellseed/cpu.hpp"
#include <iostream>
#include <stdexcept>
using namespace cellseed;
using U=std::uint32_t;
using Q=Spu::Quad;
#define CHECK(e) do{if(!(e)){std::cerr<<"MPYHHU mismatch line "<<__LINE__<<'\n';throw std::runtime_error(#e);}}while(false)
constexpr U encode(unsigned rt,unsigned ra,unsigned rb){return (0x3ceu<<21)|(rb<<14)|(ra<<7)|rt;}
// Independent unsigned-wide arithmetic oracle: division extracts the high
// halfword and a 64-bit multiplication proves full 32-bit product.
constexpr U oracle(U a,U b){
    return static_cast<U>(std::uint64_t{a/65536u}*std::uint64_t{b/65536u});
}
static_assert(encode(2,3,2)==0x79c08182);
static_assert(oracle(0xffff0000u,0xffffffffu)==0xfffe0001u);
static_assert(oracle(0x80000000u,0x8000ffffu)==0x40000000u);
static_assert(oracle(0x80000000u,0xffffffffu)==0x7fff8000u);
static_assert(oracle(0x0000ffffu,0x8000ffffu)==0u);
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
        for(unsigned lane=0;lane<4;++lane)
            expected[rt][lane]=oracle(old[ra][lane],old[rb][lane]);
        const auto code=encode(rt,ra,rb);initial.pc=4;initial.local.write(4,4,code);
        for(bool single:{false,true}){
            auto s=initial;
            auto zero=s.run(0);
            CHECK(zero.reason==Stop::budget&&!zero.retired&&s.pc==4&&s.gpr==old&&
                  s.floating_status()==initial.floating_status()&&s.local.flat_bytes_equal(initial.local));
            auto r=single?s.step():s.run(1);
            const auto reason=single?Stop::running:Stop::budget;
            CHECK(r.reason==reason&&r.retired==1&&r.pc==(single?4u:8u)&&r.opcode==(single?code:0u)&&
                  s.pc==8&&s.gpr==expected&&s.floating_status()==initial.floating_status());
            CHECK(s.local.flat_bytes_equal(initial.local));
        }
        ++cases;
    };
    constexpr U edge[]={0,1,2,0xffff,0xfffe,0x7fff,0x8000,0x1234,0x4000,0xc000,0x7ffe,0x8001};
    // Exhaustive high 16-bit patterns in both source roles in each lane.
    // Lower halves intentionally carry unrelated data and vary independently.
    for(unsigned x=0;x<65536;++x)for(bool reverse:{false,true}){
        Q a{},b{};
        for(unsigned lane=0;lane<4;++lane){
            const auto v=(x+lane*0x1235u)&0xffffu;
            const auto e=edge[(x+lane*3)%12];
            a[lane]=((reverse?e:v)<<16)|((~x+lane*0x8751u)&0xffffu);
            b[lane]=((reverse?v:e)<<16)|((x*13+lane*0x4561u)&0xffffu);
        }
        const unsigned r=x%128;
        check((r+2)%128,r,(r+1)%128,a,b);
    }
    // Complete unsigned edge cross-products in all words, with different
    // low halves. Full product must not sign-extend or truncate.
    for(unsigned a=0;a<12;++a)for(unsigned b=0;b<12;++b)
        for(unsigned lo=0;lo<16;++lo){
            Q ra{},rb{};
            for(unsigned lane=0;lane<4;++lane){
                ra[lane]=(edge[(a+lane)%12]<<16)|(0x1010u*(lo^lane)&0xffffu);
                rb[lane]=(edge[(b+lane*3)%12]<<16)|(0x0101u*((15u-lo)^lane)&0xffffu);
            }
            check(9,17,8,ra,rb);
        }
    // Every register identity, all five alias partitions, mixed high bits.
    for(unsigned r=0;r<128;++r){
        const unsigned x=(r+1)%128,y=(r+127)%128;
        const std::array<std::array<unsigned,3>,5> aliases{{{r,x,y},{r,r,y},{r,x,r},{r,x,x},{r,r,r}}};
        for(auto regs:aliases)for(unsigned t=0;t<16;++t){
            Q a{},b{};
            for(unsigned lane=0;lane<4;++lane){
                a[lane]=(edge[(r+t+lane)%12]<<16)|edge[(r+t+lane+3)%12];
                b[lane]=(edge[(r*3+t+lane+2)%12]<<16)|edge[(r*3+t+lane+5)%12];
            }
            check(regs[0],regs[1],regs[2],a,b);
        }
    }
    U rng=0x74cea355u;
    auto random=[&](){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;};
    for(unsigned n=0;n<32768;++n){
        Q a{},b{};for(unsigned i=0;i<4;++i){a[i]=random();b[i]=random();}
        const auto rt=random()%128,ra=random()%128,rb=random()%128;
        check(rt,ra,rb,a,b);
    }
    // Neighboring unimplemented opcode remains unsupported, no state changes.
    auto invalid=seed;invalid.pc=4;constexpr U other=(0x34fu<<21)|(3u<<14)|(4u<<7)|2u;
    invalid.local.write(4,4,other);
    auto before=invalid;const auto stop=invalid.step();
    CHECK(stop.reason==Stop::unsupported&&!stop.retired&&stop.pc==4&&stop.opcode==other&&
          invalid.pc==before.pc&&invalid.gpr==before.gpr&&invalid.floating_status()==before.floating_status()&&
          invalid.local.flat_bytes_equal(before.local));
    std::cout<<"SPU MPYHHU: "<<cases<<" independent four-lane vectors, all accepted; exhaustive source high halves in both roles, all unsigned edge pairs, ignored low halves, every register identity and alias partition, complete GPR/FPSCR/PC/LS step/run; neighboring unimplemented encoding atomic refusal\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
