#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;
using U=std::uint64_t;
U checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<__LINE__<<": " #x "\n";std::abort();}}while(false)
constexpr U addr=0xd0100b00,trap=0x1ff07e8;
struct Harness {
    Memory m{1u<<25};ElfResult e;Lv2Process proc;Ppu p;
    Harness(std::span<const std::uint8_t> b,bool enable,U total,U raw)
        :e(load_elf(b,m,{false,true,false,true,true})),proc(e.tls){
        CHECK(e&&e.tls&&e.process_parameters&&proc.enable_main_priority_query()&&proc.enable_spu_resource_limits_reference());
        if(enable)CHECK(proc.enable_spurs_attribute_reference()&&!proc.enable_spurs_attribute_reference());
        CHECK(proc.enable_sparse_spinlock_initialize()&&proc.enable_mmapper_address_reservation()&&proc.enable_sparse_spinlock_lock()&&proc.enable_sparse_spinlock_unlock());
        CHECK(proc.imports().bind(b,m,true).empty());
        p.pc=e.entry;p.gpr[2]=e.toc;CHECK(m.map_main_stack(e.process_parameters->primary_stacksize));p.gpr[1]=0xd0100600;
        CHECK(proc.prepare_sparse_main_tls(p,m,e));
        if(total){p.pc=0x10638;p.gpr[11]=169;p.gpr[3]=total;p.gpr[4]=raw;CHECK(proc.run(p,m,1).cpu.reason==Stop::budget&&proc.spu_resource_limits());}
        p.pc=trap;const auto* imp=proc.imports().at_trap(trap);CHECK(imp&&imp->library=="cellSpurs"&&imp->nid==0x95180230);
        p.gpr[3]=addr;p.gpr[4]=2;p.gpr[5]=0x330000;p.gpr[6]=6;p.gpr[7]=250;p.gpr[8]=1000;p.gpr[9]=1;
    }
};
void examine(std::span<const std::uint8_t> b,unsigned reg,U val,bool success,bool enable=true,U total=6,U raw=0){
    Harness h(b,enable,total,raw);h.p.gpr[reg]=val;
    const auto out=h.p.gpr[3];const U watch=(out>=h.m.main_stack_begin()+8&&out<=Memory::stack_end-520)?out:addr;
    std::array<U,528> before{};for(unsigned i=0;i<528;++i){before[i]=(i*37+0xa5)&0xff;h.m.write(watch-8+i,1,before[i]);}
    const auto regs=h.p.gpr;const auto clk=h.proc.clock_us();const auto imports=h.proc.import_calls();const auto cr=h.p.cr,xer=h.p.xer;
    Ppu foreign=h.p;CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&foreign.gpr==regs&&foreign.pc==trap);
    Memory other(1u<<20);CHECK(h.proc.run(h.p,other,1).cpu.reason==Stop::model_limit&&h.p.gpr==regs&&h.p.pc==trap);
    auto r=h.proc.run(h.p,h.m,1);auto expected=regs;if(success)expected[3]=0;
    CHECK(r.cpu.reason==(success?Stop::budget:enable?Stop::model_limit:Stop::unhandled_import)&&r.cpu.retired==1&&h.p.gpr==expected&&h.p.cr==cr&&h.p.xer==xer);
    CHECK(h.proc.clock_us()==clk&&h.proc.import_calls()==imports+1&&h.proc.tty().empty()&&bool(h.proc.spurs_attribute_reference())==success);
    for(unsigned i=0;i<528;++i){U wanted=before[i];if(success&&i>=8&&i<520){const auto j=i-8;wanted=j<20?(regs[4+j/4]>>(24-8*(j%4)))&255:j==20?regs[9]:0;}CHECK(h.m.read(watch-8+i,1)==wanted);}
    if(success){const auto& a=*h.proc.spurs_attribute_reference();CHECK(a.address==out&&a.revision==2&&a.sdk_version==0x330000&&a.n_spus==regs[6]&&a.spu_priority==regs[7]&&a.ppu_priority==regs[8]&&a.exit_if_no_work==bool(regs[9]));
        // A second overlapping object must not mutate the existing one.
        std::array<U,528> snapshot{};for(unsigned i=0;i<528;++i)snapshot[i]=h.m.read(watch-8+i,1);
        h.p.pc=trap;h.p.gpr=regs;h.p.gpr[3]=out+8;const auto again=h.p.gpr;
        CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::model_limit&&h.p.gpr==again&&a.address==out);
        for(unsigned i=0;i<528;++i)CHECK(h.m.read(watch-8+i,1)==snapshot[i]);
    }
}
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};
    unsigned cases=0;
    for(U n=1;n<=6;++n){examine(b,6,n,true);++cases;}
    for(auto v:std::array<std::pair<unsigned,U>,7>{{{7,16},{7,255},{8,0},{8,3071},{9,0},{9,1},{3,addr+8}}}){examine(b,v.first,v.second,true);++cases;}
    for(auto v:std::array<std::pair<unsigned,U>,17>{{{3,0},{3,addr+1},{3,0xd0100600},{3,Memory::stack_end-8},{3,0x10000388},{3,0x100000000ull},{4,1},{4,0x100000002ull},{5,0},{6,0},{6,7},{7,15},{7,256},{8,3072},{8,UINT64_MAX},{9,2},{9,0x100000001ull}}}){examine(b,v.first,v.second,false);++cases;}
    examine(b,6,6,false,true,6,1);++cases;examine(b,6,4,false,true,3,0);++cases;examine(b,6,6,false,true,0,0);++cases;examine(b,6,6,false,false);++cases;
    std::cout<<"SPURS attribute reference "<<checks<<" checks, "<<cases<<" cases; guarded 512-byte exact layout and atomic refusal; no SPURS instance\n";
}
