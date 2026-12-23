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
constexpr U addr=0xd0100b00,source=0x10000118,trap=0x1ff0808;
struct Harness {
    Memory m{1u<<25};ElfResult e;Lv2Process proc;Ppu p;
    Harness(std::span<const std::uint8_t> b,bool enable,bool init)
      :e(load_elf(b,m,{false,true,false,true,true})),proc(e.tls){
        CHECK(e&&e.tls&&e.process_parameters&&proc.enable_main_priority_query()&&proc.enable_spu_resource_limits_reference()&&proc.enable_spurs_attribute_reference());
        if(enable)CHECK(proc.enable_spurs_prefix_reference()&&!proc.enable_spurs_prefix_reference());
        CHECK(proc.enable_sparse_spinlock_initialize()&&proc.enable_mmapper_address_reservation()&&proc.enable_sparse_spinlock_lock()&&proc.enable_sparse_spinlock_unlock());
        CHECK(proc.imports().bind(b,m,true).empty());
        p.pc=e.entry;p.gpr[2]=e.toc;CHECK(m.map_main_stack(e.process_parameters->primary_stacksize));p.gpr[1]=0xd0100600;
        CHECK(proc.prepare_sparse_main_tls(p,m,e));
        p.pc=0x10638;p.gpr[11]=169;p.gpr[3]=6;p.gpr[4]=0;CHECK(proc.run(p,m,1).cpu.reason==Stop::budget&&proc.spu_resource_limits());
        if(init){p.pc=0x1ff07e8;p.gpr[3]=addr;p.gpr[4]=2;p.gpr[5]=0x330000;p.gpr[6]=6;p.gpr[7]=250;p.gpr[8]=1000;p.gpr[9]=1;CHECK(proc.run(p,m,1).cpu.reason==Stop::budget&&proc.spurs_attribute_reference());}
        p.pc=trap;const auto* imp=proc.imports().at_trap(trap);CHECK(imp&&imp->library=="cellSpurs"&&imp->nid==0x07529113);
        p.gpr[3]=addr;p.gpr[4]=source;p.gpr[5]=11;
        for(unsigned i=0;i<8;++i){m.write(addr-8+i,1,0x70+i);m.write(addr+512+i,1,0xa0+i);}
    }
};
void examine(std::span<const std::uint8_t> b,unsigned reg,U val,bool success,bool enable=true,bool init=true,U tamper=512){
    Harness h(b,enable,init);h.p.gpr[reg]=val;
    if(tamper<512)h.m.write(addr+tamper,1,h.m.read(addr+tamper,1)^1);
    std::array<U,528> before{};for(unsigned i=0;i<528;++i)before[i]=h.m.read(addr-8+i,1);
    std::array<U,15> src{};for(unsigned i=0;i<15;++i)src[i]=h.m.read(source+i,1);
    const auto regs=h.p.gpr;const auto clk=h.proc.clock_us(),imports=h.proc.import_calls();const auto cr=h.p.cr,xer=h.p.xer;
    Ppu foreign=h.p;CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&foreign.gpr==regs&&foreign.pc==trap);
    Memory other(1u<<20);CHECK(h.proc.run(h.p,other,1).cpu.reason==Stop::model_limit&&h.p.gpr==regs&&h.p.pc==trap);
    auto r=h.proc.run(h.p,h.m,1);auto expected=regs;if(success)expected[3]=0;
    CHECK(r.cpu.reason==(success?Stop::budget:enable?Stop::model_limit:Stop::unhandled_import)&&r.cpu.retired==1&&h.p.gpr==expected&&h.p.cr==cr&&h.p.xer==xer);
    CHECK(h.proc.clock_us()==clk&&h.proc.import_calls()==imports+1&&h.proc.tty().empty()&&bool(h.proc.spurs_attribute_reference())==init);
    const auto size=regs[5],input=regs[4];
    for(unsigned i=0;i<528;++i){U wanted=before[i];if(success&&i>=29&&i<29+size)wanted=h.m.read(input+i-29,1);if(success&&i==47)wanted=size;CHECK(h.m.read(addr-8+i,1)==wanted);}
    for(unsigned i=0;i<15;++i)CHECK(h.m.read(source+i,1)==src[i]);
    if(init)CHECK(bool(h.proc.spurs_attribute_reference()->prefix_size)==success);
    if(success){const auto& a=*h.proc.spurs_attribute_reference();CHECK(*a.prefix_size==size&&a.address==addr&&a.revision==2&&a.n_spus==6&&a.spu_priority==250&&a.ppu_priority==1000);
        for(unsigned i=0;i<15;++i)CHECK(a.prefix[i]==(i<size?h.m.read(input+i,1):0));
        std::array<U,528> snapshot{};for(unsigned i=0;i<528;++i)snapshot[i]=h.m.read(addr-8+i,1);
        h.p.pc=trap;h.p.gpr=regs;CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::model_limit&&h.p.gpr==regs);
        for(unsigned i=0;i<528;++i)CHECK(h.m.read(addr-8+i,1)==snapshot[i]);
    }
}
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};
    unsigned cases=0;
    for(U n=0;n<=15;++n){examine(b,5,n,true);++cases;}
    examine(b,4,source+1,true);++cases;
    for(auto v:std::array<std::pair<unsigned,U>,10>{{{3,addr+8},{3,0},{4,0},{4,addr},{4,addr+21},{4,0x100000000ull},{4,Memory::sparse_image_end-1},{5,16},{5,UINT64_MAX},{1,addr}}}){examine(b,v.first,v.second,false);++cases;}
    for(U tamper:{0u,4u,8u,12u,16u,20u,21u,35u,36u,40u,511u}){examine(b,5,11,false,true,true,tamper);++cases;}
    examine(b,5,11,false,false);++cases;examine(b,5,11,false,true,false);++cases;
    std::cout<<"SPURS prefix reference "<<checks<<" checks, "<<cases<<" cases; guarded 512-byte attribute exact length-delimited copy, atomic stale/foreign/overlap refusal\n";
}
