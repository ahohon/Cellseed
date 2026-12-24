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
    CHECK(m.enable_large_user_arena());CHECK(proc.enable_spu_resource_limits_reference());CHECK(proc.enable_spu_image_reference());CHECK(proc.enable_spu_group_reference());CHECK(proc.enable_owned_event_queue_reference());CHECK(proc.enable_spu_thread_reference());CHECK(proc.enable_spu_signal_config_reference());CHECK(proc.enable_spu_user_event_connection_reference());CHECK(proc.enable_spu_group_start_reference());CHECK(proc.enable_spu_signal_wait_reference());CHECK(proc.enable_spu_user_event_mailbox_reference());CHECK(proc.enable_spu_thread_exit_reference());if(enabled)CHECK(proc.enable_owned_event_receive_reference()&&!proc.enable_owned_event_receive_reference());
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
    while(p.pc!=0x10770){const auto r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(retired<20000&&r.cpu.reason==Stop::budget);}
    CHECK(retired>=6295&&proc.spu_resource_limits()&&proc.spu_image_reference()&&proc.spu_group_reference()&&proc.spu_group_reference()->completed&&proc.spu_group_reference()->exited_threads==1);
    CHECK(p.gpr[3]==0x8d010000&&p.gpr[11]==130&&p.gpr[4]==0xd0100de0&&proc.owned_event_queues()[0]->ports==1);
    }
    auto& q(){return *proc.owned_event_queues()[0];}
    void call(U id=0x8d010000,U dummy=0xd0100de0,U timeout=0){p.pc=0x10770;p.gpr[11]=130;p.gpr[3]=id;p.gpr[4]=dummy;p.gpr[5]=timeout;}
    void receive(U id,U dummy,U timeout,bool valid,Stop failure=Stop::model_limit){call(id,dummy,timeout);const auto regs=p.gpr;const auto before=q();const auto avail=m.user_memory_size().available;const auto spuret=proc.running_spu_references()[0]->retired;std::array<U,64> guard{};for(unsigned i=0;i<64;++i)guard[i]=m.read(0xd0100dd0+i,1);auto r=proc.run(p,m,1);CHECK(r.cpu.reason==(valid?Stop::budget:failure)&&r.cpu.retired==1&&m.user_memory_size().available==avail&&proc.running_spu_references()[0]->retired==spuret);auto expected=regs;auto expected_storage=before.storage;auto pending=before.pending;
        if(valid){CHECK(before.pending);expected[3]=0;for(unsigned i=0;i<4;++i)expected[4+i]=before.storage[0][i];--pending;for(unsigned i=0;i<pending;++i)expected_storage[i]=before.storage[i+1];expected_storage[pending]={};}
        CHECK(p.gpr==expected&&q().pending==pending&&q().storage==expected_storage&&q().ports==before.ports&&!q().waiters);for(unsigned i=0;i<64;++i)CHECK(m.read(0xd0100dd0+i,1)==guard[i]);}
};
constexpr U il(unsigned rt,unsigned v){return 0x081u<<23|v<<7|rt;}
constexpr U ilhu(unsigned rt,unsigned v){return 0x082u<<23|v<<7|rt;}
constexpr U ori(unsigned rt,unsigned ra,unsigned v){return 0x04u<<24|v<<14|ra<<7|rt;}
constexpr U wr(unsigned ch,unsigned rt){return 0x10du<<21|ch<<7|rt;}
constexpr U rd(unsigned ch,unsigned rt){return 0x00du<<21|ch<<7|rt;}
constexpr U rc(unsigned ch,unsigned rt){return 0x00fu<<21|ch<<7|rt;}
std::vector<U> send(U d0,U d1){return {rc(29,9),il(5,d1),wr(28,5),ilhu(8,10u<<8),ori(8,8,d0),wr(30,8),rd(29,3)};}
std::vector<std::uint8_t> variant(const std::vector<std::uint8_t>& base,std::vector<U> code){auto b=base;const U start=0x40040+0x100+0xd0;CHECK(read(b,start,4)==0x23816206&&code.size()<64);for(unsigned n=0;n<code.size();++n)for(unsigned j=0;j<4;++j)b[start+4*n+j]=static_cast<std::uint8_t>(code[n]>>(24-8*j));return b;}
int main(int argc,char** argv){CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};unsigned cases=0;
    {Harness h(b,false);h.receive(0x8d010000,0xd0100de0,0,false,Stop::unhandled_syscall);++cases;}
    for(U t:{0ull,1000ull,static_cast<unsigned long long>(UINT64_MAX)}){Harness h(b);CHECK(h.q().pending==1&&h.q().storage[0]==(Lv2OwnedEventQueueReference::Event{0xffffffff53505501ull,0x100,0xa00000021ull,55}));h.receive(0x8d010000,0xd0100de0,t,true);CHECK(!h.q().pending);++cases;}
    for(U id:{0ull,0x8d000001ull,0x8d010001ull,0x18d010000ull,static_cast<unsigned long long>(UINT64_MAX)}){Harness h(b);h.receive(id,0xd0100de0,0,false);++cases;}
    for(U addr:{0ull,0xd0100de1ull,0x10000040ull,0xd0100ff8ull,0xd0100dc1ull,static_cast<unsigned long long>(UINT64_MAX)}){Harness h(b);h.receive(0x8d010000,addr,0,false);++cases;}
    {Harness h(b);h.receive(0x8d010000,0xd0100de0,0,true);h.receive(0x8d010000,0xd0100de0,0,false);++cases;}
    {Harness h(b);Ppu foreign=h.p;Memory other(1u<<20);CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.proc.run(h.p,other,1).cpu.reason==Stop::model_limit&&h.q().pending==1);h.receive(0x8d010000,0xd0100de0,0,true);++cases;}
    {Harness h(b);h.m.write(0xd0100e14,4,2);h.p.pc=0x10770;h.p.gpr[11]=128;h.p.gpr[3]=0xd0100e3c;h.p.gpr[4]=0xd0100e10;h.p.gpr[5]=0;h.p.gpr[6]=16;CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget&&h.proc.owned_event_queues()[1]&&h.proc.owned_event_queues()[1]->type==2);h.receive(h.proc.owned_event_queues()[1]->id,0xd0100de0,0,false);++cases;}
    {std::vector<U> code{rd(3,6)};auto first=send(33,55),second=send(44,99);code.insert(code.end(),first.begin(),first.end());code.insert(code.end(),second.begin(),second.end());code.push_back(il(5,0));code.push_back(wr(28,5));code.push_back(0x102);Harness h(variant(b,code));CHECK(h.q().pending==2&&h.q().storage[0]==(Lv2OwnedEventQueueReference::Event{0xffffffff53505501ull,0x100,0xa00000021ull,55})&&h.q().storage[1]==(Lv2OwnedEventQueueReference::Event{0xffffffff53505501ull,0x100,0xa0000002cull,99}));h.receive(0x8d010000,0xd0100de0,0,true);CHECK(h.q().pending==1&&h.p.gpr[7]==55);h.receive(0x8d010000,0xd0100de0,0,true);CHECK(h.q().pending==0&&h.p.gpr[7]==99);h.receive(0x8d010000,0xd0100de0,0,false);++cases;}
    std::cout<<"Owned immediate FIFO receive cases="<<cases<<" checks="<<checks<<" PASS (owned direct traps and synthetic two-event variant, not original execution)\n";
}
