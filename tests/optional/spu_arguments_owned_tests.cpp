#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include "cellseed/spu_elf.hpp"
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;using U=std::uint64_t;using Args=std::array<U,4>;
U checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
U read(std::span<const std::uint8_t> b,U at,unsigned n){U r=0;for(unsigned i=0;i<n;++i)r=(r<<8)|b[at+i];return r;}
struct Harness {
    Memory m{1u<<25};ElfResult e;Lv2Process proc;Ppu p;
    explicit Harness(std::span<const std::uint8_t> b,bool enabled=true,U count=1,Args first={},bool args_enabled=true):e(load_elf(b,m,{false,true,false,true,true})),proc(e.tls){
    CHECK(e&&e.tls&&!e.process_parameters);
    CHECK(m.enable_large_user_arena());CHECK(proc.enable_spu_resource_limits_reference());CHECK(proc.enable_spu_image_reference());CHECK(proc.enable_spu_group_reference());CHECK(proc.enable_owned_event_queue_reference());CHECK(proc.enable_spu_thread_reference());CHECK(proc.enable_spu_signal_config_reference());CHECK(proc.enable_spu_user_event_connection_reference());if(enabled)CHECK(proc.enable_spu_group_start_reference()&&!proc.enable_spu_group_start_reference());if(args_enabled)CHECK(proc.enable_spu_group_start_arguments_reference()&&!proc.enable_spu_group_start_arguments_reference());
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
    while(p.pc!=0x10730){if(p.pc==0x106b8&&p.gpr[11]==170)p.gpr[4]=count;if(p.pc==0x106f0&&p.gpr[11]==172)for(unsigned j=0;j<4;++j)m.write(p.gpr[8]+8*j,8,first[j]);const auto r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(retired<10000&&r.cpu.reason==Stop::budget);}
    CHECK(retired==4469&&proc.spu_resource_limits()&&proc.spu_image_reference()&&proc.spu_group_reference()&&proc.spu_group_reference()->initialized_threads==1&&proc.spu_group_reference()->count==count);
    CHECK(p.gpr[3]==0x04000100&&p.gpr[11]==173&&proc.spu_thread_references()[0]&&!proc.spu_thread_references()[0]->signal_config&&proc.owned_event_queues()[0]->ports==1);
    CHECK(proc.spu_thread_references()[0]->arguments==first);
    }
    void call(U number,U a){p.pc=0x10730;p.gpr[11]=number;p.gpr[3]=a;}
    void member(unsigned slot,const Args& args,U option=0){p.pc=0x106f0;p.gpr[11]=172;p.gpr[3]=0xd0100e44;p.gpr[4]=0x04000100;p.gpr[5]=slot;p.gpr[6]=0xd0100e20;p.gpr[7]=0xd0100e30;p.gpr[8]=0xd0100dc0;
        m.write(p.gpr[7]+8,4,option);for(unsigned j=0;j<4;++j)m.write(p.gpr[8]+8*j,8,args[j]);}
    void add(unsigned slot,const Args& args){member(slot,args);CHECK(proc.run(p,m,1).cpu.reason==Stop::budget&&p.gpr[3]==0&&proc.spu_thread_references()[slot]&&proc.spu_thread_references()[slot]->arguments==args);}
    void refuse(Stop expected=Stop::model_limit){const auto old=p.gpr;const auto avail=m.user_memory_size().available;const auto count=proc.spu_group_reference()->initialized_threads;std::array<const Spu*,6> ptr{};for(unsigned i=0;i<6;++i)if(proc.spu_thread_references()[i])ptr[i]=proc.spu_thread_references()[i]->context.get();const auto r=proc.run(p,m,1);CHECK(r.cpu.reason==expected&&p.gpr==old&&!proc.spu_group_reference()->started&&proc.spu_group_reference()->initialized_threads==count&&m.user_memory_size().available==avail&&proc.owned_event_queues()[0]->ports==1&&!proc.owned_event_queues()[0]->pending);for(unsigned i=0;i<6;++i){CHECK(!proc.running_spu_references()[i]);if(ptr[i])CHECK(proc.spu_thread_references()[i]->context.get()==ptr[i]);else CHECK(!proc.spu_thread_references()[i]);}}
    std::array<std::unique_ptr<Memory>,6> start(){call(173,0x04000100);const auto avail=m.user_memory_size().available;std::array<std::unique_ptr<Memory>,6> old{};for(unsigned i=0;i<proc.spu_group_reference()->count;++i){const auto& t=*proc.spu_thread_references()[i];old[i]=std::make_unique<Memory>(t.context->local);CHECK(t.context->gpr[3]==Spu::Quad{}&&!t.context->pc);}
        auto r=proc.run(p,m,1);CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==1&&p.gpr[3]==0&&proc.spu_group_reference()->started&&m.user_memory_size().available==avail&&proc.owned_event_queues()[0]->ports==1&&!proc.owned_event_queues()[0]->pending);for(unsigned i=0;i<proc.spu_group_reference()->count;++i){const auto& t=*proc.spu_thread_references()[i];const auto& a=*proc.running_spu_references()[i];CHECK(!t.context&&a.context&&a.context->pc==t.entry&&!a.retired&&!a.stop&&a.context->gpr[1]==(Spu::Quad{0x3fff0,0,0,0}));for(unsigned j=0;j<4;++j){const auto v=t.arguments[j];CHECK(a.context->gpr[3+j]==(Spu::Quad{std::uint32_t(v>>32),std::uint32_t(v),0,0}));}for(unsigned j=0;j<Spu::local_size;++j)CHECK(a.context->local.read(j,1)==old[i]->read(j,1));}return old;}
};
std::vector<std::uint8_t> get(const char* path){std::ifstream in(path,std::ios::binary);CHECK(in);return {std::istreambuf_iterator<char>(in),{}};}
int main(int argc,char** argv){CHECK(argc==4);{Lv2Process empty;CHECK(!empty.enable_spu_group_start_arguments_reference());}auto b=get(argv[1]);auto capture=get(argv[2]);auto scalar=get(argv[3]);CHECK(capture.size()==20&&scalar.size()==80);unsigned cases=0;U execution_bytes=0;
    auto sets=[](unsigned i)->Args{return {0x0123456789abcdefull+i,0xfedcba9876543210ull-i,0x8000000000000001ull+i,0x0000000180000000ull+i};};
    {Harness h(b,true,1,sets(0),false);h.refuse();++cases;}
    {Harness h(b,true,2,sets(0));h.refuse();++cases;}
    {Harness h(b,true,6,{},false);for(unsigned i=1;i<6;++i)h.add(i,i==5?sets(5):Args{});h.call(173,0x04000100);h.refuse();++cases;}
    {auto modified=b;auto put=[](auto& v,U pos,U value){for(unsigned i=0;i<4;++i)v[pos+3-i]=static_cast<std::uint8_t>(value>>(i*8));};const U ph=0x40040+52;CHECK(read(b,ph,4)==1&&read(b,ph+4,4)==0x100);put(modified,ph+4,0x180);put(modified,ph+8,0x80);put(modified,ph+12,0x80);put(modified,ph+16,0x7c0);put(modified,ph+20,0x7c0);Harness h(modified,true,1,sets(0));CHECK(h.proc.spu_image_reference()->segments[0].ls==0x80);h.refuse();++cases;}
    {Harness h(b,true,2,sets(0));h.member(1,sets(1),1);h.refuse();++cases;}
    {Harness h(b,true,2,sets(0));h.member(1,sets(1),2);h.refuse();++cases;}
    {Harness h(b,true,2,sets(0));h.member(0,sets(1));h.refuse();++cases;}
    {Harness h(b,true,1,sets(0));h.call(173,0x04000200);h.refuse();++cases;}
    {Harness h(b,true,1,{},false);h.start();++cases;}
    {Harness h(b,true,1,{});h.start();++cases;}
    {Harness h(b,true,1,sets(0));Ppu foreign=h.p;Memory other(1u<<20);CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.proc.run(h.p,other,1).cpu.reason==Stop::model_limit&&!h.proc.spu_group_reference()->started);h.start();++cases;}
    for(bool c:{false,true}){
      auto synthetic=b;constexpr U header=0x40040,ph=header+52;CHECK(read(b,header,4)==0x7f454c46&&read(b,header+24,4)==0xd0&&read(b,ph,4)==1&&read(b,ph+4,4)==0x100&&read(b,ph+8,4)==0&&read(b,ph+16,4)>=0x300);const auto& code=c?scalar:capture;
      // Synthetic derived container: replace only the embedded owned SPU code.
      // Raw quadword witness or independently compiled scalar consumer; r0=0
      // returns to explicit STOP123 at LS0 (not thread-exit semantics).
      for(unsigned j=0;j<code.size();++j)synthetic[header+0x100+0xd0+j]=code[j];
      synthetic[header+0x100]=0;synthetic[header+0x101]=0;synthetic[header+0x102]=1;synthetic[header+0x103]=0x23;
      for(unsigned j=0;j<64;++j)synthetic[header+0x100+0x200+j]=std::uint8_t(17*j+37);
      Harness h(synthetic,true,6,sets(0));for(unsigned i=1;i<6;++i)h.add(i,sets(i));
      for(unsigned j=0;j<4;++j)h.m.write(0xd0100dc0+8*j,8,UINT64_MAX); // prove snapshot, not mutable source
      auto old=h.start();U retired=0;Lv2Result r{};do{r=h.proc.run(h.p,h.m,1);retired+=r.cpu.retired;CHECK(retired<500);}while(r.cpu.reason==Stop::budget);
      CHECK(r.cpu.reason==Stop::model_limit&&h.proc.running_spu_references()[0]->stop&&h.proc.running_spu_references()[0]->stop->reason==Stop::signal&&h.proc.running_spu_references()[0]->stop->detail==0x123&&!h.proc.spu_group_reference()->completed&&!h.proc.owned_event_queues()[0]->pending);
      const unsigned dst=c?0x200:0x100;for(unsigned i=0;i<6;++i){const auto& a=*h.proc.running_spu_references()[i];CHECK(a.context&&a.retired==(c?(i==0?21u:20u):(i==0?5u:4u))&&!a.thread_exit_status&&h.proc.spu_thread_references()[i]->arguments==sets(i));auto arg=sets(i);for(unsigned j=0;j<Spu::local_size;++j){U v=old[i]->read(j,1);if(j>=dst&&j<dst+64){unsigned argi=(j-dst)/16,pos=(j-dst)%16;if(pos<8)v=(arg[argi]>>(56-8*pos))&255u;else if(!c)v=0;}CHECK(a.context->local.read(j,1)==v);++execution_bytes;}}
      std::cout<<"Synthetic "<<(c?"independent compiler scalar":"raw assembly quadword")<<" consumer six real SPU contexts, every LS byte exact, PPU retired="<<retired<<", first explicit STOP123 (not guest exit)\n";++cases;
    }
    std::cout<<"Owned nonzero four-u64 group-start cases="<<cases<<" checks="<<checks<<" consumer LS bytes="<<execution_bytes<<" PASS (synthetic derived container, not original SPURS)\n";
}
