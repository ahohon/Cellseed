#include "cellseed/cpu.hpp"
#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>
using namespace cellseed;
using U=std::uint64_t;
std::uint64_t checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
Ppu seeded(){
    Ppu p;p.pc=4;p.lr=0x1020304050607080ull;p.ctr=0xaf9078563412abcdull;
    p.cr=0x76543210;p.xer=0xe000007f;p.fpscr=0x54124321;p.vscr=0x10001;
    for(unsigned i=0;i<32;++i){p.gpr[i]=0x1234567887654321ull*(i+1);p.fpr[i]=~p.gpr[i];
        for(unsigned j=0;j<16;++j)p.vr[i][j]=static_cast<std::uint8_t>(i*31+j*19);}
    return p;
}
bool same(const Ppu& a,const Ppu& b){
    return a.gpr==b.gpr&&a.fpr==b.fpr&&a.vr==b.vr&&a.vscr==b.vscr&&a.pc==b.pc&&a.lr==b.lr&&a.ctr==b.ctr&&a.cr==b.cr&&a.xer==b.xer&&a.fpscr==b.fpscr;
}
unsigned encoding(unsigned rt,unsigned ra,unsigned rb,bool reserved=false){return (31u<<26)|(rt<<21)|(ra<<16)|(rb<<11)|(87u<<1)|unsigned(reserved);}
int main(){
    Memory m(256);m.write(0,4,0xdeadbeef);m.write(8,8,0x0123456789abcdefull);
    U valid=0,reserved=0,faults=0;
    constexpr std::array<unsigned,8> values{0,1,0x7f,0x80,0xff,0x81,0x12,0xfe};
    for(unsigned rt=0;rt<32;++rt)for(unsigned ra=0;ra<32;++ra)for(unsigned rb=0;rb<32;++rb){
        const auto opcode=encoding(rt,ra,rb),invalid=encoding(rt,ra,rb,true);
        for(unsigned k=0;k<values.size();++k){
            const U ea=ra&&ra==rb?64u+2u*k:64u+k;
            auto old=seeded();if(!ra)old.gpr[rb]=ea;
            else if(ra==rb)old.gpr[ra]=ea/2;
            else {old.gpr[ra]=0xffffffffffffffe0ull;old.gpr[rb]=ea+32;}
            m.write(ea-1,1,0x17);m.write(ea,1,values[k]);m.write(ea+1,1,0xc3);m.write(4,4,opcode);
            auto want=old;want.gpr[rt]=values[k];want.pc=8;
            auto p=old;auto r=p.run(m,1);CHECK(r.reason==Stop::budget&&r.retired==1&&r.pc==8&&same(p,want));
            p=old;r=p.step(m);CHECK(r.reason==Stop::running&&r.retired==1&&r.pc==4&&r.opcode==opcode&&same(p,want));
            p=old;r=p.run(m,0);CHECK(r.reason==Stop::budget&&!r.retired&&same(p,old));
            CHECK(m.read(ea-1,1)==0x17&&m.read(ea,1)==values[k]&&m.read(ea+1,1)==0xc3&&m.read(4,4)==opcode&&m.read(0,4)==0xdeadbeef&&m.read(8,8)==0x0123456789abcdefull);
            ++valid;
        }
        auto old=seeded();old.gpr[rb]=0x100000000ull;if(ra&&ra!=rb)old.gpr[ra]=0;
        m.write(4,4,invalid);auto p=old;auto r=p.run(m,1);CHECK(r.reason==Stop::unsupported&&!r.retired&&r.pc==4&&r.opcode==invalid&&same(p,old));
        p=old;r=p.step(m);CHECK(r.reason==Stop::unsupported&&!r.retired&&same(p,old));++reserved;
    }
    // Every byte value at exact final mapped byte, including unaligned EA;
    // RA0 ignores gpr0, RT aliases the index, and high GPR bits are cleared.
    for(unsigned value=0;value<256;++value){
        const auto opcode=encoding(7,0,7);auto old=seeded();old.gpr[7]=255;
        m.write(255,1,value);m.write(4,4,opcode);auto want=old;want.gpr[7]=value;want.pc=8;
        auto p=old;auto r=p.step(m);CHECK(r.reason==Stop::running&&r.retired==1&&same(p,want)&&m.read(255,1)==value);++valid;
    }
    for(const U bad:std::array<U,4>{256,0x100000000ull,UINT64_MAX-2,UINT64_MAX})
      for(unsigned rt=0;rt<3;++rt)for(unsigned ra=0;ra<2;++ra){
        auto old=seeded();if(ra){old.gpr[1]=0xfffffffffffffff0ull;old.gpr[2]=bad+16;}else old.gpr[2]=bad;
        const auto opcode=encoding(rt,ra,2);m.write(4,4,opcode);auto p=old;auto r=p.run(m,1);
        CHECK(r.reason==Stop::memory&&!r.retired&&r.pc==4&&r.opcode==opcode&&same(p,old));
        p=old;r=p.step(m);CHECK(r.reason==Stop::memory&&!r.retired&&same(p,old));
        CHECK(m.read(0,4)==0xdeadbeef&&m.read(4,4)==opcode&&m.read(8,8)==0x0123456789abcdefull);++faults;
      }
    std::cout<<"PPU LBZX "<<valid<<" zero/EA/alias vectors, "<<reserved<<" reserved, "<<faults<<" atomic memory faults; "<<checks<<" full-state/memory checks\n";
}
