#include "cellseed/cpu.hpp"
#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>
using namespace cellseed;
using U=std::uint64_t;
U checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<__LINE__<<": " #x " check "<<std::dec<<checks<<"\n";std::abort();}}while(false)
bool same(const Ppu& a,const Ppu& b){return a.gpr==b.gpr&&a.fpr==b.fpr&&a.vr==b.vr&&a.vscr==b.vscr&&a.fpscr==b.fpscr&&a.cr==b.cr&&a.xer==b.xer&&a.lr==b.lr&&a.ctr==b.ctr&&a.pc==b.pc&&a.analytical_vrefp_enabled()==b.analytical_vrefp_enabled()&&a.uncalibrated_vrefp_used()==b.uncalibrated_vrefp_used()&&a.analytical_vrsqrte_enabled()==b.analytical_vrsqrte_enabled()&&a.uncalibrated_vrsqrte_used()==b.uncalibrated_vrsqrte_used();}
void put(Ppu::Vector& v,unsigned lane,std::uint32_t x){for(unsigned j=0;j<4;++j)v[lane*4+j]=static_cast<std::uint8_t>(x>>(24-8*j));}
int main(){
    unsigned enable,nj,rt,rb,ra,vx,admit,taint;std::array<std::uint32_t,4> in{},out{};U cases=0,accepted=0,refused=0,tainted=0;
    while(std::cin>>std::hex>>enable>>nj>>rt>>rb>>ra>>vx>>admit>>taint>>in[0]>>in[1]>>in[2]>>in[3]>>out[0]>>out[1]>>out[2]>>out[3]){
        Ppu p;p.pc=0;p.lr=123;p.ctr=456;p.xer=0xe000007fu;p.cr=0x12345678;p.fpscr=0x82064000;p.vscr=1|(nj?0x10000u:0u);
        for(unsigned i=0;i<32;++i){p.gpr[i]=0x1234000000000000ull+i;p.fpr[i]=0xabcdaaaaa0000000ull+i;for(unsigned j=0;j<16;++j)p.vr[i][j]=static_cast<std::uint8_t>(i*31+j*19);}
        CHECK(rt<32&&ra<32&&rb<32&&vx<2048&&!p.uncalibrated_vrefp_used()&&!p.analytical_vrefp_enabled());
        if(enable)CHECK(p.enable_analytical_vrefp()&&!p.enable_analytical_vrefp());
        for(unsigned j=0;j<4;++j)put(p.vr[rb],j,in[j]);
        const auto opcode=4u<<26|rt<<21|ra<<16|rb<<11|vx;
        Memory m(16);m.write(0,4,opcode);m.write(4,4,0xdeadbeef);m.write(8,8,0x1234567890abcdefull);
        auto expected=p;if(admit){for(unsigned j=0;j<4;++j)put(expected.vr[rt],j,out[j]);expected.pc=4;++accepted;}else ++refused;
        for(unsigned mode=0;mode<2;++mode){auto got=p;auto memory=m;const auto r=mode?got.step(memory):got.run(memory,1);
            CHECK(r.reason==(admit?(mode?Stop::running:Stop::budget):ra?Stop::unsupported:Stop::model_limit)&&r.retired==admit);
            CHECK(got.uncalibrated_vrefp_used()==bool(taint)&&got.analytical_vrefp_enabled()==bool(enable)&&!got.uncalibrated_vrsqrte_used()&&!got.analytical_vrsqrte_enabled());
            // Compare all architectural state; model metadata checked separately.
            CHECK(got.gpr==expected.gpr&&got.fpr==expected.fpr&&got.vr==expected.vr&&got.vscr==expected.vscr&&got.fpscr==expected.fpscr&&got.cr==expected.cr&&got.xer==expected.xer&&got.lr==expected.lr&&got.ctr==expected.ctr&&got.pc==expected.pc);
            CHECK(memory.read(0,4)==opcode&&memory.read(4,4)==0xdeadbeef&&memory.read(8,8)==0x1234567890abcdefull);
            if(taint){
                // Copy retains sticky diagnostic; exact-only success and later
                // refusal cannot clear it. Source==target aliases also tested.
                Ppu sticky=got;sticky.pc=0;for(unsigned j=0;j<4;++j)put(sticky.vr[rb],j,0);
                CHECK(sticky.uncalibrated_vrefp_used()&&sticky.step(memory).reason==Stop::running&&sticky.uncalibrated_vrefp_used());
                sticky.pc=0;sticky.vscr=0;for(unsigned j=0;j<4;++j)put(sticky.vr[rb],j,1);
                const auto before=sticky;CHECK(sticky.step(memory).reason==Stop::model_limit&&same(sticky,before));
            }
        }
        if(taint)++tainted;
        ++cases;
    }
    CHECK(std::cin.eof()&&cases>10000&&accepted>10000&&tainted>10000&&refused>100);
    std::cout<<"VMX VREFP bounded analytical model "<<cases<<" vectors, "<<accepted<<" admitted, "<<tainted<<" tainted, "<<refused<<" atomic refusals, "<<checks<<" state/memory/taint checks\n";
}
