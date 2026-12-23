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
    CHECK(m.enable_large_user_arena());CHECK(proc.enable_spu_resource_limits_reference());CHECK(proc.enable_spu_image_reference());CHECK(proc.enable_spu_group_reference());CHECK(proc.enable_owned_event_queue_reference());CHECK(proc.enable_spu_thread_reference());CHECK(proc.enable_spu_signal_config_reference());if(enabled)CHECK(proc.enable_spu_user_event_connection_reference()&&!proc.enable_spu_user_event_connection_reference());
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
    while(p.pc!=0x10718){if(p.pc==0x106b8&&p.gpr[11]==170)p.gpr[4]=count;const auto r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(retired<10000&&r.cpu.reason==Stop::budget);}
    CHECK(retired==2165&&proc.spu_resource_limits()&&proc.spu_image_reference()&&proc.spu_group_reference()&&proc.spu_group_reference()->initialized_threads==1&&proc.spu_group_reference()->count==count);
    CHECK(p.gpr[3]==0x100&&p.gpr[4]==0x8d010000&&p.gpr[5]==1&&p.gpr[6]==10&&proc.spu_thread_references()[0]&&!proc.spu_thread_references()[0]->signal_config);
    }
    void call(U number,U a,U b=0,U c=0,U d=0){p.pc=0x10718;p.gpr[11]=number;p.gpr[3]=a;p.gpr[4]=b;p.gpr[5]=c;p.gpr[6]=d;}
    std::array<std::array<std::uint32_t,64>,6> attachments(){std::array<std::array<std::uint32_t,64>,6> r{};unsigned i=0;for(auto& t:proc.spu_thread_references()){if(t)r[i]=t->user_event_connections;++i;}return r;}
    std::array<U,4> refs(){std::array<U,4> r{};unsigned i=0;for(auto& q:proc.owned_event_queues()){if(q)r[i]=q->ports;++i;}return r;}
    void check_context(){for(auto& t:proc.spu_thread_references())if(t){CHECK(t->context&&t->entry==0xd0&&!t->context->pc);for(auto reg:t->context->gpr)for(auto lane:reg)CHECK(!lane);Memory expected(Spu::local_size);auto loaded=load_spu_elf(m.spu_image_backing().first(proc.spu_image_reference()->elf_bytes),expected);CHECK(loaded&&loaded.entry==t->entry);for(unsigned i=0;i<Spu::local_size;++i)CHECK(t->context->local.read(i,1)==expected.read(i,1));}for(auto& q:proc.owned_event_queues())if(q){CHECK(!q->pending&&!q->waiters);for(auto& e:q->storage)for(auto v:e)CHECK(!v);}}
    void run_connection(U number,U tid,U qid,U type,U port,bool valid,Stop failure=Stop::model_limit){if(number==191)call(number,tid,qid,type,port);else call(number,tid,type,port);const auto old=p.gpr;const auto avail=m.user_memory_size().available;auto before=attachments();auto prior=refs();std::array<U,128> guard{};for(unsigned i=0;i<128;++i)guard[i]=m.read(0xd0100dc0+i,1);const auto r=proc.run(p,m,1);CHECK(r.cpu.reason==(valid?Stop::budget:failure)&&r.cpu.retired==1&&m.user_memory_size().available==avail);auto regs=old;if(valid)regs[3]=0;CHECK(p.gpr==regs);
        if(valid)for(unsigned i=0;i<6;++i)if(proc.spu_thread_references()[i]&&proc.spu_thread_references()[i]->id==tid){U key=number==191?qid:before[i][port];before[i][port]=number==191?static_cast<std::uint32_t>(qid):0;for(unsigned j=0;j<4;++j)if(proc.owned_event_queues()[j]&&proc.owned_event_queues()[j]->id==key){if(number==191)++prior[j];else --prior[j];}}
        CHECK(attachments()==before&&refs()==prior);for(unsigned i=0;i<128;++i)CHECK(m.read(0xd0100dc0+i,1)==guard[i]);for(auto& q:proc.owned_event_queues())if(q)CHECK(!q->pending&&!q->waiters);}
    void connect(U tid,U qid,U port,bool ok=true){run_connection(191,tid,qid,1,port,ok);}
    void disconnect(U tid,U port,bool ok=true){run_connection(192,tid,0,1,port,ok);}
    U second_queue(U type){m.write(0xd0100e14,4,type);call(128,0xd0100e3c,0xd0100e10,0x4444,16);CHECK(proc.run(p,m,1).cpu.reason==Stop::budget);return m.read(0xd0100e3c,4);}
};
int main(int argc,char** argv){CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};unsigned cases=0;
    {Harness h(b,false);h.run_connection(191,0x100,0x8d010000,1,10,false,Stop::unhandled_syscall);++cases;}
    {Harness h(b,false);h.run_connection(192,0x100,0,1,10,false,Stop::unhandled_syscall);++cases;}
    {Harness h(b);for(U n=0;n<64;++n)h.connect(0x100,0x8d010000,n);CHECK(h.refs()[0]==64);h.check_context();for(U n=0;n<64;++n)h.disconnect(0x100,n);CHECK(!h.refs()[0]);h.check_context();++cases;}
    for(U id:{0ull,0x101ull,0x04000100ull,0x100000100ull,static_cast<unsigned long long>(UINT64_MAX)}){Harness h(b);h.connect(id,0x8d010000,10,false);h.check_context();++cases;}
    for(U q:{0ull,0x8d000001ull,0x8d010001ull,0x18d010000ull,static_cast<unsigned long long>(UINT64_MAX)}){Harness h(b);h.connect(0x100,q,10,false);++cases;}
    for(U type:{0ull,2ull,3ull,0x100000001ull,static_cast<unsigned long long>(UINT64_MAX)}){Harness h(b);h.run_connection(191,0x100,0x8d010000,type,10,false);++cases;}
    for(U port:{64ull,255ull,0x100000001ull,static_cast<unsigned long long>(UINT64_MAX)}){Harness h(b);h.connect(0x100,0x8d010000,port,false);++cases;}
    {Harness h(b);h.connect(0x100,0x8d010000,10);h.connect(0x100,0x8d010000,10,false);h.check_context();++cases;}
    {Harness h(b);h.disconnect(0x100,10,false);++cases;}
    {Harness h(b);auto q=h.second_queue(1);h.connect(0x100,0x8d010000,10);h.connect(0x100,q,11);CHECK(h.refs()[0]==1&&h.refs()[1]==1);h.disconnect(0x100,10);h.disconnect(0x100,11);CHECK(!h.refs()[0]&&!h.refs()[1]);h.check_context();++cases;}
    {Harness h(b);auto q=h.second_queue(2);h.connect(0x100,q,10,false);++cases;}
    {Harness h(b);h.connect(0x100,0x8d010000,10);h.call(129,0x8d010000,0);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::model_limit&&h.refs()[0]==1);++cases;}
    {Harness h(b);h.connect(0x100,0x8d010000,10);h.disconnect(0x100,10);h.call(129,0x8d010000,0);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&!h.proc.owned_event_queues()[0]);h.connect(0x100,0x8d010000,10,false);++cases;}
    {Harness h(b);h.connect(0x100,0x8d010000,10);h.connect(0x100,0x8d010000,11);h.call(171,0x04000100);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&!h.proc.spu_thread_references()[0]&&!h.refs()[0]);h.call(129,0x8d010000,0);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&!h.proc.owned_event_queues()[0]);++cases;}
    {Harness h(b);h.connect(0x100,0x8d010000,10);h.call(3,0);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::guest_exit&&!h.proc.spu_thread_references()[0]&&!h.proc.owned_event_queues()[0]);++cases;}
    {Harness h(b);Ppu foreign=h.p;Memory other(1u<<20);CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.proc.run(h.p,other,1).cpu.reason==Stop::model_limit&&!h.refs()[0]);h.connect(0x100,0x8d010000,10);h.check_context();++cases;}
    {Harness h(b);h.connect(0x100,0x8d010000,10);h.run_connection(192,0x100,0,2,10,false);++cases;}
    {Harness h(b,true,2);h.call(172,0xd0100e44,0x04000100,1,0xd0100e20);h.p.gpr[7]=0xd0100e30;h.p.gpr[8]=0xd0100dc0;CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget);h.connect(0x100,0x8d010000,10);h.connect(0x01000100,0x8d010000,10);CHECK(h.refs()[0]==2);h.disconnect(0x100,10);CHECK(h.refs()[0]==1&&h.proc.spu_thread_references()[1]->user_event_connections[10]==0x8d010000);h.check_context();++cases;}
    std::cout<<"Owned user event attachment/detach cases="<<cases<<" checks="<<checks<<" PASS (not original execution)\n";
}
