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
unsigned checks=0;
std::string_view mode;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<mode<<":"<<__LINE__<<": " #x "\n";std::abort();}}while(false)
constexpr std::array<std::string_view,12> modes{"good","bad-tail","bad-color","bad-stencil","bad-depth","bad-scissor","alpha-only","draw-tail","overlap","overrun","bad-format","prior-commit"};
constexpr std::uint64_t local=Memory::rsx_local_base,color=0x100,depth=0x1a00,inactive=0x3300,put=Memory::rsx_context_base+0x40;
void dump(const Memory& m,const std::filesystem::path& out,std::uint64_t base,bool padded){
    std::ofstream f(out,std::ios::binary);CHECK(f);
    for(unsigned y=0;y<32;++y)for(unsigned x=0;x<(padded?48u:32u);++x){const auto w=m.read(local+base+192*y+4*x,4);for(int shift=24;shift>=0;shift-=8)f.put(static_cast<char>((w>>shift)&0xffu));}
    CHECK(f.good());
}
void run(const std::filesystem::path& elf,const std::string& out,bool enabled){
    std::ifstream in(elf,std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);CHECK(proc.enable_rsx_clear_state());CHECK(!proc.enable_generic_xrgb_preserve_clear());CHECK(proc.enable_rsx_xrgb_descriptor_metadata());if(enabled){CHECK(proc.enable_generic_xrgb_preserve_clear());CHECK(!proc.enable_generic_xrgb_preserve_clear());}
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    const bool good=enabled&&mode=="good",prior=enabled&&mode=="prior-commit";
    const auto pixels=[&](unsigned committed){
        CHECK(m.data_prefix(local+color-4,6144+8,false)==6144+8&&m.data_prefix(local+depth-4,6144+8,true)==6144+8);
        for(unsigned y=0;y<32;++y)for(unsigned x=0;x<48;++x){
            const bool inner=x>=8&&x<24&&y>=8&&y<24;
            const auto c=committed&&x<32?(committed==2&&inner?0xa5f2b134u:0xa51d3557u):0xa5123456u;
            const auto z=committed&&x<32?(committed==2&&inner?0x12345678u:0xffffff00u):0x9abcdef0u;
            CHECK(m.read(local+color+192*y+4*x,4)==c);CHECK(m.read(local+depth+192*y+4*x,4)==z);
        }
        for(auto off:{0x0fcu,0x1900u,0x19fcu,0x3200u,0x32fcu,0x3340u})CHECK(m.read(local+off,4)==0x10293847u);
        for(unsigned x=0;x<16;++x)CHECK(m.read(local+inactive+4*x,4)==0xdeadbeefu);
    };
    bool seen=false;Lv2Result r{};std::uint64_t retired=0;
    for(unsigned j=0;j<30000;++j){r=proc.run(p,m,1);retired+=r.cpu.retired;
        if(!seen&&proc.rsx_fifo_stats().publishes==1){
            CHECK(good||prior);seen=true;pixels(good?2:1);
            CHECK(m.read(put,4)==m.read(put+4,4)&&m.read(put+8,4)==(good?0x55667788u:0x11223344u));
            const auto& policy=*proc.rsx_generic_xrgb_clear_model();CHECK(policy.raw_x_uncalibrated&&policy.committed_clears==(good?2u:1u)&&policy.committed_rgb_pixels==(good?1280u:1024u)&&policy.committed_depth_pixels==policy.committed_rgb_pixels);
            if(good){dump(m,out+"-visible.xrgb-be.bin",color,false);dump(m,out+"-visible.z24s8-be.bin",depth,false);dump(m,out+"-pitched.xrgb-be.bin",color,true);dump(m,out+"-pitched.z24s8-be.bin",depth,true);std::cout<<"owned actual CPU PUT committed two F3 clears retired="<<retired<<" imports="<<proc.import_calls()<<" GET="<<std::hex<<m.read(put+4,4)<<std::dec<<" RGB+depth requests=1280 each; visible pixels=1024, X old-byte preserve uncalibrated; no draw/flip\n";}
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(seen==(good||prior));CHECK(!proc.headless_flip());
    if(good)CHECK(r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&proc.rsx_fifo_stats().publishes==1&&!proc.rsx_state_reject());
    else{
        CHECK(r.cpu.reason==Stop::model_limit&&proc.rsx_state_reject());pixels(prior?1:0);
        CHECK(proc.rsx_fifo_stats().publishes==(prior?1u:0u)&&m.read(put,4)>m.read(put+4,4));
        CHECK(m.read(put+8,4)==(prior?0x11223344u:UINT32_MAX));
        const auto& reject=*proc.rsx_state_reject();
        const bool none=!enabled||mode=="overlap"||mode=="overrun"||mode=="bad-format";
        const auto staged=none?0u:(mode=="bad-tail"||mode=="draw-tail"||prior)?2u:1u;
        CHECK(reject.staged_generic_xrgb_clears==staged&&reject.staged_generic_xrgb_rgb_pixels==(staged==2?1280u:staged==1?1024u:0u)&&reject.staged_generic_xrgb_depth_pixels==reject.staged_generic_xrgb_rgb_pixels&&reject.staged_generic_xrgb_uncalibrated==(staged!=0));
        if(enabled){const auto& policy=*proc.rsx_generic_xrgb_clear_model();CHECK(policy.committed_clears==(prior?1u:0u)&&policy.committed_rgb_pixels==(prior?1024u:0u)&&policy.committed_depth_pixels==policy.committed_rgb_pixels&&policy.raw_x_uncalibrated==prior);}
        else CHECK(!proc.rsx_generic_xrgb_clear_model()&&reject.method==0x1d94&&reject.value==0xf3);
    }
    const auto& c=*proc.rsx_clear_state();CHECK(c.clears==(good?2u:prior?1u:0u)&&c.color_pixels==(good?1280u:prior?1024u:0u)&&c.depth_pixels==c.color_pixels);
    std::cout<<"owned mode="<<mode<<" retired="<<retired<<" imports="<<proc.import_calls()<<" stop="<<name(r.cpu.reason)<<" committed clears="<<c.clears<<"\n";
}
int main(int argc,char** argv){
    CHECK(argc==3);const std::filesystem::path dir=argv[1];const std::string out=argv[2];
    {Lv2Process p;CHECK(!p.enable_generic_xrgb_preserve_clear());CHECK(p.enable_rsx_xrgb_clear_probe());CHECK(!p.enable_generic_xrgb_preserve_clear());}
    for(const auto m:modes){mode=m;run(dir/(std::string(m)+".elf"),out,true);}mode="strict-metadata-only";run(dir/"good.elf",out,false);
    std::cout<<"generic XRGB preserve-X clear checks="<<checks<<" cases=13; owned actual guest clear only, no original frame\n";
}
