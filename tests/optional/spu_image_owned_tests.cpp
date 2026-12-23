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
    CHECK(m.enable_large_user_arena());CHECK(proc.enable_spu_resource_limits_reference());if(enabled)CHECK(proc.enable_spu_image_reference()&&!proc.enable_spu_image_reference());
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
    while(p.pc!=0x1ff0558){const auto r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(retired<10000&&r.cpu.reason==Stop::budget);}
    CHECK(retired==2128&&proc.spu_resource_limits()&&!proc.spu_image_reference()&&m.spu_image_backing().empty());
    CHECK(p.gpr[3]==0xd0100e20&&p.gpr[4]==0x10000040&&p.gpr[5]==0);
    }
    U trap(std::uint32_t nid){for(U a=PrxImports::arena;a<PrxImports::arena+PrxImports::capacity*PrxImports::stride;a+=4){auto* imp=proc.imports().at_trap(a);if(imp&&imp->nid==nid)return a;}return 0;}
    void valid(){const auto old=p.gpr;const auto avail=m.user_memory_size().available;const auto r=proc.run(p,m,1);CHECK(r.cpu.reason==Stop::budget&&proc.spu_image_reference()&&m.spu_image_backing().size()==65536&&p.gpr[3]==0);CHECK(m.user_memory_size().available==avail-65536);auto expected=old;expected[3]=0;CHECK(expected==p.gpr);}
    void refuse(Stop expected=Stop::model_limit){const auto old=p.gpr;const auto avail=m.user_memory_size().available;std::array<U,32> guard{};for(unsigned i=0;i<32;++i)guard[i]=m.read(0xd0100e18+i,1);const auto held=m.spu_image_backing().size();const auto live=proc.spu_image_reference();const auto r=proc.run(p,m,1);CHECK(r.cpu.reason==expected&&p.gpr==old&&r.cpu.retired==1);CHECK(m.user_memory_size().available==avail&&m.spu_image_backing().size()==held&&bool(proc.spu_image_reference())==bool(live));if(live)CHECK(proc.spu_image_reference()->id==live->id);for(unsigned i=0;i<32;++i)CHECK(guard[i]==m.read(0xd0100e18+i,1));}
};
int main(int argc,char** argv){CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};unsigned cases=0;
    {Harness h(b,false);h.refuse(Stop::unhandled_import);++cases;}
    for(auto invalid:{std::pair<unsigned,U>{3,0},{3,0xd0100e21},{3,0x10000040},{3,0xd0100ff8},{3,UINT64_MAX},{4,0},{4,0x10000041},{4,0x20000000},{4,0x10010000},{4,UINT64_MAX},{5,1},{5,2},{5,UINT64_MAX}}){Harness h(b);h.p.gpr[invalid.first]=invalid.second;h.refuse();++cases;}
    for(auto patch:{std::pair<unsigned,unsigned>{0,0x53},{4,2},{18,0xff},{28,0xff},{32,0xff},{44,0xff},{52,3},{56,0xff},{68,0xff},{0xce0,0xff}}){auto modified=b;CHECK(read(b,0x40040,4)==0x7f454c46);modified[0x40040+patch.first]=static_cast<std::uint8_t>(patch.second);Harness h(modified);h.refuse();++cases;}
    {Harness h(b);auto available=h.m.user_memory_size().available;auto address=h.m.allocate_pages(available,0x10000);CHECK(address&&h.m.user_memory_size().available==0);h.refuse();++cases;}
    {Harness h(b);auto before=h.m.user_memory_size().available;h.valid();CHECK(h.proc.spu_image_reference()->id==0x22000000);h.p.pc=h.trap(0xe0da8efd);CHECK(h.p.pc);h.p.gpr[3]=0xd0100e20;const auto desc=h.m.read(0xd0100e20,8);const auto r=h.proc.run(h.p,h.m,1);CHECK(r.cpu.reason==Stop::budget&&!h.proc.spu_image_reference()&&h.m.spu_image_backing().empty()&&h.m.user_memory_size().available==before&&h.m.read(0xd0100e20,8)==desc&&h.p.gpr[3]==0);h.p.pc=0x1ff0558;h.p.gpr[3]=0xd0100e20;h.p.gpr[4]=0x10000040;h.p.gpr[5]=0;h.valid();CHECK(h.proc.spu_image_reference()->id==0x22000001);h.p.pc=h.trap(0xe0da8efd);h.p.gpr[3]=0xd0100e20;h.m.write(0xd0100e24,4,0x22000000);h.refuse();++cases;}
    {Harness h(b);h.valid();h.p.pc=0x1ff0558;h.p.gpr[3]=0xd0100e20;h.p.gpr[4]=0x10000040;h.p.gpr[5]=0;h.refuse();++cases;}
    {Harness h(b);h.p.pc=h.trap(0xe0da8efd);CHECK(h.p.pc);h.refuse();++cases;}
    for(unsigned field=0;field<4;++field){Harness h(b);h.valid();h.p.pc=h.trap(0xe0da8efd);h.p.gpr[3]=0xd0100e20;auto old=h.m.read(0xd0100e20+4*field,4);h.m.write(0xd0100e20+4*field,4,old^1);h.refuse();++cases;}
    {Harness h(b);h.valid();h.p.pc=0x106b8;h.p.gpr[11]=3;h.p.gpr[3]=0;const auto r=h.proc.run(h.p,h.m,1);CHECK(r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&h.m.spu_image_backing().empty()&&!h.proc.spu_image_reference());++cases;}
    std::cout<<"Owned mutation/lifecycle cases="<<cases<<" checks="<<checks<<" (not original execution) PASS\n";
}
