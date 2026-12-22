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
    Lv2Process proc(e.tls);check(enabled?proc.enable_gcm_bind_tile():proc.enable_gcm_tile_info(),"debug profile");
    check(proc.imports().bind(b,m,true).empty()&&m.map_main_stack(),"bind/stack");p.gpr[1]=Memory::initial_sp;
    unsigned tiles=0,binds=0;Lv2Result r{};
    constexpr std::array<std::array<U,8>,3> args{{
        {0,0,0,0x780000,0x1400,0,0,0},
        {14,0,0x10000,0x10000,0x200,0,2047,3},
        {0,0,0x10000,0x20000,0x200,0,7,2}
    }};
    constexpr std::array<U,5> bind_args{0,0,14,15,255};
    GcmTileInfoState expected{};
    for(unsigned steps=0;steps<2000;++steps){
        const auto* imp=proc.imports().at_trap(p.pc);
        if(imp&&(imp->gcm_tile_info()||imp->gcm_bind_tile())){
            const auto before=snapshot(m,proc);auto regs=p.gpr;
            const auto state=proc.gcm_tile_info();
            const auto debug=proc.gcm_debug_output();
            r=proc.run(p,m,1);
            check(snapshot(m,proc)==before,"tile/bind call changes guest memory or FIFO");
            check(debug->requests==proc.gcm_debug_output()->requests&&debug->wire_level==proc.gcm_debug_output()->wire_level,"debug state unchanged");
            if(imp->gcm_tile_info()){
                const auto& a=args.at(tiles++);
                for(unsigned i=0;i<8;++i)check(regs[i+3]==a[i],"guest argument exact");
                expected.slots[a[0]]=GcmTileDescriptor{0,0,static_cast<std::uint8_t>(a[7]),static_cast<std::uint16_t>(a[6]),
                    static_cast<std::uint32_t>(a[2]),static_cast<std::uint32_t>(a[3]),static_cast<std::uint32_t>(a[4])};
                ++expected.requests;regs[3]=0;
            }else{
                ++binds;
                if(!enabled){
                    check(r.cpu.reason==Stop::unhandled_import&&p.gpr==regs&&proc.gcm_tile_info()==state,"old tile-info gate atomic");return;
                }
                if(mode==1 || mode==3 || (mode>=2&&binds==2)){
                    check(r.cpu.reason==Stop::model_limit&&p.gpr==regs&&proc.gcm_tile_info()==state,"preinit/wide/unset atomic");
                    check(mode==1?(!proc.gcm_first_segment()&&regs[3]==0):mode==3?
                        (proc.gcm_first_segment()&&regs[3]==0&&state->requests==0):
                        (state->requests==1&&state->bind_requests==1&&state->bound[0]&&regs[3]==(mode==2?256:1)),
                        "invalid actual argument and retained prior bound metadata");
                    return;
                }
                const auto wanted=mode==0?bind_args.at(binds-1):0;
                check(regs[3]==wanted,"actual bind arg");
                if(wanted<15){expected.bound[wanted]=true;++expected.bind_requests;regs[3]=0;}
                else regs[3]=0xffffffff80210003ull;
            }
            check(r.cpu.reason==Stop::budget&&p.gpr==regs&&proc.gcm_tile_info()==expected,"exact result and descriptor/bound state");
        }else r=proc.run(p,m,1);
        if(r.cpu.reason!=Stop::budget)break;
    }
    check(mode==0&&tiles==3&&binds==5&&r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&
        expected.requests==3&&expected.bind_requests==3&&expected.bound[0]&&expected.bound[14],"guest completion");

}
}
int main(int argc,char** argv){
    try{
        check(argc==6,"expected five fixtures");
        check(PrxImport{"cellGcmSys",0x4524cccd,0}.gcm_bind_tile()&&
              !PrxImport{"other",0x4524cccd,0}.gcm_bind_tile()&&
              !PrxImport{"cellGcmSys",0x4524ccce,0}.gcm_bind_tile(),"library-qualified import");
        for(unsigned i=0;i<5;++i)run(argv[i+1],i,true);
        run(argv[1],0,false);
        std::cout<<"GCM bind tile: exact binding/repeat/slot14 overlap metadata and bound descriptor replace; invalid value/width/preinit/unset/old gate atomic: "<<checks<<" checks PASS\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
