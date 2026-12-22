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
    CHECK(argc==14);
    for(int i=1;i<argc;++i){
        std::ifstream in(argv[i],std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
        Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);
        Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
        Lv2Process proc(e.tls);CHECK(proc.enable_rsx_clear_state());
        CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
        CHECK(proc.rsx_clear_state()->clears==0 && proc.rsx_clear_state()->zstencil==0xffffff00);
        const auto pixels=[&](bool cleared){
            for(unsigned y=0;y<4;++y){
                for(unsigned x=0;x<4;++x){
                    const bool inner=x>=1 && x<=2 && y>=1 && y<=2;
                    CHECK(m.read(0xc0000000+64*y+4*x,4)==(cleared?(inner?0x0123c3d4u:0xa1b2c3d4u):0x11223344u));
                    CHECK(m.read(0xc0000100+64*y+4*x,4)==(cleared?(inner?0x89abcd8au:0xffffff88u):0x55667788u));
                }
                CHECK(m.read(0xc0000010+64*y,4)==0xdeadbeef && m.read(0xc0000110+64*y,4)==0xdeadbeef);
            }
        };
        bool seen=false;Lv2Result r{};
        for(unsigned j=0;j<1000;++j){
            r=proc.run(p,m,1);
            if(!seen && proc.rsx_fifo_stats().publishes==1){
                seen=true;pixels(true);
                CHECK(m.read(0x60100040,4)==0x10dc && m.read(0x60100044,4)==0x10dc && m.read(0x60100048,4)==0x11223344);
            }
            if(r.cpu.reason!=Stop::budget)break;
        }
        const auto& s=*proc.rsx_clear_state();
        if(i>=11){
            CHECK(!seen && r.cpu.reason==Stop::model_limit && proc.rsx_state_reject());
            CHECK(!s.packets && !s.writes && !s.clears && !s.color_pixels && !s.depth_pixels);
            CHECK(m.read(0x60100044,4)==0x1000 && m.read(0x60100048,4)==UINT32_MAX && !proc.rsx_surface_state()->complete);
            pixels(false);
            if(i==11)CHECK(proc.rsx_state_reject()->staged_clear_operations==3);
            continue;
        }
        CHECK(seen && s.packets==6 && s.writes==7 && s.clears==3 && s.color_pixels==20 && s.depth_pixels==24);
        CHECK(s.zstencil==0x89abcd5a && s.stencil_mask==0xf && s.depth_mask==1 &&
              s.scissor_h==0x20001 && s.scissor_v==0x20001);
        const auto& stats=proc.rsx_fifo_stats();
        CHECK(stats.publishes==1 && stats.nops==1 && stats.set_refs==1);
        CHECK(proc.rsx_raster_state()->color_mask==0x01010101 && proc.rsx_raster_state()->clear_color==0x01234567);
        CHECK(proc.rsx_surface_state()->complete && proc.rsx_surface_state()->color_span==208 && proc.rsx_surface_state()->depth_span==208);
        if(i==1)CHECK(r.cpu.reason==Stop::guest_exit && !r.exit_status && !proc.rsx_state_reject());
        else{
            CHECK(r.cpu.reason==Stop::model_limit && proc.rsx_state_reject());
            CHECK(m.read(0x60100044,4)==0x10dc && m.read(0x60100048,4)==0x11223344 &&
                  m.read(0x60100040,4)>0x10dc);
            const auto& reject=*proc.rsx_state_reject();
            CHECK(reject.staged_clear_operations>=1);pixels(true);
        }
    }
    std::cout<<"clear-state transactional pixel checks="<<checks<<" cases=13\n";
}
