#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <array>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
using namespace cellseed;
using U=std::uint64_t;
namespace {
unsigned checks=0;
void check(bool v,const char* why){++checks;if(!v)throw std::runtime_error(why);}
std::vector<U> snapshot(const Memory& m,const Lv2Process& proc){
    std::vector<U> out;
    if(const auto& g=proc.gcm_first_segment()){
        for(const auto offset:{0u,0x10000u,0x77fffcu,0x780000u,0xb3fffcu,0x0f8ffffcu})
            out.push_back(m.read(Memory::rsx_local_base+offset,4));
        for(unsigned i=0;i<4;++i)out.push_back(m.read(g->context+4*i,4));
        for(unsigned i=0;i<3;++i)out.push_back(m.read(0x60100040+4*i,4));
        const auto cur=m.read(g->context+8,4);
        for(unsigned i=0;i<4;++i)out.push_back(m.read(cur+4*i,4));
    }
    for(U offset:{0x23080u,0x23084u,0x23088u,0x2308cu,0x230a0u})
        out.push_back(m.read(offset,4));
    const auto quota=m.user_memory_size();out.push_back(quota.total);out.push_back(quota.available);
    out.push_back(proc.rsx_fifo_stats().publishes);return out;
}
void run(const char* path,unsigned mode,bool enabled){
    std::ifstream in(path,std::ios::binary);check(bool(in),"fixture input");
    std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});check(bool(e),"fixture ELF");
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);check(enabled?proc.enable_gcm_flip_handler():proc.enable_gcm_depth_tile_metadata(),"debug profile");
    check(proc.imports().bind(b,m,true).empty()&&m.map_main_stack(),"bind/stack");p.gpr[1]=Memory::initial_sp;
    unsigned hits=0;Lv2Result r{};
    const U toc=mode==10?0x2f0a0:mode==11?0x20480:0x2b0a0;
    GcmFlipHandlerState expected{};expected.initial_toc=toc;
    constexpr std::array<U,5> ptrs{0x23080,0x23088,0,0,0x23080};
    for(unsigned steps=0;steps<2000;++steps){
        const auto* imp=proc.imports().at_trap(p.pc);
        if(imp&&imp->gcm_flip_handler()){
            const auto before=snapshot(m,proc);const auto regs=p.gpr;
            const auto state=proc.gcm_flip_handler();
            const auto debug=proc.gcm_debug_output();
            r=proc.run(p,m,1);++hits;
            check(snapshot(m,proc)==before&&p.gpr==regs,"void handler call changes guest memory or registers");
            check(debug->requests==proc.gcm_debug_output()->requests&&debug->wire_level==proc.gcm_debug_output()->wire_level,"debug state unchanged");
            if(!enabled){
                check(r.cpu.reason==Stop::unhandled_import&&!proc.gcm_flip_handler(),"old profile gate");return;
            }
            if(mode==1 || mode>=10 || (mode>=2&&hits==2)){
                const auto reason=(mode==2||mode==3)?Stop::memory:Stop::model_limit;
                check(r.cpu.reason==reason&&proc.gcm_flip_handler()==state,"invalid/profile handler atomic");
                const U wanted=mode==1||mode>=10?0x23080:mode==2?0x23089:mode==3?0x40000000:mode==4?0x100003088ull:0x23088;
                check(regs[3]==wanted&&state->initial_toc==toc,"invalid exact argument");
                if(mode==1||mode>=10)check(!state->handler&&state->registrations==0,"no state admitted");
                else check(state->handler==GcmFlipHandlerRegistration{0x23080,0x18480,0x2b0a0}&&state->registrations==1,"prior valid snapshot retained");
                if(mode>=5&&mode<=9){
                    const U entry=mode==5?0x23080:mode==6?0x18491:mode==7?0x1ff0010:0x18490;
                    const U bad_toc=mode==8?0x2b0a4:mode==9?0x2b0a1:0x2b0a0;
                    check(m.read(0x23088,4)==entry&&m.read(0x2308c,4)==bad_toc,"actual invalid guest descriptor words");
                }
                if(mode>=10)check(m.read(0x23080,4)==0x18480&&m.read(0x23084,4)==toc,"actual bad TOC anchor descriptor");

                return;
            }
            const auto wanted=ptrs.at(hits-1);
            check(regs[3]==wanted,"actual register/null pointer sequence");
            if(wanted){
                expected.handler=GcmFlipHandlerRegistration{static_cast<std::uint32_t>(wanted),wanted==0x23080?0x18480u:0x18490u,static_cast<std::uint32_t>(toc)};
                ++expected.registrations;
            }else{expected.handler.reset();++expected.unregistrations;}
            check(r.cpu.reason==Stop::budget&&proc.gcm_flip_handler()==expected,"exact descriptor registration and void state");
        }else r=proc.run(p,m,1);
        if(r.cpu.reason!=Stop::budget)break;
    }
    check(mode==0&&hits==5&&r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&
        expected.registrations==3&&expected.unregistrations==2,"guest normal completion, no callback invoked");

}
}
int main(int argc,char** argv){
    try{
        check(argc==13,"expected twelve fixtures");
        check(PrxImport{"cellGcmSys",0xa41ef7e8,0}.gcm_flip_handler()&&
              !PrxImport{"other",0xa41ef7e8,0}.gcm_flip_handler()&&
              !PrxImport{"cellGcmSys",0xa41ef7e9,0}.gcm_flip_handler(),"library-qualified import");
        const auto never_render=[](const RsxPointDraw&,std::span<std::uint8_t>,std::span<std::uint8_t>) noexcept {return false;};
        Lv2Process depth;
        check(depth.enable_gcm_flip_handler()&&!depth.enable_rsx_raster_state()&&
              !depth.enable_rsx_surface_state()&&!depth.enable_rsx_point_bridge(never_render)&&
              !depth.enable_headless_point_flip(never_render)&&!depth.enable_rsx_draw_prefix(never_render,never_render)&&
              !depth.rsx_raster_state()&&!depth.headless_flip()&&!depth.rsx_draw_prefix()&&depth.gcm_tile_info().has_value(),"depth profile excludes raster and every renderer route");
        Lv2Process raster;
        check(raster.enable_rsx_point_bridge(never_render)&&!raster.enable_gcm_flip_handler()&&
              raster.rsx_raster_state().has_value()&&!raster.gcm_tile_info(),"reverse raster gate atomic");
        for(unsigned i=0;i<12;++i)run(argv[i+1],i,true);
        run(argv[1],0,false);
        std::cout<<"GCM flip handler: exact void registration/replace/null/unregister, executable descriptor and biased TOC, atomic invalid, raster exclusion: "<<checks<<" checks PASS\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
