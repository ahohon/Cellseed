#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include "cellseed/spu_elf.hpp"
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;
using U=std::uint64_t;using W=std::uint32_t;
U checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
U read(std::span<const std::uint8_t> b,U at,unsigned n){U r=0;for(unsigned i=0;i<n;++i)r=(r<<8)|b[at+i];return r;}
struct Harness {
 Memory m{1u<<25};ElfResult e;Lv2Process proc;Ppu p;
 explicit Harness(std::span<const std::uint8_t>b,bool enabled=true,U target=0x1ff0248):e(load_elf(b,m,{false,true,false,true,true})),proc(e.tls){
    CHECK(e&&e.tls&&!e.process_parameters&&m.enable_large_user_arena());CHECK(proc.enable_spu_resource_limits_reference()&&proc.enable_spu_image_reference()&&proc.enable_spu_group_reference()&&proc.enable_owned_event_queue_reference()&&proc.enable_spu_thread_reference()&&proc.enable_spu_signal_config_reference()&&proc.enable_spu_user_event_connection_reference()&&proc.enable_spu_group_start_reference()&&proc.enable_spu_group_start_arguments_reference()&&proc.enable_spu_signal_wait_reference()&&proc.enable_spu_user_event_mailbox_reference()&&proc.enable_spu_thread_exit_reference()&&proc.enable_owned_event_receive_reference()&&proc.enable_spu_group_join_reference()&&proc.enable_joined_spu_cleanup_reference()&&proc.enable_joined_spu_image_close_reference());
    CHECK(proc.enable_sparse_spinlock_initialize()&&proc.enable_mmapper_address_reservation()&&proc.enable_sparse_spinlock_lock()&&proc.enable_sparse_spinlock_unlock());
    CHECK(proc.enable_mmapper_memory_object()&&proc.enable_mmapper_search_map()&&proc.enable_mapped_lwmutex_create()&&proc.enable_mapped_lwmutex_lock()&&proc.enable_initial_tls_lwmutex_create()&&proc.enable_tls_ro_lwmutex_attributes());
    CHECK(proc.enable_spu_thread_mapped_output_reference()&&proc.enable_spu_owned_mapped_dma_setup_reference()&&proc.enable_spu_owned_mapped_dma_get_reference()&&proc.enable_spu_owned_mapped_dma_tag_reference()&&proc.enable_spu_owned_mapped_dma_second_get_reference()&&proc.enable_spu_owned_mapped_dma_return_put_reference()&&proc.enable_spu_sfx_reserved_input_experimental()&&proc.enable_spu_owned_mapped_dma_response_put_reference()&&proc.enable_spu_owned_mapped_dma_sync_putf_reference()&&proc.enable_mmapper_teardown_reference());if(enabled)CHECK(proc.enable_joined_spu_mapping_teardown_reference()&&!proc.enable_joined_spu_mapping_teardown_reference());
    CHECK(proc.enable_rsxtimestamp_ram_output()&&proc.enable_rsxtimestamp_virtual_chmod());
    CHECK(proc.enable_initial_tls_second_lwmutex_create()&&proc.enable_initial_tls_third_lwmutex_create()&&proc.enable_mapped_lwmutex_recursive_lock()&&proc.enable_mapped_lwmutex_recursive_unlock());
    CHECK(proc.enable_rsxtimestamp_virtual_fstat()&&proc.enable_rsxtimestamp_virtual_lseek()&&proc.enable_mapped_lwmutex_final_unlock()&&proc.enable_initial_tls_second_lwmutex_lock());
    CHECK(proc.enable_rsxtimestamp_stdout_fstat_error()&&proc.enable_initial_tls_owned_lwmutex_operations()&&proc.enable_rsxtimestamp_mapped_tty_capture()&&proc.enable_rsxtimestamp_mapped_ramfs_append()&&proc.enable_stdout_fstat_owned_stack());
    CHECK(proc.imports().bind(b,m,true).empty());p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=read(b,24,8);
    p.gpr[7]=CellTls::thread;p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;p.gpr[12]=0x100000;
    CHECK(m.map_main_stack(Memory::stack_bytes));p.gpr[1]=Memory::initial_sp;
    const std::array<std::string_view,1> args{"spuparallel.elf"};CHECK(install_entry_arguments(p,m,args,{})&&proc.prepare_sparse_main_tls(p,m,e));
    U retired=0;while(p.pc!=target){const auto r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(retired<150000&&r.cpu.reason==Stop::budget);}
    CHECK(proc.spu_group_reference()&&m.mmapper_mapped()&&m.mmapper_backing_size()==Memory::mmapper_object_bytes);
 }
 U trap(U nid){for(U a=PrxImports::arena;a<PrxImports::arena+PrxImports::capacity*PrxImports::stride;a+=4){auto* imp=proc.imports().at_trap(a);if(imp&&imp->nid==nid)return a;}return 0;}
 void unmap_call(U addr=Memory::mmapper_map_base,U out=0xd0100c40){p.pc=trap(0x4643ba6e);CHECK(p.pc);p.gpr[3]=addr;p.gpr[4]=out;}
 void free_call(U id=0x08000001){p.pc=trap(0x409ad939);CHECK(p.pc);p.gpr[3]=id;}
 void address_call(){p.pc=0x10b94;p.gpr[11]=331;p.gpr[3]=Memory::mmapper_map_base;}
 void refuse(){
    const auto orig=m;const auto regs=p.gpr;const auto avail=m.user_memory_size().available;const auto g=*proc.spu_group_reference();const bool mapped=m.mmapper_mapped();
    std::array<std::unique_ptr<Spu>,6> snapshot{};std::array<const Spu*,6> identities{};
    for(unsigned i=0;i<6;++i)if(const auto& t=proc.spu_thread_references()[i];t){const auto& a=proc.running_spu_references()[i];const auto* c=a?a->context.get():t->context.get();CHECK(c);snapshot[i]=std::make_unique<Spu>(*c);identities[i]=c;}
    const auto r=proc.run(p,m,1);CHECK(r.cpu.reason==Stop::model_limit&&p.gpr==regs&&m.user_memory_size().available==avail&&m.mmapper_mapped()==mapped&&m.mmapper_backing_size()==orig.mmapper_backing_size()&&bool(proc.spu_image_reference())==(orig.spu_image_backing().size()!=0));
    const auto& group=*proc.spu_group_reference();CHECK(group.id==g.id&&group.started==g.started&&group.completed==g.completed&&group.joined==g.joined&&group.closed_image_id==g.closed_image_id&&group.initialized_threads==g.initialized_threads&&group.exited_threads==g.exited_threads);
    CHECK(std::equal(orig.spu_group_context_backing().begin(),orig.spu_group_context_backing().end(),m.spu_group_context_backing().begin(),m.spu_group_context_backing().end()));
    CHECK(std::equal(orig.spu_image_backing().begin(),orig.spu_image_backing().end(),m.spu_image_backing().begin(),m.spu_image_backing().end()));
    auto left=orig,right=m;
    if(!mapped){CHECK(left.map_mmapper_object(Memory::mmapper_map_base)&&right.map_mmapper_object(Memory::mmapper_map_base));}
    for(unsigned i=0;i<Memory::mmapper_object_bytes;i+=8)CHECK(left.read(Memory::mmapper_map_base+i,8)==right.read(Memory::mmapper_map_base+i,8));
    for(unsigned i=0;i<6;++i)if(snapshot[i]){const auto& t=*proc.spu_thread_references()[i];const auto& a=proc.running_spu_references()[i];const auto* c=a?a->context.get():t.context.get();CHECK(c==identities[i]);if(!g.started||g.completed)CHECK(c->local.flat_bytes_equal(snapshot[i]->local)&&c->gpr==snapshot[i]->gpr&&c->pc==snapshot[i]->pc);}
 }
 void unmap_success(){
    unmap_call();const auto orig=m;const auto avail=m.user_memory_size().available;const auto g=*proc.spu_group_reference();CHECK(g.closed_image_id&&g.joined&&g.completed);
    std::array<std::unique_ptr<Spu>,6> snapshot{};
    for(unsigned i=0;i<6;++i){const auto& a=*proc.running_spu_references()[i];const auto& t=*proc.spu_thread_references()[i];CHECK(a.signal_channels->owned_mapped_sync_retired_quiescent(m,*a.context,t.arguments[0]));snapshot[i]=std::make_unique<Spu>(*a.context);}
    CHECK(proc.run(p,m,1).cpu.reason==Stop::budget&&p.gpr[3]==0&&m.read(0xd0100c40,4)==0x08000001&&!m.mmapper_mapped()&&!m.covers(Memory::mmapper_map_base,1)&&m.user_memory_size().available==avail&&proc.mmapper_memory_object()&&proc.mmapper_address_reservation());
    auto copy=m;CHECK(copy.map_mmapper_object(Memory::mmapper_map_base));
    for(unsigned i=0;i<Memory::mmapper_object_bytes;i+=8)CHECK(copy.read(Memory::mmapper_map_base+i,8)==orig.read(Memory::mmapper_map_base+i,8));
    for(unsigned i=0;i<6;++i){const auto& a=*proc.running_spu_references()[i];const auto& t=*proc.spu_thread_references()[i];CHECK(a.context->local.flat_bytes_equal(snapshot[i]->local)&&a.context->gpr==snapshot[i]->gpr&&a.context->pc==snapshot[i]->pc&&a.signal_channels->owned_mapped_sync_retired_quiescent(m,*a.context,t.arguments[0]));}
 }
};
int main(int argc,char** argv){
 CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};unsigned cases=0;
 {Lv2Process p;CHECK(!p.enable_joined_spu_mapping_teardown_reference());++cases;}
 {Harness h(b,false);h.unmap_call();h.refuse();++cases;}
 for(U target:{0x10828ull,0x1082cull,0x10988ull,0x1ff0548ull}){Harness h(b,true,target);h.unmap_call();h.refuse();++cases;}
 for(U addr:{0ull,0x20000001ull,0x20100000ull,0x100000000ull}){Harness h(b);h.unmap_call(addr);h.refuse();++cases;}
 for(U out:{0ull,0xd0100c41ull,0x20000000ull,0x100000000ull}){Harness h(b);h.unmap_call(Memory::mmapper_map_base,out);h.refuse();++cases;}
 {Harness h(b);h.free_call();h.refuse();++cases;}
 {Harness h(b);const auto& a=*h.proc.running_spu_references()[0];const auto& t=*h.proc.spu_thread_references()[0];CHECK(a.signal_channels->owned_mapped_sync_retired_quiescent(h.m,*a.context,t.arguments[0]));CHECK(a.signal_channels->host_write_signal(0,0xdead));CHECK(!a.signal_channels->owned_mapped_sync_retired_quiescent(h.m,*a.context,t.arguments[0]));h.unmap_call();h.refuse();CHECK(a.signal_channels->host_peek_signal(0)==0xdead);++cases;}
 {Harness h(b);const auto& a=*h.proc.running_spu_references()[0];const auto& t=*h.proc.spu_thread_references()[0];Memory other(1<<16);Spu foreign;CHECK(!a.signal_channels->owned_mapped_sync_retired_quiescent(other,*a.context,t.arguments[0])&&!a.signal_channels->owned_mapped_sync_retired_quiescent(h.m,foreign,t.arguments[0])&&!a.signal_channels->owned_mapped_sync_retired_quiescent(h.m,*a.context,t.arguments[0]+4));CHECK(a.signal_channels->host_write_inbound(0xabad)==InboundWriteStatus::accepted);h.unmap_call();h.refuse();CHECK(a.signal_channels->inbound_count()==1u);++cases;}
 {Harness h(b);h.unmap_success();h.free_call(0x08000002);h.refuse();++cases;}
 {Harness h(b);h.unmap_success();h.address_call();h.refuse();++cases;}
 {Harness h(b);h.unmap_success();const auto available=h.m.user_memory_size().available;const auto out=h.m.read(0xd0100c40,4);h.unmap_call(0);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&static_cast<W>(h.p.gpr[3])==0x80010002u&&h.m.read(0xd0100c40,4)==out&&h.m.user_memory_size().available==available);
    h.free_call();CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&h.p.gpr[3]==0&&!h.proc.mmapper_memory_object()&&!h.m.mmapper_backing_size()&&h.m.user_memory_size().available==available+Memory::mmapper_object_bytes);
    h.address_call();CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&h.p.gpr[3]==0&&!h.proc.mmapper_address_reservation()&&h.proc.spu_group_reference()->joined);h.p.pc=h.trap(0xe6f2c1e7);CHECK(h.p.pc);h.p.gpr[3]=0;const auto r=h.proc.run(h.p,h.m,1);CHECK(r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&h.m.user_memory_size().available==33554432&&!h.proc.spu_group_reference()&&!h.proc.spu_image_reference());++cases;}
 std::cout<<"Owned completed joined mapping teardown cases="<<cases<<" checks="<<checks<<" PASS (exact bounded quiescence and negative owner/control cases; direct synthetic calls)\n";
}
