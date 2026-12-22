#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#ifdef CELLSEED_TEST_POINT_RENDERER
#include "cellseed/rsx_points_cpu.hpp"
#endif
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;
unsigned checks=0,refusal_calls=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
// Deliberate test-only rejecting backend; never claims a rendered draw.
// Mutates its PRIVATE copy to prove failure containment.
bool refuse(const RsxPointDraw& d,std::span<std::uint8_t> color,std::span<std::uint8_t> depth) noexcept {
    ++refusal_calls;
    CHECK(d.first==0 && d.count==4 && d.surface.width==16 && d.surface.height==16);
    CHECK(color.size()==1984 && depth.size()==1984 && d.attributes[0].size()==60 && d.attributes[3].size()==52);
    CHECK(d.fragment_code.size()==16 && color[0]==0x40 && depth[0]==0xff && depth[3]==0);
    color[0]=0xc1;depth[0]=0xc2;
    return false;
}
#ifdef CELLSEED_TEST_POINT_RENDERER
// Actual renderer execution followed by a deliberate test-only padding
// corruption; caller must reject, not publish successful-looking pixels.
bool corrupt_second_padding(const RsxPointDraw& d,std::span<std::uint8_t> color,std::span<std::uint8_t> depth) noexcept {
    if(!render_rsx_points(d,color,depth))return false;
    if(d.first==4)depth[64]^=0xff;
    return true;
}
bool corrupt_padding(const RsxPointDraw& d,std::span<std::uint8_t> color,std::span<std::uint8_t> depth) noexcept {
    if(!render_rsx_points(d,color,depth))return false;
    color[64]^=0xff;return true;
}
#endif
void run(const char* path,RsxPointRenderer renderer,bool accepted,unsigned calls,bool missing,bool refused,bool padding=false,unsigned draws=1){
    std::ifstream in(path,std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);CHECK(proc.enable_rsx_point_bridge(renderer));
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    bool seen=false;Lv2Result r{};std::uint64_t total=0;
    const auto pixels=[&](bool drawn){
        for(unsigned y=0;y<16;++y){
            for(unsigned x=0;x<16;++x){
                std::uint32_t expected=drawn?0x40404040u:0u,z=drawn?0xffffff00u:0u;
                if(drawn){
                    const bool top=y>=3 && y<=5,bottom=y>=10 && y<=12,left=x>=2 && x<=4,right=x>=9 && x<=11;
                    if((top||bottom)&&(left||right)){
                        expected=top?(left?0xffff0000u:0xff00ff00u):(left?0xff0000ffu:0xffffffffu);
                        z=0;
                    }
                    // Second draw overlaps red and white at equal depth;
                    // LESS preserves both originals. Only new yellow/cyan
                    // squares fill the otherwise untouched central columns.
                    if(draws==2 && x>=6 && x<=8 && (top||bottom)){
                        expected=top?0xffffff00u:0xff00ffffu;z=0;
                    }
                }
                CHECK(m.read(0xc0000000+128*y+4*x,4)==expected);
                CHECK(m.read(0xc0000800+128*y+4*x,4)==z);
            }
            if(y<15)for(unsigned i=64;i<128;++i){
                CHECK(m.read(0xc0000000+128*y+i,1)==0 && m.read(0xc0000800+128*y+i,1)==0);
            }
        }
    };
    for(unsigned j=0;j<10000;++j){
        r=proc.run(p,m,1);total+=r.cpu.retired;
        if(!seen && proc.rsx_fifo_stats().publishes==1){
            seen=true;CHECK(accepted);pixels(true);
            CHECK(m.read(0x60100040,4)==m.read(0x60100044,4) && m.read(0x60100048,4)==0x11223344);
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    const auto& stats=*proc.rsx_point_bridge();
    CHECK(stats.renderer_calls==calls && stats.renderer_missing==missing && stats.renderer_refused==refused &&
          stats.committed_draws==(accepted?draws:0u) && stats.padding_refused==padding);
    if(accepted){
        CHECK(seen && r.cpu.reason==Stop::guest_exit && !r.exit_status && proc.rsx_clear_state()->clears==1 &&
              proc.rsx_surface_state()->complete && proc.rsx_primitive_state()->point_size==0x40400000);
        std::cout<<"owned POINTS guest retired="<<total<<" imports="<<proc.import_calls()<<" accepted_draws="<<draws<<" exit=0\n";
    }else{
        CHECK(!seen && r.cpu.reason==Stop::model_limit && proc.rsx_state_reject() &&
              !proc.rsx_clear_state()->clears && !proc.rsx_surface_state()->complete);
        CHECK(m.read(0x60100044,4)==0x1000 && m.read(0x60100048,4)==UINT32_MAX && m.read(0x60100040,4)>0x1000);
        pixels(false);
    }
}
int main(int argc,char** argv){
    CHECK(argc==15);
    run(argv[1],nullptr,false,0,true,false);
    run(argv[1],refuse,false,1,false,true);
    CHECK(refusal_calls==1);
    // after-flip, after-draw, malformed topology/count/END, alias:
    // valid-looking prior point scope must never call adapter.
    for(int i=2;i<=8;++i)run(argv[i],refuse,false,0,false,false);
    CHECK(refusal_calls==1);
    // Second scope malformed, flip, or state mutation: no invocation.
    for(int i=12;i<=14;++i)run(argv[i],refuse,false,0,false,false);
    CHECK(refusal_calls==1);
    run(argv[10],nullptr,false,0,true,false);
#ifdef CELLSEED_TEST_POINT_RENDERER
    run(argv[1],render_rsx_points,true,1,false,false);
    run(argv[9],render_rsx_points,false,1,false,true);
    run(argv[1],corrupt_padding,false,1,false,false,true);
    run(argv[10],render_rsx_points,true,2,false,false,false,2);
    run(argv[11],render_rsx_points,false,2,false,true);
    run(argv[10],corrupt_second_padding,false,2,false,false,true);
    std::cout<<"owned two POINTS draws: 54 colored pixels, 202 clear; equal-depth overlap preserved, second refusal and padding rollback verified\n";
    std::cout<<"owned POINTS real renderer exact guest commit: 36 point pixels, 220 clear, complete Z/padding verified\n";
#endif
    std::cout<<"point bridge transactional checks="<<checks<<" refused callbacks="<<refusal_calls<<"\n";
}
