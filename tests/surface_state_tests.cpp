#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;
unsigned checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
int main(int argc,char** argv){
    CHECK(argc==21);
    for(int i=1;i<argc;++i){
        std::ifstream in(argv[i],std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
        Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);
        Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
        Lv2Process proc(e.tls);CHECK(proc.enable_rsx_surface_state());
        CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
        CHECK(proc.rsx_surface_state()->packets==0 && !proc.rsx_surface_state()->complete);
        const auto canaries=[&](){CHECK(m.read(0xc0000000,4)==0xcafe1234 && m.read(0xc0001ffc,4)==0xcafe1234 &&
                                        m.read(0xc0002000,4)==0xdeadbeef && m.read(0xc0003ffc,4)==0xdeadbeef);};
        bool seen=false;Lv2Result r{};
        for(unsigned j=0;j<1000;++j){
            r=proc.run(p,m,1);
            if(!seen && proc.rsx_fifo_stats().publishes==1){
                seen=true;canaries();
                if(i==20)CHECK(m.read(0x60100040,4)==0x1008 && m.read(0x60100044,4)==0x1008);
                else CHECK(m.read(0x60100040,4)==0x10a4 && m.read(0x60100044,4)==0x10a4 && m.read(0x60100048,4)==0x11223344);
            }
            if(r.cpu.reason!=Stop::budget)break;
        }
        const auto& s=*proc.rsx_surface_state();
        if(i==19){
            CHECK(!seen && r.cpu.reason==Stop::model_limit && proc.rsx_state_reject());
            CHECK(!s.packets && !s.writes && !s.complete && !s.format && !s.dma[0]);
            CHECK(m.read(0x60100044,4)==0x1000 && m.read(0x60100048,4)==UINT32_MAX);
            canaries();continue;
        }
        if(i==20){
            CHECK(seen && r.cpu.reason==Stop::guest_exit && s.packets==1 && s.writes==1 && !s.complete);
            CHECK(s.dma[0]==0xfeed0000 && !s.dma[1] && !s.format && !s.pitch[0] && !s.offset[0]);
            continue;
        }
        CHECK(seen && s.packets==11 && s.writes==21 && s.complete && s.width==64 && s.height==32 &&
              s.color_span==8192 && s.depth_span==8192 && s.format==0x05060148 && s.target==1 &&
              s.clip_h==0x00400000 && s.clip_v==0x00200000 && s.window_offset==0 && s.shader_window==0x1020);
        for(unsigned j=0;j<5;++j){
            CHECK(s.dma[j]==0xfeed0000);
            CHECK(s.pitch[j]==(j==0||j==4?256u:64u));
            CHECK(s.offset[j]==(j==4?8192u:0u));
        }
        const auto& stats=proc.rsx_fifo_stats();
        CHECK(stats.publishes==1 && stats.nops==1 && stats.set_refs==1);
        CHECK(proc.rsx_raster_state()->color_mask==0x01010101 && proc.rsx_raster_state()->packets==1);
        const auto& f=*proc.rsx_fragment_binding();CHECK(f.address==0x101 && f.local_offset==0x100 && f.control==0x02000440 && f.packets==2);
        if(i==1)CHECK(r.cpu.reason==Stop::guest_exit && !r.exit_status && !proc.rsx_state_reject());
        else{
            CHECK(r.cpu.reason==Stop::model_limit && proc.rsx_state_reject());
            CHECK(m.read(0x60100044,4)==0x10a4 && m.read(0x60100048,4)==0x11223344 &&
                  m.read(0x60100040,4)>0x10a4);
            const auto& reject=*proc.rsx_state_reject();
            CHECK(reject.staged_fragment_packets==1 && reject.staged_packets==1);
            canaries();
        }
    }
    std::cout<<"surface state transactional checks="<<checks<<" cases=20\n";
}
