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
    Lv2Process proc(e.tls);check(enabled?proc.enable_gcm_tile_info():proc.enable_gcm_tiled_pitch(),"debug profile");
    check(proc.imports().bind(b,m,true).empty()&&m.map_main_stack(),"bind/stack");p.gpr[1]=Memory::initial_sp;
    unsigned hits=0;Lv2Result r{};
    constexpr std::array<std::array<U,8>,14> args{{
        {0,0,0,0x780000,0x1400,0,0,0},{14,0,0x780000,0x3c0000,0x1400,0,2047,3},
        {0,0,0x10000,0x20000,0x200,0,7,2},{15,0,0,0x10000,0x200,0,0,0},
        {0,0,0,0x10000,0x200,0,2048,0},{0,0,0,0x10000,0x200,0,0,4},
        {0,0,1,0x10000,0x200,0,0,0},{0,0,0,0x10001,0x200,0,0,0},
        {0,0,0,0x10000,0x201,0,0,0},{0,2,0,0x10000,0x200,0,0,0},
        {0,0,0,0x10000,0x200,6,0,0},{0,0,0,0x10000,0x200,13,0,0},
        {15,2,1,0x10001,0x201,13,2048,4},{0,2,1,0x10000,0x200,13,0,0}
    }};
    constexpr std::array<U,14> result{0,0,0,0xffffffff80210003,0xffffffff80210003,0xffffffff80210003,
        0xffffffff80210004,0xffffffff80210004,0xffffffff80210004,0xffffffff80210002,
        0xffffffff80210002,0xffffffff80210002,0xffffffff80210003,0xffffffff80210004};
    GcmTileInfoState expected{};
    for(unsigned steps=0;steps<2000;++steps){
        const auto* imp=proc.imports().at_trap(p.pc);
        if(imp&&imp->gcm_tile_info()){
            const auto before=snapshot(m,proc);auto regs=p.gpr;
            const auto state=proc.gcm_tile_info();
            const auto debug=proc.gcm_debug_output();
            r=proc.run(p,m,1);++hits;
            check(snapshot(m,proc)==before,"tile call changes guest memory or FIFO");
            check(debug->requests==proc.gcm_debug_output()->requests&&debug->wire_level==proc.gcm_debug_output()->wire_level,"debug state unchanged");
            if(!enabled){
                check(r.cpu.reason==Stop::unhandled_import&&p.gpr==regs&&!proc.gcm_tile_info(),"old gate atomic");return;
            }
            if(mode==1 || (mode>=2&&hits==2)){
                check(r.cpu.reason==Stop::model_limit&&p.gpr==regs&&proc.gcm_tile_info()==state,"preinit/unsupported semantics atomic");
                check(mode==1?!proc.gcm_first_segment():state->requests==1,"prior record retained");
                if(mode>=2){
                    constexpr std::array<std::array<U,8>,15> invalid{{
                        {256,0,0,0x10000,0x200,0,0,0},{0,1,0,0x10000,0x200,0,0,0},
                        {0,0,0,0x10000,0x200,7,0,0},{0,0,0,0,0x200,0,0,0},
                        {0,0,0,0x10000,0,0,0,0},{0,0,0,0x10000,0x100,0,0,0},
                        {0,0,0x0f900000,0x10000,0x200,0,0,0},
                        {0,256,0,0x10000,0x200,0,0,0},{0,0,0x100000000ull,0x10000,0x200,0,0,0},
                        {0,0,0,0x100000000ull,0x200,0,0,0},{0,0,0,0x10000,0x100000000ull,0,0,0},
                        {0,0,0,0x10000,0x200,256,0,0},{0,0,0,0x10000,0x200,0,65536,0},
                        {0,0,0,0x10000,0x200,0,0,256},{0,0,0xffff0000,0x10000,0x200,0,0,0}
                    }};
                    for(unsigned i=0;i<8;++i)check(regs[i+3]==invalid.at(mode-2)[i],"invalid exact argument");
                }

                return;
            }
            const auto& a=args.at(hits-1);
            for(unsigned i=0;i<8;++i){if(regs[i+3]!=a[i])std::cerr<<"mode="<<mode<<" hits="<<hits<<" arg"<<i<<" actual="<<std::hex<<regs[i+3]<<" expect="<<a[i]<<"\n";check(regs[i+3]==a[i],"guest argument exact");}
            if(hits<=3){
                const auto index=a[0];
                expected.slots[index]=GcmTileDescriptor{0,0,static_cast<std::uint8_t>(a[7]),static_cast<std::uint16_t>(a[6]),
                    static_cast<std::uint32_t>(a[2]),static_cast<std::uint32_t>(a[3]),static_cast<std::uint32_t>(a[4])};
                ++expected.requests;
            }
            regs[3]=result.at(hits-1);
            check(r.cpu.reason==Stop::budget&&p.gpr==regs&&proc.gcm_tile_info()==expected,"exact result and descriptor state");
        }else r=proc.run(p,m,1);
        if(r.cpu.reason!=Stop::budget)break;
    }
    check(mode==0&&hits==14&&r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&expected.requests==3,"guest completion");

}
}
int main(int argc,char** argv){
    try{
        check(argc==18,"expected seventeen fixtures");
        check(PrxImport{"cellGcmSys",0xbd100dbc,0}.gcm_tile_info()&&
              !PrxImport{"other",0xbd100dbc,0}.gcm_tile_info()&&
              !PrxImport{"cellGcmSys",0xbd100dbd,0}.gcm_tile_info(),"library-qualified import");
        for(unsigned i=0;i<17;++i)run(argv[i+1],i,true);
        run(argv[1],0,false);
        std::cout<<"GCM tile info ABI 8 args, record replace and slot14, primary invalid value/alignment/enum priority; unsupported/old gate atomic: "<<checks<<" checks PASS\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
