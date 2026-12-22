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
    Lv2Process proc(e.tls);check(enabled?proc.enable_gcm_tiled_pitch():proc.enable_gcm_debug_output(),"debug profile");
    check(proc.imports().bind(b,m,true).empty()&&m.map_main_stack(),"bind/stack");p.gpr[1]=Memory::initial_sp;
    unsigned hits=0;Lv2Result r{};
    // Independent interval oracle: indexed by each lower/upper inclusive range
    // using hex primary table; no production lower_bound or implementation helper.
    constexpr std::array<U,33> upper{0x0,0x200,0x300,0x400,0x500,0x600,0x700,0x800,
        0xa00,0xc00,0xd00,0xe00,0x1000,0x1400,0x1800,0x1a00,0x1c00,0x2000,0x2800,
        0x3000,0x3400,0x3800,0x4000,0x5000,0x6000,0x6800,0x7000,0x8000,0xa000,
        0xc000,0xd000,0xe000,0x10000};
    std::vector<U> expected(65537);
    for(unsigned i=1;i<upper.size();++i)
        for(U j=upper[i-1]+1;j<=upper[i];++j)expected[j]=upper[i];
    for(unsigned steps=0;steps<1600000;++steps){
        const auto* imp=proc.imports().at_trap(p.pc);
        if(imp&&imp->gcm_tiled_pitch()){
            const auto arg=p.gpr[3];const auto mem_before=snapshot(m,proc);auto regs=p.gpr;
            const auto state=proc.gcm_debug_output();
            r=proc.run(p,m,1);++hits;
            if(!enabled){
                check(r.cpu.reason==Stop::unhandled_import&&p.gpr==regs&&snapshot(m,proc)==mem_before,"old profile atomic");return;
            }
            if(mode==1 || (mode==2&&hits==2)){
                check(r.cpu.reason==Stop::model_limit&&p.gpr==regs&&snapshot(m,proc)==mem_before,"invalid profile atomic");
                check(mode==1?(!proc.gcm_first_segment()&&arg==2):arg==0x100001400ull,"invalid actual arg");
                return;
            }
            const auto wanted=mode==0?(hits<=65537?U(hits-1):std::array<U,4>{65537,65538,0x7fffffff,0xffffffff}.at(hits-65538)):5120;
            check(arg==wanted,"guest arg sequence");
            regs[3]=arg<expected.size()?expected[arg]:0;
            check(r.cpu.reason==Stop::budget&&p.gpr==regs&&snapshot(m,proc)==mem_before,"pitch exact return and unchanged state");
            check(state->wire_level==proc.gcm_debug_output()->wire_level&&state->requests==proc.gcm_debug_output()->requests,"debug state unchanged");
        }else r=proc.run(p,m,1);
        if(r.cpu.reason!=Stop::budget)break;
    }
    check(mode==0&&hits==65541&&r.cpu.reason==Stop::guest_exit&&r.exit_status==0,"guest completion");

}
}
int main(int argc,char** argv){
    try{
        check(argc==4,"expected three fixtures");
        check(PrxImport{"cellGcmSys",0x055bd74d,0}.gcm_tiled_pitch()&&
              !PrxImport{"other",0x055bd74d,0}.gcm_tiled_pitch()&&
              !PrxImport{"cellGcmSys",0x055bd74c,0}.gcm_tiled_pitch(),"library-qualified import");
        for(unsigned i=0;i<3;++i)run(argv[i+1],i,true);
        run(argv[1],0,false);
        std::cout<<"GCM tiled pitch exhaustive 0..65536, four overflow u32, noncanonical width/preinit/old gate atomic: "<<checks<<" checks PASS\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
