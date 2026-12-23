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
constexpr std::uint64_t reports=0x60300000,control=0x60100040;
void examine(const std::filesystem::path& path,std::string_view kind,bool enable=true){
    mode=std::string(kind)+(enable?"":" predecessor");
    const auto test_kind=kind=="bad-duration"||kind=="no-query"||kind=="second-sleep"?kind:"valid";
    const bool success=enable&&kind!="bad-duration"&&kind!="no-query";
    std::ifstream in(path/(std::string(test_kind)+".elf"),std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);CHECK(!proc.enable_rsx_xrgb_poll_sleep());CHECK(proc.enable_rsx_xrgb_headless_readback(255));
    CHECK(!proc.enable_rsx_xrgb_poll_sleep());CHECK(proc.enable_gcm_xrgb_wait_flip_enqueue());
    if(enable){CHECK(proc.enable_rsx_xrgb_poll_sleep());CHECK(!proc.enable_rsx_xrgb_poll_sleep());}
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    bool seeded=false;unsigned waits=0;Lv2Result r{};
    for(unsigned j=0;j<6000;++j){
        r=proc.run(p,m,1);
        if(!seeded&&proc.gcm_first_segment()){
            for(unsigned i=0;i<4;++i)m.write(reports+0x10+4*i,4,0x13456789u+i);
            seeded=true;
        }
        if(proc.rsx_xrgb_headless_readback()->pending)CHECK(proc.latch_rsx_xrgb_readback(m));
        if(r.cpu.reason==Stop::timer_wait){
            ++waits;CHECK(success&&waits==1&&r.syscall==141&&r.cpu.retired==1&&p.gpr[3]==200&&proc.wake_us()==200&&proc.clock_us()==0);
            const auto before=p.gpr;const auto pc=p.pc;
            CHECK(!proc.flip_waiting()->done&&proc.flip_waiting()->waiting_queries==1&&!proc.flip_waiting()->completed_queries);
            CHECK(!proc.advance_to(201)&&proc.advance_to(199)&&!proc.advance_to(198));
            CHECK(proc.run(p,m,0).cpu.reason==Stop::timer_wait&&p.gpr==before&&p.pc==pc);
            CHECK(proc.run(p,m,1).cpu.retired==0&&p.gpr==before&&p.pc==pc);
            Memory foreign(1u<<20);Ppu other=p;
            CHECK(proc.run(other,m,0).cpu.reason==Stop::model_limit&&proc.run(p,foreign,0).cpu.reason==Stop::model_limit&&p.gpr==before);
            CHECK(proc.advance_to(200)&&!proc.advance_to(201));
            if(kind=="tampered-label")m.write(reports+0x14,4,0);
            if(kind=="tampered-pc")p.pc+=4;
            if(kind=="tampered-packet"){const auto wait=*proc.gcm_xrgb_wait_flip_ea();m.write(wait+8,4,1);}
            r=proc.run(p,m,0);
            if(kind.starts_with("tampered")){
                CHECK(r.cpu.reason==Stop::model_limit&&!proc.rsx_xrgb_poll_sleep()->completed&&!proc.flip_waiting()->done);
                break;
            }
            auto expected=before;expected[3]=0;
            CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==0&&p.gpr==expected&&p.pc==pc&&!proc.wake_us());
            CHECK(proc.rsx_xrgb_poll_sleep()->requested==1&&proc.rsx_xrgb_poll_sleep()->completed==1&&!proc.rsx_xrgb_poll_sleep()->pending_pc);
            CHECK(!proc.flip_waiting()->done&&!proc.advance_to(201));
            for(unsigned i=0;i<4;++i)CHECK(m.read(reports+0x10+4*i,4)==0x13456789u+i);
            if(kind!="second-sleep")break;
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(seeded&&waits==unsigned(success)&&proc.rsx_fifo_stats().publishes==1);
    CHECK(m.read(control,4)==m.read(control+4,4)&&m.read(control+8,4)==UINT32_MAX&&!proc.flip_waiting()->done);
    if(!success||kind=="second-sleep")CHECK(r.cpu.reason==Stop::model_limit);
}
int main(int argc,char** argv){
    CHECK(argc==2);const std::filesystem::path dir(argv[1]);
    for(std::string_view kind:{"valid","bad-duration","no-query","second-sleep","tampered-label","tampered-pc","tampered-packet"})examine(dir,kind);
    examine(dir,"valid",false);
    std::cout<<"Explicit XRGB poll sleep checks="<<checks<<" cases=8; virtual PPU sleep only, no DONE or physical timing\n";
}
