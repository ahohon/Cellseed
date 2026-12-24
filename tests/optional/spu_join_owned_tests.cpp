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
    explicit Harness(std::span<const std::uint8_t> b,bool enabled=true,bool earlier=false):e(load_elf(b,m,{false,true,false,true,true})),proc(e.tls){
    CHECK(e&&e.tls&&!e.process_parameters);
    CHECK(m.enable_large_user_arena());CHECK(proc.enable_spu_resource_limits_reference());CHECK(proc.enable_spu_image_reference());CHECK(proc.enable_spu_group_reference());CHECK(proc.enable_owned_event_queue_reference());CHECK(proc.enable_spu_thread_reference());CHECK(proc.enable_spu_signal_config_reference());CHECK(proc.enable_spu_user_event_connection_reference());CHECK(proc.enable_spu_group_start_reference());CHECK(proc.enable_spu_signal_wait_reference());CHECK(proc.enable_spu_user_event_mailbox_reference());CHECK(proc.enable_spu_thread_exit_reference());CHECK(proc.enable_owned_event_receive_reference());if(enabled)CHECK(proc.enable_spu_group_join_reference()&&!proc.enable_spu_group_join_reference());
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
    while(p.pc!=(earlier?0x10730u:0x107c4u)){const auto r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(retired<20000&&r.cpu.reason==Stop::budget);}
    if(earlier){CHECK(retired==4469&&proc.spu_group_reference()&&!proc.spu_group_reference()->started&&!proc.spu_group_reference()->completed);}
    else{CHECK(retired>=8292&&proc.spu_group_reference()->completed&&proc.spu_group_reference()->exited_threads==1&&p.gpr[3]==0x04000100&&p.gpr[11]==178&&p.gpr[4]==0xd0100e4c&&p.gpr[5]==0xd0100e48&&!proc.spu_group_reference()->joined);}
    }
    void call(U id=0x04000100,U cause=0xd0100e4c,U status=0xd0100e48){p.pc=0x107c4;p.gpr[11]=178;p.gpr[3]=id;p.gpr[4]=cause;p.gpr[5]=status;}
    void join(U id,U cause,U status,bool valid,Stop failure=Stop::model_limit){call(id,cause,status);const auto regs=p.gpr;const auto avail=m.user_memory_size().available;const auto group=*proc.spu_group_reference();std::array<U,40> guard{};for(unsigned i=0;i<40;++i)guard[i]=m.read(0xd0100e38+i,1);const auto r=proc.run(p,m,1);CHECK(r.cpu.reason==(valid?Stop::budget:failure)&&r.cpu.retired==1&&m.user_memory_size().available==avail);auto expected=regs;
        if(valid){expected[3]=0;expected[4]=2;expected[5]=0;CHECK(m.read(cause,4)==2&&m.read(status,4)==0&&proc.spu_group_reference()->joined);}
        else CHECK(proc.spu_group_reference()->joined==group.joined);
        CHECK(p.gpr==expected&&proc.spu_group_reference()->completed==group.completed&&proc.spu_group_reference()->exited_threads==group.exited_threads&&proc.spu_group_reference()->group_exit_status==group.group_exit_status);for(unsigned i=0;i<40;++i){const U a=0xd0100e38+i;if(valid&&a>=cause&&a<cause+4)CHECK(m.read(a,1)==(a==cause+3?2u:0u));else if(valid&&a>=status&&a<status+4)CHECK(m.read(a,1)==0);else CHECK(m.read(a,1)==guard[i]);}}
};
constexpr U il(unsigned rt,unsigned v){return 0x081u<<23|v<<7|rt;}
constexpr U ilhu(unsigned rt,unsigned v){return 0x082u<<23|v<<7|rt;}
constexpr U ori(unsigned rt,unsigned ra,unsigned v){return 0x04u<<24|v<<14|ra<<7|rt;}
constexpr U wr(unsigned ch,unsigned rt){return 0x10du<<21|ch<<7|rt;}
constexpr U rd(unsigned ch,unsigned rt){return 0x00du<<21|ch<<7|rt;}
constexpr U rc(unsigned ch,unsigned rt){return 0x00fu<<21|ch<<7|rt;}
std::vector<std::uint8_t> variant(const std::vector<std::uint8_t>& base,std::vector<U> code){auto b=base;const U start=0x40040+0x100+0xd0;CHECK(read(b,start,4)==0x23816206&&code.size()<64);for(unsigned n=0;n<code.size();++n)for(unsigned j=0;j<4;++j)b[start+4*n+j]=static_cast<std::uint8_t>(code[n]>>(24-8*j));return b;}
int main(int argc,char** argv){CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};unsigned cases=0;
    {Harness h(b,false);h.join(0x04000100,0xd0100e4c,0xd0100e48,false,Stop::unhandled_syscall);++cases;}
    {Harness h(b);h.join(0x04000100,0xd0100e4c,0xd0100e48,true);h.join(0x04000100,0xd0100e4c,0xd0100e48,false);++cases;}
    for(U id:{0ull,0x04000200ull,0x104000100ull,static_cast<unsigned long long>(UINT64_MAX)}){Harness h(b);h.join(id,0xd0100e4c,0xd0100e48,false);++cases;}
    for(U ptr:{0ull,0xd0100e4dull,0x10000040ull,0xd0100fffull,static_cast<unsigned long long>(UINT64_MAX)}){
        Harness one(b);one.join(0x04000100,ptr,0xd0100e48,false);++cases;
        Harness two(b);two.join(0x04000100,0xd0100e4c,ptr,false);++cases;
    }
    {Harness h(b);h.join(0x04000100,0xd0100e48,0xd0100e48,false);++cases;}
    {Harness h(b,true,true);h.join(0x04000100,0xd0100e4c,0xd0100e48,false);++cases;}
    {Harness h(b,true,true);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&h.proc.spu_group_reference()->started);h.join(0x04000100,0xd0100e4c,0xd0100e48,false);CHECK(h.proc.running_spu_references()[0]->retired==1&&!h.proc.spu_group_reference()->completed);++cases;}
    {Harness h(b);Ppu foreign=h.p;Memory other(1u<<20);CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.proc.run(h.p,other,1).cpu.reason==Stop::model_limit&&!h.proc.spu_group_reference()->joined);h.join(0x04000100,0xd0100e4c,0xd0100e48,true);++cases;}
    {auto code=std::vector<U>{rd(3,6),rc(29,9),il(5,55),wr(28,5),ilhu(8,10u<<8),ori(8,8,33),wr(30,8),rd(29,3),il(5,17),wr(28,5),0x102};Harness h(variant(b,code));CHECK(h.proc.running_spu_references()[0]->thread_exit_status==17u);h.join(0x04000100,0xd0100e4c,0xd0100e48,true);CHECK(h.proc.running_spu_references()[0]->thread_exit_status==17u&&h.proc.spu_group_reference()->group_exit_status==0u);++cases;}
    std::cout<<"Owned completed normal join cases="<<cases<<" checks="<<checks<<" PASS (owned direct traps/synthetic member-status variant)\n";
}
