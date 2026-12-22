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
    CHECK(argc==15);
    for(int i=1;i<argc;++i){
        std::ifstream in(argv[i],std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
        Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);
        Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
        Lv2Process proc(e.tls);CHECK(proc.enable_rsx_primitive_state());
        CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
        CHECK(proc.rsx_primitive_state()->packets==0 && !proc.rsx_primitive_state()->point_size);
        bool seen=false;Lv2Result r{};
        for(unsigned j=0;j<1000;++j){
            r=proc.run(p,m,1);
            if(!seen && proc.rsx_fifo_stats().publishes==1){
                seen=true;CHECK(m.read(0x60100040,4)==0x10f8 && m.read(0x60100044,4)==0x10f8 && m.read(0x60100048,4)==0x11223344);
            }
            if(r.cpu.reason!=Stop::budget)break;
        }
        const auto& s=*proc.rsx_primitive_state();
        CHECK(seen && s.packets==12 && s.writes==45 && s.invalidations==4 &&
              s.point_size==0x40a00000 && s.line_width==0x28 && s.line_smooth==1 &&
              s.line_stipple==1 && s.line_stipple_pattern==0x12340003 && s.polygon_smooth==1 &&
              s.polygon_stipple==1 && s.front_polygon_mode==0x1b00 && s.back_polygon_mode==0x1b02 &&
              s.polygon_stipple_pattern);
        for(unsigned j=0;j<32;++j)CHECK((*s.polygon_stipple_pattern)[j]==(1u<<j));
        const auto& stats=proc.rsx_fifo_stats();
        CHECK(stats.publishes==1 && stats.nops==1 && stats.set_refs==1);
        CHECK(proc.rsx_raster_state()->color_mask==0x01010101 && proc.rsx_raster_state()->packets==1 &&
              proc.rsx_clear_state()->clears==0);
        if(i==1)CHECK(r.cpu.reason==Stop::guest_exit && !r.exit_status && !proc.rsx_state_reject());
        else{
            CHECK(r.cpu.reason==Stop::model_limit && proc.rsx_state_reject());
            CHECK(m.read(0x60100044,4)==0x10f8 && m.read(0x60100048,4)==0x11223344 &&
                  m.read(0x60100040,4)>0x10f8);
            const auto& reject=*proc.rsx_state_reject();
            CHECK(reject.staged_primitive_packets==2 && reject.staged_primitive_writes==2 &&
                  reject.staged_invalidations==0 && reject.staged_packets==1);
        }
    }
    std::cout<<"primitive-state transactional checks="<<checks<<" cases=14\n";
}
