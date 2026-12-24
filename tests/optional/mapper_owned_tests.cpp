#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include "cellseed/spu_elf.hpp"
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;using U=std::uint64_t;
U checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
U read(std::span<const std::uint8_t> b,U at,unsigned n){U r=0;for(unsigned i=0;i<n;++i)r=(r<<8)|b[at+i];return r;}
struct Harness {
    Memory m{1u<<25};ElfResult e;Lv2Process proc;Ppu p;
    explicit Harness(std::span<const std::uint8_t> b,bool enabled=true,bool early=false):e(load_elf(b,m,{false,true,false,true,true})),proc(e.tls){
    CHECK(e&&e.tls&&!e.process_parameters);
    CHECK(m.enable_large_user_arena());CHECK(proc.enable_spu_resource_limits_reference());CHECK(proc.enable_spu_image_reference());CHECK(proc.enable_spu_group_reference());CHECK(proc.enable_owned_event_queue_reference());CHECK(proc.enable_spu_thread_reference());CHECK(proc.enable_spu_signal_config_reference());CHECK(proc.enable_spu_user_event_connection_reference());CHECK(proc.enable_spu_group_start_reference());CHECK(proc.enable_spu_signal_wait_reference());CHECK(proc.enable_spu_user_event_mailbox_reference());CHECK(proc.enable_spu_thread_exit_reference());CHECK(proc.enable_owned_event_receive_reference());CHECK(proc.enable_spu_group_join_reference());CHECK(proc.enable_joined_spu_cleanup_reference());
    CHECK(proc.enable_sparse_spinlock_initialize()&&proc.enable_mmapper_address_reservation()&&proc.enable_sparse_spinlock_lock()&&proc.enable_sparse_spinlock_unlock());
    CHECK(proc.enable_mmapper_memory_object()&&proc.enable_mmapper_search_map()&&proc.enable_mapped_lwmutex_create()&&proc.enable_mapped_lwmutex_lock()&&proc.enable_initial_tls_lwmutex_create());CHECK(proc.enable_tls_ro_lwmutex_attributes());if(enabled)CHECK(proc.enable_mmapper_teardown_reference()&&!proc.enable_mmapper_teardown_reference());
    CHECK(proc.enable_rsxtimestamp_ram_output()&&proc.enable_rsxtimestamp_virtual_chmod());
    CHECK(proc.enable_initial_tls_second_lwmutex_create()&&proc.enable_initial_tls_third_lwmutex_create()&&proc.enable_mapped_lwmutex_recursive_lock()&&proc.enable_mapped_lwmutex_recursive_unlock());
    CHECK(proc.enable_rsxtimestamp_virtual_fstat()&&proc.enable_rsxtimestamp_virtual_lseek()&&proc.enable_mapped_lwmutex_final_unlock()&&proc.enable_initial_tls_second_lwmutex_lock());
    CHECK(proc.enable_rsxtimestamp_stdout_fstat_error()&&proc.enable_initial_tls_owned_lwmutex_operations()&&proc.enable_rsxtimestamp_mapped_tty_capture()&&proc.enable_rsxtimestamp_mapped_ramfs_append());CHECK(proc.enable_stdout_fstat_owned_stack());
    const auto err=proc.imports().bind(b,m,true);CHECK(err.empty());
    p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=read(b,24,8);
    p.gpr[7]=CellTls::thread;p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;p.gpr[12]=0x100000;
    CHECK(m.map_main_stack(Memory::stack_bytes));p.gpr[1]=Memory::initial_sp;
    const std::array<std::string_view,1> args{"sputhread.elf"};CHECK(install_entry_arguments(p,m,args,{})&&proc.prepare_sparse_main_tls(p,m,e));
    U retired=0;
    while(p.pc!=(early?0x107d8u:0x1ff0248u)){const auto r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(retired<20000&&r.cpu.reason==Stop::budget);}
    CHECK(m.mmapper_mapped()&&m.mmapper_backing_size()==1048576&&proc.mmapper_memory_object()->id==0x08000001&&proc.mmapper_address_reservation()->base==0x20000000);
    if(early)CHECK(proc.spu_group_reference());else CHECK(!proc.spu_group_reference()&&!proc.spu_image_reference()&&proc.owned_event_queues()[0]);
    }
    void imp(U nid,U a,U b=0){for(U ea=PrxImports::arena;ea<PrxImports::arena+PrxImports::capacity*PrxImports::stride;ea+=4){auto* x=proc.imports().at_trap(ea);if(x&&x->nid==nid){p.pc=ea;p.gpr[3]=a;p.gpr[4]=b;return;}}CHECK(false);}
    void raw(U n,U a){p.pc=0x10994;p.gpr[11]=n;p.gpr[3]=a;}
    static constexpr U out=0xd0100c40,base=0x20000000,id=0x08000001;
    struct Snapshot {U quota,bytes,word;bool mapped,obj,res;std::array<U,32> guard;std::array<U,7> mutexes;};
    Snapshot snapshot(){Snapshot x{m.user_memory_size().available,m.mmapper_backing_size(),m.mmapper_mapped()?m.read(base,8):0,m.mmapper_mapped(),bool(proc.mmapper_memory_object()),bool(proc.mmapper_address_reservation()),{}, {}};for(unsigned i=0;i<32;++i)x.guard[i]=m.read(out-8+i,1);unsigned n=0;for(auto q:proc.lwmutex_queues()){CHECK(n<x.mutexes.size());x.mutexes[n++]=q.id;}return x;}
    void unchanged(const Snapshot& x){auto y=snapshot();CHECK(x.quota==y.quota&&x.bytes==y.bytes&&x.word==y.word&&x.mapped==y.mapped&&x.obj==y.obj&&x.res==y.res&&x.guard==y.guard&&x.mutexes==y.mutexes);}
    void refuse(Stop expected=Stop::model_limit){const auto x=snapshot();const auto regs=p.gpr;const auto r=proc.run(p,m,1);CHECK(r.cpu.reason==expected&&p.gpr==regs);unchanged(x);}
    void error(U code){const auto x=snapshot();auto regs=p.gpr;const auto r=proc.run(p,m,1);CHECK(r.cpu.reason==Stop::budget&&std::uint32_t(p.gpr[3])==code);regs[3]=p.gpr[3];CHECK(regs==p.gpr);unchanged(x);}
    void unmap(){imp(0x4643ba6e,base,out);auto x=snapshot();CHECK(proc.run(p,m,1).cpu.reason==Stop::budget&&p.gpr[3]==0&&!m.mmapper_mapped()&&!m.covers(base,1)&&!m.covers(base+1048575,1)&&m.mmapper_backing_size()==1048576&&m.user_memory_size().available==x.quota&&proc.mmapper_memory_object()->id==id&&proc.mmapper_address_reservation()&&m.read(out,4)==id);for(unsigned i=0;i<32;++i)if(i<8||i>=12)CHECK(m.read(out-8+i,1)==x.guard[i]);}
    void free_mem(){imp(0x409ad939,id);auto x=snapshot();CHECK(proc.run(p,m,1).cpu.reason==Stop::budget&&p.gpr[3]==0&&!m.mmapper_mapped()&&!m.mmapper_backing_size()&&!proc.mmapper_memory_object()&&proc.mmapper_address_reservation()&&m.user_memory_size().available==x.quota+1048576);}
    void free_addr(){raw(331,base);auto x=snapshot();CHECK(proc.run(p,m,1).cpu.reason==Stop::budget&&p.gpr[3]==0&&!proc.mmapper_address_reservation()&&!proc.mmapper_memory_object()&&!m.mmapper_backing_size()&&m.user_memory_size().available==x.quota);}
};
int main(int argc,char** argv){CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};unsigned cases=0;
    {Harness h(b,false);h.imp(0x4643ba6e,h.base,h.out);h.refuse(Stop::unhandled_import);++cases;}
    {Harness h(b,true,true);h.imp(0x4643ba6e,h.base,h.out);h.refuse();++cases;}
    for(U ptr:{0ull,0x20000000ull,0xd0100c41ull,0x10000040ull,static_cast<unsigned long long>(UINT64_MAX)}){Harness h(b);h.imp(0x4643ba6e,h.base,ptr);h.refuse();++cases;}
    for(U addr:{0ull,0x20000001ull,0x200fffffull,0x20100000ull,0x120000000ull}){Harness h(b);h.imp(0x4643ba6e,addr,h.out);h.refuse();++cases;}
    {Harness h(b);h.imp(0x409ad939,h.id);h.refuse();++cases;}
    {Harness h(b);h.raw(331,h.base);h.refuse();++cases;}
    {Harness h(b);h.unmap();h.raw(331,h.base);h.refuse();++cases;}
    {Harness h(b);h.unmap();h.imp(0x409ad939,h.id+1);h.refuse();++cases;}
    {Harness h(b);h.unmap();h.imp(0x409ad939,h.id+0x100000000ull);h.refuse();++cases;}
    {Harness h(b);h.unmap();h.imp(0x4643ba6e,h.base,h.out);h.error(0x80010002u);h.free_mem();h.imp(0x4643ba6e,0,h.out);h.error(0x80010002u);h.imp(0x409ad939,h.id);h.error(0x80010005u);h.free_addr();h.raw(331,h.base);h.error(0x80010002u);++cases;}
    {Harness h(b);h.unmap();h.raw(337,h.base);h.p.gpr[4]=h.id;h.p.gpr[5]=0x40000;h.p.gpr[6]=h.out;h.refuse();++cases;}
    {Harness h(b);h.unmap();h.free_mem();h.free_addr();h.raw(330,0x10000000);h.p.gpr[4]=0x40f;h.p.gpr[5]=0;h.p.gpr[6]=h.out;h.refuse();++cases;}
    {Harness h(b);auto x=h.snapshot();Ppu foreign=h.p;Memory other(1u<<20);CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.proc.run(h.p,other,1).cpu.reason==Stop::model_limit);h.unchanged(x);h.unmap();h.free_mem();h.free_addr();++cases;}
    {Harness h(b);h.unmap();h.free_mem();h.raw(331,h.base+1);h.refuse();++cases;}
    {Harness h(b);h.unmap();h.free_mem();h.free_addr();h.raw(3,0);auto r=h.proc.run(h.p,h.m,1);CHECK(r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&!h.proc.owned_event_queues()[0]&&h.m.user_memory_size().available==33554432);++cases;}
    std::cout<<"Owned one-way mapper teardown cases="<<cases<<" checks="<<checks<<" PASS (owned direct traps, not original execution)\n";
}
