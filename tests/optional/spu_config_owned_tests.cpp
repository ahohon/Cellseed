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
    CHECK(m.enable_large_user_arena());CHECK(proc.enable_spu_resource_limits_reference());CHECK(proc.enable_spu_image_reference());CHECK(proc.enable_spu_group_reference());CHECK(proc.enable_owned_event_queue_reference());CHECK(proc.enable_spu_thread_reference());if(enabled)CHECK(proc.enable_spu_signal_config_reference()&&!proc.enable_spu_signal_config_reference());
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
    while(p.pc!=0x10700){if(p.pc==0x106b8&&p.gpr[11]==170)p.gpr[4]=count;const auto r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(retired<10000&&r.cpu.reason==Stop::budget);}
    CHECK(retired==2159&&proc.spu_resource_limits()&&proc.spu_image_reference()&&proc.spu_group_reference()&&proc.spu_group_reference()->initialized_threads==1&&proc.spu_group_reference()->count==count);
    CHECK(p.gpr[3]==0x100&&p.gpr[4]==0&&proc.spu_thread_references()[0]&&!proc.spu_thread_references()[0]->signal_config);
    }
    void call(U number,U id,U arg){p.pc=0x10700;p.gpr[11]=number;p.gpr[3]=id;p.gpr[4]=arg;}
    std::array<U,6> configs(){std::array<U,6> r{};unsigned i=0;for(auto& t:proc.spu_thread_references()){if(t)r[i]=1+t->signal_config;++i;}return r;}
    void check_context(){for(auto& t:proc.spu_thread_references())if(t){CHECK(t->context&&t->entry==0xd0&&!t->context->pc);for(auto reg:t->context->gpr)for(auto lane:reg)CHECK(!lane);Memory expected(Spu::local_size);auto loaded=load_spu_elf(m.spu_image_backing().first(proc.spu_image_reference()->elf_bytes),expected);CHECK(loaded&&loaded.entry==t->entry);for(unsigned i=0;i<Spu::local_size;++i)CHECK(t->context->local.read(i,1)==expected.read(i,1));}CHECK(proc.owned_event_queues()[0]&&!proc.owned_event_queues()[0]->pending&&!proc.owned_event_queues()[0]->ports);}
    void run_config(U number,U id,U value,bool valid,Stop failure=Stop::model_limit){call(number,id,value);const auto old=p.gpr;const auto avail=m.user_memory_size().available;const auto prior=configs();std::array<U,128> guard{};for(unsigned i=0;i<128;++i)guard[i]=m.read(0xd0100dc0+i,1);const auto r=proc.run(p,m,1);CHECK(r.cpu.reason==(valid?Stop::budget:failure)&&r.cpu.retired==1&&m.user_memory_size().available==avail);auto regs=old;if(valid)regs[3]=0;CHECK(p.gpr==regs);auto expected=prior;U get=0;if(valid)for(unsigned i=0;i<6;++i)if(proc.spu_thread_references()[i]&&proc.spu_thread_references()[i]->id==id){if(number==187)expected[i]=1+value;else get=prior[i]-1;}
        CHECK(configs()==expected);for(unsigned i=0;i<128;++i){U wanted=guard[i];const U a=0xd0100dc0+i;if(valid&&number==188&&a>=value&&a<value+8)wanted=(get>>((value+7-a)*8))&255;CHECK(m.read(a,1)==wanted);}if(valid&&number==188)CHECK(m.read(value,8)==get);check_context();}
};
int main(int argc,char** argv){CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};unsigned cases=0;
    {Harness h(b,false);h.run_config(187,0x100,0,false,Stop::unhandled_syscall);++cases;}
    {Harness h(b,false);h.run_config(188,0x100,0xd0100dd0,false,Stop::unhandled_syscall);++cases;}
    {Harness h(b);for(U v:{0u,1u,2u,3u,1u,0u}){h.run_config(187,0x100,v,true);h.m.write(0xd0100dd0,8,UINT64_MAX);h.run_config(188,0x100,0xd0100dd0,true);}++cases;}
    for(U v:{4ull,0x100000000ull,static_cast<unsigned long long>(UINT64_MAX)}){Harness h(b);h.run_config(187,0x100,3,true);h.run_config(187,0x100,v,false);++cases;}
    for(U id:{0ull,0x04000100ull,0x101ull,0x100000100ull,static_cast<unsigned long long>(UINT64_MAX)})for(U n:{187u,188u}){Harness h(b);h.run_config(n,id,n==187?0:0xd0100dd0,false);++cases;}
    for(U ptr:{0ull,0xd0100dd1ull,0x10000040ull,0xd0100ffbull,static_cast<unsigned long long>(UINT64_MAX)}){Harness h(b);h.run_config(188,0x100,ptr,false);++cases;}
    {Harness h(b,true,2);h.p.pc=0x106f0;h.p.gpr[11]=172;h.p.gpr[3]=0xd0100e44;h.p.gpr[4]=0x04000100;h.p.gpr[5]=1;h.p.gpr[6]=0xd0100e20;h.p.gpr[7]=0xd0100e30;h.p.gpr[8]=0xd0100dc0;CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget);h.run_config(187,0x100,1,true);h.run_config(187,0x01000100,3,true);h.run_config(188,0x100,0xd0100dd0,true);CHECK(h.m.read(0xd0100dd0,8)==1);h.run_config(188,0x01000100,0xd0100dd0,true);CHECK(h.m.read(0xd0100dd0,8)==3);++cases;}
    {Harness h(b);h.call(171,0x04000100,0);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&!h.proc.spu_thread_references()[0]);h.run_config(187,0x100,3,false);++cases;}
    {Harness h(b);h.call(187,0x100,2);Ppu foreign=h.p;Memory other(1u<<20);CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.proc.run(h.p,other,1).cpu.reason==Stop::model_limit&&!h.proc.spu_thread_references()[0]->signal_config);h.run_config(187,0x100,2,true);++cases;}
    std::cout<<"Owned signal config/getter lifecycle cases="<<cases<<" checks="<<checks<<" PASS (not original execution)\n";
}
