#include "cellseed/lv2.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
using namespace cellseed;
using U=std::uint64_t;
U checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<__LINE__<<": " #x "\n";std::abort();}}while(false)
constexpr U code=0x2000, poison=0xcab1e5d271fa4092ull;
struct Harness {
    Memory mem{0x4000}; Ppu cpu; Lv2Process proc;
    U begin;
    explicit Harness(bool enabled=true,std::uint32_t size=0x10000):begin(Memory::stack_end-size) {
        CHECK(mem.map_main_stack(size));CHECK(mem.main_stack_begin()==begin);
        // An actual guest loads the raw query number and traps. On success
        // it then exits through its own process syscall, not a host shortcut.
        mem.write(code,4,0x3960015f);mem.write(code+4,4,0x44000002);
        mem.write(code+8,4,0x39600003);mem.write(code+12,4,0x44000002);
        cpu.pc=code;cpu.gpr[1]=Memory::initial_sp;
        for(U a=begin;a<Memory::stack_end;a+=8)mem.write(a,8,poison);
        if(enabled){CHECK(proc.enable_owned_main_stack_page_query());CHECK(!proc.enable_owned_main_stack_page_query());}
    }
    void run(U addr,U out,Stop expected){
        cpu.gpr[3]=addr;cpu.gpr[4]=out;
        const auto before=cpu.gpr;
        const auto r=proc.run(cpu,mem,2);
        const bool ok=expected==Stop::budget;
        auto after=before;after[11]=351;if(ok)after[3]=0;
        CHECK(r.cpu.reason==expected&&r.cpu.retired==2&&cpu.gpr==after);
        if(!ok){CHECK(r.syscall==351);const auto retry=proc.run(cpu,mem,10);CHECK(retry.cpu.reason==expected&&!retry.cpu.retired);}
        else CHECK(!proc.enable_owned_main_stack_page_query());
        // Exact full private stack and code guard compare; only complete output
        // record changes. Query target itself is never read for content.
        for(U a=begin;a<Memory::stack_end;a+=8){
            U value=poison;
            if(ok&&a==out)value=0x40000;
            if(ok&&a==out+8)value=8;
            if(ok&&a==out+16)value=0x100000000000ull;
            CHECK(mem.read(a,8)==value);
        }
        CHECK(mem.read(code,4)==0x3960015f&&mem.read(code+4,4)==0x44000002&&mem.read(code+8,4)==0x39600003&&mem.read(code+12,4)==0x44000002);
        if(ok){CHECK(mem.read(out+16,4)==4096&&mem.read(out+20,4)==0);
            const auto exit=proc.run(cpu,mem,2);CHECK(exit.cpu.reason==Stop::guest_exit&&exit.cpu.retired==2&&exit.exit_status==0);}
    }
};
int main(){
    // Both documented owned stack sizes and address endpoints, unaligned
    // query within the page, aligned independent output; no physical claim.
    {Harness t;t.run(t.begin,t.begin+24,Stop::budget);}
    {Harness t(true,Memory::stack_bytes);t.run(Memory::stack_end-1,Memory::stack_end-24,Stop::budget);}
    {Harness t;t.run(t.begin+4097,t.begin+4096,Stop::budget);}
    {Harness t(false);t.run(t.begin,t.begin+24,Stop::unhandled_syscall);}
    {Harness t;t.run(t.begin-1,t.begin+24,Stop::model_limit);}
    {Harness t;t.run(Memory::stack_end,t.begin+24,Stop::model_limit);}
    {Harness t;t.run(0x2000,t.begin+24,Stop::model_limit);}
    {Harness t;t.run(t.begin+(U{1}<<32),t.begin+24,Stop::model_limit);}
    {Harness t;t.run(t.begin,t.begin+25,Stop::model_limit);}
    {Harness t;t.run(t.begin,Memory::stack_end-16,Stop::model_limit);}
    {Harness t;t.run(t.begin,t.begin-8,Stop::model_limit);}
    {Harness t;t.run(t.begin,0,Stop::model_limit);}
    {Harness t;t.run(t.begin,UINT64_MAX,Stop::model_limit);}
    {Harness t;t.cpu.gpr[1]=t.begin-1;t.run(t.begin,t.begin+24,Stop::model_limit);}
    {Harness t;Ppu foreign;foreign.pc=code;foreign.gpr[1]=t.cpu.gpr[1];foreign.gpr[3]=t.begin;foreign.gpr[4]=t.begin+24;
        CHECK(t.proc.run(t.cpu,t.mem,1).cpu.retired==1);const auto before=foreign.gpr;
        const auto r=t.proc.run(foreign,t.mem,2);CHECK(r.cpu.reason==Stop::model_limit&&!r.cpu.retired&&foreign.gpr==before&&foreign.pc==code);
        CHECK(t.mem.read(t.begin+24,8)==poison);CHECK(!t.proc.enable_owned_main_stack_page_query());}
    {Harness t;Memory foreign{0x4000};CHECK(foreign.map_main_stack(0x10000));
        CHECK(t.proc.run(t.cpu,t.mem,1).cpu.retired==1);const auto before=t.cpu.gpr;
        const auto r=t.proc.run(t.cpu,foreign,1);CHECK(r.cpu.reason==Stop::model_limit&&!r.cpu.retired&&t.cpu.gpr==before&&t.cpu.pc==code+4);}
    // Never compose with pair workers; both option orders are denied.
    {Lv2Process p(CellTls{0x3000,0,8});CHECK(p.enable_owned_main_stack_page_query());CHECK(!p.enable_thread_pair());}
    {Lv2Process p(CellTls{0x3000,0,8});CHECK(p.enable_thread_pair());CHECK(!p.enable_owned_main_stack_page_query());}
    std::cout<<"Owned main-stack page query checks="<<checks<<" cases=18; exact 24-byte BE metadata, default/refusal and owner isolation PASS\n";
}
