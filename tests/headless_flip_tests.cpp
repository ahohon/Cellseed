#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include "cellseed/rsx_points_cpu.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;
unsigned checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
std::uint32_t expected(unsigned x,unsigned y){
    const bool top=y>=3 && y<=5,bottom=y>=10 && y<=12,left=x>=2 && x<=4,right=x>=9 && x<=11;
    if((top||bottom)&&(left||right))return top?(left?0xffff0000u:0xff00ff00u):(left?0xff0000ffu:0xffffffffu);
    if((top||bottom)&&x>=6&&x<=8)return top?0xffffff00u:0xff00ffffu;
    return 0x40404040u;
}
void run(const char* path,bool enable,bool accepted,unsigned calls){
    std::ifstream in(path,std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);
    CHECK(enable?proc.enable_headless_point_flip(render_rsx_points):proc.enable_rsx_point_bridge(render_rsx_points));
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    CHECK(!proc.latch_headless_flip(m));
    const auto pixels=[&](bool drawn){
        for(unsigned y=0;y<16;++y){
            for(unsigned x=0;x<16;++x){
                auto pixel=drawn?expected(x,y):0u;
                auto z=drawn&&pixel==0x40404040u?0xffffff00u:0u;
                CHECK(m.read(0xc0000000+128*y+4*x,4)==pixel);
                CHECK(m.read(0xc0000800+128*y+4*x,4)==z);
            }
            if(y<15)for(unsigned i=64;i<128;++i)CHECK(!m.read(0xc0000000+128*y+i,1) && !m.read(0xc0000800+128*y+i,1));
        }
    };
    bool submitted=false,latched=false;Lv2Result r{};std::uint64_t total=0;
    for(unsigned j=0;j<10000;++j){
        r=proc.run(p,m,1);total+=r.cpu.retired;
        if(enable && proc.headless_flip()->pending && !submitted){
            submitted=true;pixels(true);CHECK(accepted && !proc.headless_flip()->front && !proc.flip_waiting()->done);
            CHECK(proc.headless_flip()->submitted==1 && proc.headless_flip()->completed==0);
            CHECK(proc.headless_flip()->pending->id==3);
            CHECK(proc.rsx_fifo_stats().publishes==1 && proc.rsx_point_bridge()->committed_draws==2);
            CHECK(m.read(0x60100040,4)==m.read(0x60100044,4) && m.read(0x60100048,4)==0x11223344);
        }
        if(submitted && !latched && proc.flip_waiting()->waiting_queries==1){
            // Exact guest status query has returned WAITING. No fake DONE
            // until the host actually latches the committed guest A bytes.
            CHECK(!proc.flip_waiting()->done && !proc.headless_flip()->front);
            CHECK(proc.latch_headless_flip(m));latched=true;
            const auto& h=*proc.headless_flip();
            CHECK(!h.pending && h.front && h.front->id==3 && h.front->descriptor.pitch==128);
            CHECK(h.completed==1 && proc.flip_waiting()->done);
            CHECK(!proc.latch_headless_flip(m));
            for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x){
                unsigned offset=(y*16+x)*4;std::uint32_t pixel=0;
                for(unsigned k=0;k<4;++k)pixel=(pixel<<8)|h.front_pixels[offset+k];
                CHECK(pixel==expected(x,y));
            }
            for(unsigned i=1024;i<h.front_pixels.size();++i)CHECK(!h.front_pixels[i]);
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(proc.rsx_point_bridge()->renderer_calls==calls);
    if(accepted){
        CHECK(submitted && latched && r.cpu.reason==Stop::guest_exit && !r.exit_status &&
              proc.flip_waiting()->completed_queries==1 && proc.flip_waiting()->waiting_queries==1);
        CHECK(proc.headless_flip()->front->id==3 && proc.headless_flip()->completed==1);
        std::cout<<"owned queued flip -> WAITING -> actual headless scanout -> DONE; retired="<<total<<" imports="<<proc.import_calls()<<" exit=0; no host present or timing\n";
    }else{
        CHECK(!submitted && !latched && r.cpu.reason==Stop::model_limit && proc.rsx_state_reject());
        CHECK(!proc.rsx_point_bridge()->committed_draws && !proc.rsx_clear_state()->clears && !proc.rsx_surface_state()->complete);
        if(enable)CHECK(!proc.headless_flip()->pending && !proc.headless_flip()->front && !proc.headless_flip()->submitted && !proc.headless_flip()->completed);
        CHECK(!proc.flip_waiting()->done && !proc.latch_headless_flip(m));
        CHECK(m.read(0x60100044,4)==0x1000 && m.read(0x60100048,4)==UINT32_MAX && m.read(0x60100040,4)>0x1000);
    }
    if(!accepted)pixels(false);
}
int main(int argc,char** argv){
    CHECK(argc==9);
    run(argv[1],true,true,2);
    run(argv[1],false,false,0);
    for(int i=2;i<argc;++i)run(argv[i],true,false,i==6?2:0);
    std::cout<<"headless flip transactional checks="<<checks<<"\n";
}
