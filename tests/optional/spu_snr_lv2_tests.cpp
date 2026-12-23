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
    explicit Harness(std::span<const std::uint8_t> b,bool enabled=true,U count=1,bool nonzero=false):e(load_elf(b,m,{false,true,false,true,true})),proc(e.tls){
    CHECK(e&&e.tls&&!e.process_parameters);
    CHECK(m.enable_large_user_arena());CHECK(proc.enable_spu_resource_limits_reference());CHECK(proc.enable_spu_image_reference());CHECK(proc.enable_spu_group_reference());CHECK(proc.enable_owned_event_queue_reference());CHECK(proc.enable_spu_thread_reference());CHECK(proc.enable_spu_signal_config_reference());CHECK(proc.enable_spu_user_event_connection_reference());CHECK(proc.enable_spu_group_start_reference());if(enabled)CHECK(proc.enable_spu_signal_wait_reference()&&!proc.enable_spu_signal_wait_reference());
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
    while(p.pc!=0x10730){if(p.pc==0x106b8&&p.gpr[11]==170)p.gpr[4]=count;if(nonzero&&p.pc==0x106f0&&p.gpr[11]==172)m.write(p.gpr[8],8,1);const auto r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(retired<10000&&r.cpu.reason==Stop::budget);}
    CHECK(retired==4469&&proc.spu_resource_limits()&&proc.spu_image_reference()&&proc.spu_group_reference()&&proc.spu_group_reference()->initialized_threads==1&&proc.spu_group_reference()->count==count);
    CHECK(p.gpr[3]==0x04000100&&p.gpr[11]==173&&proc.spu_thread_references()[0]&&!proc.spu_thread_references()[0]->signal_config&&proc.owned_event_queues()[0]->ports==1);
    }
    void call(U number,U a,U b=0,U c=0){p.pc=0x10750;p.gpr[11]=number;p.gpr[3]=a;p.gpr[4]=b;p.gpr[5]=c;}
    void start_wait(){auto r=proc.run(p,m,1);CHECK(r.cpu.reason==Stop::budget&&proc.spu_group_reference()->started);U retired=0;do{r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(retired<1000&&r.cpu.reason==Stop::budget);}while(!proc.running_spu_references()[0]->signal_wait);auto& active=*proc.running_spu_references()[0];CHECK(active.retired==141&&active.signal_wait->pc==0x90&&active.signal_wait->detail==3&&active.context->pc==0x90&&active.signal_channels->signal_count(0)==0u&&!active.stop&&!active.signal_reads&&!active.signal_writes);}
    void refuse(U id,U index,U value){call(184,id,index,value);const auto regs=p.gpr;const auto& a=*proc.running_spu_references()[0];const auto cpu=*a.context;const auto count=a.retired;const auto avail=m.user_memory_size().available;const auto r=proc.run(p,m,1);CHECK(r.cpu.reason==Stop::model_limit&&r.cpu.retired==1&&p.gpr==regs&&a.retired==count&&a.context->gpr==cpu.gpr&&a.context->pc==cpu.pc&&a.context->local.flat_bytes_equal(cpu.local)&&a.signal_wait&&a.signal_channels->signal_count(0)==0u&&a.signal_channels->signal_count(1)==0u&&!a.signal_reads&&!a.signal_writes&&m.user_memory_size().available==avail);}
};
int main(int argc,char** argv){CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};unsigned cases=0;
    for(U id:{0ull,0x04000100ull,0x101ull,0x100000100ull,static_cast<unsigned long long>(UINT64_MAX)}){Harness h(b);h.start_wait();h.refuse(id,0,11);++cases;}
    for(U index:{2ull,0x100000001ull,static_cast<unsigned long long>(UINT64_MAX)}){Harness h(b);h.start_wait();h.refuse(0x100,index,11);++cases;}
    for(U value:{0x100000000ull,static_cast<unsigned long long>(UINT64_MAX)}){Harness h(b);h.start_wait();h.refuse(0x100,0,value);++cases;}
    {Harness h(b);h.start_wait();auto& a=*h.proc.running_spu_references()[0];const auto before=*a.context;auto ppu=h.p.pc;CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&h.p.pc!=ppu&&a.retired==141&&a.context->pc==0x90&&a.context->gpr==before.gpr&&a.context->local.flat_bytes_equal(before.local));h.call(184,0x100,1,77);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&a.retired==141&&a.signal_channels->host_peek_signal(1)==77u&&a.signal_wait);h.call(184,0x100,0,0);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&a.retired==141&&a.signal_channels->host_peek_signal(0)==0u&&a.signal_channels->signal_count(0)==1u);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&a.retired==142&&!a.signal_wait&&a.context->gpr[5][0]==0&&a.signal_channels->signal_count(0)==0u&&a.signal_channels->host_peek_signal(1)==77u&&a.signal_reads==1&&a.signal_writes==2&&!h.proc.owned_event_queues()[0]->pending);++cases;}
    {Harness h(b);h.start_wait();auto& a=*h.proc.running_spu_references()[0];Ppu foreign=h.p;Memory other(1u<<20);CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.proc.run(h.p,other,1).cpu.reason==Stop::model_limit&&a.retired==141&&!a.signal_writes);++cases;}
    {Harness h(b,false);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget);auto r=h.proc.run(h.p,h.m,1000);CHECK(r.cpu.reason==Stop::model_limit&&h.proc.running_spu_references()[0]->stop&&h.proc.running_spu_references()[0]->stop->reason==Stop::channel_fault);++cases;}
    std::cout<<"Owned raw184 signal write / cooperative block cases="<<cases<<" checks="<<checks<<" PASS (not original execution)\n";
}
