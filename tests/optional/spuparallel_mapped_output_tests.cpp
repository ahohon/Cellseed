#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include "cellseed/spu_elf.hpp"
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;using U=std::uint64_t;using Args=std::array<U,4>;
U checks=0,mapped_bytes=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
U read(std::span<const std::uint8_t> b,U at,unsigned n){U r=0;for(unsigned i=0;i<n;++i)r=(r<<8)|b[at+i];return r;}
struct Harness {
    Memory m{1u<<25};ElfResult e;Lv2Process proc;Ppu p;
    explicit Harness(std::span<const std::uint8_t> b,bool enabled=true):e(load_elf(b,m,{false,true,false,true,true})),proc(e.tls){
    CHECK(e&&e.tls&&!e.process_parameters);
    CHECK(m.enable_large_user_arena());CHECK(proc.enable_spu_resource_limits_reference());CHECK(proc.enable_spu_image_reference());CHECK(proc.enable_spu_group_reference());CHECK(proc.enable_owned_event_queue_reference());CHECK(proc.enable_spu_thread_reference());CHECK(proc.enable_spu_signal_config_reference());CHECK(proc.enable_spu_user_event_connection_reference());CHECK(proc.enable_spu_group_start_reference());CHECK(proc.enable_spu_group_start_arguments_reference());
    CHECK(proc.enable_sparse_spinlock_initialize()&&proc.enable_mmapper_address_reservation()&&proc.enable_sparse_spinlock_lock()&&proc.enable_sparse_spinlock_unlock());
    CHECK(proc.enable_mmapper_memory_object()&&proc.enable_mmapper_search_map()&&proc.enable_mapped_lwmutex_create()&&proc.enable_mapped_lwmutex_lock()&&proc.enable_initial_tls_lwmutex_create());CHECK(proc.enable_tls_ro_lwmutex_attributes());if(enabled)CHECK(proc.enable_spu_thread_mapped_output_reference()&&!proc.enable_spu_thread_mapped_output_reference());
    CHECK(proc.enable_rsxtimestamp_ram_output()&&proc.enable_rsxtimestamp_virtual_chmod());
    CHECK(proc.enable_initial_tls_second_lwmutex_create()&&proc.enable_initial_tls_third_lwmutex_create()&&proc.enable_mapped_lwmutex_recursive_lock()&&proc.enable_mapped_lwmutex_recursive_unlock());
    CHECK(proc.enable_rsxtimestamp_virtual_fstat()&&proc.enable_rsxtimestamp_virtual_lseek()&&proc.enable_mapped_lwmutex_final_unlock()&&proc.enable_initial_tls_second_lwmutex_lock());
    CHECK(proc.enable_rsxtimestamp_stdout_fstat_error()&&proc.enable_initial_tls_owned_lwmutex_operations()&&proc.enable_rsxtimestamp_mapped_tty_capture()&&proc.enable_rsxtimestamp_mapped_ramfs_append());CHECK(proc.enable_stdout_fstat_owned_stack());
    const auto err=proc.imports().bind(b,m,true);CHECK(err.empty());
    p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=read(b,24,8);
    p.gpr[7]=CellTls::thread;p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;p.gpr[12]=0x100000;
    CHECK(m.map_main_stack(Memory::stack_bytes));p.gpr[1]=Memory::initial_sp;
    const std::array<std::string_view,1> args{"spuparallel.elf"};CHECK(install_entry_arguments(p,m,args,{})&&proc.prepare_sparse_main_tls(p,m,e));
    U retired=0;while(p.pc!=0x107b4){auto r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(retired<20000&&r.cpu.reason==Stop::budget);}CHECK(retired==13204&&p.gpr[11]==172&&p.gpr[3]==0x20000030&&proc.spu_group_reference()->count==6&&!proc.spu_group_reference()->initialized_threads&&proc.spu_image_reference()&&m.mmapper_mapped());}
    std::vector<std::uint8_t> mapping(){std::vector<std::uint8_t> v;if(m.mmapper_mapped()){v.resize(Memory::mmapper_object_bytes);for(unsigned i=0;i<v.size();++i)v[i]=std::uint8_t(m.read(Memory::mmapper_map_base+i,1));}return v;}
    std::array<U,64> stack(){std::array<U,64> v{};for(unsigned i=0;i<32;++i)v[i]=m.read(0xd0100cf0+i,1);for(unsigned i=0;i<32;++i)v[32+i]=m.read(0xd0100dc0+i,1);return v;}
    void refuse(){const auto old=p.gpr;const auto st=stack();const auto before=mapping();const auto avail=m.user_memory_size().available;const auto count=proc.spu_group_reference()->initialized_threads;std::array<const Spu*,6> ptr{};for(unsigned i=0;i<6;++i)if(proc.spu_thread_references()[i])ptr[i]=proc.spu_thread_references()[i]->context.get();auto r=proc.run(p,m,1);CHECK(r.cpu.reason==Stop::model_limit&&p.gpr==old&&proc.spu_group_reference()->initialized_threads==count&&m.user_memory_size().available==avail&&stack()==st);for(unsigned i=0;i<6;++i){CHECK(!proc.running_spu_references()[i]);if(ptr[i])CHECK(proc.spu_thread_references()[i]->context.get()==ptr[i]);else CHECK(!proc.spu_thread_references()[i]);}{auto after=mapping();CHECK(after==before);mapped_bytes+=before.size();}}
    void success(U addr){p.gpr[3]=addr;const auto old=p.gpr;auto before=mapping();const auto st=stack();const auto avail=m.user_memory_size().available;const auto slot=p.gpr[5];std::array<U,4> args{};for(unsigned i=0;i<4;++i)args[i]=m.read(p.gpr[8]+8*i,8);auto r=proc.run(p,m,1);CHECK(r.cpu.reason==Stop::budget&&p.gpr[3]==0&&m.user_memory_size().available==avail&&proc.spu_thread_references()[slot]&&proc.spu_thread_references()[slot]->arguments==args&&m.read(addr,4)==proc.spu_thread_references()[slot]->id&&!proc.running_spu_references()[slot]&&stack()==st);if(addr>=Memory::mmapper_map_base&&addr<Memory::mmapper_map_base+Memory::mmapper_object_bytes){for(unsigned i=0;i<4;++i)before[addr-Memory::mmapper_map_base+i]=std::uint8_t(proc.spu_thread_references()[slot]->id>>(24-8*i));CHECK(!m.valid_output(addr,4)&&!m.data_prefix(addr,4,true)&&m.owned_first_mmapper_range(addr,4));}{auto after=mapping();CHECK(after==before);mapped_bytes+=before.size();}auto want=old;want[3]=0;CHECK(p.gpr==want);}
};
int main(int argc,char** argv){CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};unsigned cases=0;
    {Lv2Process p;CHECK(!p.enable_spu_thread_mapped_output_reference());++cases;}
    {Harness h(b,false);h.refuse();++cases;}
    for(U addr:{0x20000030ull,0x20000800ull,0x200ffffcull}){Harness h(b);h.success(addr);++cases;}
    {Harness h(b,false);h.success(0xd0100df0);++cases;}
    for(U addr:{0ull,0x20000031ull,0x200fffffull,0x20100000ull,0x120000030ull,0x10000040ull,0x10010000ull,0xd0100dc0ull,0xd0100dd0ull,0xd0100cf8ull}){Harness h(b);h.p.gpr[3]=addr;h.refuse();++cases;}
    {Harness h(b);h.p.gpr[4]=0x04000200;h.refuse();++cases;}
    {Harness h(b);h.p.gpr[5]=6;h.refuse();++cases;}
    {Harness h(b);h.p.gpr[8]+=4;h.refuse();++cases;}
    {Harness h(b);h.p.gpr[6]+=4;h.refuse();++cases;}
    {Harness h(b);h.m.write(h.p.gpr[7]+8,4,3);h.refuse();++cases;}
    {Harness h(b);CHECK(h.m.unmap_single_mmapper_object(0x20000000)&&!h.m.owned_first_mmapper_range(0x20000030,4));h.refuse();++cases;}
    {Harness h(b);Ppu foreign=h.p;Memory other(1u<<20);auto before=h.mapping();CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.proc.run(h.p,other,1).cpu.reason==Stop::model_limit&&h.mapping()==before);h.success(0x20000030);++cases;}
    {Harness h(b);auto saved=h.p;h.success(0x20000030);h.p=saved;h.refuse();++cases;}
    // Synthetic private fixture only: reserve a real existing lwmutex record
    // in the first mapped backing and ensure output span cannot alias it.
    {auto modified=b;const U off=0x40300;for(unsigned i=0;i<16;++i)modified[off+i]=0;modified[off+3]=2;modified[off+7]=0x10;Harness h(modified);auto saved=h.p;for(unsigned i=0;i<24;++i)h.m.write(0x200000e0+i,1,0);for(U a=PrxImports::arena;a<PrxImports::arena+PrxImports::capacity*PrxImports::stride;a+=4){auto* imp=h.proc.imports().at_trap(a);if(imp&&imp->nid==0x2f85c0ef){h.p.pc=a;break;}}CHECK(h.p.pc!=saved.pc);h.p.gpr[3]=0x200000e0;h.p.gpr[4]=0x10000300;CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&h.p.gpr[3]==0);bool found=false;for(auto q:h.proc.lwmutex_queues())found=found||q.control==0x200000e0;CHECK(found);h.p=saved;h.p.gpr[3]=0x200000e4;h.refuse();++cases;}
    std::cout<<"Owned raw172 mapped output cases="<<cases<<" checks="<<checks<<" mapped bytes="<<mapped_bytes<<" PASS; full mapped backing unchanged except exact admitted BE32 output, no generic pointer widening\n";
}
