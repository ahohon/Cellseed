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
constexpr std::uint64_t reports=0x60300000,report_base=reports+0x1400,control=0x60100040;
void examine(const std::filesystem::path& path,std::string_view kind,bool enabled=true){
    mode=path.filename().string()+(enabled?"":" predecessor");
    const bool full=kind.starts_with("full-"),prior=kind=="split-flip";
    const bool success=enabled&&(kind=="valid"||kind=="full-valid"||kind=="id7");
    std::ifstream in(path,std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);CHECK(enabled?proc.enable_rsx_xrgb_headless_readback(255):proc.enable_rsx_xrgb_backend_label_model(255));
    CHECK(!proc.enable_rsx_xrgb_headless_readback(255)&&!proc.headless_flip());
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    const unsigned w=full?1280u:4u,h=full?720u:4u,pitch=full?5120u:64u;
    const auto color=std::uint64_t(Memory::rsx_local_base)+(full?0x0f57afc0u:0x100u);
    const auto depth=std::uint64_t(Memory::rsx_local_base)+(full?0x0ee72f40u:0x300u);
    const unsigned stride=pitch/4,words=stride*h;
    auto seed=[](unsigned i){return ((i*73+17)&255)<<24|0x00112233u;};
    bool seeded=false;Lv2Result r{};
    CHECK(!proc.latch_rsx_xrgb_readback(m));
    for(unsigned j=0;j<6000;++j){
        r=proc.run(p,m,1);
        if(!seeded&&proc.gcm_first_segment()){
            for(unsigned i=0;i<words;++i){m.write(color+4*i,4,seed(i));m.write(depth+4*i,4,0x55667788);}
            m.write(reports+255*16,4,0x76543210);seeded=true;
        }
        if(enabled&&proc.rsx_xrgb_headless_readback()->pending)break;
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(seeded&&proc.flip_waiting()&&proc.flip_waiting()->status_known&&!proc.flip_waiting()->done);
    const bool committed=success||prior;
    CHECK(proc.rsx_fifo_stats().publishes==unsigned(committed));
    for(unsigned i=0;i<words;++i){const bool clear=committed&&i%stride<w;
        CHECK(m.read(color+4*i,4)==(clear?(seed(i)&0xff000000u)|0x00fe0100u:seed(i)));
        CHECK(m.read(depth+4*i,4)==(clear?0xffffff00u:0x55667788u));}
    const auto& model=proc.rsx_xrgb_headless_readback();CHECK(bool(model)==enabled);
    if(!success){
        CHECK(r.cpu.reason==Stop::model_limit&&proc.rsx_state_reject()&&proc.rsx_state_reject()->method==0xfeac);
        CHECK(!model||(!model->pending&&!model->captured&&model->rgb_pixels.empty()));CHECK(!proc.latch_rsx_xrgb_readback(m));
        CHECK(m.read(control,4)>m.read(control+4,4)&&m.read(control+8,4)==UINT32_MAX);
        CHECK(bool(proc.rsx_xrgb_backend_label_model()->committed_release)==prior);
        return;
    }
    CHECK(model->pending&&!model->captured&&model->rgb_pixels.empty());
    const auto frame=*model->pending;
    CHECK(frame.selected.id==(kind=="id7"?7u:0u)&&frame.selected.descriptor.width==w&&frame.selected.descriptor.height==h&&frame.selected.descriptor.pitch==pitch);
    CHECK(frame.raw_x_uncalibrated&&frame.logical_timing_only&&frame.begin_tick==1&&frame.end_tick==3&&frame.backend_index==255);
    CHECK(frame.guest_get==frame.guest_put&&frame.guest_get==frame.flip_io+8&&frame.guest_ref==UINT32_MAX);
    CHECK(m.read(control,4)==frame.guest_put&&m.read(control+4,4)==frame.guest_get);
    Memory foreign(1u<<20);CHECK(!proc.latch_rsx_xrgb_readback(foreign));
    for(const auto addr:{color,depth,reports+255*16,report_base,control+4}){
        const auto v=m.read(addr,4);m.write(addr,4,v^1u);
        CHECK(!proc.latch_rsx_xrgb_readback(m)&&model->pending&&!model->captured&&model->rgb_pixels.empty());m.write(addr,4,v);
    }
    const auto before_clock=proc.clock_us();
    CHECK(proc.latch_rsx_xrgb_readback(m)&&!model->pending&&model->captured&&model->rgb_pixels.size()==w*h*3);
    for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x)for(unsigned c=0;c<3;++c){
        const auto v=model->rgb_pixels[(y*w+x)*3+c];CHECK(v==m.read(color+y*pitch+4*x+1+c,1));
        CHECK((v==std::array<unsigned,3>{0xfe,1,0}[c]));
    }
    CHECK(!proc.flip_waiting()->done&&!proc.latch_rsx_xrgb_readback(m)&&proc.clock_us()==before_clock);
    CHECK(m.read(control,4)==frame.guest_put&&m.read(control+4,4)==frame.guest_get&&m.read(control+8,4)==UINT32_MAX);
}
int main(int argc,char** argv){
    CHECK(argc==2);const std::filesystem::path dir(argv[1]);
    {Lv2Process p;CHECK(!p.enable_rsx_xrgb_headless_readback(1)&&!p.rsx_xrgb_headless_readback());}
    for(std::string_view kind:{"valid","full-valid","id7","wrong-offset","wrong-size","wrong-pitch","manual-flip","late-nop","split-flip"})
        examine(dir/(std::string(kind)+".elf"),kind);
    examine(dir/"valid.elf","valid",false);
    std::cout<<"Explicit XRGB headless readback checks="<<checks<<" cases=10; owned model, real backing RGB; no guest completion or physical timing\n";
}
