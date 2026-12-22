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
    CHECK(argc==12);
    for(int i=1;i<argc;++i){
        std::ifstream in(argv[i],std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
        Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);
        Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
        Lv2Process proc(e.tls);CHECK(proc.enable_rsx_raster_state());
        CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
        CHECK(proc.rsx_raster_state()->packets==0 && !proc.rsx_raster_state()->color_mask);
        bool seen=false;Lv2Result r{};
        for(unsigned j=0;j<1000;++j){
            r=proc.run(p,m,1);
            if(!seen && proc.rsx_fifo_stats().publishes==1){
                seen=true;CHECK(m.read(0x60100040,4)==0x1070 && m.read(0x60100044,4)==0x1070 && m.read(0x60100048,4)==0x11223344);
            }
            if(r.cpu.reason!=Stop::budget)break;
        }
        CHECK(seen);
        const auto& s=*proc.rsx_raster_state();
        CHECK(s.packets==8 && s.writes==17 && s.color_mask==0x01010101 && s.mrt_mask==0 &&
              s.viewport_horizontal==0x05000000 && s.viewport_vertical==0x02d00000 &&
              s.clip_min==0 && s.clip_max==0x3f800000 && s.clear_color==0x40404040 &&
              s.depth_test==1 && s.depth_func==0x201);
        const std::uint32_t expected[]{0x44200000,0x43b40000,0x3f000000,0,0x44200000,0xc3b40000,0x3f000000,0};
        for(unsigned j=0;j<8;++j)CHECK(s.viewport_transform[j]==expected[j]);
        const auto& stats=proc.rsx_fifo_stats();
        CHECK(stats.publishes==1 && stats.nops==1 && stats.set_refs==1);
        if(i==1)CHECK(r.cpu.reason==Stop::guest_exit && !r.exit_status && !proc.rsx_state_reject());
        else{
            CHECK(r.cpu.reason==Stop::model_limit && proc.rsx_state_reject());
            CHECK(m.read(0x60100044,4)==0x1070 && m.read(0x60100048,4)==0x11223344 &&
                  m.read(0x60100040,4)>0x1070);
            const auto& reject=*proc.rsx_state_reject();
            CHECK(reject.io==0x1080 && reject.staged_packets==1 && reject.staged_writes==1);
        }
    }
    std::cout<<"raster-state transactional checks="<<checks<<" cases=11\n";
}
