#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string_view>
using namespace cellseed;
std::uint64_t checks=0;
std::string mode;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<mode<<":"<<__LINE__<<": " #b "\n";std::abort();}}while(false)
constexpr std::array<std::string_view,15> special{"foreign-index","misaligned","out-of-range","late-flip","without-report1",
    "partial-offset","standalone-release","wrong-release-header","wrong-offset-header","duplicate-release","split-valid",
    "split-late-flip","after-valid-nop","full-valid","full-late-flip"};
constexpr std::uint64_t reports=0x60300000,report_base=reports+0x1400,control=0x60100040;
constexpr auto label_value(unsigned i){return static_cast<std::uint32_t>(0x12345678u+i*0x0103070bu);}
// Independent encoding oracle using explicit bytes in guest-order positions.
constexpr auto encoded_value(std::uint32_t v){return ((v>>24)&255u)*0x1000000u+(v&255u)*0x10000u+((v>>8)&255u)*0x100u+((v>>16)&255u);}
constexpr auto label_seed(unsigned i){return 0x9a710000u+i;}
constexpr std::uint32_t color_seed(unsigned i){return ((i*73u+17u)&255u)<<24|0x00112233u;}
void examine(const std::filesystem::path& path,unsigned owner,std::string_view kind,bool backend=true){
    mode=path.filename().string()+(backend?"":" predecessor");
    const bool full=kind.starts_with("full-");
    std::ifstream in(path,std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);CHECK(backend?proc.enable_rsx_xrgb_backend_label_model(owner):proc.enable_rsx_xrgb_preserve_storage_model());
    CHECK(!proc.enable_rsx_xrgb_backend_label_model(owner) && !proc.enable_rsx_point_bridge() && !proc.headless_flip());
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    const unsigned w=full?1280u:4u,h=full?720u:4u,pitch=full?5120u:64u;
    const std::uint32_t color=full?0x0f57afc0u:0x100u,depth=full?0x0ee72f40u:0x300u;
    const unsigned stride=pitch/4,pixels=w*h,words=stride*h;
    constexpr auto local=Memory::rsx_local_base;
    const bool success=backend&&(kind=="valid"||kind=="split-valid"||kind=="after-valid-nop"||kind=="full-valid");
    const bool prior=kind.starts_with("split-");
    const unsigned final_publishes=(success?1u:0u)+(prior||kind=="after-valid-nop"?1u:0u);
    const auto model_state=[&](bool cleared,bool released){
        if(backend){const auto& model=proc.rsx_xrgb_backend_label_model();CHECK(model && model->owned_index==owner);
            CHECK(bool(model->committed_release)==released);
            if(released){const auto& v=*model->committed_release;CHECK(v.index==owner && v.encoded==encoded_value(label_value(owner)) && v.before==label_seed(owner*4) && v.value==label_value(owner));}
        }else CHECK(!proc.rsx_xrgb_backend_label_model());
        const auto& preserve=proc.rsx_xrgb_preserve_storage_model();CHECK(preserve && preserve->raw_x_uncalibrated==cleared && bool(preserve->committed_clear)==cleared);
        CHECK(preserve->committed_rgb_pixels==(cleared?pixels:0u));
        if(cleared){const auto& c=*preserve->committed_clear;CHECK(c.x_storage_unknown&&c.command==0xf3u&&c.rgb_mask==0xffffffu&&c.rgb==0x00fe0100u&&c.zmask==UINT32_MAX);}
        const auto& report=proc.rsx_local_report_model();CHECK(report&&report->committed_events==(cleared?3u:0u)&&report->committed_depth_clears==unsigned(cleared));
        CHECK(report->ticks[0].has_value()==cleared&&report->ticks[1].has_value()==cleared);
        if(cleared)CHECK(report->ticks[0]==1u&&report->ticks[1]==3u);
        CHECK(proc.rsx_clear_state()->clears==unsigned(cleared)&&proc.rsx_clear_state()->color_pixels==(cleared?pixels:0u)&&proc.rsx_clear_state()->depth_pixels==(cleared?pixels:0u));
        CHECK(!proc.headless_flip());
    };
    const auto seed=[&]{
        for(unsigned i=0;i<words;++i){m.write(std::uint64_t(local)+color+4*i,4,color_seed(i));m.write(std::uint64_t(local)+depth+4*i,4,0x55667788u);}
        for(auto at:{color,depth}){m.write(std::uint64_t(local)+at-4,4,0x10293847u);m.write(std::uint64_t(local)+at+4*words,4,0x10293847u);}
        // Test-owned label words vary individually: the release may alter
        // only the selected first word, including against adjacent sentinels.
        for(unsigned i=0;i<1024;++i)m.write(reports+4*i,4,label_seed(i));
    };
    const auto data=[&](bool cleared,bool released){
        for(unsigned i=0;i<words;++i){const bool clear=cleared&&i%stride<w;
            CHECK(m.read(std::uint64_t(local)+color+4*i,4)==(clear?((color_seed(i)&0xff000000u)|0x00fe0100u):color_seed(i)));
            CHECK(m.read(std::uint64_t(local)+depth+4*i,4)==(clear?0xffffff00u:0x55667788u));}
        for(auto at:{color,depth}){CHECK(m.read(std::uint64_t(local)+at-4,4)==0x10293847u);CHECK(m.read(std::uint64_t(local)+at+4*words,4)==0x10293847u);}
        for(unsigned i=0;i<1024;++i)CHECK(m.read(reports+4*i,4)==(released&&i==owner*4?label_value(owner):label_seed(i)));
        for(unsigned i=0;i<64;++i){CHECK(m.read(reports+0x1000+16*i,8)==UINT64_MAX);CHECK(m.read(reports+0x1008+16*i,8)==0);}
        for(unsigned i=0;i<2048;++i){const bool committed=cleared&&i<2;
            CHECK(m.read(report_base+16*i,8)==(committed?(i==0?1ull:3ull):UINT64_MAX));
            CHECK(m.read(report_base+16*i+8,4)==0&&m.read(report_base+16*i+12,4)==(committed?0u:UINT32_MAX));}
    };
    bool seeded=false;unsigned seen=0;std::uint64_t last_get=0x1000;Lv2Result r{};
    for(unsigned j=0;j<6000;++j){r=proc.run(p,m,1);
        if(!seeded&&proc.gcm_first_segment()){seed();seeded=true;}
        const auto count=proc.rsx_fifo_stats().publishes;
        if(count>seen){CHECK(seeded&&count==seen+1);++seen;
            const bool released=success&&(!prior||seen>1);model_state(true,released);data(true,released);last_get=m.read(control+4,4);
            CHECK(last_get==m.read(control,4)&&m.read(control+8,4)==UINT32_MAX);
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(seeded&&seen==final_publishes);model_state(success||prior,success);
    if(success){CHECK(r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&!proc.rsx_state_reject());}
    else{CHECK(r.cpu.reason==Stop::model_limit&&proc.rsx_state_reject());data(prior,false);
        CHECK(m.read(control+4,4)==last_get&&m.read(control+8,4)==UINT32_MAX&&m.read(control,4)>last_get);
        if(kind.ends_with("late-flip"))CHECK(proc.rsx_state_reject()->method==0xfeac);
        else if(kind=="standalone-release")CHECK(proc.rsx_state_reject()->method==0x1d70);
        else CHECK(proc.rsx_state_reject()->method==0x1d6c);
    }
}
int main(int argc,char** argv){
    CHECK(argc==2);const std::filesystem::path dir(argv[1]);
    {Lv2Process p;CHECK(!p.enable_rsx_xrgb_backend_label_model(1)&&!p.enable_rsx_xrgb_backend_label_model(256)&&!p.enable_rsx_xrgb_backend_label_model(UINT32_MAX));CHECK(!p.rsx_xrgb_preserve_storage_model());}
    for(unsigned i=0;i<256;++i)if(i!=1)examine(dir/("valid-"+std::to_string(i)+".elf"),i,"valid");
    for(auto kind:special)examine(dir/(std::string(kind)+".elf"),255,kind);
    examine(dir/"valid-255.elf",255,"valid",false);
    std::cout<<"Explicit owned backend-label model checks="<<checks<<" cases=271; all 255 admissible indices; prior work ordered, no physical timing, flip, frame or game claim\n";
}
