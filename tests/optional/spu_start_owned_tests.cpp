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
    CHECK(m.enable_large_user_arena());CHECK(proc.enable_spu_resource_limits_reference());CHECK(proc.enable_spu_image_reference());CHECK(proc.enable_spu_group_reference());CHECK(proc.enable_owned_event_queue_reference());CHECK(proc.enable_spu_thread_reference());CHECK(proc.enable_spu_signal_config_reference());CHECK(proc.enable_spu_user_event_connection_reference());if(enabled)CHECK(proc.enable_spu_group_start_reference()&&!proc.enable_spu_group_start_reference());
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
    void call(U number,U a){p.pc=0x10730;p.gpr[11]=number;p.gpr[3]=a;}
    void refuse(Stop expected=Stop::model_limit){const auto old=p.gpr;const auto available=m.user_memory_size().available;const auto* dormant=proc.spu_thread_references()[0]->context.get();CHECK(dormant&&!proc.spu_group_reference()->started);const auto r=proc.run(p,m,1);CHECK(r.cpu.reason==expected&&p.gpr==old&&r.cpu.retired==1&&!proc.spu_group_reference()->started&&!proc.running_spu_references()[0]&&proc.spu_thread_references()[0]->context.get()==dormant&&m.user_memory_size().available==available&&proc.owned_event_queues()[0]->ports==1&&!proc.owned_event_queues()[0]->pending);}
    void start(){const auto old=p.gpr;const auto available=m.user_memory_size().available;const auto r=proc.run(p,m,1);CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==1&&proc.spu_group_reference()->started&&m.user_memory_size().available==available&&proc.owned_event_queues()[0]->ports==1&&!proc.owned_event_queues()[0]->pending);auto wanted=old;wanted[3]=0;CHECK(p.gpr==wanted);for(unsigned i=0;i<proc.spu_group_reference()->count;++i){const auto& a=*proc.running_spu_references()[i];CHECK(a.context&&!a.retired&&!a.stop&&a.context->pc==0xd0&&!proc.spu_thread_references()[i]->context);CHECK((a.context->gpr[1]==Spu::Quad{0x3fff0,0,0,0}));}}
    std::pair<U,Result> finish(U quantum){U retired=0;Lv2Result r{};do{r=proc.run(p,m,quantum);retired+=r.cpu.retired;CHECK(retired<1000);}while(r.cpu.reason==Stop::budget);auto& a=*proc.running_spu_references()[0];CHECK(r.cpu.reason==Stop::model_limit&&a.stop&&a.stop->reason==Stop::channel_fault&&a.stop->pc==0x90&&a.stop->opcode==0x01a00185&&a.stop->detail==3&&a.retired==141&&retired==141&&p.pc==0x13994&&!proc.owned_event_queues()[0]->pending);return {retired,*a.stop};}
};
int main(int argc,char** argv){CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};unsigned cases=0;
    {Harness h(b,false);h.refuse(Stop::unhandled_syscall);++cases;}
    for(U id:{0ull,0x04000200ull,0x104000100ull,static_cast<unsigned long long>(UINT64_MAX)}){Harness h(b);h.call(173,id);h.refuse();++cases;}
    {Harness h(b,true,2);h.refuse();++cases;}
    {Harness h(b,true,1,true);h.refuse();++cases;}
    {auto modified=b;auto put=[](auto& v,U pos,U value){for(unsigned i=0;i<4;++i)v[pos+3-i]=static_cast<std::uint8_t>(value>>(i*8));};const U ph=0x40040+52;CHECK(read(b,ph,4)==1&&read(b,ph+4,4)==0x100);put(modified,ph+4,0x180);put(modified,ph+8,0x80);put(modified,ph+12,0x80);put(modified,ph+16,0x7c0);put(modified,ph+20,0x7c0);Harness h(modified);CHECK(h.proc.spu_image_reference()->segments[0].ls==0x80);h.refuse();++cases;}
    {Harness h(b);Ppu foreign=h.p;Memory other(1u<<20);CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.proc.run(h.p,other,1).cpu.reason==Stop::model_limit&&!h.proc.spu_group_reference()->started);h.start();CHECK(h.proc.run(h.p,h.m,0).cpu.retired==0&&!h.proc.running_spu_references()[0]->retired);++cases;}
    {Harness h(b);h.start();h.call(173,0x04000100);const auto* active=h.proc.running_spu_references()[0]->context.get();CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::model_limit&&h.proc.spu_group_reference()->started&&h.proc.running_spu_references()[0]->context.get()==active&&h.proc.running_spu_references()[0]->retired==1);++cases;}
    {Harness h(b);h.start();h.call(171,0x04000100);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::model_limit&&h.proc.running_spu_references()[0]->retired==1&&h.proc.spu_group_reference()->started);++cases;}
    {Harness h(b);h.start();auto a=h.finish(1);Harness other(b);other.start();auto c=other.finish(1000);CHECK(a.first==c.first&&a.second.pc==c.second.pc&&a.second.opcode==c.second.opcode&&a.second.retired==c.second.retired);const auto& one=*h.proc.running_spu_references()[0]->context;const auto& two=*other.proc.running_spu_references()[0]->context;CHECK(one.gpr==two.gpr&&one.pc==two.pc);for(unsigned i=0;i<Spu::local_size;++i)CHECK(one.local.read(i,1)==two.local.read(i,1));const auto n=h.proc.running_spu_references()[0]->retired;CHECK(h.proc.run(h.p,h.m,100).cpu.retired==0&&h.proc.running_spu_references()[0]->retired==n);++cases;}
    {Harness h(b,true,2);h.p.pc=0x106f0;h.p.gpr[11]=172;h.p.gpr[3]=0xd0100e44;h.p.gpr[4]=0x04000100;h.p.gpr[5]=1;h.p.gpr[6]=0xd0100e20;h.p.gpr[7]=0xd0100e30;h.p.gpr[8]=0xd0100dc0;CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget);h.call(173,0x04000100);h.start();CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&h.proc.running_spu_references()[0]->retired==1&&!h.proc.running_spu_references()[1]->retired);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&h.proc.running_spu_references()[0]->retired==1&&h.proc.running_spu_references()[1]->retired==1);++cases;}
    std::cout<<"Owned group start/cooperative execution cases="<<cases<<" checks="<<checks<<" PASS (not original execution)\n";
}
