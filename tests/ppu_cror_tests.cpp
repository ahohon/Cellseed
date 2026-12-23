#include "cellseed/cpu.hpp"
#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>
using namespace cellseed;
using U=std::uint64_t;
U checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<__LINE__<<": " #x " check "<<std::dec<<checks<<"\n";std::abort();}}while(false)
bool same(const Ppu& a,const Ppu& b){return a.gpr==b.gpr&&a.fpr==b.fpr&&a.vr==b.vr&&a.vscr==b.vscr&&a.fpscr==b.fpscr&&a.cr==b.cr&&a.xer==b.xer&&a.lr==b.lr&&a.ctr==b.ctr&&a.pc==b.pc&&a.mfocrf_defined_mask_enabled()==b.mfocrf_defined_mask_enabled()&&a.mfocrf_undefined_representative_used()==b.mfocrf_undefined_representative_used()&&a.mfocrf_pending()==b.mfocrf_pending()&&a.analytical_vrsqrte_enabled()==b.analytical_vrsqrte_enabled()&&a.uncalibrated_vrsqrte_used()==b.uncalibrated_vrsqrte_used();}
Ppu initial(std::uint32_t cr){Ppu p;p.pc=0;p.lr=123;p.ctr=456;p.xer=0xe000007fu;p.cr=cr;p.fpscr=0x82064000;p.vscr=0x10001u;for(unsigned i=0;i<32;++i){p.gpr[i]=0x1234000000000000ull+i;p.fpr[i]=0xabcdaaaaa0000000ull+i;for(unsigned j=0;j<16;++j)p.vr[i][j]=static_cast<std::uint8_t>(i*31+j*19);}return p;}
constexpr std::uint32_t encode(unsigned bt,unsigned ba,unsigned bb,bool reserved=false){return 19u<<26|bt<<21|ba<<16|bb<<11|449u<<1|unsigned(reserved);}
std::uint32_t put(std::uint32_t cr,unsigned bit,bool value){const auto mask=std::uint32_t{0x80000000u}>>bit;return (cr&~mask)|(value?mask:0u);}
// Oracle via a separate bit array indexed in architectural MSB-first order.
std::uint32_t oracle(std::uint32_t cr,unsigned bt,unsigned ba,unsigned bb){std::array<bool,32> bits{};for(unsigned i=0;i<32;++i)bits[i]=(cr>>(31u-i))&1u;bits[bt]=bits[ba]||bits[bb];std::uint32_t out=0;for(bool bit:bits)out=(out<<1)|bit;return out;}
void examine(unsigned bt,unsigned ba,unsigned bb,std::uint32_t cr,bool reserved){auto p=initial(cr);const auto opcode=encode(bt,ba,bb,reserved);Memory m(16);m.write(0,4,opcode);m.write(4,4,0xdeadbeef);m.write(8,8,0x1234567890abcdefull);auto expected=p;if(!reserved){expected.cr=oracle(cr,bt,ba,bb);expected.pc=4;}
    for(unsigned mode=0;mode<2;++mode){auto got=p;auto memory=m;auto r=mode?got.step(memory):got.run(memory,1);CHECK(r.reason==(reserved?Stop::unsupported:mode?Stop::running:Stop::budget)&&r.retired==(reserved?0u:1u)&&same(got,expected));CHECK(memory.read(0,4)==opcode&&memory.read(4,4)==0xdeadbeef&&memory.read(8,8)==0x1234567890abcdefull);}}
int main(){U admitted=0,reserved=0;
    for(unsigned bt=0;bt<32;++bt)for(unsigned ba=0;ba<32;++ba)for(unsigned bb=0;bb<32;++bb){
        for(unsigned truth=0;truth<8;++truth){auto cr=0x96a5c3f0u^(bt<<16)^(ba<<8)^bb;cr=put(cr,bt,truth&4u);cr=put(cr,ba,truth&2u);cr=put(cr,bb,truth&1u);examine(bt,ba,bb,cr,false);++admitted;}
        examine(bt,ba,bb,0x5a5a1234u^bt^ba^bb,true);++reserved;
    }
    examine(2,1,3,0x80000204u,false);++admitted;
    std::cout<<"PPU CROR "<<admitted<<" truth/alias vectors, "<<reserved<<" reserved encodings; "<<checks<<" full-state/memory checks\n";}
