#include "cellseed/cpu.hpp"
#include <iostream>
#include <stdexcept>
using namespace cellseed;
using U=std::uint32_t;
using Q=Spu::Quad;
#define CHECK(e) do{if(!(e)){std::cerr<<"CGX mismatch line "<<__LINE__<<'\n';throw std::runtime_error(#e);}}while(false)
constexpr U encode(unsigned rt,unsigned ra,unsigned rb){return (0x342u<<21)|(rb<<14)|(ra<<7)|rt;}
static_assert(encode(2,4,3)==0x6840c202);
constexpr U oracle(U a,U b,U c){
    // Propagate the carry by a bit-wise full-adder truth table independent
    // of the production wide-sum implementation.
    for(unsigned bit=0;bit<32;++bit){
        const auto x=(a/(1u<<bit))%2u,y=(b/(1u<<bit))%2u;
        c=(x+y+c)/2u;
    }
    return c;
}
static_assert(oracle(0xffffffffu,0,0)==0);
static_assert(oracle(0xffffffffu,0,1)==1);
static_assert(oracle(0x80000000u,0x80000000u,0)==1);
static_assert(oracle(0x7fffffffu,0x80000000u,0)==0);
int main()try{
    std::size_t cases=0,accepted=0,rejected=0;
    for(bool old_addx:{false,true})for(bool old_sfx:{false,true}){
        Spu seed(old_addx?SpuAddxCarryProfile::low_bit_only_experimental:SpuAddxCarryProfile::strict_reserved,
                 old_sfx?SpuSfxCarryProfile::low_bit_only_experimental:SpuSfxCarryProfile::strict_reserved);
        seed.local=Memory(128);
        for(unsigned i=0;i<128;i+=4)seed.local.write(i,4,0xdeadbeefu+i);
        for(unsigned n=0;n<128;++n)seed.gpr[n]={0x7124d340u^n,n*0x103fu,~n,n+999u};
        seed.gpr[17]={0x0f07,0x3f07,0x2d05,0x603};
        seed.local.write(0,4,(0x3bau<<21)|(17<<7)|9);
        CHECK(seed.step().reason==Stop::running&&seed.floating_status()==seed.gpr[17]);
        auto check=[&](unsigned rt,unsigned ra,unsigned rb,Q a,Q b,Q carry){
            auto initial=seed;
            initial.gpr[ra]=a;initial.gpr[rb]=b;initial.gpr[rt]=carry;
            const auto old=initial.gpr;auto expected=old;bool valid=true;
            for(unsigned lane=0;lane<4;++lane){
                if(old[rt][lane]>1u){valid=false;break;}
                expected[rt][lane]=oracle(old[ra][lane],old[rb][lane],old[rt][lane]);
            }
            if(!valid)expected=old;
            const auto code=encode(rt,ra,rb);initial.pc=4;initial.local.write(4,4,code);
            for(bool single:{false,true}){
                auto s=initial;auto zero=s.run(0);
                CHECK(zero.reason==Stop::budget&&!zero.retired&&s.pc==4&&s.gpr==old&&
                      s.floating_status()==initial.floating_status()&&s.local.flat_bytes_equal(initial.local));
                auto r=single?s.step():s.run(1);
                const auto reason=valid?(single?Stop::running:Stop::budget):Stop::unsupported;
                CHECK(r.reason==reason&&r.retired==unsigned(valid)&&r.pc==(reason==Stop::budget?8u:4u)&&
                      r.opcode==(reason==Stop::budget?0u:code)&&s.pc==(valid?8u:4u)&&s.gpr==expected&&
                      s.floating_status()==initial.floating_status()&&s.local.flat_bytes_equal(initial.local));
                CHECK(s.sfx_reserved_input_experimental_used()==initial.sfx_reserved_input_experimental_used());
            }
            ++cases;if(valid)++accepted;else ++rejected;
        };
        constexpr U edge[]={0,1,2,0xffffffffu,0xfffffffeu,0x7fffffffu,0x80000000u,0x12345678u,
                            0x55555555u,0xaaaaaaaau,0x80000001u,0x7ffffffeu,0x0000ffffu,0xffff0000u,0x01000000u,0x00ffffffu};
        for(unsigned a=0;a<16;++a)for(unsigned b=0;b<16;++b)for(unsigned mask=0;mask<16;++mask){
            Q av{},bv{},c{};for(unsigned lane=0;lane<4;++lane){av[lane]=edge[(a+lane)%16];bv[lane]=edge[(b+lane*3)%16];c[lane]=(mask>>lane)&1u;}
            check(2,4,3,av,bv,c);
        }
        for(unsigned reg=0;reg<128;++reg){
            const unsigned x=(reg+1)%128,y=(reg+127)%128;
            const std::array<std::array<unsigned,3>,5> aliases{{{reg,x,y},{reg,reg,y},{reg,x,reg},{reg,x,x},{reg,reg,reg}}};
            for(auto r:aliases)for(unsigned mask=0;mask<16;++mask){
                Q a{},b{},carry{};
                for(unsigned lane=0;lane<4;++lane){a[lane]=edge[(reg+lane+mask)%16];b[lane]=edge[(reg*3+lane*2+mask)%16];carry[lane]=(mask>>lane)&1u;}
                check(r[0],r[1],r[2],a,b,carry);
            }
        }
        for(unsigned lane=0;lane<4;++lane)for(unsigned bit=1;bit<32;++bit)for(unsigned mask=0;mask<16;++mask){
            Q carry{};for(unsigned i=0;i<4;++i)carry[i]=(mask>>i)&1u;carry[lane]|=1u<<bit;
            check(3,4,5,{0xffffffff,0xfffffffe,0x80000000,1},{1,2,0x80000000,0xffffffff},carry);
            check(3,3,5,{1,2,3,4},{0xffffffff,0xfffffffe,0x80000000,1},carry);
            check(3,4,3,{1,2,3,4},{0xffffffff,0xfffffffe,0x80000000,1},carry);
        }
        U rng=0xbe85cc31u;auto random=[&](){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;};
        for(unsigned n=0;n<32768;++n){
            Q a{},b{},carry{};for(unsigned i=0;i<4;++i){a[i]=random();b[i]=random();carry[i]=random()&1u;}
            if(n%4==0)carry[n%4]|=2u;
            check(random()%128,random()%128,random()%128,a,b,carry);
        }
    }
    std::cout<<"SPU CGX strict: "<<cases<<" independent four-lane vectors, accepted="<<accepted<<" reserved-refused="<<rejected
             <<"; all carry masks and register alias partitions, all 31 reserved bits per lane, independent ADDX/SFX profile controls, atomic GPR/FPSCR/PC/LS step/run\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
