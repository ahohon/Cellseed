#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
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
constexpr std::uint64_t reports=0x60300000,control=0x60100040;
void examine(const std::filesystem::path& path,std::string_view kind,bool enable=true){
    mode=std::string(kind)+(enable?"":" predecessor");
    std::ifstream in(path/"valid.elf",std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);CHECK(!proc.enable_rsx_xrgb_completion_model());CHECK(proc.enable_rsx_xrgb_headless_readback(255));
    CHECK(proc.enable_gcm_xrgb_wait_flip_enqueue());CHECK(proc.enable_rsx_xrgb_poll_sleep());
    if(enable){CHECK(proc.enable_rsx_xrgb_completion_model());CHECK(!proc.enable_rsx_xrgb_completion_model());}
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    CHECK(!proc.schedule_rsx_xrgb_completion(p,m,0,0x10dc,137)&&!proc.deliver_rsx_xrgb_completion(p,m));
    bool seeded=false;unsigned waits=0;Lv2Result r{};
    for(unsigned j=0;j<6000;++j){
        r=proc.run(p,m,1);
        if(!seeded&&proc.gcm_first_segment()){
            for(unsigned i=0;i<4;++i)m.write(reports+0x10+4*i,4,0x13456789u+i);
            seeded=true;
        }
        if(proc.rsx_xrgb_headless_readback()->pending)CHECK(proc.latch_rsx_xrgb_readback(m));
        if(r.cpu.reason==Stop::timer_wait){
            ++waits;CHECK(waits==1&&proc.wake_us()==200&&proc.clock_us()==0&&proc.flip_waiting()->waiting_queries==1&&!proc.flip_waiting()->done);
            const auto& f=*proc.rsx_xrgb_headless_readback()->captured;
            const auto before=p.gpr;const auto pc=p.pc;
            const auto due=kind=="alternate"?101u:137u;
            const auto& model=proc.rsx_xrgb_completion_model();
            CHECK(!proc.schedule_rsx_xrgb_completion(p,m,f.selected.id^1u,f.flip_io,due)&&!proc.schedule_rsx_xrgb_completion(p,m,f.selected.id,f.flip_io+4,due));
            CHECK(!proc.schedule_rsx_xrgb_completion(p,m,f.selected.id,f.flip_io,0)&&!proc.schedule_rsx_xrgb_completion(p,m,f.selected.id,f.flip_io,201));
            Memory foreign(1u<<20);Ppu other=p;
            CHECK(!proc.schedule_rsx_xrgb_completion(other,m,f.selected.id,f.flip_io,due)&&!proc.schedule_rsx_xrgb_completion(p,foreign,f.selected.id,f.flip_io,due));
            const auto label=m.read(reports+0xff0,4);
            if(!enable){CHECK(!proc.schedule_rsx_xrgb_completion(p,m,f.selected.id,f.flip_io,due)&&!proc.deliver_rsx_xrgb_completion(p,m));CHECK(proc.advance_to(200)&&proc.run(p,m,0).cpu.reason==Stop::budget&&!proc.flip_waiting()->done);break;}
            CHECK(proc.schedule_rsx_xrgb_completion(p,m,f.selected.id,f.flip_io,due)&&model->pending&&!model->completed);
            CHECK(!proc.schedule_rsx_xrgb_completion(p,m,f.selected.id,f.flip_io,due)&&!proc.deliver_rsx_xrgb_completion(p,m));
            CHECK(proc.advance_to(due-1)&&!proc.advance_to(due+1)&&!proc.deliver_rsx_xrgb_completion(p,m));
            CHECK(proc.advance_to(due)&&!proc.deliver_rsx_xrgb_completion(other,m)&&!proc.deliver_rsx_xrgb_completion(p,foreign));
            const auto color=std::uint64_t(Memory::rsx_local_base)+f.selected.descriptor.offset;
            const auto depth=std::uint64_t(Memory::rsx_local_base)+proc.rsx_xrgb_preserve_storage_model()->committed_clear->depth_offset;
            const auto wait=*proc.gcm_xrgb_wait_flip_ea();
            for(auto addr:{color,depth,reports+0x14,reports+0x1400,reports+0xff0,control+4,std::uint64_t(wait)+8,std::uint64_t(proc.gcm_first_segment()->io)+f.flip_io+4,std::uint64_t(proc.gcm_first_segment()->context)+12}){
                const auto old=m.read(addr,4);m.write(addr,4,old^1u);
                CHECK(!proc.deliver_rsx_xrgb_completion(p,m)&&model->pending&&!model->completed&&!proc.flip_waiting()->done);
                CHECK(m.read(reports+0x10,4)==0x13456789u);
                m.write(addr,4,old);
            }
            CHECK(proc.deliver_rsx_xrgb_completion(p,m)&&model->completed&&!model->pending&&proc.flip_waiting()->done);
            CHECK(model->completed->due==due&&model->completed->raw_x_uncalibrated&&model->completed->logical_timing_only);
            CHECK(!proc.deliver_rsx_xrgb_completion(p,m)&&!proc.schedule_rsx_xrgb_completion(p,m,f.selected.id,f.flip_io,due+1));
            CHECK(p.gpr==before&&p.pc==pc&&proc.wake_us()==200&&proc.clock_us()==due);
            for(unsigned i=0;i<4;++i)CHECK(!m.read(reports+0x10+4*i,4));
            CHECK(m.read(reports+0xff0,4)==label&&m.read(control,4)==f.guest_put&&m.read(control+4,4)==f.guest_get&&m.read(control+8,4)==f.guest_ref);
            CHECK(proc.advance_to(199)&&proc.run(p,m,0).cpu.reason==Stop::timer_wait&&p.gpr==before);
            CHECK(proc.advance_to(200)&&proc.run(p,m,0).cpu.reason==Stop::budget&&p.gpr[3]==0&&proc.flip_waiting()->done);
        }
        if(r.cpu.reason!=Stop::budget&&r.cpu.reason!=Stop::timer_wait)break;
    }
    CHECK(seeded&&waits==1&&proc.rsx_fifo_stats().publishes==1);
    if(enable){CHECK(r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&proc.flip_waiting()->completed_queries==1&&proc.flip_waiting()->waiting_queries==2&&!proc.flip_waiting()->done);
        CHECK(proc.rsx_xrgb_completion_model()->completed&&proc.flip_waiting()->resets==2);}
}
int main(int argc,char** argv){
    CHECK(argc==2);const std::filesystem::path dir(argv[1]);
    examine(dir,"valid");examine(dir,"alternate");examine(dir,"valid",false);
    std::cout<<"Explicit XRGB completion event checks="<<checks<<" cases=3; two caller-chosen virtual times, no physical vblank/IRQ/present\n";
}
