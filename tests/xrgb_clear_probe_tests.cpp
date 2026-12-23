#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string_view>
using namespace cellseed;
unsigned checks=0;
std::string_view mode;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<mode<<":"<<__LINE__<<": " #b "\n";std::abort();}}while(false)
constexpr std::array<std::string_view,22> modes{"descriptor","depth","depth-masked","f3","f3-after-depth","f3-after-descriptor",
    "rgb-partial","alpha-only","bad-inactive-offset","bad-inactive-pitch","argb-disabled","bad-format","bad-dma","overlap","bad-align",
    "bad-extent","bad-color-mask","bad-scissor","bad-clear-mask","bad-depth-mask","bad-tail","report-first"};
void examine(const char* path,bool enabled){
    std::ifstream in(path,std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);CHECK(enabled?proc.enable_rsx_xrgb_clear_probe():proc.enable_rsx_clear_state());
    // Profile cannot widen the already-created RSX resource profile or add a renderer.
    CHECK(!proc.enable_rsx_xrgb_clear_probe() && !proc.enable_rsx_point_bridge());
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    CHECK(!proc.rsx_xrgb_clear_witness() && !proc.rsx_surface_state()->complete && !proc.headless_flip());
    const bool depth=enabled && mode=="depth",masked=enabled && mode=="depth-masked";
    const bool descriptor=enabled && mode=="descriptor",prior_descriptor=enabled && mode=="f3-after-descriptor";
    const bool success=descriptor || depth || masked;
    const bool witness=enabled && (mode=="f3" ||mode=="f3-after-depth" ||prior_descriptor ||mode=="rgb-partial" ||mode=="alpha-only");
    const auto pixels=[&](){
        constexpr std::uint64_t local=Memory::rsx_local_base;
        CHECK(m.data_prefix(local+0x0fc,0x508,false)==0x508);
        for(unsigned y=0;y<4;++y)for(unsigned w=0;w<16;++w){
            // Every color word, including unknown X and row padding, is
            // unchanged. The other buffer is never consumed or written.
            CHECK(m.read(local+0x100+64*y+4*w,4)==0x11223344u);
            CHECK(m.read(local+0x500+64*y+4*w,4)==0xdeadbeefu);
            const bool inner=w>=1 && w<=2 && y>=1 && y<=2;
            const auto expect=depth && w<4?0xffffff00u:masked && inner?0x89abcd8au:0x55667788u;
            CHECK(m.read(local+0x300+64*y+4*w,4)==expect);
        }
        for(auto off:{0x0fcu,0x200u,0x2fcu,0x400u,0x4fcu,0x600u})CHECK(m.read(local+off,4)==0x10293847u);
    };
    bool seen=false;Lv2Result r{};
    for(unsigned j=0;j<6000;++j){r=proc.run(p,m,1);
        if(!seen && proc.rsx_fifo_stats().publishes==1){
            seen=true;pixels();
            CHECK(m.read(0x60100044,4)==m.read(0x60100040,4));
            CHECK(m.read(0x60100048,4)==((descriptor||prior_descriptor)?0x11223344u:0x55667788u));
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(seen==(success||prior_descriptor));
    CHECK(!proc.headless_flip());
    if(!success)pixels(); // guest exit legitimately releases the local backing
    const auto& s=*proc.rsx_surface_state();const auto& c=*proc.rsx_clear_state();
    const auto& stats=proc.rsx_fifo_stats();const auto& rejected=proc.rsx_state_reject();
    if(success){CHECK(r.cpu.reason==Stop::guest_exit && r.exit_status==0 && !rejected);}
    else{CHECK(r.cpu.reason==Stop::model_limit && rejected);}
    if(success||prior_descriptor){
        CHECK(stats.publishes==1 && stats.set_refs==1 && s.complete && s.width==4 && s.height==4);
        CHECK(s.format==0x02020145 && s.target==1 && s.color_span==208 && s.depth_span==208);
        CHECK(s.packets==11 && s.writes==21);
        for(unsigned i=0;i<5;++i){CHECK(s.dma[i]==0xfeed0000 && s.pitch[i]==64);CHECK(s.offset[i]==(i==4?0x300u:0x100u));}
        if(prior_descriptor){CHECK(m.read(0x60100044,4)==0x1088 && m.read(0x60100040,4)>0x1088);}
    }else{
        CHECK(stats.publishes==0 && stats.set_refs==0 && !s.complete && s.packets==0 && s.writes==0 && !s.format);
        CHECK(m.read(0x60100044,4)==0x1000 && m.read(0x60100048,4)==UINT32_MAX && m.read(0x60100040,4)>0x1000);
    }
    if(depth||masked){CHECK(c.clears==1 && c.color_pixels==0 && c.depth_pixels==(depth?16u:4u));}
    else{CHECK(c.clears==0 && c.color_pixels==0 && c.depth_pixels==0);}
    if(witness){
        CHECK(proc.rsx_xrgb_clear_witness());const auto& w=*proc.rsx_xrgb_clear_witness();
        CHECK(w.x_storage_unknown && w.format==0x02020145 && w.command==(mode=="rgb-partial"?0x30u:mode=="alpha-only"?0x80u:0xf3u));
        CHECK(w.width==4 && w.height==4 && w.x==0 && w.y==0);
        CHECK(w.color_offset==0x100 && w.depth_offset==0x300 && w.color_pitch==64 && w.depth_pitch==64);
        const auto mask=mode=="rgb-partial"?0x00ffff00u:mode=="alpha-only"?0u:0x00ffffffu;
        CHECK(w.rgb_mask==mask && w.rgb==(mode=="rgb-partial"?0x00b2c300u:mode=="alpha-only"?0u:0x00fe0100u));
        CHECK(w.zmask==((mode=="rgb-partial"||mode=="alpha-only")?0u:UINT32_MAX));
        CHECK(w.zstencil==((mode=="rgb-partial"||mode=="alpha-only")?0u:0xffffff00u));
        CHECK(rejected->io==w.io && rejected->method==0x1d94 && rejected->value==w.command && rejected->staged_surface_complete);
        CHECK(rejected->staged_clear_operations==(mode=="f3-after-depth"?1u:0u));
    }else{CHECK(!proc.rsx_xrgb_clear_witness());}
    if(mode=="report-first")CHECK(rejected->method==0x1800);
    if(!enabled)CHECK(rejected->method==0x208 && rejected->value==0x02020145);
    if(mode=="bad-tail")CHECK(rejected->staged_clear_operations==1);
}
int main(int argc,char** argv){
    CHECK(argc==static_cast<int>(modes.size()+1));
    for(unsigned i=0;i<modes.size();++i){mode=modes[i];examine(argv[i+1],true);}
    mode="strict-legacy-refusal";examine(argv[1],false);
    std::cout<<"XRGB descriptor/depth-only and uncommitted color witness checks="<<checks
             <<" cases=23; unknown X storage preserved as explicit refusal; no RGB write, frame or hardware calibration\n";
}
