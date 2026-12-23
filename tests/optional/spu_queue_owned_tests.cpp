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
    explicit Harness(std::span<const std::uint8_t> b,bool enabled=true):e(load_elf(b,m,{false,true,false,true,true})),proc(e.tls){
    CHECK(e&&e.tls&&!e.process_parameters);
    CHECK(m.enable_large_user_arena());CHECK(proc.enable_spu_resource_limits_reference());CHECK(proc.enable_spu_image_reference());CHECK(proc.enable_spu_group_reference());if(enabled)CHECK(proc.enable_owned_event_queue_reference()&&!proc.enable_owned_event_queue_reference());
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
    while(p.pc!=0x106d0){const auto r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(retired<10000&&r.cpu.reason==Stop::budget);}
    CHECK(retired==2147&&proc.spu_resource_limits()&&proc.spu_image_reference()&&proc.spu_group_reference()&&!proc.spu_group_reference()->initialized_threads);
    CHECK(p.gpr[3]==0xd0100e3c&&p.gpr[4]==0xd0100e10&&p.gpr[5]==0x4242&&p.gpr[6]==16);
    }
    unsigned live(){unsigned n=0;for(auto& q:proc.owned_event_queues())if(q)++n;return n;}
    std::array<U,4> ids(){std::array<U,4> r{};unsigned i=0;for(auto& q:proc.owned_event_queues()){if(q)r[i]=q->id;++i;}return r;}
    void valid(){const auto old=p.gpr;const auto avail=m.user_memory_size().available;const auto n=live();const auto r=proc.run(p,m,1);
        CHECK(r.cpu.reason==Stop::budget&&p.gpr[3]==0&&live()==n+1&&m.user_memory_size().available==avail);
        bool found=false;for(auto& q:proc.owned_event_queues())if(q&&q->id==m.read(old[3],4)){CHECK(!found);found=true;CHECK(q->protocol==m.read(old[4],4)&&q->type==m.read(old[4]+4,4)&&q->key==old[5]&&q->capacity==old[6]&&q->storage.size()==old[6]&&!q->pending&&!q->waiters&&!q->ports);for(auto& evt:q->storage)for(auto field:evt)CHECK(!field);for(unsigned i=0;i<8;++i)CHECK(q->name[i]==m.read(old[4]+8+i,1));}
        CHECK(found&&proc.spu_image_reference()&&proc.spu_group_reference()&&!proc.spu_group_reference()->initialized_threads);auto expected=old;expected[3]=0;CHECK(expected==p.gpr);}
    void refuse(Stop expected=Stop::model_limit){const auto old=p.gpr;const auto avail=m.user_memory_size().available;std::array<U,80> guard{};for(unsigned i=0;i<80;++i)guard[i]=m.read(0xd0100df8+i,1);const auto before=ids();const auto r=proc.run(p,m,1);CHECK(r.cpu.reason==expected&&p.gpr==old&&r.cpu.retired==1);CHECK(m.user_memory_size().available==avail&&ids()==before);for(unsigned i=0;i<80;++i)CHECK(guard[i]==m.read(0xd0100df8+i,1));for(auto& q:proc.owned_event_queues())if(q){CHECK(!q->pending&&!q->waiters&&!q->ports&&q->storage.size()==q->capacity);for(auto& evt:q->storage)for(auto field:evt)CHECK(!field);}CHECK(proc.spu_image_reference()&&proc.spu_group_reference()&&!proc.spu_group_reference()->initialized_threads);}
    void create(U key,U cap=16){p.pc=0x106d0;p.gpr[11]=128;p.gpr[3]=0xd0100e3c;p.gpr[4]=0xd0100e10;p.gpr[5]=key;p.gpr[6]=cap;}
    void call(U number,U arg,U mode=0){p.pc=0x106d0;p.gpr[11]=number;p.gpr[3]=arg;p.gpr[4]=mode;}
};
int main(int argc,char** argv){CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};unsigned cases=0;
    {Harness h(b,false);h.refuse(Stop::unhandled_syscall);++cases;}
    for(U protocol:{1u,2u})for(U type:{1u,2u})for(U size=1;size<=127;++size){Harness h(b);h.m.write(0xd0100e10,4,protocol);h.m.write(0xd0100e14,4,type);h.p.gpr[6]=size;h.valid();++cases;}
    for(auto invalid:{std::pair<unsigned,U>{3,0},{3,0xd0100e3d},{3,0x10000040},{3,0xd0100e10},{3,UINT64_MAX},{4,0},{4,0xd0100e11},{4,0x10000040},{4,0xd0100e3c},{4,UINT64_MAX},{6,0},{6,128},{6,UINT64_MAX},{6,0x100000010ull}}){Harness h(b);h.p.gpr[invalid.first]=invalid.second;h.refuse();++cases;}
    for(auto mutation:{std::pair<unsigned,U>{0,0},{0,3},{0,0xffffffff},{4,0},{4,3},{4,0xffffffff}}){Harness h(b);h.m.write(0xd0100e10+mutation.first,4,mutation.second);h.refuse();++cases;}
    {Harness h(b);h.valid();h.create(0x4242);h.refuse();++cases;}
    {Harness h(b);for(unsigned i=0;i<4;++i){h.create(0,127);h.valid();}CHECK(h.live()==4);h.create(0,127);h.refuse();++cases;}
    {Harness h(b);h.valid();const auto id=h.ids()[0];h.call(129,id);const auto r=h.proc.run(h.p,h.m,1);CHECK(r.cpu.reason==Stop::budget&&h.live()==0&&h.p.gpr[3]==0);h.create(0x4242);h.valid();CHECK(h.ids()[0]==id+1);h.call(129,id);h.refuse();++cases;}
    {Harness h(b);h.valid();h.call(129,h.ids()[0],1);h.refuse();++cases;}
    {Harness h(b);h.valid();h.call(129,h.ids()[0],UINT64_MAX);h.refuse();++cases;}
    {Harness h(b);h.call(129,0x8d010000);h.refuse();++cases;}
    {Harness h(b);h.valid();h.call(129,0x8d000001);h.refuse();++cases;}
    {Harness h(b);Ppu foreign=h.p;Memory foreign_mem(1u<<20);const auto available=h.m.user_memory_size().available;CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.proc.run(h.p,foreign_mem,1).cpu.reason==Stop::model_limit&&!h.live()&&h.m.user_memory_size().available==available);h.valid();++cases;}
    for(U n:{130u,131u,133u,134u,136u,137u,138u,139u,140u}){Harness h(b);h.valid();h.call(n,h.ids()[0]);h.refuse(Stop::unhandled_syscall);++cases;}
    {Harness h(b);h.valid();h.call(3,0);const auto r=h.proc.run(h.p,h.m,1);CHECK(r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&h.live()==0&&!h.proc.spu_group_reference()&&!h.proc.spu_image_reference());++cases;}
    std::cout<<"Owned empty-queue mutation/lifecycle cases="<<cases<<" checks="<<checks<<" (not original execution) PASS\n";
}
