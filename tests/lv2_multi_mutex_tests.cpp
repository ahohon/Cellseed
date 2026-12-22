// Actual final joinable guest wave after four detached creations.
#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
using namespace cellseed;
using U=std::uint64_t;
std::size_t checks=0;
void check(bool v,const char* why){++checks;if(!v)throw std::runtime_error(why);}
constexpr U tls_addr(std::size_t slot){return Memory::worker_tls_at(slot)+Memory::worker_tls_system;}
void check_slot(Memory& m,std::size_t slot,bool live){
    const U stack=Memory::worker_stack_at(slot),tls=Memory::worker_tls_at(slot);std::uint32_t op=0;
    check(m.covers(stack,1)==live&&m.covers(tls,1)==live,"slot actual liveness");
    check(!m.covers(stack-1,1)&&!m.covers(stack+Memory::worker_stack_bytes,1)&&!m.covers(tls-1,1)&&
          !m.fetch32(stack,op)&&!m.fetch32(tls,op),"slot actual NX/guards");
    if(live)check(m.data_prefix(stack,8192,true)==4096&&!m.covers(stack+4092,8)&&!m.valid_output(stack+4092,8),"stack bounded");
}

struct Fixture{
    Memory mem{32u<<20};Ppu main{};
    std::vector<std::uint8_t> bytes;ElfResult elf;
    std::unique_ptr<Lv2Process> p;
    explicit Fixture(const char* path){
        std::ifstream in(path,std::ios::binary);bytes.assign(std::istreambuf_iterator<char>{in},{});
        elf=load_elf(bytes,mem,{.cell_thread=true});
        check(bool(elf)&&bool(elf.tls),"load");
        p=std::make_unique<Lv2Process>(elf.tls);
        check(p->enable_thread_multi_mutex()&&p->thread_pair_multi_mutex_stats(),"enable joinable wave profile");
        check(!p->enable_thread_sibling_sync()&&!p->enable_thread_nested_sync()&&!p->enable_event_flags(true,true,true)&&
            !p->enable_large_tty()&&!p->enable_ram_output()&&!p->enable_rsx_resources(),"isolated profiles");
        check(p->imports().bind(bytes,mem,true).empty()&&mem.map_main_stack(),"bind/map");
        main.pc=elf.entry;main.gpr[2]=elf.toc;main.gpr[1]=Memory::initial_sp;
        main.gpr[7]=CellTls::thread;main.gpr[8]=elf.tls->va;main.gpr[9]=elf.tls->filesz;main.gpr[10]=elf.tls->memsz;
        main.gpr[12]=0x100000;check(!p->advance_to(1),"no injected time");
    }
};

struct Case {const char* name;U total,enqueued,transfers,timeouts,clock;Stop stop;};
constexpr Case cases[]={
 {"fifo",1669,3,3,0,0,Stop::guest_exit},{"priority",1669,3,3,0,0,Stop::guest_exit},
 {"recursive",1724,3,3,0,0,Stop::guest_exit},{"timeout-all",1581,3,0,3,1000000,Stop::guest_exit},
 {"timeout-one",1649,3,2,1,1000000,Stop::guest_exit},{"atomic-unlock",2593,4,4,0,0,Stop::guest_exit},
 {"atomic-timeout",2479,4,0,4,1000000,Stop::guest_exit},{"priority-main",2315,4,0,0,0,Stop::model_limit},{"alias-deadline",2327,3,0,0,0,Stop::model_limit}};
constexpr U obj=0x23140;
int main(int argc,char** argv)try{
 if(argc!=std::size(cases)+1)return 2;
 for(std::size_t n=0;n<std::size(cases);++n){
  const auto& c=cases[n];
  for(U slice:{1,7,1000}){
   Fixture f(argv[n+1]);auto& p=*f.p;Lv2Result r{};U total=0;std::vector<U> owners;
   do {
    auto before=*p.thread_pair_mutex_stats();auto old=p.thread_pair_mutex_waiters();auto clock=p.clock_us();auto owner=f.mem.read(obj,4);
    r=p.run(f.main,f.mem,slice);total+=r.cpu.retired;check(total<5000,"bounded progress");
    auto now=*p.thread_pair_mutex_stats();auto multi=*p.thread_pair_multi_mutex_stats();
    if(slice==1&&now.transfers>before.transfers){
     check(now.transfers==before.transfers+1&&p.thread_pair_mutex_waiters()+1==old&&multi.last_owner==owner&&multi.last_woken==f.mem.read(obj,4)&&multi.last_remaining==f.mem.read(obj+4,4)&&p.clock_us()==clock,"atomic actual transfer");
     owners.push_back(multi.last_woken);
    }
    if(slice==1&&now.timeouts>before.timeouts)check(f.mem.read(obj,4)==owner&&p.thread_pair_mutex_waiters()+now.timeouts-before.timeouts==old&&p.clock_us()==100,"actual timeout batch");
   }while(r.cpu.reason==Stop::budget);
   auto st=*p.thread_pair_mutex_stats();auto multi=*p.thread_pair_multi_mutex_stats();
   check(r.cpu.reason==c.stop&&total==c.total&&st.enqueued==c.enqueued&&st.transfers==c.transfers&&st.timeouts==c.timeouts&&p.clock_us()==c.clock&&multi.peak_waiters==c.enqueued,"exact final trace");
   if(c.stop==Stop::guest_exit){
    check(!p.thread_pair_mutex_waiters()&&p.lwmutex_queues().empty()&&st.reaped==1&&f.mem.read(obj,4)==UINT32_MAX,"real exit cleanup");
    for(std::size_t s=0;s<4;++s)check_slot(f.mem,s,false);
   }else if(n==8)check(p.thread_pair_mutex_waiters()==3&&p.thread_pair_flag_waiters()==1&&f.mem.read(obj,4)==0x1000002&&f.mem.read(obj+4,4)==3&&!st.transfers&&!st.timeouts&&!p.thread_pair_flag_stats()->timeouts,"flag result alias refused before deadline publication");
   else check(p.thread_pair_mutex_waiters()==4&&f.mem.read(obj,4)==0x1000002&&f.mem.read(obj+4,4)==4&&!st.transfers&&!st.timeouts,"unknown main priority refused atomically");
   if(slice==1){
    const std::vector<U> expected=n==1?std::vector<U>{0x1000003,0x1000004,0x1000005}:n==4?std::vector<U>{0x1000005,0x1000003}:n==5?std::vector<U>{0x1000004,0x1000005,0x1000003,1}:c.transfers?std::vector<U>{0x1000004,0x1000005,0x1000003}:std::vector<U>{};
    check(owners==expected,"actual FIFO vs priority transfer order");
   }
  }
 }
 for(std::size_t n:{5u,6u}){
  Fixture f(argv[n+1]);auto& p=*f.p;Lv2Result r{};
  for(U i=0;i<5000&&p.thread_pair_mutex_waiters()!=4;++i){r=p.run(f.main,f.mem,1);check(r.cpu.reason==Stop::budget,"reach real wait queue");}
  check(p.thread_pair_mutex_waiters()==4&&f.main.gpr[3]==obj,"actual main pending request");
  f.main.gpr[4]^=1;
  do{r=p.run(f.main,f.mem,1);}while(r.cpu.reason==Stop::budget);
  auto st=*p.thread_pair_mutex_stats();
  check(r.cpu.reason==Stop::model_limit&&f.mem.read(obj,4)==0x1000002&&f.mem.read(obj+4,4)==4&&p.thread_pair_mutex_waiters()==4&&!st.transfers&&!st.timeouts&&!p.clock_us(),"corrupt saved request fails atomically");
 }
 std::cout<<"multi-mutex PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
