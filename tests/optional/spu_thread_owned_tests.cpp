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
    CHECK(m.enable_large_user_arena());CHECK(proc.enable_spu_resource_limits_reference());CHECK(proc.enable_spu_image_reference());CHECK(proc.enable_spu_group_reference());CHECK(proc.enable_owned_event_queue_reference());if(enabled)CHECK(proc.enable_spu_thread_reference()&&!proc.enable_spu_thread_reference());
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
    while(p.pc!=0x106f0){if(p.pc==0x106b8&&p.gpr[11]==170)p.gpr[4]=count;const auto r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(retired<10000&&r.cpu.reason==Stop::budget);}
    CHECK(retired==2155&&proc.spu_resource_limits()&&proc.spu_image_reference()&&proc.spu_group_reference()&&!proc.spu_group_reference()->initialized_threads&&proc.spu_group_reference()->count==count);
    CHECK(p.gpr[3]==0xd0100e44&&p.gpr[4]==0x04000100&&!p.gpr[5]&&p.gpr[6]==0xd0100e20&&p.gpr[7]==0xd0100e30&&p.gpr[8]==0xd0100dc0);
    }
    unsigned live(){unsigned n=0;for(auto& t:proc.spu_thread_references())if(t)++n;return n;}
    std::array<U,6> ids(){std::array<U,6> r{};unsigned i=0;for(auto& t:proc.spu_thread_references()){if(t)r[i]=t->id;++i;}return r;}
    void valid(){const auto old=p.gpr;const auto avail=m.user_memory_size().available;const auto n=live();const auto r=proc.run(p,m,1);
        CHECK(r.cpu.reason==Stop::budget&&p.gpr[3]==0&&live()==n+1&&m.user_memory_size().available==avail&&proc.spu_group_reference()->initialized_threads==live());
        const auto& t=*proc.spu_thread_references()[old[5]];CHECK(t.id==((n<<24)|0x100u)&&t.group_id==old[4]&&t.slot==old[5]&&t.image_id==proc.spu_image_reference()->id&&t.entry==0xd0&&t.context&&t.option==0&&m.read(old[3],4)==t.id);
        for(unsigned i=0;i<4;++i)CHECK(t.arguments[i]==m.read(old[8]+8*i,8));CHECK(t.context->pc==0);for(auto reg:t.context->gpr)for(auto lane:reg)CHECK(!lane);
        Memory independent(Spu::local_size);const auto loaded=load_spu_elf(m.spu_image_backing().first(proc.spu_image_reference()->elf_bytes),independent);CHECK(loaded&&loaded.entry==t.entry);
        for(unsigned i=0;i<Spu::local_size;++i)CHECK(t.context->local.read(i,1)==independent.read(i,1));
        CHECK(proc.spu_image_reference()&&proc.spu_group_reference()&&proc.owned_event_queues()[0]&&!proc.owned_event_queues()[0]->pending);auto expected=old;expected[3]=0;CHECK(expected==p.gpr);}
    void refuse(Stop expected=Stop::model_limit){const auto old=p.gpr;const auto avail=m.user_memory_size().available;std::array<U,128> guard{};for(unsigned i=0;i<128;++i)guard[i]=m.read(0xd0100dc0+i,1);const auto before=ids();const auto r=proc.run(p,m,1);CHECK(r.cpu.reason==expected&&p.gpr==old&&r.cpu.retired==1);CHECK(m.user_memory_size().available==avail&&ids()==before&&proc.spu_group_reference()->initialized_threads==live());for(unsigned i=0;i<128;++i)CHECK(guard[i]==m.read(0xd0100dc0+i,1));CHECK(proc.spu_image_reference()&&proc.spu_group_reference()&&proc.owned_event_queues()[0]&&!proc.owned_event_queues()[0]->pending);}
    void init(U slot){p.pc=0x106f0;p.gpr[11]=172;p.gpr[3]=0xd0100e44;p.gpr[4]=0x04000100;p.gpr[5]=slot;p.gpr[6]=0xd0100e20;p.gpr[7]=0xd0100e30;p.gpr[8]=0xd0100dc0;}
    void call(U number,U arg){p.pc=0x106f0;p.gpr[11]=number;p.gpr[3]=arg;}
    U close_trap(){for(U a=PrxImports::arena;a<PrxImports::arena+PrxImports::capacity*PrxImports::stride;a+=4){auto* imp=proc.imports().at_trap(a);if(imp&&imp->nid==0xe0da8efd)return a;}return 0;}
};
int main(int argc,char** argv){CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};unsigned cases=0;
    {Harness h(b,false);h.refuse(Stop::unhandled_syscall);++cases;}
    for(auto invalid:{std::pair<unsigned,U>{3,0},{3,0xd0100e45},{3,0x10000040},{3,0xd0100e20},{3,0xd0100e30},{3,0xd0100dc0},{3,UINT64_MAX},{4,0},{4,0x04000200},{4,0x104000100ull},{5,1},{5,6},{5,UINT64_MAX},{6,0},{6,0xd0100e24},{6,0xd0100e30},{6,UINT64_MAX},{7,0},{7,0xd0100e31},{7,0xd0100e20},{7,0x10000040},{7,UINT64_MAX},{8,0},{8,0xd0100dc4},{8,0xd0100e20},{8,0x10000040},{8,UINT64_MAX}}){Harness h(b);h.p.gpr[invalid.first]=invalid.second;h.refuse();++cases;}
    for(unsigned field=0;field<4;++field){Harness h(b);auto old=h.m.read(0xd0100e20+4*field,4);h.m.write(0xd0100e20+4*field,4,old^1);h.refuse();++cases;}
    for(auto mutation:{std::pair<unsigned,U>{4,129},{4,8},{4,10},{4,0},{0,0},{0,0x20000000},{0,0xd0100e00},{8,1},{8,2},{8,UINT32_MAX}}){Harness h(b);h.m.write(0xd0100e30+mutation.first,4,mutation.second);h.refuse();++cases;}
    {Harness h(b);h.m.write(0xd0100e30,4,0);h.m.write(0xd0100e34,4,0);h.valid();CHECK(h.proc.spu_thread_references()[0]->name_size==0);++cases;}
    {Harness h(b);for(unsigned i=0;i<4;++i)h.m.write(0xd0100dc0+8*i,8,0xfedcba9876543210ull+i);h.valid();for(unsigned i=0;i<4;++i)CHECK(h.proc.spu_thread_references()[0]->arguments[i]==0xfedcba9876543210ull+i);++cases;}
    {Harness h(b);h.valid();h.init(0);h.refuse();++cases;}
    {Harness h(b,true,6);for(U n:{5u,3u,1u,4u,0u,2u}){h.init(n);h.valid();}CHECK(h.live()==6&&h.proc.spu_group_reference()->initialized_threads==6);for(unsigned i=0;i<6;++i)for(unsigned j=0;j<i;++j)CHECK(h.proc.spu_thread_references()[i]->context.get()!=h.proc.spu_thread_references()[j]->context.get());h.init(5);h.refuse();++cases;}
    {Harness h(b,true,6);h.init(4);h.valid();h.init(4);h.refuse();++cases;}
    {Harness h(b);h.valid();h.p.pc=h.close_trap();CHECK(h.p.pc);h.p.gpr[3]=0xd0100e20;h.refuse();++cases;}
    {Harness h(b);h.valid();const auto available=h.m.user_memory_size().available;h.call(171,0x04000100);const auto r=h.proc.run(h.p,h.m,1);CHECK(r.cpu.reason==Stop::budget&&!h.live()&&!h.proc.spu_group_reference()&&h.m.spu_group_context_backing().empty()&&h.m.user_memory_size().available==available+262144&&h.proc.spu_image_reference());h.p.pc=h.close_trap();h.p.gpr[3]=0xd0100e20;CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&!h.proc.spu_image_reference()&&h.m.spu_image_backing().empty()&&h.m.user_memory_size().available==available+262144+65536);++cases;}
    {Harness h(b);h.valid();h.call(3,0);const auto r=h.proc.run(h.p,h.m,1);CHECK(r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&h.live()==0&&!h.proc.spu_group_reference()&&!h.proc.spu_image_reference()&&!h.proc.owned_event_queues()[0]);++cases;}
    {Harness h(b);Ppu foreign=h.p;Memory other(1u<<20);const auto available=h.m.user_memory_size().available;CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.proc.run(h.p,other,1).cpu.reason==Stop::model_limit&&!h.live()&&h.m.user_memory_size().available==available);h.valid();++cases;}
    for(U n:{173u,178u,187u}){Harness h(b);h.valid();h.call(n,n==187?0x100:0x04000100);h.refuse(Stop::unhandled_syscall);++cases;}
    std::cout<<"Owned dormant-thread mutation/lifecycle cases="<<cases<<" checks="<<checks<<" (not original execution) PASS\n";
}
