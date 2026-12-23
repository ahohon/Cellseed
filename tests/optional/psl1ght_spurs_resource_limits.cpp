#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;
using U=std::uint64_t;
std::uint64_t checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
U read(std::span<const std::uint8_t> b,U at,unsigned n){U r=0;for(unsigned i=0;i<n;++i)r=(r<<8)|b[at+i];return r;}
struct Harness {
    Memory m{1u<<25};ElfResult e;Lv2Process proc;Ppu p;
    explicit Harness(std::span<const std::uint8_t> b,bool enable)
        :e(load_elf(b,m,{false,true,false,true,true})),proc(e.tls){
        CHECK(e&&e.tls&&e.process_parameters&&m.enable_large_user_arena());const auto params=*e.process_parameters;
        if(enable)CHECK(proc.enable_spu_resource_limits_reference()&&!proc.enable_spu_resource_limits_reference());
        CHECK(proc.enable_sparse_spinlock_initialize()&&proc.enable_mmapper_address_reservation()&&proc.enable_sparse_spinlock_lock()&&proc.enable_sparse_spinlock_unlock());
        CHECK(proc.enable_mmapper_memory_object()&&proc.enable_mmapper_search_map()&&proc.enable_mapped_lwmutex_create()&&proc.enable_mapped_lwmutex_lock()&&proc.enable_initial_tls_lwmutex_create());
        CHECK(proc.imports().bind(b,m,true).empty());
        p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=read(b,24,8);
        p.gpr[7]=CellTls::thread;p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;p.gpr[12]=params.malloc_pagesize;
        CHECK(m.map_main_stack(params.primary_stacksize));p.gpr[1]=Memory::initial_sp;
        const std::array<std::string_view,1> args{"spurs.elf"};CHECK(install_entry_arguments(p,m,args,{})&&proc.prepare_sparse_main_tls(p,m,e));
        U retired=0;
        for(unsigned j=0;j<6000;++j){
            std::uint32_t w=0;
            if(p.pc==0x10638&&m.fetch32(p.pc,w)&&w==0x44000002&&p.gpr[11]==169)break;
            const auto r=proc.run(p,m,1);retired+=r.cpu.retired;
            CHECK(r.cpu.reason==Stop::budget);
        }
        CHECK(retired==2092&&proc.import_calls()==17&&p.pc==0x10638&&p.gpr[3]==6&&p.gpr[4]==0&&m.mmapper_mapped()&&!proc.spu_resource_limits());
    }
};
void examine(std::span<const std::uint8_t> b,U total,U raw,bool enabled,bool success){
    Harness h(b,enabled);
    // Owned direct API mutation only; original execution evidence separate.
    h.p.gpr[3]=total;h.p.gpr[4]=raw;
    const auto regs=h.p.gpr;const auto mem=h.m.user_memory_size();
    const auto ppc_stack=h.p.gpr[1],mapped_word=h.m.read(0x20000000,8),stack_word=h.m.read(ppc_stack,8);
    const auto before_imports=h.proc.import_calls(),clock=h.proc.clock_us();
    Ppu foreign=h.p;CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&!h.proc.spu_resource_limits());
    Memory foreign_memory(1u<<20);CHECK(h.proc.run(h.p,foreign_memory,1).cpu.reason==Stop::model_limit&&!h.proc.spu_resource_limits());
    const auto r=h.proc.run(h.p,h.m,1);
    auto expected=regs;if(success)expected[3]=0;
    CHECK(r.cpu.reason==(success?Stop::budget:enabled?Stop::model_limit:Stop::unhandled_syscall)&&r.cpu.retired==1&&h.p.gpr==expected);
    CHECK(h.m.user_memory_size().total==mem.total&&h.m.user_memory_size().available==mem.available&&h.m.read(0x20000000,8)==mapped_word&&h.m.read(ppc_stack,8)==stack_word);
    CHECK(h.proc.import_calls()==before_imports&&h.proc.clock_us()==clock&&h.proc.tty().empty()&&h.m.mmapper_mapped()&&bool(h.proc.spu_resource_limits())==success);
    if(success){
        const auto& state=*h.proc.spu_resource_limits();CHECK(state.requested_total==total&&state.raw_limit==raw&&state.managed_limit==6-raw);
        // Repeat exactly the same raw request at an owned direct trap; no
        // new resource publication, same record, memory and registers.
        h.p.pc=0x10638;h.p.gpr[11]=169;h.p.gpr[3]=total;h.p.gpr[4]=raw;
        const auto repeat=h.p.gpr;const auto r2=h.proc.run(h.p,h.m,1);
        CHECK(r2.cpu.reason==Stop::model_limit&&r2.cpu.retired==1&&h.p.gpr==repeat);
        CHECK(state.requested_total==total&&state.raw_limit==raw&&state.managed_limit==6-raw&&h.m.user_memory_size().available==mem.available);
    }
}
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    unsigned cases=0;
    for(U total=1;total<=6;++total)for(U raw=0;raw<=5&&raw<=total;++raw){examine(b,total,raw,true,true);++cases;}
    for(auto invalid:{std::pair<U,U>{0,0},{7,0},{6,6},{1,2},{UINT64_MAX,0},{6,UINT64_MAX},{0x100000006ull,0},{6,0x100000000ull}}){examine(b,invalid.first,invalid.second,true,false);++cases;}
    examine(b,6,0,false,false);++cases;
    std::cout<<"Explicit empty-process reference SPU resource limits checks="<<checks<<" cases="<<cases<<" including all 26 admissible requests, repeated/invalid/foreign/strict refusal; no SPU objects, threads, scheduling or events\n";
}
