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
    explicit Harness(std::span<const std::uint8_t> b,bool enabled=true,U count=1):e(load_elf(b,m,{false,true,false,true,true})),proc(e.tls){
    CHECK(e&&e.tls&&!e.process_parameters);
    CHECK(m.enable_large_user_arena());CHECK(proc.enable_spu_resource_limits_reference());CHECK(proc.enable_spu_image_reference());CHECK(proc.enable_spu_group_reference());CHECK(proc.enable_owned_event_queue_reference());CHECK(proc.enable_spu_thread_reference());CHECK(proc.enable_spu_signal_config_reference());CHECK(proc.enable_spu_user_event_connection_reference());CHECK(proc.enable_spu_group_start_reference());CHECK(proc.enable_spu_signal_wait_reference());CHECK(proc.enable_spu_user_event_mailbox_reference());if(enabled)CHECK(proc.enable_spu_thread_exit_reference()&&!proc.enable_spu_thread_exit_reference());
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
    while(p.pc!=0x10730){if(p.pc==0x106b8&&p.gpr[11]==170)p.gpr[4]=count;const auto r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(retired<10000&&r.cpu.reason==Stop::budget);}
    CHECK(retired==4469&&proc.spu_resource_limits()&&proc.spu_image_reference()&&proc.spu_group_reference()&&proc.spu_group_reference()->initialized_threads==1&&proc.spu_group_reference()->count==count);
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
    for(U value:{0u,1u,0x1234u,0xffffu}){Harness h(variant(b,{il(5,value),wr(28,5),0x102}));h.start();auto r=h.proc.run(h.p,h.m,3);CHECK(r.cpu.reason==Stop::budget&&h.active().retired==3&&h.active().stop&&h.active().stop->reason==Stop::signal&&h.active().stop->detail==0x102&&h.active().thread_exit_status==((value&0x8000u)?(value|0xffff0000u):value)&&h.active().signal_channels->outbound_count()==0u&&h.proc.spu_group_reference()->exited_threads==1&&h.proc.spu_group_reference()->completed&&h.proc.spu_group_reference()->started&&!h.queue().pending);const auto pc=h.p.pc;CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&h.p.pc!=pc&&h.active().retired==3);++cases;}
    {Harness h(variant(b,{0x102}));h.run_to_stop();CHECK(h.active().stop->detail==0x102&&!h.active().thread_exit_status&&!h.proc.spu_group_reference()->completed&&!h.proc.spu_group_reference()->exited_threads&&h.active().signal_channels->outbound_count()==0u);++cases;}
    {Harness h(variant(b,{il(5,7),wr(28,5),0x123}));h.run_to_stop();CHECK(h.active().stop->detail==0x123&&!h.active().thread_exit_status&&!h.proc.spu_group_reference()->completed&&h.active().signal_channels->host_peek_outbound()==7u);++cases;}
    {Harness h(variant(b,{il(5,0),wr(28,5),0x102}),false);h.run_to_stop();CHECK(h.active().stop->detail==0x102&&!h.active().thread_exit_status&&!h.proc.spu_group_reference()->completed&&h.active().signal_channels->host_peek_outbound()==0u);++cases;}
    {auto code=send(10,true,false);code.push_back(il(5,7));code.push_back(wr(28,5));code.push_back(0x102);Harness h(variant(b,code));h.run_to_stop();h.check_event();CHECK(h.active().stop->detail==0x102&&!h.active().thread_exit_status&&h.active().signal_channels->inbound_count()==1u&&h.active().signal_channels->host_peek_outbound()==7u&&!h.proc.spu_group_reference()->completed);++cases;}
    {Harness h(variant(b,{il(5,17),wr(28,5),0x102}),true,2);h.p.pc=0x106f0;h.p.gpr[11]=172;h.p.gpr[3]=0xd0100e44;h.p.gpr[4]=0x04000100;h.p.gpr[5]=1;h.p.gpr[6]=0xd0100e20;h.p.gpr[7]=0xd0100e30;h.p.gpr[8]=0xd0100dc0;CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget);h.p.pc=0x10730;h.p.gpr[11]=173;h.p.gpr[3]=0x04000100;h.start();for(unsigned i=0;i<5;++i)CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget);CHECK(h.proc.spu_group_reference()->exited_threads==1&&!h.proc.spu_group_reference()->completed&&h.active().thread_exit_status==17u&&!h.proc.running_spu_references()[1]->thread_exit_status);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&h.proc.spu_group_reference()->exited_threads==2&&h.proc.spu_group_reference()->completed&&h.proc.running_spu_references()[1]->thread_exit_status==17u);++cases;}
    for(U n:{171u,178u}){Harness h(variant(b,{il(5,0),wr(28,5),0x102}));h.start();CHECK(h.proc.run(h.p,h.m,3).cpu.reason==Stop::budget&&h.proc.spu_group_reference()->completed);h.p.pc=0x10730;h.p.gpr[11]=n;h.p.gpr[3]=0x04000100;auto r=h.proc.run(h.p,h.m,1);CHECK(r.cpu.reason==(n==171?Stop::model_limit:Stop::unhandled_syscall)&&h.active().thread_exit_status==0u&&h.active().retired==3&&h.proc.spu_group_reference()->completed);++cases;}
    {Harness h(variant(b,{il(5,0),wr(28,5),0x102}));h.start();CHECK(h.proc.run(h.p,h.m,3).cpu.reason==Stop::budget&&h.proc.spu_group_reference()->completed);h.p.pc=0x10730;h.p.gpr[11]=3;h.p.gpr[3]=0;CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::guest_exit&&!h.proc.spu_group_reference()&&!h.proc.running_spu_references()[0]&&!h.proc.spu_thread_references()[0]&&!h.proc.owned_event_queues()[0]);++cases;}
    std::cout<<"Owned actual STOP0x102 thread-exit cases="<<cases<<" checks="<<checks<<" PASS (synthetic guest instruction variants, not original execution)\n";
}
