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
    const auto test_kind=kind=="uncommitted"||kind=="bad-index"||kind=="repeat-reversed"?kind:"valid";
    const bool success=enable&&(kind=="valid"||kind=="repeat-reversed");
    const bool repeated=kind=="repeat-reversed";
    std::ifstream in(path/(std::string(test_kind)+".elf"),std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);CHECK(!proc.enable_rsx_xrgb_logical_timestamp_reads());CHECK(proc.enable_rsx_xrgb_headless_readback(255));
    CHECK(proc.enable_gcm_xrgb_wait_flip_enqueue());CHECK(proc.enable_rsx_xrgb_poll_sleep());CHECK(proc.enable_rsx_xrgb_completion_model());
    if(enable){CHECK(proc.enable_rsx_xrgb_logical_timestamp_reads());CHECK(!proc.enable_rsx_xrgb_logical_timestamp_reads());}
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    bool seeded=false;unsigned calls=0;Lv2Result r{};
    for(unsigned j=0;j<6000;++j){
        if(const auto* imp=proc.imports().at_trap(p.pc);imp&&imp->gcm_timestamp()){
            ++calls;
            if(kind=="high-index")p.gpr[3]=0x100000000ull;
            if(kind=="out-of-bounds")p.gpr[3]=2048;
            if(kind=="stale-report")m.write(reports+0x1400,8,2);
            if(kind=="stale-padding")m.write(reports+0x140c,4,1);
            const auto before=p.gpr;const auto controls=std::array<std::uint64_t,3>{m.read(control,4),m.read(control+4,4),m.read(control+8,4)};
            const auto a=m.read(reports+0x1400,8),z=m.read(reports+0x1410,8),pad=m.read(reports+0x1408,8),clock=proc.clock_us();
            auto expected=before;
            r=proc.run(p,m,1);
            CHECK(m.read(reports+0x1400,8)==a&&m.read(reports+0x1410,8)==z&&m.read(reports+0x1408,8)==pad&&proc.clock_us()==clock);
            CHECK(m.read(control,4)==controls[0]&&m.read(control+4,4)==controls[1]&&m.read(control+8,4)==controls[2]);
            if(success){
                const unsigned index=repeated?(calls%2?1u:0u):calls-1;
                CHECK(before[3]==index);
                expected[3]=index?3u:1u;
                CHECK(r.cpu.reason==Stop::budget&&p.gpr==expected&&proc.rsx_xrgb_logical_timestamp_reads()->logical_timing_only);
                CHECK(proc.rsx_xrgb_logical_timestamp_reads()->counts[index]==(repeated?(calls+1)/2u:1u));
            }else{
                CHECK(r.cpu.reason==(enable?Stop::model_limit:Stop::unhandled_import)&&p.gpr==expected);
                if(enable)CHECK(!proc.rsx_xrgb_logical_timestamp_reads()->counts[0]&&!proc.rsx_xrgb_logical_timestamp_reads()->counts[1]);
                break;
            }
        }else r=proc.run(p,m,1);
        if(!seeded&&proc.gcm_first_segment())seeded=true;
        if(proc.rsx_xrgb_headless_readback()->pending)CHECK(proc.latch_rsx_xrgb_readback(m));
        if(r.cpu.reason==Stop::timer_wait){
            const auto& f=*proc.rsx_xrgb_headless_readback()->captured;
            CHECK(proc.schedule_rsx_xrgb_completion(p,m,f.selected.id,f.flip_io,137)&&proc.advance_to(137)&&proc.deliver_rsx_xrgb_completion(p,m));
            CHECK(proc.advance_to(200));r=proc.run(p,m,0);CHECK(r.cpu.reason==Stop::budget);
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(seeded&&calls==(success?(repeated?4u:2u):1u));
    if(success){CHECK(r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&proc.flip_waiting()->completed_queries==1&&!proc.flip_waiting()->done);
        CHECK(proc.rsx_xrgb_logical_timestamp_reads()->counts[0]==(repeated?2u:1u)&&proc.rsx_xrgb_logical_timestamp_reads()->counts[1]==(repeated?2u:1u));}
}
int main(int argc,char** argv){
    CHECK(argc==2);const std::filesystem::path dir(argv[1]);
    for(std::string_view kind:{"valid","uncommitted","bad-index","out-of-bounds","high-index","stale-report","stale-padding","repeat-reversed"})examine(dir,kind);
    examine(dir,"valid",false);
    std::cout<<"Explicit logical report timestamp getter checks="<<checks<<" cases=9; committed BE64 read only, model ordinals not physical nanos\n";
}
