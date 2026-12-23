#include "cellseed/cpu.hpp"
#include <array>
#include <iostream>
#include <stdexcept>
using namespace cellseed;
using U=std::uint32_t;using Q=Spu::Quad;
std::uint64_t checks=0;
#define CHECK(e) do{++checks;if(!(e)){std::cerr<<"ROTMAI mismatch line "<<__LINE__<<'\n';throw std::runtime_error(#e);}}while(false)
constexpr U encode(unsigned rt,unsigned ra,unsigned raw){return (0x07au<<21)|(raw<<14)|(ra<<7)|rt;}
constexpr U oracle(U a,unsigned raw){
    const unsigned n=(128u-raw)%64u;
    const std::int64_t signed_word=a>=0x80000000u?static_cast<std::int64_t>(a)-0x100000000ll:static_cast<std::int64_t>(a);
    if(n>=32)return signed_word<0?0xffffffffu:0u;
    const auto divisor=std::int64_t{1}<<n;
    const auto quotient=signed_word<0?-((-signed_word+divisor-1)/divisor):signed_word/divisor;
    return static_cast<U>(quotient);
}
static_assert(encode(7,6,126)==0x0f5f8307u);
static_assert(oracle(0x80000000u,126)==0xe0000000u);
static_assert(oracle(0x7fffffffu,126)==0x1fffffffu);
static_assert(oracle(0x80000001u,1)==0xffffffffu);
static_assert(oracle(0xdeadbeefu,64)==0xdeadbeefu);
int main()try{
    Spu seed;seed.local=Memory(128);
    for(unsigned i=0;i<128;i+=4)seed.local.write(i,4,0xdeadbeefu+i);
    for(unsigned n=0;n<128;++n)seed.gpr[n]={0x7124d340u^n,n*0x103fu,~n,n+999u};
    seed.gpr[17]={0x0f07,0x3f07,0x2d05,0x603};
    seed.local.write(0,4,(0x3bau<<21)|(17<<7)|9);
    CHECK(seed.step().reason==Stop::running&&seed.floating_status()==seed.gpr[17]);
    std::uint64_t cases=0;
    auto check=[&](unsigned rt,unsigned ra,unsigned imm,Q a){
        auto initial=seed;initial.gpr[ra]=a;
        const auto old=initial.gpr;auto expected=old;
        for(unsigned lane=0;lane<4;++lane)expected[rt][lane]=oracle(old[ra][lane],imm);
        const auto code=encode(rt,ra,imm);initial.pc=4;initial.local.write(4,4,code);
        for(bool single:{false,true}){
            auto s=initial;auto zero=s.run(0);
            CHECK(zero.reason==Stop::budget&&!zero.retired&&s.pc==4&&s.gpr==old&&s.floating_status()==initial.floating_status()&&s.local.flat_bytes_equal(initial.local));
            auto r=single?s.step():s.run(1);
            CHECK(r.reason==(single?Stop::running:Stop::budget)&&r.retired==1&&r.pc==(single?4u:8u)&&r.opcode==(single?code:0u)&&s.pc==8&&s.gpr==expected&&s.floating_status()==initial.floating_status());
            CHECK(s.local.flat_bytes_equal(initial.local));
        }
        ++cases;
    };
    constexpr std::array<U,16> edge{0,1,2,0x7fffffff,0x80000000,0x80000001,0xffffffff,0xfffffffe,0x40000000,0xc0000000,0x55555555,0xaaaaaaaa,0x12345678,0x87654321,0x0000ffff,0xffff0000};
    for(unsigned imm=0;imm<128;++imm)for(unsigned r=0;r<128;++r){
        Q a{};for(unsigned lane=0;lane<4;++lane)a[lane]=edge[(r+imm+lane*3)%edge.size()];
        check(r,r,imm,a);check((r+1)%128,r,imm,a);
    }
    for(unsigned imm=0;imm<128;++imm)for(unsigned bit=0;bit<32;++bit){
        Q a{U{1}<<bit,~(U{1}<<bit),0x80000000u|(U{1}<<bit),0x7fffffffu&~(U{1}<<bit)};
        check(7,6,imm,a);check(6,6,imm,a);
    }
    U rnd=0x9e3779b9;for(unsigned imm=0;imm<128;++imm)for(unsigned trial=0;trial<128;++trial){Q a{};for(auto& x:a){rnd^=rnd<<13;rnd^=rnd>>17;rnd^=rnd<<5;x=rnd;}check(trial,(trial+imm)%128,imm,a);}
    for(auto invalid:{std::pair<U,Stop>{5,Stop::alignment},{128,Stop::memory}}){auto s=seed;s.pc=invalid.first;const auto before=s;const auto r=s.step();CHECK(r.reason==invalid.second&&!r.retired&&s.pc==before.pc&&s.gpr==before.gpr&&s.floating_status()==before.floating_status()&&s.local.flat_bytes_equal(before.local));}
    {auto s=seed;s.pc=4;s.local.write(4,4,0x1e000102u);const auto before=s;const auto r=s.step();CHECK(r.reason==Stop::unsupported&&!r.retired&&s.pc==before.pc&&s.gpr==before.gpr&&s.floating_status()==before.floating_status()&&s.local.flat_bytes_equal(before.local));}
    std::cout<<"SPU ROTMAI: "<<cases<<" independent four-lane vectors, "<<checks<<" full-state checks; all I7 encodings, aliases/all registers, signed boundary/large sign-fill, randomized words, step/run, unaligned/missing/other-opcode atomic refusal PASS\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
