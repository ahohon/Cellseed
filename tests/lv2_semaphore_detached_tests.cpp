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
        check(p->enable_thread_semaphore_detached()&&p->sequential_join_stats(),"enable joinable wave profile");
        check(!p->enable_thread_sibling_sync()&&!p->enable_thread_nested_sync()&&!p->enable_event_flags(true,true,true)&&
            !p->enable_large_tty()&&!p->enable_ram_output()&&!p->enable_rsx_resources(),"isolated profiles");
        check(p->imports().bind(bytes,mem,true).empty()&&mem.map_main_stack(),"bind/map");
        main.pc=elf.entry;main.gpr[2]=elf.toc;main.gpr[1]=Memory::initial_sp;
        main.gpr[7]=CellTls::thread;main.gpr[8]=elf.tls->va;main.gpr[9]=elf.tls->filesz;main.gpr[10]=elf.tls->memsz;
        main.gpr[12]=0x100000;check(!p->advance_to(1),"no injected time");
    }
};



struct Case {const char* name;U total,det_create,det_reap,det_retired,waits,woken,timeouts,pending,clock;Stop stop;};
constexpr Case cases[]={
 {"normal",863,1,1,75,1,1,0,0,1000000,Stop::guest_exit},{"overflow",872,1,1,75,1,1,0,0,1000000,Stop::guest_exit},
 {"timeout",860,1,1,78,1,0,1,0,1000000,Stop::guest_exit},{"deadlock",818,1,0,49,2,0,0,2,0,Stop::model_limit},
 {"main-exit-live",817,1,0,49,1,0,0,1,0,Stop::model_limit},{"raw-exit",839,1,0,65,1,1,0,0,0,Stop::model_limit},
 {"invalid-tp",850,1,0,76,1,1,0,0,0,Stop::model_limit},{"stale-join",819,1,0,49,1,0,0,1,0,Stop::model_limit},
 {"detached-capacity",836,1,0,49,1,0,0,1,0,Stop::model_limit},{"after-reap",876,1,1,75,1,1,0,0,1000000,Stop::model_limit},
 {"joinable-refusal",836,1,0,49,1,0,0,1,0,Stop::model_limit},{"before-second-join",405,0,0,0,0,0,0,0,0,Stop::model_limit},
 {"stale-sequential",819,1,0,49,1,0,0,1,0,Stop::model_limit},{"both-timeout",869,1,1,78,2,0,2,0,1000100,Stop::guest_exit}};
int main(int argc,char** argv)try{
 if(argc!=std::size(cases)+1)return 2;
 for(std::size_t n=0;n<std::size(cases);++n){
  const auto& c=cases[n];
  for(U slice:{1,7,1000}){
   Fixture f(argv[n+1]);auto& p=*f.p;Lv2Result r{};U total=0;bool saw_second=false,saw_detached=false,saw_wait=false,saw_reap=false;
   do {
    auto before=*p.thread_pair_stats();auto old=*p.thread_pair_reuse_stats();auto seq=*p.sequential_join_stats();auto se=*p.semaphore_stats();auto clock=p.clock_us();auto pending=p.semaphore_waiters();
    r=p.run(f.main,f.mem,slice);total+=r.cpu.retired;check(total<5000,"bounded progress");
    auto st=*p.thread_pair_stats();auto ds=*p.thread_pair_reuse_stats();auto sq=*p.sequential_join_stats();auto now=*p.semaphore_stats();
    if(slice==1&&sq.joined>seq.joined){saw_second=true;check(st.joins==2&&sq.id==0x100000d&&!f.mem.covers(Memory::worker_stack_at(0),1)&&!f.mem.covers(Memory::worker_tls_at(0),1),"actual second join frees mapping");}
    if(slice==1&&ds.creates>old.creates){
      saw_detached=true;check(saw_second&&ds.last_id==0x100000e&&ds.last_slot==0&&st.creates==before.creates+1&&f.mem.read(0x23020,8)==0x1000002&&f.mem.read(0x23070,8)==0x100000d&&f.mem.read(0x230a0,8)==0x100000e,"fresh detached generation after two genuine reaps");
      check_slot(f.mem,0,true);check(f.mem.read(tls_addr(0),8)==0x1234&&f.mem.read(tls_addr(0)+8,8)==0,"new generation pristine TLS");
      for(std::size_t i=1;i<10;++i)check_slot(f.mem,i,false);
    }
    if(slice==1&&now.enqueued>se.enqueued){
      check(p.semaphore_waiters()==pending+1&&p.clock_us()==clock&&p.semaphores()[0].value==0,"actual pending wait");
      if(st.last_context==1)saw_wait=true;
    }
    if(slice==1&&now.woken>se.woken)check(p.semaphore_waiters()+1==pending&&p.clock_us()==clock&&now.woken==se.woken+1&&p.semaphores()[0].value==0,"actual post consumes credit");
    if(slice==1&&now.timeouts>se.timeouts)check(p.semaphore_waiters()+now.timeouts-se.timeouts==pending&&p.clock_us()==100&&p.semaphores()[0].value==0,"actual timeout batch");
    if(slice==1&&ds.reaped>old.reaped){
      saw_reap=true;check(ds.last_reaped_id==0x100000e&&ds.last_reaped_slot==0&&st.joins==before.joins&&st.exits==before.exits+1&&p.thread_pair_exit_stats()->last_value==0x65,"actual detached wrapper reaps without invented join");
      check_slot(f.mem,0,false);
    }
   }while(r.cpu.reason==Stop::budget);
   auto st=*p.thread_pair_stats();auto ds=*p.thread_pair_reuse_stats();auto se=*p.semaphore_stats();
   check(r.cpu.reason==c.stop&&total==c.total&&ds.creates==c.det_create&&ds.reaped==c.det_reap&&ds.retired==c.det_retired&&se.enqueued==c.waits&&se.woken==c.woken&&se.timeouts==c.timeouts&&p.semaphore_waiters()==c.pending&&p.clock_us()==c.clock,"exact state");
   check(st.joins==(n==11?1:2)&&st.exits==(n==11?1:2+c.det_reap)&&ds.last_id==(c.det_create?0x100000e:0)&&ds.last_reaped_id==(c.det_reap?0x100000e:0),"real join and identity counts");
   if(n==3)check(se.deadlocks==1,"genuine all-blocked deadlock");
   if(n==7||n==12)check(f.mem.read(0x23358,8)==0,"stale identity did not publish join output");
   if(n==8||n==9||n==10)check(f.mem.read(0x230a0,8)==0x100000e,"capacity refusal preserves returned ID");
   if(c.stop==Stop::guest_exit)check(!p.semaphore_waiters()&&p.semaphores().empty(),"actual guest exit cleanup");
   if(c.det_create)check_slot(f.mem,0,!c.det_reap);
   if(slice==1&&c.det_create)check(saw_detached&&saw_wait&&saw_reap==bool(c.det_reap),"actual lifetime/wait events observed");
  }
 }
 {
  Fixture f(argv[14]);auto& p=*f.p;Lv2Result r{};
  for(U i=0;i<2000&&p.semaphore_waiters()!=2;++i){r=p.run(f.main,f.mem,1);check(r.cpu.reason==Stop::budget,"reach actual mixed wait queue");}
  check(p.semaphore_waiters()==2&&p.thread_pair_main_waiting()&&f.main.gpr[11]==92&&f.main.gpr[4]==100,"actual main wait");
  f.main.gpr[4]=101;
  do{r=p.run(f.main,f.mem,1);}while(r.cpu.reason==Stop::budget);
  check(r.cpu.reason==Stop::model_limit&&p.semaphore_waiters()==2&&p.semaphore_stats()->timeouts==0&&p.semaphore_stats()->woken==0&&!p.clock_us()&&p.thread_pair_reuse_stats()->reaped==0,"corrupt wait refused before time or reap");
  check_slot(f.mem,0,true);
 }
 std::cout<<"semaphore detached PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
