#include "cellseed/cpu.hpp"
#include <iostream>
#include <stdexcept>
using namespace cellseed;
using U=std::uint32_t;
using Q=Spu::Quad;
#define CHECK(e) do{if(!(e)){std::cerr<<"SFX mismatch line "<<__LINE__<<'\n';throw std::runtime_error(#e);}}while(false)
constexpr U encode(unsigned rt,unsigned ra,unsigned rb){return (0x341u<<21)|(rb<<14)|(ra<<7)|rt;}
int main()try{
    Spu seed(SpuSfxCarryProfile::low_bit_only_experimental),addx_opt(SpuAddxCarryProfile::low_bit_only_experimental,SpuSfxCarryProfile::low_bit_only_experimental);seed.local=Memory(128);addx_opt.local=Memory(128);
    for(unsigned i=0;i<128;i+=4){seed.local.write(i,4,0xdeadbeefu+i);addx_opt.local.write(i,4,0xdeadbeefu+i);}
    for(unsigned n=0;n<128;++n){seed.gpr[n]={0x7124d340u^n,n*0x103fu,~n,n+999u};addx_opt.gpr[n]=seed.gpr[n];}
    seed.gpr[17]={0x0f07,0x3f07,0x2d05,0x603};addx_opt.gpr[17]=seed.gpr[17];
    seed.local.write(0,4,(0x3bau<<21)|(17<<7)|9);addx_opt.local.write(0,4,(0x3bau<<21)|(17<<7)|9);
    CHECK(seed.step().reason==Stop::running&&seed.floating_status()==seed.gpr[17]);
    CHECK(addx_opt.step().reason==Stop::running&&addx_opt.floating_status()==addx_opt.gpr[17]);
    std::size_t cases=0,accepted=0,rejected=0,reserved_lanes=0;
    auto check=[&](unsigned rt,unsigned ra,unsigned rb,Q a,Q b,Q carry){
        // Distinct SFX-only profile and combined ADDX/SFX profile.
        for(bool experimental:{false,true}){
        auto initial=experimental?addx_opt:seed;
        initial.gpr[ra]=a;initial.gpr[rb]=b;initial.gpr[rt]=carry;
        const auto old=initial.gpr;
        auto expected=old;
        bool valid=true;
        for(unsigned lane=0;lane<4;++lane){
            if(old[rt][lane]>1)++reserved_lanes;
            const auto wide=std::int64_t{old[rb][lane]}-std::int64_t{old[ra][lane]}-1+std::int64_t{old[rt][lane]&1u};
            expected[rt][lane]=static_cast<U>((wide+0x100000000ll)%0x100000000ll);
        }
        if(!valid)expected=old;
        const auto code=encode(rt,ra,rb);initial.pc=4;initial.local.write(4,4,code);
        for(bool single:{false,true}){
            auto s=initial;
            auto zero=s.run(0);
            CHECK(zero.reason==Stop::budget&&!zero.retired&&s.pc==4&&s.gpr==old&&s.floating_status()==initial.floating_status());
            auto r=single?s.step():s.run(1);
            const auto reason=valid?(single?Stop::running:Stop::budget):Stop::unsupported;
            CHECK(r.reason==reason&&r.retired==unsigned(valid)&&r.pc==(reason==Stop::budget?8u:4u)&&
                  r.opcode==(reason==Stop::budget?0u:code)&&s.pc==(valid?8u:4u)&&s.gpr==expected&&
                  s.floating_status()==initial.floating_status());
            for(unsigned pos=0;pos<128;pos+=4)CHECK(s.local.read(pos,4)==initial.local.read(pos,4));
        }
        ++cases;if(valid)++accepted;else ++rejected;
        }
    };
    constexpr U edge[]={0,1,2,0xffffffffu,0xfffffffeu,0x7fffffffu,0x80000000u,0x12345678u};
    for(unsigned reg=0;reg<128;++reg){
        const unsigned x=(reg+1)%128,y=(reg+127)%128;
        const std::array<std::array<unsigned,3>,5> aliases{{{reg,x,y},{reg,reg,y},{reg,x,reg},{reg,x,x},{reg,reg,reg}}};
        for(auto r:aliases)for(unsigned mask=0;mask<16;++mask){
            Q a{},b{},carry{};
            for(unsigned lane=0;lane<4;++lane){a[lane]=edge[(reg+lane+mask)%8];b[lane]=edge[(reg*3+lane*2+mask)%8];carry[lane]=(mask>>lane)&1u;}
            check(r[0],r[1],r[2],a,b,carry);
            // Aliased RT reads the old carry word as the corresponding
            // source, not a result produced for an earlier slot.
        }
    }
    for(unsigned lane=0;lane<4;++lane)for(unsigned bit=1;bit<32;++bit)
    for(unsigned mask=0;mask<16;++mask){
        Q carry{};for(unsigned i=0;i<4;++i)carry[i]=(mask>>i)&1u;
        carry[lane]|=1u<<bit;
        check(3,4,5,{0xffffffff,0xfffffffe,0x80000000,1},{1,2,0x80000000,0xffffffff},carry);
        check(3,3,5,{1,2,3,4},{0xffffffff,0xfffffffe,0x80000000,1},carry);
    }
    U rng=0xadd0059u;
    auto random=[&](){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;};
    for(unsigned n=0;n<20000;++n){
        Q a{},b{},carry{};for(unsigned i=0;i<4;++i){a[i]=random();b[i]=random();carry[i]=n%3==0?random():(random()&1u);}
        if(n%3==0)carry[n%4]|=2u;
        check(random()%128,random()%128,random()%128,a,b,carry);
    }
    // Independent profile selection: SFX-only must not permit reserved ADDX.
    // Combined profile permits both; old strict/ADDX-only remain covered by 067.
    for(bool combined:{false,true}){
        auto x=combined?addx_opt:seed;
        x.gpr[3]={2,3,4,5};x.gpr[4]={1,1,1,1};x.gpr[5]={2,2,2,2};
        const auto old=x.gpr;const auto flags=x.floating_status();
        x.pc=4;x.local.write(4,4,(0x340u<<21)|(5u<<14)|(4u<<7)|3u);
        auto r=x.step();auto expected=old;
        if(combined)expected[3]={3,4,3,4};
        CHECK(r.reason==(combined?Stop::running:Stop::unsupported)&&r.retired==unsigned(combined)&&
              x.pc==(combined?8u:4u)&&x.gpr==expected&&x.floating_status()==flags);
    }
    std::cout<<"SPU SFX experimental LSB-only: "<<cases<<" independent four-lane vectors (SFX-only and combined ADDX/SFX opt-in), accepted="<<accepted<<" rejected="<<rejected
             <<"; reserved lanes="<<reserved_lanes<<"; all register identities, aliasing, borrow-input patterns, every reserved bit/lane, full GPR/FPSCR/PC/LS; ADDX independence\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
