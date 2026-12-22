#include "cellseed/cpu.hpp"
#include <cstdint>
#include <iostream>

using namespace cellseed;
using Q=Spu::Quad;
int main() {
    Spu s;
    for (unsigned i=0;i<128;++i) s.gpr[i]={0x93d50000u+17*i,~i,i*999,0xef200002u^i};
    unsigned cases=0;
    for (unsigned imm=0;imm<128;++imm) for (unsigned bit=0;bit<128;++bit)
        for (const bool invert : {false,true}) for (unsigned dest : {0u,127u}) {
            // Different index convention from the interpreter: number bits upward from
            // the LEAST significant bit of the final word, move the one/zero marker.
            const auto one=[](unsigned n){Q q{};if(n<128)q[3-n/32]=1u<<(n%32);return q;};
            Q input=one(bit), expected{};
            const unsigned displacement=8u*(imm%32);
            // Shift the one/zero source bit, and (for inverted one-hot) only
            // fill the surviving high window. All vacated bits stay zero.
            if (!invert) expected=one(bit+displacement);
            else {
                for (auto& word:input) word=~word;
                for (unsigned n=displacement;n<128;++n) if (n!=bit+displacement) {
                    const auto m=one(n); expected[3-n/32]|=m[3-n/32];
                }
            }
            s.gpr[127]=input;
            auto all=s.gpr; all[dest]=expected;
            const auto opcode=(0x1ffu<<21)|(imm<<14)|(127u<<7)|dest;
            s.pc=0x140;s.local.write(s.pc,4,opcode);
            const auto r=s.step();
            if(r.reason!=Stop::running || r.retired!=1 || r.opcode!=opcode || r.pc!=0x140 ||
               s.pc!=0x144 || s.gpr!=all) {
                std::cerr<<"SHLQBYI failed I7="<<imm<<" bit="<<bit<<" dest="<<dest<<" invert="<<invert<<'\n';
                return 1;
            }
            ++cases;
        }
    std::cout<<cases<<" SHLQBYI isolated cases: every I7, every source bit, one-hot/one-cold, "
             <<"distinct and aliased destination, all non-target registers\n";
}
