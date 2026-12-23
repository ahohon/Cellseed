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
    const auto test_kind=kind=="duplicate"||kind=="wrong-context"||kind=="before-capture"||kind=="capacity-real"||kind=="capacity-exact"?kind:"valid";
    std::ifstream in(path/(std::string(test_kind)+".elf"),std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);CHECK(!proc.enable_gcm_xrgb_wait_flip_enqueue());CHECK(proc.enable_rsx_xrgb_headless_readback(255));
    if(enable){CHECK(proc.enable_gcm_xrgb_wait_flip_enqueue());CHECK(!proc.enable_gcm_xrgb_wait_flip_enqueue());}
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    bool seeded=false;unsigned calls=0;Lv2Result r{};
    for(unsigned j=0;j<60000;++j){
        if(const auto* imp=proc.imports().at_trap(p.pc);imp&&imp->gcm_wait_flip()){
            ++calls;
            const auto& g=*proc.gcm_first_segment();
            const auto current=m.read(g.context+8,4);
            const auto actual_put=m.read(control,4);
            if(kind=="capacity")m.write(g.context+8,4,g.io+GcmFirstSegment::first_end-8);
            else if(kind=="foreign-put")m.write(control,4,0x1000);
            else if(kind=="bad-callback")m.write(g.context+12,4,g.callback+4);
            else if(kind=="wrong-context-high")p.gpr[3]+=1ull<<32;
            else if(kind=="modified-flip")m.write(g.io+actual_put-4,4,7);
            const auto at=m.read(g.context+8,4);
            std::array<std::uint64_t,3> suffix{};
            // Exact checked suffix and context, including a refusal near the end.
            for(unsigned i=0;i<3;++i)suffix[i]=m.read(at+4*i,4);
            const auto before=p.gpr;
            const std::array<std::uint64_t,3> controls{m.read(control,4),m.read(control+4,4),m.read(control+8,4)};
            const auto reserved=m.read(reports+0x10,4),label=m.read(reports+0xff0,4),clock=proc.clock_us();
            const auto prior=proc.gcm_xrgb_wait_flip_ea();
            const bool success=enable&&(kind=="valid"||kind=="capacity-exact"||(kind=="duplicate"&&calls==1));
            if(kind=="capacity-real"||kind=="capacity-exact")CHECK(current==g.io+GcmFirstSegment::first_end-(kind=="capacity-real"?8u:12u));
            r=proc.run(p,m,1);
            CHECK(p.gpr==before&&m.read(control,4)==controls[0]&&m.read(control+4,4)==controls[1]&&m.read(control+8,4)==controls[2]);
            CHECK(m.read(reports+0x10,4)==reserved&&reserved==0x13456789u&&m.read(reports+0xff0,4)==label);
            CHECK(!proc.flip_waiting()->done&&proc.clock_us()==clock&&!proc.flip_waiting()->completed_queries);
            CHECK(proc.rsx_fifo_stats().publishes==unsigned(kind!="before-capture"));
            if(success){
                CHECK(r.cpu.reason==Stop::budget&&proc.gcm_xrgb_wait_flip_ea()==current&&m.read(g.context+8,4)==current+12);
                CHECK(m.read(current,4)==0x00080064u&&m.read(current+4,4)==0x10u&&m.read(current+8,4)==0);
                if(kind!="duplicate")break;
            }else{
                CHECK(r.cpu.reason==(enable?Stop::model_limit:Stop::unhandled_import));
                CHECK(m.read(g.context+8,4)==at&&proc.gcm_xrgb_wait_flip_ea()==prior);
                for(unsigned i=0;i<3;++i)CHECK(m.read(at+4*i,4)==suffix[i]);
                break;
            }
        }else r=proc.run(p,m,1);
        if(!seeded&&proc.gcm_first_segment()){
            m.write(reports+0x10,4,0x13456789u);seeded=true;
        }
        if(proc.rsx_xrgb_headless_readback()->pending)CHECK(proc.latch_rsx_xrgb_readback(m));
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(seeded&&calls==(kind=="duplicate"?2u:1u));
}
int main(int argc,char** argv){
    CHECK(argc==2);const std::filesystem::path dir(argv[1]);
    for(std::string_view kind:{"valid","wrong-context","duplicate","before-capture","capacity","capacity-real","capacity-exact","foreign-put","bad-callback","wrong-context-high","modified-flip"})examine(dir,kind);
    examine(dir,"valid",false);
    std::cout<<"Explicit reference wait flip enqueue checks="<<checks<<" cases=12; no guest completion, slot1 write, PUT or time\n";
}
