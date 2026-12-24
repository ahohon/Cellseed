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
    explicit Harness(std::span<const std::uint8_t> b,bool enabled=true,U capacity=16):e(load_elf(b,m,{false,true,false,true,true})),proc(e.tls){
    CHECK(e&&e.tls&&!e.process_parameters);
    CHECK(m.enable_large_user_arena());CHECK(proc.enable_spu_resource_limits_reference());CHECK(proc.enable_spu_image_reference());CHECK(proc.enable_spu_group_reference());CHECK(proc.enable_owned_event_queue_reference());CHECK(proc.enable_spu_thread_reference());CHECK(proc.enable_spu_signal_config_reference());CHECK(proc.enable_spu_user_event_connection_reference());CHECK(proc.enable_spu_group_start_reference());CHECK(proc.enable_spu_signal_wait_reference());if(enabled)CHECK(proc.enable_spu_user_event_mailbox_reference()&&!proc.enable_spu_user_event_mailbox_reference());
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
    while(p.pc!=0x10730){if(p.pc==0x106d0&&p.gpr[11]==128)p.gpr[6]=capacity;const auto r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(retired<10000&&r.cpu.reason==Stop::budget);}
    CHECK(retired==4469&&proc.spu_resource_limits()&&proc.spu_image_reference()&&proc.spu_group_reference()&&proc.spu_group_reference()->initialized_threads==1&&proc.spu_group_reference()->count==1);
    CHECK(p.gpr[3]==0x04000100&&p.gpr[11]==173&&proc.spu_thread_references()[0]&&!proc.spu_thread_references()[0]->signal_config&&proc.owned_event_queues()[0]->ports==1);
    }
    void start(){CHECK(proc.run(p,m,1).cpu.reason==Stop::budget&&proc.spu_group_reference()->started);}
    auto& active(){return *proc.running_spu_references()[0];}
    auto& queue(){return *proc.owned_event_queues()[0];}
    void run_to_stop(){start();U retired=0;Lv2Result r{};do{r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(retired<1000);}while(r.cpu.reason==Stop::budget);CHECK(r.cpu.reason==Stop::model_limit&&active().stop);}
    void check_event(){CHECK(queue().pending>=1&&queue().storage[0]==(Lv2OwnedEventQueueReference::Event{0xffffffff53505501ull,0x100,0x0000000a00000021ull,55}));}
    void no_irq(bool pending=false){auto irq=active().signal_channels->host_class2_mailbox_state();CHECK(irq&&irq->status==pending&&!irq->mask&&!irq->request_issued&&!irq->request_count);}
};
constexpr U il(unsigned rt,unsigned v){return 0x081u<<23|v<<7|rt;}
constexpr U ilhu(unsigned rt,unsigned v){return 0x082u<<23|v<<7|rt;}
constexpr U ori(unsigned rt,unsigned ra,unsigned v){return 0x04u<<24|v<<14|ra<<7|rt;}
constexpr U wr(unsigned ch,unsigned rt){return 0x10du<<21|ch<<7|rt;}
constexpr U rd(unsigned ch,unsigned rt){return 0x00du<<21|ch<<7|rt;}
constexpr U rc(unsigned ch,unsigned rt){return 0x00fu<<21|ch<<7|rt;}
std::vector<U> send(unsigned port,bool outgoing=true,bool ack=true){std::vector<U> p{rc(29,9),il(5,55),outgoing?wr(28,5):0x00200000,ilhu(8,port<<8),ori(8,8,33),wr(30,8)};if(ack)p.push_back(rd(29,3));return p;}
std::vector<std::uint8_t> variant(const std::vector<std::uint8_t>& base,std::vector<U> code){auto b=base;const U start=0x40040+0x100+0xd0;CHECK(read(b,start,4)==0x23816206&&code.size()<64);for(unsigned n=0;n<code.size();++n)for(unsigned j=0;j<4;++j)b[start+4*n+j]=static_cast<std::uint8_t>(code[n]>>(24-8*j));return b;}
int main(int argc,char** argv){CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};unsigned cases=0;
    {auto p=send(10);p.push_back(0x123);Harness h(variant(b,p));h.run_to_stop();h.check_event();CHECK(h.active().user_events_admitted==1&&h.active().stop->reason==Stop::signal&&h.active().stop->detail==0x123&&h.active().context->gpr[3][0]==0&&h.active().signal_channels->inbound_count()==0u&&h.active().signal_channels->outbound_count()==0u&&h.active().signal_channels->interrupt_outbound_count()==0u);h.no_irq();++cases;}
    for(U port:{0u,11u,64u,255u}){Harness h(variant(b,send(port)));h.run_to_stop();CHECK(!h.queue().pending&&!h.active().user_events_admitted&&h.active().stop->reason==Stop::model_limit&&h.active().stop->detail==30&&h.active().signal_channels->host_peek_outbound()==55u&&h.active().signal_channels->host_peek_interrupt_outbound()==((port<<24)|33u)&&h.active().signal_channels->inbound_count()==0u);h.no_irq(true);++cases;}
    {Harness h(variant(b,send(10,false)));h.run_to_stop();CHECK(!h.queue().pending&&!h.active().user_events_admitted&&h.active().stop->reason==Stop::model_limit&&h.active().signal_channels->outbound_count()==0u&&h.active().signal_channels->host_peek_interrupt_outbound()==0x0a000021u&&h.active().signal_channels->inbound_count()==0u);++cases;}
    {auto code=send(10);const auto next=send(10);code.insert(code.end(),next.begin(),next.end());Harness h(variant(b,code),true,1);h.run_to_stop();h.check_event();CHECK(h.queue().pending==1&&h.active().user_events_admitted==1&&h.active().stop->reason==Stop::model_limit&&h.active().signal_channels->host_peek_outbound()==55u&&h.active().signal_channels->host_peek_interrupt_outbound()==0x0a000021u&&h.active().signal_channels->inbound_count()==0u);++cases;}
    {auto code=send(10,true,false);const auto next=send(10);code.insert(code.end(),next.begin(),next.end());Harness h(variant(b,code));h.run_to_stop();h.check_event();CHECK(h.queue().pending==1&&h.active().user_events_admitted==1&&h.active().stop->reason==Stop::model_limit&&h.active().signal_channels->inbound_count()==1u&&h.active().signal_channels->host_peek_outbound()==55u&&h.active().signal_channels->host_peek_interrupt_outbound()==0x0a000021u);++cases;}
    {Harness h(variant(b,send(10)));h.p.pc=0x10718;h.p.gpr[11]=192;h.p.gpr[3]=0x100;h.p.gpr[4]=1;h.p.gpr[5]=10;CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&!h.queue().ports);h.p.pc=0x10730;h.p.gpr[11]=173;h.p.gpr[3]=0x04000100;h.run_to_stop();CHECK(!h.queue().pending&&!h.active().user_events_admitted&&h.active().stop->reason==Stop::model_limit&&h.active().signal_channels->inbound_count()==0u&&h.active().signal_channels->host_peek_outbound()==55u);++cases;}
    {Harness h(variant(b,{il(5,55),wr(28,5),wr(28,5)}));h.start();auto r=h.proc.run(h.p,h.m,12);CHECK(r.cpu.reason==Stop::budget&&h.active().retired==2&&h.active().mailbox_wait&&h.active().mailbox_wait->detail==28&&h.active().signal_channels->host_peek_outbound()==55u&&!h.queue().pending&&!h.active().user_events_admitted);++cases;}
    {Harness h(variant(b,{rd(29,3)}));h.start();auto r=h.proc.run(h.p,h.m,8);CHECK(r.cpu.reason==Stop::budget&&h.active().retired==0&&h.active().context->pc==0xd0&&h.active().mailbox_wait&&h.active().mailbox_wait->detail==29&&!h.queue().pending&&h.active().signal_channels->inbound_count()==0u);++cases;}
    {Harness h(variant(b,send(10)),false);h.run_to_stop();CHECK(!h.queue().pending&&!h.active().user_events_admitted&&h.active().stop->reason==Stop::unsupported&&h.active().signal_channels->inbound_count()==std::nullopt);++cases;}
    std::cout<<"Owned secure user-event mailbox route cases="<<cases<<" checks="<<checks<<" PASS (synthetic guest instruction variants, not original execution)\n";
}
