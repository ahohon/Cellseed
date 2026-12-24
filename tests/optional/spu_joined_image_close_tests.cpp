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
    explicit Harness(std::span<const std::uint8_t> b,bool enabled=true,unsigned phase=3):e(load_elf(b,m,{false,true,false,true,true})),proc(e.tls){
    CHECK(e&&e.tls&&!e.process_parameters);
    CHECK(m.enable_large_user_arena());CHECK(proc.enable_spu_resource_limits_reference());CHECK(proc.enable_spu_image_reference());CHECK(proc.enable_spu_group_reference());CHECK(proc.enable_owned_event_queue_reference());CHECK(proc.enable_spu_thread_reference());CHECK(proc.enable_spu_signal_config_reference());CHECK(proc.enable_spu_user_event_connection_reference());CHECK(proc.enable_spu_group_start_reference());CHECK(proc.enable_spu_signal_wait_reference());CHECK(proc.enable_spu_user_event_mailbox_reference());CHECK(proc.enable_spu_thread_exit_reference());CHECK(proc.enable_owned_event_receive_reference());CHECK(proc.enable_spu_group_join_reference());CHECK(proc.enable_joined_spu_cleanup_reference()&&!proc.enable_joined_spu_cleanup_reference());if(enabled)CHECK(proc.enable_joined_spu_image_close_reference()&&!proc.enable_joined_spu_image_close_reference());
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
    const auto target=phase==0?0x10730u:phase==1?0x10734u:phase==2?0x107c4u:0x107d8u;
    while(p.pc!=target){const auto r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(retired<20000&&r.cpu.reason==Stop::budget);}
    CHECK(proc.spu_group_reference()&&proc.spu_group_reference()->started==(phase!=0)&&proc.spu_group_reference()->completed==(phase>=2)&&proc.spu_group_reference()->joined==(phase==3)&&proc.owned_event_queues()[0]->ports==1);if(phase>=2)CHECK(proc.running_spu_references()[0]->thread_exit_status==0u);
    }
    void call(U number,U a,U b=0,U c=0){p.pc=0x107d8;p.gpr[11]=number;p.gpr[3]=a;p.gpr[4]=b;p.gpr[5]=c;}
    U trap(U nid){for(U a=PrxImports::arena;a<PrxImports::arena+PrxImports::capacity*PrxImports::stride;a+=4){auto* imp=proc.imports().at_trap(a);if(imp&&imp->nid==nid)return a;}return 0;}
    void close_call(U addr=0xd0100e20){p.pc=trap(0xe0da8efd);CHECK(p.pc);p.gpr[3]=addr;}
    void refuse(){
        const auto regs=p.gpr;const auto avail=m.user_memory_size().available;const auto group=*proc.spu_group_reference();const auto q=*proc.owned_event_queues()[0];const auto& t=*proc.spu_thread_references()[0];
        const auto image=proc.spu_image_reference();const auto img=std::vector<std::uint8_t>(m.spu_image_backing().begin(),m.spu_image_backing().end());const auto backing=std::vector<std::uint8_t>(m.spu_group_context_backing().begin(),m.spu_group_context_backing().end());
        const auto* active=proc.running_spu_references()[0]?proc.running_spu_references()[0]->context.get():nullptr;const auto retired_before=active?proc.running_spu_references()[0]->retired:0;const auto* dormant=t.context.get();const auto* context=active?active:dormant;CHECK(context);const auto ls=context->local;const auto gpr=context->gpr;const auto pc=context->pc;const auto ports=t.user_event_connections;
        const auto r=proc.run(p,m,1);CHECK(r.cpu.reason==Stop::model_limit&&p.gpr==regs&&m.user_memory_size().available==avail);
        const auto& g=*proc.spu_group_reference();CHECK(g.id==group.id&&g.started==group.started&&g.completed==group.completed&&g.joined==group.joined&&g.exited_threads==group.exited_threads&&g.closed_image_id==group.closed_image_id&&g.initialized_threads==group.initialized_threads);
        CHECK(proc.owned_event_queues()[0]->ports==q.ports&&proc.owned_event_queues()[0]->storage==q.storage&&proc.spu_thread_references()[0]->user_event_connections==ports);
        CHECK(bool(proc.spu_image_reference())==bool(image));if(image)CHECK(proc.spu_image_reference()->id==image->id);
        CHECK(std::equal(img.begin(),img.end(),m.spu_image_backing().begin(),m.spu_image_backing().end())&&std::equal(backing.begin(),backing.end(),m.spu_group_context_backing().begin(),m.spu_group_context_backing().end()));
        CHECK((active?proc.running_spu_references()[0]->context.get():proc.spu_thread_references()[0]->context.get())==context);
        // A running group can genuinely retire one instruction in service
        // before the rejected PPU trap. Its mutable CPU state is not
        // expected to be frozen; all ownership/backing checks hold.
        if(group.started&&!group.completed)CHECK(proc.running_spu_references()[0]->retired>=retired_before&&proc.running_spu_references()[0]->retired<=retired_before+1);
        else CHECK(context->local.flat_bytes_equal(ls)&&context->gpr==gpr&&context->pc==pc);
    }
    void close_image(){
        close_call();const auto available=m.user_memory_size().available;const auto image=proc.spu_image_reference()->id;const auto desc=m.read(0xd0100e20,8),tail=m.read(0xd0100e28,8);const auto* context=proc.running_spu_references()[0]->context.get();const auto ls=context->local;const auto regs=context->gpr;const auto pc=context->pc;const auto fpscr=context->floating_status();const auto q=*proc.owned_event_queues()[0];const auto group=*proc.spu_group_reference();const auto backing=std::vector<std::uint8_t>(m.spu_group_context_backing().begin(),m.spu_group_context_backing().end());
        CHECK(proc.run(p,m,1).cpu.reason==Stop::budget&&p.gpr[3]==0&&!proc.spu_image_reference()&&m.spu_image_backing().empty()&&m.user_memory_size().available==available+65536);
        const auto& g=*proc.spu_group_reference();CHECK(g.closed_image_id==image&&g.id==group.id&&g.count==group.count&&g.completed&&g.joined&&g.started&&g.exited_threads==group.exited_threads&&g.initialized_threads==group.initialized_threads&&g.group_exit_status==group.group_exit_status);
        CHECK(proc.running_spu_references()[0]->context.get()==context&&context->local.flat_bytes_equal(ls)&&context->gpr==regs&&context->pc==pc&&context->floating_status()==fpscr&&proc.running_spu_references()[0]->thread_exit_status==0u&&proc.running_spu_references()[0]->retired==174);
        CHECK(proc.spu_thread_references()[0]->image_id==image&&proc.spu_thread_references()[0]->user_event_connections[10]==q.id&&proc.owned_event_queues()[0]->ports==1&&proc.owned_event_queues()[0]->storage==q.storage);
        CHECK(m.read(0xd0100e20,8)==desc&&m.read(0xd0100e28,8)==tail&&std::equal(backing.begin(),backing.end(),m.spu_group_context_backing().begin(),m.spu_group_context_backing().end()));
    }
    void detach_destroy(){
        const auto avail=m.user_memory_size().available;const auto* context=proc.running_spu_references()[0]->context.get();
        call(192,0x100,1,10);CHECK(proc.run(p,m,1).cpu.reason==Stop::budget&&p.gpr[3]==0&&proc.running_spu_references()[0]->context.get()==context&&!proc.owned_event_queues()[0]->ports&&!proc.spu_thread_references()[0]->user_event_connections[10]&&m.user_memory_size().available==avail&&!proc.spu_image_reference());
        call(171,0x04000100);CHECK(proc.run(p,m,1).cpu.reason==Stop::budget&&p.gpr[3]==0&&!proc.running_spu_references()[0]&&!proc.spu_thread_references()[0]&&!proc.spu_group_reference()&&m.spu_group_context_backing().empty()&&m.user_memory_size().available==avail+262144&&!proc.spu_image_reference());
        call(129,0x8d010000,0);CHECK(proc.run(p,m,1).cpu.reason==Stop::budget&&!proc.owned_event_queues()[0]);
    }
};
int main(int argc,char** argv){
 CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};unsigned cases=0;
 {Lv2Process p;CHECK(!p.enable_joined_spu_image_close_reference());++cases;}
 {Harness h(b,false);h.close_call();h.refuse();++cases;}
 for(unsigned phase:{0u,1u,2u}){Harness h(b,true,phase);h.close_call(h.proc.spu_image_reference()->descriptor);h.refuse();++cases;}
 for(U addr:{0ull,0xd0100e21ull,0xd0100e30ull,0x100000000ull}){Harness h(b);h.close_call(addr);h.refuse();++cases;}
 for(unsigned field=0;field<4;++field){Harness h(b);const auto d=h.proc.spu_image_reference()->descriptor;h.m.write(d+field*4,4,0x12345678);h.close_call();h.refuse();++cases;}
 {Harness h(b);h.close_image();h.close_call();h.refuse();++cases;}
 {Harness h(b);h.close_image();h.call(173,0x04000100);h.refuse();++cases;}
 {Harness h(b);h.close_image();h.p.pc=h.trap(0xebe5f72f);CHECK(h.p.pc);h.p.gpr[3]=0xd0100e20;h.p.gpr[4]=0x10000040;h.p.gpr[5]=0;h.refuse();++cases;}
 {Harness h(b);h.close_image();h.call(171,0x04000100);h.refuse();++cases;}
 {Harness h(b);const auto old=h.proc.spu_image_reference()->id;h.close_image();h.detach_destroy();const auto avail=h.m.user_memory_size().available;h.p.pc=h.trap(0xebe5f72f);CHECK(h.p.pc);h.p.gpr[3]=0xd0100e20;h.p.gpr[4]=0x10000040;h.p.gpr[5]=0;CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&h.proc.spu_image_reference()&&h.proc.spu_image_reference()->id!=old&&h.m.user_memory_size().available==avail-65536);h.close_call();CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&!h.proc.spu_image_reference()&&h.m.user_memory_size().available==avail);++cases;}
 {Harness h(b);h.close_image();h.detach_destroy();h.call(3,0);const auto r=h.proc.run(h.p,h.m,1);CHECK(r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&!h.proc.spu_group_reference()&&!h.proc.spu_image_reference());++cases;}
 {Harness h(b);h.close_image();h.call(3,0);const auto r=h.proc.run(h.p,h.m,1);CHECK(r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&!h.proc.spu_group_reference()&&!h.proc.spu_image_reference()&&!h.proc.owned_event_queues()[0]&&h.m.spu_group_context_backing().empty());++cases;}
 std::cout<<"Owned joined image close cases="<<cases<<" checks="<<checks<<" PASS (exact owner quota/LS/group and ports, explicit direct traps)\n";
}
