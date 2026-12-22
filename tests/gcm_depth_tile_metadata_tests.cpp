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
    const auto quota=m.user_memory_size();out.push_back(quota.total);out.push_back(quota.available);
    out.push_back(proc.rsx_fifo_stats().publishes);return out;
}
void run(const char* path,unsigned mode,bool enabled){
    std::ifstream in(path,std::ios::binary);check(bool(in),"fixture input");
    std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});check(bool(e),"fixture ELF");
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);check(enabled?proc.enable_gcm_depth_tile_metadata():proc.enable_gcm_bind_tile(),"debug profile");
    check(proc.imports().bind(b,m,true).empty()&&m.map_main_stack(),"bind/stack");p.gpr[1]=Memory::initial_sp;
    unsigned tiles=0,binds=0;Lv2Result r{};
    constexpr std::array<std::array<U,8>,5> args{{
        {0,0,0,0x780000,0x1400,0,0,0},
        {1,0,0x780000,0x3c0000,0x1400,9,0,3},
        {1,0,0x780000,0x20000,0x200,9,2047,3},
        {1,0,0x780000,0x10000,0x200,6,0,0},
        {1,0,0x780000,0x10000,0x200,13,0,0}
    }};
    constexpr std::array<U,3> bind_args{0,1,1};
    GcmTileInfoState expected{};
    for(unsigned steps=0;steps<2000;++steps){
        const auto* imp=proc.imports().at_trap(p.pc);
        if(imp&&(imp->gcm_tile_info()||imp->gcm_bind_tile())){
            const auto before=snapshot(m,proc);auto regs=p.gpr;
            const auto state=proc.gcm_tile_info();
            const auto debug=proc.gcm_debug_output();
            r=proc.run(p,m,1);
            check(snapshot(m,proc)==before,"tile call changes guest memory or FIFO");
            check(debug->requests==proc.gcm_debug_output()->requests&&debug->wire_level==proc.gcm_debug_output()->wire_level,"debug state unchanged");
            if(imp->gcm_tile_info()){
                ++tiles;
                if((!enabled||mode!=0)&&tiles==2){
                    check(r.cpu.reason==Stop::model_limit&&p.gpr==regs&&proc.gcm_tile_info()==state&&state->bound[0]&&
                        !state->slots[1]&&state->requests==1&&state->bind_requests==1,"unsupported comp/profile atomic");
                    const auto comp=mode?std::array<U,8>{7,8,10,11,12,9,9,265}.at(mode-1):9;
                    const std::array<U,8> bad{1,mode==6?1u:0u,mode==7?0x0f900000u:0x780000u,0x3c0000,0x1400,comp,0,3};
                    for(unsigned i=0;i<8;++i)check(regs[i+3]==bad[i],"unsupported actual argument exact");
                    return;
                }
                const auto& a=args.at(tiles-1);
                for(unsigned i=0;i<8;++i)check(regs[i+3]==a[i],"guest argument exact");
                if(tiles<=3){
                    expected.slots[a[0]]=GcmTileDescriptor{0,static_cast<std::uint8_t>(a[5]),static_cast<std::uint8_t>(a[7]),
                        static_cast<std::uint16_t>(a[6]),static_cast<std::uint32_t>(a[2]),static_cast<std::uint32_t>(a[3]),static_cast<std::uint32_t>(a[4])};
                    ++expected.requests;regs[3]=0;
                }else regs[3]=0xffffffff80210002ull;
            }else{
                const auto wanted=bind_args.at(binds++);
                check(regs[3]==wanted,"actual bind arg");
                expected.bound[wanted]=true;++expected.bind_requests;regs[3]=0;
            }
            check(r.cpu.reason==Stop::budget&&p.gpr==regs&&proc.gcm_tile_info()==expected,"exact result and descriptor/bound state");
        }else r=proc.run(p,m,1);
        if(r.cpu.reason!=Stop::budget)break;
    }
    check(mode==0&&tiles==5&&binds==3&&r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&
        expected.requests==3&&expected.bind_requests==3&&expected.bound[0]&&expected.bound[1],"guest completion");

}
}
int main(int argc,char** argv){
    try{
        check(argc==10,"expected nine fixtures");
        check(PrxImport{"cellGcmSys",0x4524cccd,0}.gcm_bind_tile()&&
              !PrxImport{"other",0x4524cccd,0}.gcm_bind_tile()&&
              !PrxImport{"cellGcmSys",0x4524ccce,0}.gcm_bind_tile(),"library-qualified import");
        const auto never_render=[](const RsxPointDraw&,std::span<std::uint8_t>,std::span<std::uint8_t>) noexcept {return false;};
        Lv2Process depth;
        check(depth.enable_gcm_depth_tile_metadata()&&!depth.enable_rsx_raster_state()&&
              !depth.enable_rsx_surface_state()&&!depth.enable_rsx_point_bridge(never_render)&&
              !depth.enable_headless_point_flip(never_render)&&!depth.enable_rsx_draw_prefix(never_render,never_render)&&
              !depth.rsx_raster_state()&&!depth.headless_flip()&&!depth.rsx_draw_prefix()&&depth.gcm_tile_info().has_value(),"depth profile excludes raster and every renderer route");
        Lv2Process raster;
        check(raster.enable_rsx_point_bridge(never_render)&&!raster.enable_gcm_depth_tile_metadata()&&
              raster.rsx_raster_state().has_value()&&!raster.gcm_tile_info(),"reverse raster gate atomic");
        for(unsigned i=0;i<9;++i)run(argv[i+1],i,true);
        run(argv[1],0,false);
        std::cout<<"GCM depth comp9 metadata, exact record and bind/replace, other modes/width/main/range/old gate atomic, exclusive raster gate: "<<checks<<" checks PASS\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
