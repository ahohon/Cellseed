#include "cellseed/cpu.hpp"
#include <iostream>
#include <stdexcept>
using namespace cellseed;
using U=std::uint32_t;
using Q=Spu::Quad;
#define CHECK(e) do{if(!(e)){std::cerr<<"MPYHHA mismatch line "<<__LINE__<<'\n';throw std::runtime_error(#e);}}while(false)
constexpr U encode(unsigned rt,unsigned ra,unsigned rb){return (0x346u<<21)|(rb<<14)|(ra<<7)|rt;}
// Independent signed-wide arithmetic oracle: division extracts the high
// halfword. Add the entire original RT, explicitly normalize modulo 2^32.
constexpr std::int64_t signed_high16(U v){
    const auto high=static_cast<std::int64_t>(v/65536u);
    return high>=32768?high-65536:high;
}
constexpr U oracle(U a,U b,U acc){
    const auto sum=signed_high16(a)*signed_high16(b)+std::int64_t{acc};
    constexpr std::int64_t modulus=0x100000000ll;
    return static_cast<U>((sum%modulus+modulus)%modulus);
}
static_assert(encode(2,4,3)==0x68c0c202);
static_assert(oracle(0x80000000u,0x8000ffffu,0xc0000000u)==0u);
static_assert(oracle(0x7fffffffu,0x80000000u,0)==0xc0008000u);
static_assert(oracle(0x0001ffffu,0xffff1234u,0)==0xffffffffu);
static_assert(oracle(0x0001ffffu,0x0001ffffu,0xffffffffu)==0u);
static_assert(oracle(0x0000ffffu,0x8000ffffu,0x12345678u)==0x12345678u);
int main()try{
    Spu seed;seed.local=Memory(128);
    for(unsigned i=0;i<128;i+=4)seed.local.write(i,4,0xdeadbeefu+i);
    for(unsigned n=0;n<128;++n)seed.gpr[n]={0x7124d340u^n,n*0x103fu,~n,n+999u};
    seed.gpr[17]={0x0f07,0x3f07,0x2d05,0x603};
    seed.local.write(0,4,(0x3bau<<21)|(17<<7)|9);
    CHECK(seed.step().reason==Stop::running&&seed.floating_status()==seed.gpr[17]);
    std::size_t cases=0;
    auto check=[&](unsigned rt,unsigned ra,unsigned rb,Q a,Q b,Q accumulator){
        auto initial=seed;
        // Real source/destination aliases share one original value; derive
        // all oracle inputs from that fully initialized pre-instruction state.
        initial.gpr[rt]=accumulator;initial.gpr[ra]=a;initial.gpr[rb]=b;
        const auto old=initial.gpr;
        auto expected=old;
        for(unsigned lane=0;lane<4;++lane)
            expected[rt][lane]=oracle(old[ra][lane],old[rb][lane],old[rt][lane]);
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
    constexpr U acc_edge[]={0,1,2,0xffffffffu,0xfffffffeu,0x7fffffffu,0x80000000u,0xc0000000u,
                            0x3fffffffu,0x40000000u,0x55555555u,0xaaaaaaaau,0x80000001u,
                            0x7ffffffeu,0xffff0000u,0x0000ffffu};
    // Exhaustive high 16-bit patterns in both source roles in each lane.
    // Lower halves differ; full-width accumulator is varied independently.
    for(unsigned x=0;x<65536;++x)for(bool reverse:{false,true}){
        Q a{},b{},acc{};
        for(unsigned lane=0;lane<4;++lane){
            const auto v=(x+lane*0x1235u)&0xffffu;
            const auto e=edge[(x+lane*3)%12];
            a[lane]=((reverse?e:v)<<16)|((~x+lane*0x8751u)&0xffffu);
            b[lane]=((reverse?v:e)<<16)|((x*13+lane*0x4561u)&0xffffu);
            acc[lane]=acc_edge[(x+lane*5+unsigned(reverse))%16];
        }
        const unsigned r=x%128;
        check((r+2)%128,r,(r+1)%128,a,b,acc);
    }
    // Complete signed edge cross-products with wraparound and distinct
    // accumulator lanes, no cross-lane carry and no product truncation.
    for(unsigned a=0;a<12;++a)for(unsigned b=0;b<12;++b)
        for(unsigned lo=0;lo<16;++lo){
            Q ra{},rb{},acc{};
            for(unsigned lane=0;lane<4;++lane){
                ra[lane]=(edge[(a+lane)%12]<<16)|(0x1010u*(lo^lane)&0xffffu);
                rb[lane]=(edge[(b+lane*3)%12]<<16)|(0x0101u*((15u-lo)^lane)&0xffffu);
                acc[lane]=acc_edge[(lo+lane*3)%16];
            }
            check(9,17,8,ra,rb,acc);
        }
    // Every register identity, all five alias partitions, mixed signs and
    // distinct destination when possible. Original RT is always an operand.
    for(unsigned r=0;r<128;++r){
        const unsigned x=(r+1)%128,y=(r+127)%128;
        const std::array<std::array<unsigned,3>,5> aliases{{{r,x,y},{r,r,y},{r,x,r},{r,x,x},{r,r,r}}};
        for(auto regs:aliases)for(unsigned t=0;t<16;++t){
            Q a{},b{},acc{};
            for(unsigned lane=0;lane<4;++lane){
                a[lane]=(edge[(r+t+lane)%12]<<16)|edge[(r+t+lane+3)%12];
                b[lane]=(edge[(r*3+t+lane+2)%12]<<16)|edge[(r*3+t+lane+5)%12];
                acc[lane]=acc_edge[(r+t+lane*7)%16];
            }
            check(regs[0],regs[1],regs[2],a,b,acc);
        }
    }
    U rng=0x72346a55u;
    auto random=[&](){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;};
    for(unsigned n=0;n<32768;++n){
        Q a{},b{},acc{};for(unsigned i=0;i<4;++i){a[i]=random();b[i]=random();acc[i]=random();}
        const auto rt=random()%128,ra=random()%128,rb=random()%128;
        check(rt,ra,rb,a,b,acc);
    }
    // Neighboring unsigned multiply accumulate stays unsupported. Its
    // failure must not change any original destination or other state.
    auto invalid=seed;invalid.pc=4;constexpr U other=(0x34eu<<21)|(3u<<14)|(4u<<7)|2u;
    invalid.local.write(4,4,other);
    auto before=invalid;const auto stop=invalid.step();
    CHECK(stop.reason==Stop::unsupported&&!stop.retired&&stop.pc==4&&stop.opcode==other&&
          invalid.pc==before.pc&&invalid.gpr==before.gpr&&invalid.floating_status()==before.floating_status()&&
          invalid.local.flat_bytes_equal(before.local));
    std::cout<<"SPU MPYHHA: "<<cases<<" independent four-lane vectors, all accepted; exhaustive source high halves in both roles, all signed edge pairs, ignored low halves, original RT wraparound, every register identity and alias partition, complete GPR/FPSCR/PC/LS step/run; neighboring unsigned encoding atomic refusal\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
