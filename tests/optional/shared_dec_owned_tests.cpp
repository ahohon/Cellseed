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
    Memory m{1u<<25};ElfResult e;Lv2Process proc;Ppu p;std::shared_ptr<TimebaseReference> owner;
    explicit Harness(std::span<const std::uint8_t> b,bool dec_enabled=true,bool bind_owner=true,U count=1,U first_option=0,bool pause_init=false,Args first={},bool args_enabled=true,bool mailbox=true):e(load_elf(b,m,{false,true,false,true,true})),proc(e.tls){
    CHECK(e&&e.tls&&!e.process_parameters);
    CHECK(m.enable_large_user_arena());CHECK(proc.enable_spu_resource_limits_reference());CHECK(proc.enable_spu_image_reference());CHECK(proc.enable_spu_group_reference());CHECK(proc.enable_owned_event_queue_reference());CHECK(proc.enable_spu_thread_reference());CHECK(proc.enable_spu_signal_config_reference());CHECK(proc.enable_spu_user_event_connection_reference());CHECK(proc.enable_spu_group_start_reference());if(args_enabled)CHECK(proc.enable_spu_group_start_arguments_reference());CHECK(proc.enable_spu_signal_wait_reference());if(mailbox)CHECK(proc.enable_spu_user_event_mailbox_reference());if(dec_enabled)CHECK(proc.enable_spu_group_decrementer_sync_reference()&&!proc.enable_spu_group_decrementer_sync_reference());if(bind_owner){owner=std::make_shared<TimebaseReference>(0x1fffffffcull);CHECK(p.enable_timebase_reference(owner));}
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
    while(p.pc!=(pause_init?0x106f0u:0x10730u)){if(p.pc==0x106b8&&p.gpr[11]==170)p.gpr[4]=count;if(p.pc==0x106f0&&p.gpr[11]==172){m.write(p.gpr[7]+8,4,first_option);for(unsigned j=0;j<4;++j)m.write(p.gpr[8]+8*j,8,first[j]);}const auto r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(retired<10000&&r.cpu.reason==Stop::budget);}
    if(pause_init){CHECK(retired==2155&&proc.spu_group_reference()&&!proc.spu_group_reference()->initialized_threads);m.write(p.gpr[7]+8,4,first_option);return;}
    CHECK(retired==4469&&proc.spu_resource_limits()&&proc.spu_image_reference()&&proc.spu_group_reference()&&proc.spu_group_reference()->initialized_threads==1&&proc.spu_group_reference()->count==count);
    CHECK(p.gpr[3]==0x04000100&&p.gpr[11]==173&&proc.spu_thread_references()[0]&&proc.spu_thread_references()[0]->option==first_option&&proc.spu_thread_references()[0]->arguments==first&&proc.owned_event_queues()[0]->ports==1);
    }
    void call(U number,U a){p.pc=0x10730;p.gpr[11]=number;p.gpr[3]=a;}
    void member(unsigned slot,U option,const Args& args={}){p.pc=0x106f0;p.gpr[11]=172;p.gpr[3]=0xd0100e44;p.gpr[4]=0x04000100;p.gpr[5]=slot;p.gpr[6]=0xd0100e20;p.gpr[7]=0xd0100e30;p.gpr[8]=0xd0100dc0;
        m.write(p.gpr[7]+8,4,option);for(unsigned j=0;j<4;++j)m.write(p.gpr[8]+8*j,8,args[j]);}
    void add(unsigned slot,U option,const Args& args={}){member(slot,option,args);CHECK(proc.run(p,m,1).cpu.reason==Stop::budget&&p.gpr[3]==0&&proc.spu_thread_references()[slot]&&proc.spu_thread_references()[slot]->option==option&&proc.spu_thread_references()[slot]->arguments==args);}
    void refuse(){const auto old=p.gpr;const auto avail=m.user_memory_size().available;const auto count=proc.spu_group_reference()->initialized_threads;const auto ports=proc.owned_event_queues()[0]->ports;const auto out=m.read(0xd0100e44,4);std::array<const Spu*,6> ptr{};for(unsigned i=0;i<6;++i)if(proc.spu_thread_references()[i])ptr[i]=proc.spu_thread_references()[i]->context.get();auto r=proc.run(p,m,1);CHECK(r.cpu.reason==Stop::model_limit&&p.gpr==old&&!proc.spu_group_reference()->started&&count==proc.spu_group_reference()->initialized_threads&&avail==m.user_memory_size().available&&ports==proc.owned_event_queues()[0]->ports&&!proc.owned_event_queues()[0]->pending&&m.read(0xd0100e44,4)==out);for(unsigned i=0;i<6;++i){CHECK(!proc.running_spu_references()[i]);if(ptr[i])CHECK(proc.spu_thread_references()[i]->context.get()==ptr[i]);else CHECK(!proc.spu_thread_references()[i]);}}
    std::array<std::unique_ptr<Memory>,6> start(){call(173,0x04000100);const auto avail=m.user_memory_size().available;std::array<std::unique_ptr<Memory>,6> old{};for(unsigned i=0;i<proc.spu_group_reference()->count;++i){const auto& t=*proc.spu_thread_references()[i];old[i]=std::make_unique<Memory>(t.context->local);CHECK(t.context->gpr[3]==Spu::Quad{}&&!t.context->pc);}
        auto r=proc.run(p,m,1);CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==1&&p.gpr[3]==0&&proc.spu_group_reference()->started&&m.user_memory_size().available==avail&&proc.owned_event_queues()[0]->ports==1&&!proc.owned_event_queues()[0]->pending);for(unsigned i=0;i<proc.spu_group_reference()->count;++i){const auto& t=*proc.spu_thread_references()[i];const auto& a=*proc.running_spu_references()[i];CHECK(!t.context&&a.context&&a.context->pc==t.entry&&!a.retired&&!a.stop&&a.signal_channels);if(t.option==2){CHECK(a.signal_channels->shared_decrementer_timebase()==owner&&a.signal_channels->decrementer_state()==(DecrementerReferenceState{owner->tick(),~std::uint32_t(owner->tick()),true})&&!a.signal_channels->host_advance_decrementer_timebase(owner->tick()+1));}else CHECK(!a.signal_channels->shared_decrementer_timebase()&&!a.signal_channels->decrementer_state());for(unsigned j=0;j<4;++j){const auto v=t.arguments[j];CHECK(a.context->gpr[3+j]==(Spu::Quad{std::uint32_t(v>>32),std::uint32_t(v),0,0}));}}return old;}
    void run(unsigned n){const auto r=proc.run(p,m,n);CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==n);}
    void tb_words(U tick){CHECK(m.read(0xd0100800,8)==tick&&m.read(0xd0100808,8)==tick>>32&&p.gpr[14]==tick&&p.gpr[15]==tick>>32);}
};
std::vector<std::uint8_t> get(const char* path){std::ifstream in(path,std::ios::binary);CHECK(in);return {std::istreambuf_iterator<char>(in),{}};}
int main(int argc,char** argv){CHECK(argc==4);auto b=get(argv[1]);auto spu=get(argv[2]);auto ppu=get(argv[3]);CHECK(spu.size()==60&&ppu.size()==20);unsigned cases=0;U ls_bytes=0;
    {Lv2Process p;CHECK(!p.enable_spu_group_decrementer_sync_reference());++cases;}
    {Harness h(b,false,true,1,2,true);h.refuse();++cases;}
    {Harness h(b,true,false,1,2,true);h.refuse();++cases;}
    for(U opt:{1ull,3ull,4ull,0xffffffffull}){Harness h(b,true,true,1,opt,true);h.refuse();++cases;}
    {Harness h(b,true,true,2,2);h.refuse();++cases;}
    {Harness h(b,true,true,1,2,false,Args{1,2,3,4},false);h.refuse();++cases;}
    {Harness h(b,true,true,2,2);h.add(1,0);h.start();CHECK(h.proc.running_spu_references()[0]->signal_channels->decrementer_state()&&!h.proc.running_spu_references()[1]->signal_channels->decrementer_state());++cases;}
    {Harness h(b,true,true,2,0);h.member(1,3);h.refuse();++cases;}
    {Harness h(b,true,true,1,2);Ppu foreign=h.p;Memory other(1u<<20);CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.proc.run(h.p,other,1).cpu.reason==Stop::model_limit&&!h.proc.spu_group_reference()->started);h.start();++cases;}
    {Harness h(b,true,false,1,0);h.start();CHECK(!h.proc.running_spu_references()[0]->signal_channels->decrementer_state());++cases;}
    for(bool bind_foreign:{false,true}){Harness h(b,true,true,2,2);h.add(1,2);h.start();std::array<DecrementerReferenceState,2> old{};for(unsigned i=0;i<2;++i)old[i]=*h.proc.running_spu_references()[i]->signal_channels->decrementer_state();Ppu changed;changed.gpr=h.p.gpr;changed.pc=h.p.pc;changed.lr=h.p.lr;changed.ctr=h.p.ctr;changed.cr=h.p.cr;changed.xer=h.p.xer;if(bind_foreign)CHECK(changed.enable_timebase_reference(std::make_shared<TimebaseReference>(h.owner->tick())));h.p=changed;CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::model_limit);for(unsigned i=0;i<2;++i){const auto& a=*h.proc.running_spu_references()[i];CHECK(a.signal_channels->decrementer_state()==old[i]&&!a.retired&&a.signal_channels->shared_decrementer_timebase()==h.owner);}++cases;}
    for(bool mailbox:{false,true}){
      auto synthetic=b;constexpr U header=0x40040,ph=header+52;CHECK(read(b,header,4)==0x7f454c46&&read(b,header+24,4)==0xd0&&read(b,ph,4)==1&&read(b,ph+4,4)==0x100&&read(b,ph+8,4)==0&&read(b,ph+16,4)>=0x300&&read(b,0x730,4)==0x44000002);
      // Synthetic derived open fixture: unchanged startup before raw173, own
      // SPU DEC consumer and own PPU read/store loop from original post-SC PC.
      for(unsigned j=0;j<spu.size();++j)synthetic[header+0x100+0xd0+j]=spu[j];
      for(unsigned j=0;j<ppu.size();++j)synthetic[0x734+j]=ppu[j];
      Harness h(synthetic,true,true,6,2,false,Args{1,2,3,4},true,mailbox);for(unsigned i=1;i<6;++i)h.add(i,2,Args{1+i,2+i,3+i,4+i});auto old=h.start();h.p.gpr[16]=0xd0100800;
      auto all=[&](auto check){for(unsigned i=0;i<6;++i){const auto& a=*h.proc.running_spu_references()[i];const auto d=a.signal_channels->decrementer_state();CHECK(d&&a.signal_channels->shared_decrementer_timebase()==h.owner&&d->tick==h.owner->tick()&&check(a,*d)&&!a.thread_exit_status&&!a.signal_wait&&!a.mailbox_wait);}};
      h.run(30);h.tb_words(0x1fffffffcull);all([](const auto& a,const auto& d){return a.retired==4&&a.decrementer_wait&&a.context->pc==0xe0&&d.value==3&&d.running&&d.mask&&!d.pending&&!d.event_count&&a.context->local.read(0x200,4)==3;});
      CHECK(h.owner->advance_to(0x1ffffffffull));h.run(20);h.tb_words(0x1ffffffffull);all([](const auto& a,const auto& d){return a.retired==4&&a.decrementer_wait&&d.value==0&&d.running&&!d.pending&&!d.event_count;});
      CHECK(h.owner->advance_to(0x200000000ull));h.run(6);all([](const auto& a,const auto& d){return a.retired==5&&!a.decrementer_wait&&a.context->gpr[4]==(Spu::Quad{0x20,0,0,0})&&d.value==0xffffffffu&&d.pending&&!d.event_count;});
      h.run(42);h.tb_words(0x200000000ull);all([](const auto& a,const auto& d){return a.retired==12&&a.context->pc==0x100&&d.value==0xffffffffu&&!d.running&&!d.mask&&!d.pending&&!d.event_count;});
      CHECK(h.owner->advance_to(0x20000000bull)&&!h.owner->advance_to(0x20000000aull));h.run(12);h.tb_words(0x20000000bull);all([](const auto& a,const auto& d){return a.retired==14&&a.context->pc==0x108&&d.value==0xffffffffu&&!d.running;});
      auto r=h.proc.run(h.p,h.m,1);CHECK(r.cpu.reason==Stop::model_limit&&!r.cpu.retired&&h.proc.running_spu_references()[0]->stop&&h.proc.running_spu_references()[0]->stop->reason==Stop::signal&&h.proc.running_spu_references()[0]->stop->detail==0x123&&!h.proc.spu_group_reference()->completed&&h.proc.owned_event_queues()[0]->ports==1&&!h.proc.owned_event_queues()[0]->pending);
      for(unsigned i=0;i<6;++i){const auto& a=*h.proc.running_spu_references()[i];CHECK(a.retired==(i==0?15u:14u)&&!a.thread_exit_status&&!a.signal_channels->host_class2_mailbox_state().value_or(Class2MailboxState{}).request_count);for(unsigned j=0;j<Spu::local_size;++j){U v=old[i]->read(j,1);if(j>=0x200&&j<0x240){const std::array<std::uint32_t,4> answers{3,0x20,0xffffffffu,0xffffffffu};const unsigned n=(j-0x200)/16,pos=(j-0x200)%16;v=pos<4?(answers[n]>>(24-8*pos))&255u:0u;}CHECK(a.context->local.read(j,1)==v);++ls_bytes;}}
      std::cout<<"Synthetic six option2 SPUs with "<<(mailbox?"signal+mailbox":"signal-only")<<" composition: actual PPU TB stores 1fffffffc->1ffffffff->200000000; all block on DEC0, same owner underflow, timer0x20 consumed, masked ACK freeze through tick20000000b; explicit STOP123, complete LS exact\n";++cases;
    }
    std::cout<<"Shared-owner option2 lifecycle cases="<<cases<<" checks="<<checks<<" LS bytes="<<ls_bytes<<" PASS; explicit external timebase only, no SPURS/game claim\n";
}
