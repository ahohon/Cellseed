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
    explicit Harness(std::span<const std::uint8_t> b,bool enabled=true,bool unjoined=false):e(load_elf(b,m,{false,true,false,true,true})),proc(e.tls){
    CHECK(e&&e.tls&&!e.process_parameters);
    CHECK(m.enable_large_user_arena());CHECK(proc.enable_spu_resource_limits_reference());CHECK(proc.enable_spu_image_reference());CHECK(proc.enable_spu_group_reference());CHECK(proc.enable_owned_event_queue_reference());CHECK(proc.enable_spu_thread_reference());CHECK(proc.enable_spu_signal_config_reference());CHECK(proc.enable_spu_user_event_connection_reference());CHECK(proc.enable_spu_group_start_reference());CHECK(proc.enable_spu_signal_wait_reference());CHECK(proc.enable_spu_user_event_mailbox_reference());CHECK(proc.enable_spu_thread_exit_reference());CHECK(proc.enable_owned_event_receive_reference());CHECK(proc.enable_spu_group_join_reference());if(enabled)CHECK(proc.enable_joined_spu_cleanup_reference()&&!proc.enable_joined_spu_cleanup_reference());
    CHECK(proc.enable_sparse_spinlock_initialize()&&proc.enable_mmapper_address_reservation()&&proc.enable_sparse_spinlock_lock()&&proc.enable_sparse_spinlock_unlock());
    CHECK(proc.enable_mmapper_memory_object()&&proc.enable_mmapper_search_map()&&proc.enable_mapped_lwmutex_create()&&proc.enable_mapped_lwmutex_lock()&&proc.enable_initial_tls_lwmutex_create());CHECK(proc.enable_tls_ro_lwmutex_attributes());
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
    while(p.pc!=(unjoined?0x107c4u:0x107d8u)){const auto r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(retired<20000&&r.cpu.reason==Stop::budget);}
    CHECK(proc.spu_group_reference()&&proc.spu_group_reference()->completed&&proc.spu_group_reference()->joined==!unjoined&&proc.running_spu_references()[0]->thread_exit_status==0u&&proc.owned_event_queues()[0]->ports==1);
    }
    void call(U number,U a,U b=0,U c=0){p.pc=0x107d8;p.gpr[11]=number;p.gpr[3]=a;p.gpr[4]=b;p.gpr[5]=c;}
    U close_trap(){for(U a=PrxImports::arena;a<PrxImports::arena+PrxImports::capacity*PrxImports::stride;a+=4){auto* imp=proc.imports().at_trap(a);if(imp&&imp->nid==0xe0da8efd)return a;}return 0;}
    void refuse(Stop expected=Stop::model_limit){const auto regs=p.gpr;const auto avail=m.user_memory_size().available;const auto* t=proc.running_spu_references()[0]->context.get();const auto group=*proc.spu_group_reference();const auto q=*proc.owned_event_queues()[0];const auto r=proc.run(p,m,1);CHECK(r.cpu.reason==expected&&p.gpr==regs&&m.user_memory_size().available==avail&&proc.running_spu_references()[0]->context.get()==t&&proc.spu_group_reference()->joined==group.joined&&proc.owned_event_queues()[0]->ports==q.ports&&proc.owned_event_queues()[0]->storage==q.storage&&proc.spu_image_reference()&&m.spu_group_context_backing().size()==262144&&m.spu_image_backing().size()==65536);}
    void detach(){call(192,0x100,1,10);const auto* context=proc.running_spu_references()[0]->context.get();const auto available=m.user_memory_size().available;const auto r=proc.run(p,m,1);CHECK(r.cpu.reason==Stop::budget&&p.gpr[3]==0&&proc.running_spu_references()[0]->context.get()==context&&proc.running_spu_references()[0]->thread_exit_status==0u&&proc.running_spu_references()[0]->retired==174&&!proc.spu_thread_references()[0]->user_event_connections[10]&&!proc.owned_event_queues()[0]->ports&&m.user_memory_size().available==available&&proc.spu_group_reference()->joined&&m.spu_image_backing().size()==65536&&m.spu_group_context_backing().size()==262144);}
    void destroy(){call(171,0x04000100);const auto available=m.user_memory_size().available;const auto r=proc.run(p,m,1);CHECK(r.cpu.reason==Stop::budget&&p.gpr[3]==0&&!proc.running_spu_references()[0]&&!proc.spu_thread_references()[0]&&!proc.spu_group_reference()&&m.spu_group_context_backing().empty()&&m.user_memory_size().available==available+262144&&proc.spu_image_reference()&&m.spu_image_backing().size()==65536);}
    void close_image(){p.pc=close_trap();CHECK(p.pc);p.gpr[3]=0xd0100e20;const auto available=m.user_memory_size().available;CHECK(proc.run(p,m,1).cpu.reason==Stop::budget&&!proc.spu_image_reference()&&m.spu_image_backing().empty()&&m.user_memory_size().available==available+65536);}
};
int main(int argc,char** argv){CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};unsigned cases=0;
    {Harness h(b,false);h.call(192,0x100,1,10);h.refuse();++cases;}
    for(U id:{0ull,0x101ull,0x04000100ull,0x100000100ull,static_cast<unsigned long long>(UINT64_MAX)}){Harness h(b);h.call(192,id,1,10);h.refuse();++cases;}
    for(U port:{0ull,11ull,64ull,static_cast<unsigned long long>(UINT64_MAX)}){Harness h(b);h.call(192,0x100,1,port);h.refuse();++cases;}
    {Harness h(b);h.call(192,0x100,2,10);h.refuse();++cases;}
    {Harness h(b);h.detach();h.call(192,0x100,1,10);h.refuse();++cases;}
    {Harness h(b);h.call(171,0x04000100);h.refuse();++cases;}
    {Harness h(b,true,true);h.call(171,0x04000100);h.refuse();++cases;}
    {Harness h(b,true,true);h.call(192,0x100,1,10);h.refuse();++cases;}
    {Harness h(b);h.detach();h.call(171,0x04000200);h.refuse();++cases;}
    {Harness h(b);h.detach();h.p.pc=h.close_trap();CHECK(h.p.pc);h.p.gpr[3]=0xd0100e20;h.refuse();++cases;}
    {Harness h(b);h.detach();h.destroy();CHECK(h.proc.owned_event_queues()[0]&&!h.proc.owned_event_queues()[0]->ports&&!h.proc.owned_event_queues()[0]->pending);h.close_image();CHECK(h.proc.owned_event_queues()[0]);h.call(192,0x100,1,10);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::model_limit);++cases;}
    {Harness h(b);h.detach();h.destroy();h.close_image();h.call(129,0x8d010000,0);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&!h.proc.owned_event_queues()[0]);++cases;}
    {Harness h(b);h.call(192,0x100,1,10);Ppu foreign=h.p;Memory other(1u<<20);CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.proc.run(h.p,other,1).cpu.reason==Stop::model_limit&&h.proc.owned_event_queues()[0]->ports==1);h.detach();h.destroy();h.close_image();++cases;}
    {Harness h(b);h.detach();h.destroy();h.close_image();h.call(3,0);const auto r=h.proc.run(h.p,h.m,1);CHECK(r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&!h.proc.owned_event_queues()[0]&&!h.proc.spu_group_reference()&&!h.proc.spu_image_reference());++cases;}
    std::cout<<"Owned joined cleanup lifecycle cases="<<cases<<" checks="<<checks<<" PASS (owned direct traps, not original execution)\n";
}
