#include "cellseed/cpu.hpp"
#include <iostream>
#include <stdexcept>
using namespace cellseed;
using U=std::uint32_t;
using Q=Spu::Quad;
#define CHECK(e) do{if(!(e)){std::cerr<<"ANDHI mismatch line "<<__LINE__<<'\n';throw std::runtime_error(#e);}}while(false)
constexpr U encode(unsigned rt,unsigned ra,unsigned raw){return (0x15u<<24)|(raw<<14)|(ra<<7)|rt;}
constexpr U oracle(U a,unsigned raw){
    const auto half=[raw](U h){
        U result=0;
        for(unsigned bit=0;bit<16;++bit){
            const unsigned imm_bit=(raw/(1u<<(bit<10?bit:9)))%2;
            if(imm_bit+(h/(1u<<bit))%2==2)result+=1u<<bit;
        }
        return result;
    };
    return half(a/65536u)*65536u+half(a%65536u);
}
static_assert(encode(2,2,257)==0x15404102);
static_assert(oracle(0x0000ffffu,1)==0x00000001u);
static_assert(oracle(0x00010000u,1023)==0x00010000u);
static_assert(oracle(0x7fffffffu,512)==0x7e00fe00u);
static_assert(oracle(0xffffffffu,511)==0x01ff01ffu);
int main()try{
    Spu seed;seed.local=Memory(128);
    for(unsigned i=0;i<128;i+=4)seed.local.write(i,4,0xdeadbeefu+i);
    for(unsigned n=0;n<128;++n)seed.gpr[n]={0x7124d340u^n,n*0x103fu,~n,n+999u};
    seed.gpr[17]={0x0f07,0x3f07,0x2d05,0x603};
    seed.local.write(0,4,(0x3bau<<21)|(17<<7)|9);
    CHECK(seed.step().reason==Stop::running&&seed.floating_status()==seed.gpr[17]);
    std::size_t cases=0;
    auto check=[&](unsigned rt,unsigned ra,unsigned imm,Q a){
        auto initial=seed;initial.gpr[ra]=a;
        const auto old=initial.gpr;auto expected=old;
        for(unsigned lane=0;lane<4;++lane)expected[rt][lane]=oracle(old[ra][lane],imm);
        const auto code=encode(rt,ra,imm);initial.pc=4;initial.local.write(4,4,code);
        for(bool single:{false,true}){
            auto s=initial;auto zero=s.run(0);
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
    constexpr U edge[]={0,1,2,0xffff,0xfffe,0x7fff,0x8000,0x1234,0x4000,0xc000,0x7ffe,0x8001,0x01ff,0xfe00,0x0200,0xfdff};
    // Every immediate encoding and all 16x16 halfword edge combinations,
    // packed into each lane with offsets to distinguish both halfword roles.
    for(unsigned imm=0;imm<1024;++imm)
        for(unsigned hi=0;hi<16;++hi)for(unsigned lo=0;lo<16;++lo){
            Q a{};for(unsigned lane=0;lane<4;++lane)a[lane]=edge[(hi+lane)%16]*65536u+edge[(lo+lane*3)%16];
            const unsigned rt=(imm+hi)%128,ra=(imm+lo+1)%128;check(rt,ra,imm,a);
        }
    // Every possible halfword in both positions, independently permuted;
    // extreme immediates, identity, -1, +1 and mixed sign bit patterns.
    for(unsigned x=0;x<65536;++x){
        Q a{};for(unsigned lane=0;lane<4;++lane)a[lane]=((x+lane*0x1235u)%65536u)*65536u+((65535u-x+lane*0x8751u)%65536u);
        constexpr unsigned immediates[]={0,1,511,512,1023,513,510,0x155};
        for(unsigned imm:immediates)check(x%128,(x+imm)%128,imm,a);
    }
    for(unsigned r=0;r<128;++r)for(unsigned i=0;i<1024;++i){
        Q a{};for(unsigned lane=0;lane<4;++lane)a[lane]=edge[(r+i+lane)%16]*65536u+edge[(r*3+i+lane*5)%16];
        check(r,r,i,a);check((r+1)%128,r,i,a);
    }
    auto invalid=seed;invalid.pc=4;constexpr U other=0x17000102;
    invalid.local.write(4,4,other);const auto before=invalid;
    const auto stop=invalid.step();
    CHECK(stop.reason==Stop::unsupported&&!stop.retired&&stop.pc==4&&stop.opcode==other&&
          invalid.pc==before.pc&&invalid.gpr==before.gpr&&invalid.floating_status()==before.floating_status()&&
          invalid.local.flat_bytes_equal(before.local));
    std::cout<<"SPU ANDHI: "<<cases<<" independent eight-halfword vectors, all accepted; exhaustive immediates, halfword ranges in both roles, sign extension and lane independence, all register identities and aliases, complete GPR/FPSCR/PC/LS step/run; neighboring unimplemented encoding atomic refusal\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
