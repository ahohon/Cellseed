#include "cellseed/cpu.hpp"
#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>

using namespace cellseed;
using Q=Spu::Quad;
#define CHECK(e) do{if(!(e)){std::cerr<<"SPU O2 ISA check failed at "<<__LINE__<<'\n';std::exit(1);}}while(false)
namespace {
Result at(Spu& s,std::uint32_t pos,std::uint32_t insn) {
    s.pc=pos;s.local.write(pos,4,insn);
    auto r=s.step();CHECK(r.pc==pos && r.opcode==insn);return r;
}
void hints() {
    Spu s;
    for(unsigned j=0;j<128;++j)s.gpr[j]={0xffff0233u+j,0x13572468u*j,0x88112202u,j};
    const auto saved=s.gpr;
    constexpr auto addr=Spu::local_size-4;
    s.local.write(0,8,0x1032547698badcfeull);
    auto check=[&](std::uint32_t word,bool accept) {
        auto r=at(s,addr,word);
        CHECK(r.reason==(accept?Stop::running:Stop::unsupported) && r.retired==(accept?1u:0u));
        CHECK(s.pc==(accept?0u:addr) && s.gpr==saved);
        CHECK(s.local.read(0,8)==0x1032547698badcfeull && s.local.read(addr,4)==word);
    };
    for(unsigned reg=0;reg<128;++reg){
        check(0x35900000u|(reg<<7),true); // HBR[P] ignores RA; RO=0 mandatory
        check(0x40200000u|reg,true);      // NOP treats RT as a false destination
    }
    for(unsigned ro=0;ro<512;++ro){
        auto rg=((ro>>7)<<14)|(ro&127u);
        check(0x35800000u|(37u<<7)|rg,true);
        check(0x35900000u|(37u<<7)|rg,ro==0);
        // HBRR has a different ROH position. Vary signs, displacements and wrap.
        for(unsigned imm:{0u,1u,0x7fffu,0x8000u,0xffffu})
            check(0x12000000u|((ro>>7)<<23)|(imm<<7)|(ro&127u),true);
    }
    for(unsigned reserved=1;reserved<16;++reserved){
        check(0x35800000u|(reserved<<16),false);
        check(0x35900000u|(reserved<<16),false);
    }
    for(unsigned bit=7;bit<=20;++bit)check(0x40200000u|(1u<<bit)|61u,false);
    check(0x10000000u,false); // HBRA is a different instruction, not part of this delta.
    // Replace a previously executed instruction and fetch the new STOP at the same address.
    check(0x35900000u,true);auto stop=at(s,addr,0x2123);
    CHECK(stop.reason==Stop::signal && stop.detail==0x2123 && stop.retired==1 && s.pc==0);
}
constexpr std::uint32_t op(unsigned opcode,unsigned d,unsigned a,unsigned b) {
    return opcode<<21 | b<<14 | a<<7 | d;
}
std::uint32_t shifted(std::uint32_t input,unsigned left,unsigned count) {
    // Scalar per-bit oracle, independent of the decoder's host shifts on whole words.
    std::uint32_t result=0;
    for(int bit=0;bit<32;++bit) {
        const int from=left?bit-static_cast<int>(count):bit+static_cast<int>(count);
        if(from>=0 && from<32 && (input&(1u<<from)))result|=1u<<bit;
    }
    return result;
}
void shifts_and_compare() {
    Spu s;
    for(unsigned raw=0;raw<128;++raw)for(unsigned opc:{0x079u,0x07bu})
        for(unsigned bit=0;bit<32;++bit)for(unsigned d:{2u,127u}){
            const Q input={1u<<bit,~(1u<<bit),0xc184ffa5u,0x28283838};
            s.gpr[127]=input;
            auto r=at(s,0x200,op(opc,d,127,raw));CHECK(r.reason==Stop::running && r.retired==1 && s.pc==0x204);
            const auto left=opc==0x07bu;const auto count=left?raw%64:(128-raw)%64;
            for(unsigned i=0;i<4;++i)CHECK(s.gpr[d][i]==shifted(input[i],left,count));
        }
    for(unsigned mask=0;mask<16;++mask)for(unsigned diff=0;diff<32;++diff)
        for(unsigned b:{76u,77u})for(unsigned d:{3u,76u,77u}){
            const Q a={0,0x80000000u,0xfedcba98u,0xffffffffu};
            auto other=a;
            for(unsigned i=0;i<4;++i)if(!(mask&(1u<<i)))other[i]^=1u<<diff;
            s.gpr[76]=a;s.gpr[77]=other;
            auto r=at(s,0,op(0x3c0,d,76,b));CHECK(r.reason==Stop::running && r.retired==1 && s.pc==4);
            for(unsigned i=0;i<4;++i)CHECK(s.gpr[d][i]==((b==76 || (mask&(1u<<i)))?0xffffffffu:0));
        }
    // ROTMAI is now an independently verified architectural operation.
    // Raw I7=1 negates modulo 64 to 63, so each word sign-fills.
    s.gpr[3]=Q{0u,0x80000000u,0x7fffffffu,0xffffffffu};
    auto expected=s.gpr;expected[3]=Q{0u,0xffffffffu,0u,0xffffffffu};
    auto r=at(s,0,op(0x07a,3,3,1));CHECK(r.reason==Stop::running && r.retired==1 && s.pc==4 && s.gpr==expected);
}
}
int main() {
    hints();shifts_and_compare();
    std::cout<<"SPU O2: P/RO/RA rules, relative hints, NOP false targets, reserved bits, I7 word shifts and CEQ aliases passed\n";
}
