#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string_view>
using namespace cellseed;
std::uint64_t checks=0;
std::string_view mode;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<mode<<":"<<__LINE__<<": " #b "\n";std::abort();}}while(false)
constexpr std::array<std::string_view,13> modes{"small-pair","small-split","small-clear-split","small-bad-tail","small-after-tail","small-bad-mask",
    "small-bad-scissor","small-bad-zmask","small-bad-alias","small-after-nop","small-raw-read","full-pair","full-backend-refusal"};
constexpr std::uint64_t reports=0x60300000,report_base=reports+0x1400,control=0x60100040;
constexpr std::uint32_t color_seed(unsigned i){return ((i*73u+17u)&255u)<<24|0x00112233u;}
void examine(const char* path,unsigned profile){
    const bool enabled=profile==2,full=mode.starts_with("full-");
    std::ifstream in(path,std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);CHECK(enabled?proc.enable_rsx_xrgb_preserve_storage_model():profile==1?proc.enable_rsx_xrgb_local_report_model():proc.enable_rsx_clear_state());
    CHECK(!proc.enable_rsx_xrgb_preserve_storage_model() && !proc.enable_rsx_point_bridge() && !proc.headless_flip());
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    const unsigned w=full?1280u:4u,h=full?720u:4u,pitch=full?5120u:64u;
    const std::uint32_t color=full?0x0f57afc0u:0x100u,depth=full?0x0ee72f40u:0x300u;
    const std::uint32_t other=full?0x0f1f6f80u:0x500u;
    const unsigned stride=pitch/4,pixels=w*h,words=stride*h;
    constexpr auto local=Memory::rsx_local_base;
    const bool success=enabled&&(mode=="small-pair"||mode=="small-split"||mode=="small-clear-split"||mode=="small-after-nop"||mode=="small-raw-read"||mode=="full-pair");
    const unsigned final_events=success||(enabled&&mode=="small-after-tail")?3u:0u;
    const unsigned final_publishes=(enabled&& (mode=="small-split"||mode=="small-clear-split"||mode=="small-after-nop"))?2u:final_events?1u:0u;
    const auto model_state=[&](unsigned events){
        if(enabled){
            const auto& model=proc.rsx_xrgb_preserve_storage_model();CHECK(model);
            CHECK(model->raw_x_uncalibrated==(events>=2));CHECK(bool(model->committed_clear)==(events>=2));
            CHECK(model->committed_rgb_pixels==(events>=2?pixels:0u));
            if(events>=2){
                const auto& c=*model->committed_clear;
                CHECK(c.x_storage_unknown && c.command==0xf3u && c.rgb_mask==0xffffffu && c.rgb==0x00fe0100u);
                CHECK(c.zmask==UINT32_MAX && c.zstencil==0xffffff00u && c.width==w && c.height==h && c.x==0 && c.y==0);
                CHECK(c.color_offset==color && c.depth_offset==depth && c.color_pitch==pitch && c.depth_pitch==pitch);
                CHECK((c.format&0xffffu)==0x145u);
            }
        }else CHECK(!proc.rsx_xrgb_preserve_storage_model());
        if(profile){
            const auto& report=proc.rsx_local_report_model();CHECK(report && report->committed_events==events);
            CHECK(report->committed_depth_clears==(events>=2?1u:0u));
            CHECK(report->ticks[0].has_value()==(events>0) && report->ticks[1].has_value()==(events==3));
            if(events)CHECK(report->ticks[0]==1u);
            if(events==3)CHECK(report->ticks[1]==3u);
        }else CHECK(!proc.rsx_local_report_model());
        CHECK(proc.rsx_clear_state()->clears==(events>=2?1u:0u));
        CHECK(proc.rsx_clear_state()->color_pixels==(events>=2?pixels:0u) && proc.rsx_clear_state()->depth_pixels==(events>=2?pixels:0u));
        CHECK(!proc.headless_flip());
    };
    const auto seed=[&]{
        for(unsigned i=0;i<words;++i){
            m.write(std::uint64_t(local)+color+4*i,4,color_seed(i));
            m.write(std::uint64_t(local)+depth+4*i,4,0x55667788u);
            m.write(std::uint64_t(local)+other+4*i,4,0x89abcdefu);
        }
        // Actual allocations are separated by an aligned guard; check each
        // four-byte adjacent sentinel, not just active pixel words.
        for(auto at:{color,depth,other}){m.write(std::uint64_t(local)+at-4,4,0x10293847u);m.write(std::uint64_t(local)+at+4*words,4,0x10293847u);}
    };
    const auto data=[&](unsigned events){
        for(unsigned i=0;i<words;++i){
            const bool clear=events>=2 && i%stride<w;
            const auto c=m.read(std::uint64_t(local)+color+4*i,4);
            CHECK(c==(clear?((color_seed(i)&0xff000000u)|0x00fe0100u):color_seed(i)));
            CHECK(m.read(std::uint64_t(local)+depth+4*i,4)==(clear?0xffffff00u:0x55667788u));
            CHECK(m.read(std::uint64_t(local)+other+4*i,4)==0x89abcdefu);
        }
        for(auto at:{color,depth,other}){CHECK(m.read(std::uint64_t(local)+at-4,4)==0x10293847u);CHECK(m.read(std::uint64_t(local)+at+4*words,4)==0x10293847u);}
        constexpr std::array<std::uint32_t,4> pattern{0x1337c0d3,0x1337babe,0x1337beef,0x1337f001};
        for(unsigned i=0;i<1024;++i)CHECK(m.read(reports+4*i,4)==pattern[i%4]);
        for(unsigned i=0;i<64;++i){CHECK(m.read(reports+0x1000+16*i,8)==UINT64_MAX);CHECK(m.read(reports+0x1008+16*i,8)==0);}
        for(unsigned i=0;i<2048;++i){
            const bool committed=(i==0&&events>0)||(i==1&&events==3);
            CHECK(m.read(report_base+16*i,8)==(committed?(i==0?1ull:3ull):UINT64_MAX));
            CHECK(m.read(report_base+16*i+8,4)==0 && m.read(report_base+16*i+12,4)==(committed?0u:UINT32_MAX));
        }
    };
    bool seeded=false;unsigned seen=0;std::uint64_t last_get=0x1000;Lv2Result r{};
    for(unsigned j=0;j<6000;++j){
        r=proc.run(p,m,1);
        if(!seeded && proc.gcm_first_segment()){seed();seeded=true;}
        const auto count=proc.rsx_fifo_stats().publishes;
        if(count>seen){
            CHECK(seeded && count==seen+1);++seen;
            unsigned events=final_events;
            if(seen==1&&mode=="small-split")events=1;
            if(seen==1&&mode=="small-clear-split")events=2;
            model_state(events);data(events);last_get=m.read(control+4,4);
            CHECK(last_get==m.read(control,4)&&m.read(control+8,4)==UINT32_MAX);
            CHECK(!proc.rsx_xrgb_clear_witness());
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(seeded && seen==final_publishes);model_state(final_events);
    if(success){
        CHECK(r.cpu.reason==Stop::guest_exit && r.exit_status==0 && !proc.rsx_state_reject());
        if(mode=="small-raw-read")CHECK(p.gpr[27]==((color_seed(0)&0xff000000u)|0x00fe0100u)); // observable model bytes, not physical.
        CHECK(proc.rsx_xrgb_preserve_storage_model()->raw_x_uncalibrated);
    }else{
        CHECK(r.cpu.reason==Stop::model_limit && proc.rsx_state_reject());data(final_events);
        CHECK(m.read(control+4,4)==last_get && m.read(control+8,4)==UINT32_MAX && m.read(control,4)>last_get);
        if(mode=="full-backend-refusal" || mode=="small-bad-tail" || mode=="small-after-tail")
            CHECK(proc.rsx_state_reject()->method==0x1d6c);
        if(mode=="full-backend-refusal" || mode=="small-bad-tail")
            CHECK(proc.rsx_state_reject()->staged_clear_operations==1);
        if(mode=="legacy-report")CHECK(proc.rsx_state_reject()->method==0x1d94 && proc.rsx_xrgb_clear_witness());
        if(mode=="legacy-strict")CHECK(proc.rsx_state_reject()->method==0x1800);
    }
}
int main(int argc,char** argv){
    CHECK(argc==static_cast<int>(modes.size()+1));
    for(unsigned i=0;i<modes.size();++i){mode=modes[i];examine(argv[i+1],2);}
    mode="legacy-report";examine(argv[1],1);
    mode="legacy-strict";examine(argv[1],0);
    std::cout<<"Explicit preserve-X RGB storage model checks="<<checks<<" cases=15; X raw storage and logical time uncalibrated; no original publication, backend label, present, frame or game claim\n";
}
