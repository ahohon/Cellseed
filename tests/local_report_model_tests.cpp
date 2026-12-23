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
constexpr std::array<std::string_view,29> modes{"begin","pair","split","split-end","f3","split-f3","tail","clear-tail","end-first","end-without-clear",
    "duplicate-begin","duplicate-end","second-clear","clear-before-begin","other-mask","bad-type","bad-type2","bad-index","misaligned-offset","big-offset",
    "bad-count","nonincrement","truncated","counter-enable","query-dma","tamper-driver","tamper-sentinel","tamper-prior","late-repeat"};
constexpr std::uint64_t report_base=0x60301400,control=0x60100040,reports=0x60300000;
void examine(const char* path,unsigned profile){
    const bool enabled=profile==2;
    std::ifstream in(path,std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);CHECK(enabled?proc.enable_rsx_xrgb_local_report_model():profile==1?proc.enable_rsx_xrgb_clear_probe():proc.enable_rsx_clear_state());
    CHECK(!proc.enable_rsx_xrgb_local_report_model() && !proc.enable_rsx_point_bridge());
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    CHECK((!enabled || (proc.rsx_local_report_model() && !proc.rsx_local_report_model()->context_id)) && !proc.headless_flip());
    const bool success=enabled && (mode=="begin" || mode=="pair" || mode=="split" ||mode=="split-end");
    const unsigned final_events=enabled && (mode=="pair" || mode=="split" || mode=="split-end" ||mode=="late-repeat")?3u:
      enabled && (mode=="begin" || mode=="split-f3" ||mode=="tamper-prior")?1u:0u;
    const unsigned final_publishes=enabled && (mode=="split" ||mode=="split-end")?2u:final_events?1u:0u;
    const auto model_state=[&](unsigned events){
        if(enabled){const auto& model=proc.rsx_local_report_model();CHECK(model && model->committed_events==events);
            CHECK(model->context_id.has_value()==(events!=0));
            CHECK(model->ticks[0].has_value()==(events!=0));
            CHECK(model->ticks[1].has_value()==(events==3));
            if(events)CHECK(model->ticks[0]==1u);
            if(events==3)CHECK(model->ticks[1]==3u);
            CHECK(model->committed_depth_clears==(events>=2?1u:0u));
        }else CHECK(!proc.rsx_local_report_model());
        CHECK(!proc.headless_flip());
        CHECK(proc.rsx_clear_state()->clears==(events>=2?1u:0u) && proc.rsx_clear_state()->color_pixels==0 && proc.rsx_clear_state()->depth_pixels==(events>=2?16u:0u));
    };
    const auto data=[&](unsigned events,bool terminal){
        CHECK(m.data_prefix(reports,0x9400,false)==0x9400);
        constexpr std::array<std::uint32_t,4> pattern{0x1337c0d3,0x1337babe,0x1337beef,0x1337f001};
        for(unsigned i=0;i<1024;++i)CHECK(m.read(reports+4*i,4)==pattern[i%4]);
        for(unsigned i=0;i<64;++i){CHECK(m.read(reports+0x1000+16*i,8)==UINT64_MAX);CHECK(m.read(reports+0x1008+16*i,8)==0);}
        // Every neighboring report retains its exact unsignalled fields.
        for(unsigned i=0;i<2048;++i){
            const bool committed=(i==0 && events>0)||(i==1 && events==3);
            const auto time=(terminal && enabled && mode=="tamper-prior" && i==0)?0x12345678ull:committed?(i==0?1ull:3ull):UINT64_MAX;
            const auto zero=terminal && enabled && mode=="tamper-sentinel" && i==1?0xabcdef01u:committed?0u:UINT32_MAX;
            CHECK(m.read(report_base+16*i,8)==time && m.read(report_base+16*i+8,4)==0 && m.read(report_base+16*i+12,4)==zero);
        }
        CHECK(m.read(reports+0x9400,8)==0);
        CHECK(m.read(0x60200034,4)==(terminal && enabled && mode=="tamper-driver"?0x1000u:0x1400u));
        constexpr std::uint64_t local=Memory::rsx_local_base;
        CHECK(m.data_prefix(local+0x0fc,0x508,false)==0x508);
        for(unsigned y=0;y<4;++y)for(unsigned w=0;w<16;++w){
            CHECK(m.read(local+0x100+64*y+4*w,4)==0x11223344u);
            CHECK(m.read(local+0x500+64*y+4*w,4)==0xdeadbeefu);
            CHECK(m.read(local+0x300+64*y+4*w,4)==(events>=2 && w<4?0xffffff00u:0x55667788u));
        }
        for(auto off:{0x0fcu,0x200u,0x2fcu,0x400u,0x4fcu,0x600u})CHECK(m.read(local+off,4)==0x10293847u);
    };
    unsigned seen=0;std::uint64_t last_get=0x1000,last_ref=UINT32_MAX;Lv2Result r{};
    for(unsigned j=0;j<6000;++j){r=proc.run(p,m,1);
        const auto count=proc.rsx_fifo_stats().publishes;
        if(count>seen){CHECK(count==seen+1);++seen;
            unsigned expected=final_events;
            if(seen==1 && mode=="split")expected=1;
            if(seen==1 && mode=="split-end")expected=2;
            model_state(expected);data(expected,false);
            last_get=m.read(control+4,4);last_ref=m.read(control+8,4);
            CHECK(last_get==m.read(control,4));
            CHECK(last_ref==((mode=="begin"|| (seen==1 && (mode=="split"||mode=="split-end"||mode=="split-f3"||mode=="tamper-prior")))?0x11223344u:0x55667788u));
            // Pair reports never imply backend label or flip completion.
            CHECK(!proc.rsx_xrgb_clear_witness());
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(seen==final_publishes);model_state(final_events);
    if(success){CHECK(r.cpu.reason==Stop::guest_exit && r.exit_status==0 && !proc.rsx_state_reject());}
    else{
        CHECK(r.cpu.reason==Stop::model_limit && proc.rsx_state_reject());data(final_events,true);
        CHECK(m.read(control+4,4)==last_get && m.read(control+8,4)==last_ref && m.read(control,4)>last_get);
        const auto& rejected=*proc.rsx_state_reject();
        const bool f3=enabled && (mode=="f3"||mode=="split-f3");
        if(f3){CHECK(proc.rsx_xrgb_clear_witness() && proc.rsx_xrgb_clear_witness()->x_storage_unknown);CHECK(rejected.method==0x1d94 && rejected.value==0xf3);}
        else CHECK(!proc.rsx_xrgb_clear_witness());
        if(mode=="tail"||mode=="clear-tail"||mode=="duplicate-end"||mode=="second-clear")CHECK(rejected.staged_clear_operations==1);
        if(!enabled)CHECK(rejected.method==0x1800 && rejected.value==0x01000000u);
    }
}
int main(int argc,char** argv){
    CHECK(argc==static_cast<int>(modes.size()+1));
    for(unsigned i=0;i<modes.size();++i){mode=modes[i];examine(argv[i+1],2);}
    mode="xrgb-probe-legacy-refusal";examine(argv[1],1);
    mode="strict-legacy-refusal";examine(argv[1],0);
    std::cout<<"Local first-pair report model checks="<<checks<<" cases=31; logical ticks only, no physical timestamp, label, frame or game claim\n";
}
