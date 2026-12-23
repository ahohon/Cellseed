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
    CHECK(m.enable_large_user_arena());CHECK(proc.enable_spu_resource_limits_reference());CHECK(proc.enable_spu_image_reference());if(enabled)CHECK(proc.enable_spu_group_reference()&&!proc.enable_spu_group_reference());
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
    while(p.pc!=0x106b8){const auto r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(retired<10000&&r.cpu.reason==Stop::budget);}
    CHECK(retired==2141&&proc.spu_resource_limits()&&proc.spu_image_reference()&&!proc.spu_group_reference()&&m.spu_group_context_backing().empty());
    CHECK(p.gpr[3]==0xd0100e40&&p.gpr[4]==1&&p.gpr[5]==100&&p.gpr[6]==0xd0100e00);
    }
    void valid(){const auto old=p.gpr;const auto avail=m.user_memory_size().available;const auto r=proc.run(p,m,1);
        CHECK(r.cpu.reason==Stop::budget&&proc.spu_group_reference()&&p.gpr[3]==0);
        const auto& g=*proc.spu_group_reference();CHECK(g.count==old[4]&&g.priority==old[5]&&!g.initialized_threads&&g.context_bytes==old[4]*262144&&m.spu_group_context_backing().size()==g.context_bytes&&m.user_memory_size().available==avail-g.context_bytes&&m.read(old[3],4)==g.id);auto expected=old;expected[3]=0;CHECK(expected==p.gpr);for(auto b:m.spu_group_context_backing())CHECK(!b);CHECK(proc.spu_image_reference()&&m.spu_image_backing().size()==65536);}
    void refuse(Stop expected=Stop::model_limit){const auto old=p.gpr;const auto avail=m.user_memory_size().available;std::array<U,80> guard{};for(unsigned i=0;i<80;++i)guard[i]=m.read(0xd0100df8+i,1);const auto held=m.spu_group_context_backing().size();const auto live=proc.spu_group_reference();const auto r=proc.run(p,m,1);CHECK(r.cpu.reason==expected&&p.gpr==old&&r.cpu.retired==1);CHECK(m.user_memory_size().available==avail&&m.spu_group_context_backing().size()==held&&bool(proc.spu_group_reference())==bool(live));if(live)CHECK(proc.spu_group_reference()->id==live->id);for(unsigned i=0;i<80;++i)CHECK(guard[i]==m.read(0xd0100df8+i,1));CHECK(proc.spu_image_reference()&&m.spu_image_backing().size()==65536);}
    void call(U number,U arg){p.pc=0x106b8;p.gpr[11]=number;p.gpr[3]=arg;}
};
int main(int argc,char** argv){CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};unsigned cases=0;
    {Harness h(b,false);h.refuse(Stop::unhandled_syscall);++cases;}
    for(U count=1;count<=6;++count)for(U prio:{16u,100u,255u}){Harness h(b);h.p.gpr[4]=count;h.p.gpr[5]=prio;h.valid();++cases;}
    for(auto invalid:{std::pair<unsigned,U>{3,0},{3,0xd0100e41},{3,0x10000040},{3,0xd0100e00},{3,UINT64_MAX},{4,0},{4,7},{4,UINT64_MAX},{5,15},{5,256},{5,UINT64_MAX},{6,0},{6,0xd0100e01},{6,0x10000040},{6,0xd0100e40},{6,UINT64_MAX}}){Harness h(b);h.p.gpr[invalid.first]=invalid.second;h.refuse();++cases;}
    for(auto mutation:{std::pair<unsigned,U>{0,129},{0,7},{0,9},{0,0},{4,0},{4,0x20000000},{4,0xd0100e00},{8,1},{8,0x1000}}){Harness h(b);h.m.write(0xd0100e00+mutation.first,4,mutation.second);h.refuse();++cases;}
    {Harness h(b);h.m.write(0xd0100e00,4,0);h.m.write(0xd0100e04,4,0);h.valid();CHECK(h.proc.spu_group_reference()->name_size==0);++cases;}
    {Harness h(b);auto available=h.m.user_memory_size().available;auto address=h.m.allocate_pages(available,0x10000);CHECK(address&&h.m.user_memory_size().available==0);h.refuse();++cases;}
    {Harness h(b);auto before=h.m.user_memory_size().available;h.valid();CHECK(h.proc.spu_group_reference()->id==0x04000100);h.call(171,0x04000100);const auto r=h.proc.run(h.p,h.m,1);CHECK(r.cpu.reason==Stop::budget&&!h.proc.spu_group_reference()&&h.m.spu_group_context_backing().empty()&&h.m.user_memory_size().available==before&&h.p.gpr[3]==0);h.call(170,0xd0100e40);h.p.gpr[4]=6;h.p.gpr[5]=250;h.p.gpr[6]=0xd0100e00;h.valid();CHECK(h.proc.spu_group_reference()->id==0x04000200);h.call(171,0x04000100);h.refuse();++cases;}
    {Harness h(b);h.valid();h.call(170,0xd0100e40);h.p.gpr[4]=1;h.p.gpr[5]=100;h.p.gpr[6]=0xd0100e00;h.refuse();++cases;}
    {Harness h(b);h.call(171,0x04000100);h.refuse();++cases;}
    {Harness h(b);h.valid();h.call(173,0x04000100);h.refuse(Stop::unhandled_syscall);++cases;}
    {Harness h(b);h.valid();h.call(172,0xd0100e44);h.refuse(Stop::unhandled_syscall);++cases;}
    {Harness h(b);h.valid();h.call(178,0x04000100);h.refuse(Stop::unhandled_syscall);++cases;}
    {Harness h(b);h.valid();h.call(3,0);const auto r=h.proc.run(h.p,h.m,1);CHECK(r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&h.m.spu_group_context_backing().empty()&&!h.proc.spu_group_reference()&&h.m.spu_image_backing().empty()&&!h.proc.spu_image_reference());++cases;}
    {Harness h(b);Ppu foreign=h.p;Memory foreign_mem(1u<<20);const auto available=h.m.user_memory_size().available;CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.proc.run(h.p,foreign_mem,1).cpu.reason==Stop::model_limit&&!h.proc.spu_group_reference()&&h.m.spu_group_context_backing().empty()&&h.m.user_memory_size().available==available);h.valid();++cases;}
    std::cout<<"Owned empty-group mutation/lifecycle cases="<<cases<<" checks="<<checks<<" (not original execution) PASS\n";
}
