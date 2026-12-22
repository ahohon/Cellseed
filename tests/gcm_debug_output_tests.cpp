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
    Lv2Process proc(e.tls);check(enabled?proc.enable_gcm_debug_output():proc.enable_flip_append(),"debug profile");
    check(proc.imports().bind(b,m,true).empty()&&m.map_main_stack(),"bind/stack");p.gpr[1]=Memory::initial_sp;
    unsigned hits=0;Lv2Result r{};
    for(unsigned steps=0;steps<1000;++steps){
        const auto* imp=proc.imports().at_trap(p.pc);
        if(imp&&imp->gcm_debug_output()){
            const auto arg=p.gpr[3];const auto mem_before=snapshot(m,proc);const auto regs=p.gpr;
            const auto state=proc.gcm_debug_output();
            r=proc.run(p,m,1);++hits;
            check(p.gpr==regs&&snapshot(m,proc)==mem_before,"debug call changed registers/guest memory/FIFO");
            if(!enabled){
                check(r.cpu.reason==Stop::unhandled_import&&!proc.gcm_debug_output(),"opt-in gate");return;
            }
            const auto& now=proc.gcm_debug_output();check(now.has_value()&&state.has_value(),"debug state");
            if(mode==1 || (mode>=2&&hits==2)){
                check(r.cpu.reason==Stop::model_limit&&now->wire_level==state->wire_level&&now->requests==state->requests,
                      "invalid/preinit debug call committed");
                if(mode==1)check(!proc.gcm_first_segment()&&arg==2&&now->requests==0,"preinit state");
                else{
                    constexpr std::array<U,4> bad{0,4,UINT64_MAX,0x100000002ull};
                    check(arg==bad[mode-2]&&now->wire_level==2&&now->requests==1,"actual invalid argument/prior state");
                }
                return;
            }
            const auto wanted=mode==0?std::array<U,4>{1,2,3,2}.at(hits-1):2;
            check(r.cpu.reason==Stop::budget&&arg==wanted&&now->wire_level==arg&&now->requests==state->requests+1,
                  "valid debug state commit");
        }else r=proc.run(p,m,1);
        if(r.cpu.reason!=Stop::budget)break;
    }
    check(mode==0&&hits==4&&r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&
          proc.gcm_debug_output()->requests==4&&proc.gcm_debug_output()->wire_level==2,"guest completion");
}
}
int main(int argc,char** argv){
    try{
        check(argc==7,"expected six fixtures");
        check(PrxImport{"cellGcmSys",0x51c9d62b,0}.gcm_debug_output()&&
              !PrxImport{"other",0x51c9d62b,0}.gcm_debug_output()&&
              !PrxImport{"cellGcmSys",0x51c9d62a,0}.gcm_debug_output(),"library-qualified import");
        for(unsigned i=0;i<6;++i)run(argv[i+1],i,true);
        run(argv[1],0,false);
        std::cout<<"GCM debug wire levels1/2/3, void registers, state-only commits, four invalid + preinit + old gate atomic: "<<checks<<" checks PASS\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
