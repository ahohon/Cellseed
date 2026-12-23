#include "cellseed/cpu.hpp"
#include <cstdint>
#include <cstdlib>
#include <iostream>

using namespace cellseed;
using U=std::uint64_t;
std::uint64_t checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
bool same(const Ppu& a,const Ppu& b){
    return a.gpr==b.gpr && a.fpr==b.fpr && a.vr==b.vr && a.vscr==b.vscr &&
      a.pc==b.pc && a.lr==b.lr && a.ctr==b.ctr && a.cr==b.cr && a.xer==b.xer && a.fpscr==b.fpscr;
}
Ppu seeded(std::uint32_t pattern,bool so){
    Ppu p;p.pc=4;p.lr=0x987654321ull;p.ctr=0xaabbccddeeff1234ull;
    p.cr=pattern;p.xer=0x6421307fu|(so?0x80000000u:0u);p.fpscr=0x5c49f3ac;p.vscr=0x10001;
    for(unsigned i=0;i<32;++i){p.gpr[i]=0x1234567887654321ull*i;p.fpr[i]=~p.gpr[i];
        for(unsigned j=0;j<16;++j)p.vr[i][j]=static_cast<uint8_t>(i*31+j*19);}
    return p;
}
int main(){
    Memory m(24);m.write(0,4,0xdeadbeef);m.write(8,8,0x89abcdef01234567ull);
    U valid=0,invalid=0;
    for(unsigned dst=0;dst<8;++dst)for(unsigned src=0;src<8;++src)
      for(unsigned sv=0;sv<16;++sv)for(unsigned dv=0;dv<16;++dv)for(bool so:{false,true}){
        // Reference operates on an array of independent CR fields rather
        // than production's combined register mask.
        std::array<unsigned,8> fields{};
        for(unsigned i=0;i<8;++i)fields[i]=(3*i+sv+dv+src+dst)&15u;
        fields[dst]=dv;fields[src]=sv;
        uint32_t initial=0;for(auto f:fields)initial=16u*initial+f;
        const auto opcode=0x4c000000u|(dst<<23)|(src<<18);
        m.write(4,4,opcode);const auto original=seeded(initial,so);
        auto p=original,want=original;fields[dst]=fields[src];want.cr=0;
        for(auto f:fields)want.cr=16u*want.cr+f;
        want.pc=8;
        auto r=p.run(m,1);
        CHECK(r.reason==Stop::budget && r.retired==1 && r.pc==8 && same(p,want));
        p=original;r=p.step(m);
        CHECK(r.reason==Stop::running && r.retired==1 && r.pc==4 && r.opcode==opcode && same(p,want));
        CHECK(m.read(0,4)==0xdeadbeef && m.read(4,4)==opcode && m.read(8,8)==0x89abcdef01234567ull);
        ++valid;
      }
    constexpr std::array<unsigned,10> reserved{0,11,12,13,14,15,16,17,21,22};
    for(unsigned dst=0;dst<8;++dst)for(unsigned src=0;src<8;++src)for(unsigned bits=1;bits<1024;++bits){
        auto opcode=0x4c000000u|(dst<<23)|(src<<18);
        for(unsigned i=0;i<reserved.size();++i)if(bits&(1u<<i))opcode|=1u<<reserved[i];
        m.write(4,4,opcode);auto old=seeded(0x01234567u^bits,(bits&1)!=0),p=old;
        auto r=p.run(m,1);CHECK(r.reason==Stop::unsupported && !r.retired && r.pc==4 && r.opcode==opcode && same(p,old));
        CHECK(m.read(0,4)==0xdeadbeef && m.read(4,4)==opcode && m.read(8,8)==0x89abcdef01234567ull);
        ++invalid;
    }
    std::cout<<"PPU MCRF "<<valid<<" valid field/alias/value/SO cases; "<<invalid<<" rejected reserved patterns; "<<checks<<" full-state/memory checks\n";
}
