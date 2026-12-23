#include "cellseed/cpu.hpp"
#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>
using namespace cellseed;
using U=std::uint64_t;
U checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<__LINE__<<": " #x " case "<<std::dec<<checks<<"\n";std::abort();}}while(false)
bool same(const Ppu& a,const Ppu& b){return a.gpr==b.gpr&&a.fpr==b.fpr&&a.vr==b.vr&&a.vscr==b.vscr&&a.fpscr==b.fpscr&&a.cr==b.cr&&a.xer==b.xer&&a.lr==b.lr&&a.ctr==b.ctr&&a.pc==b.pc;}
int main(int argc,char** argv){
    const bool single=argc==2&&std::string_view(argv[1])=="--single";CHECK(argc==1||single);
    U a,c,b,result;unsigned flags,wanted_status,admit,rt,ra,fc,rb,rc;U cases=0,accepted=0,refused=0;
    while(std::cin>>std::hex>>a>>c>>b>>result>>flags>>wanted_status>>admit>>rt>>ra>>fc>>rb>>rc){
        CHECK(rt<32&&ra<32&&fc<32&&rb<32&&rc<2);
        Ppu p;p.pc=0;p.lr=123;p.ctr=456;p.xer=0xe000007fu;p.cr=0x12345678;p.fpscr=flags;p.vscr=0x10001u;
        for(unsigned i=0;i<32;++i){p.gpr[i]=0x1234000000000000ull+i;p.fpr[i]=0xabcdaaaaa0000000ull+i;for(unsigned j=0;j<16;++j)p.vr[i][j]=static_cast<std::uint8_t>(i*31+j*19);}
        p.fpr[ra]=a;p.fpr[fc]=c;p.fpr[rb]=b;CHECK(p.fpr[ra]==a&&p.fpr[fc]==c&&p.fpr[rb]==b);
        const auto opcode=(single?59u:63u)<<26|rt<<21|ra<<16|rb<<11|fc<<6|29u<<1|rc;
        Memory m(16);m.write(0,4,opcode);m.write(4,4,0xdeadbeef);m.write(8,8,0x1234567890abcdefull);
        auto expected=p;if(admit){expected.fpr[rt]=result;expected.fpscr=wanted_status;expected.pc=4;if(rc)expected.cr=(expected.cr&0xf0ffffffu)|((expected.fpscr>>4)&0x0f000000u);++accepted;}else ++refused;
        for(unsigned mode=0;mode<2;++mode){auto got=p;auto memory=m;const auto r=mode?got.step(memory):got.run(memory,1);
            CHECK(r.reason==(admit?(mode?Stop::running:Stop::budget):Stop::model_limit)&&r.retired==admit&&same(got,expected));
            CHECK(memory.read(0,4)==opcode&&memory.read(4,4)==0xdeadbeef&&memory.read(8,8)==0x1234567890abcdefull);
        }
        ++cases;
    }
    CHECK(std::cin.eof()&&cases>10000&&accepted>10000&&refused>100);
    std::cout<<(single?"PPU FMADDS":"PPU FMADD")<<" independent integer oracle "<<cases<<" vectors, "<<accepted<<" admitted, "<<refused<<" explicit atomic refusals, "<<checks<<" full-state/memory checks\n";
}
