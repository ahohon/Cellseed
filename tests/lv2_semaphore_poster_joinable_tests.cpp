// Actual bounded first joinable poster after three validated semaphore waiters.
#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <algorithm>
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
        check(p->enable_thread_semaphore_poster_joinable()&&p->sequential_join_stats(),"enable semaphore poster joinable profile");
        check(!p->enable_thread_sibling_sync()&&!p->enable_thread_nested_sync()&&!p->enable_event_flags(true,true,true)&&
            !p->enable_large_tty()&&!p->enable_ram_output()&&!p->enable_rsx_resources(),"isolated profiles");
        check(p->imports().bind(bytes,mem,true).empty()&&mem.map_main_stack(),"bind/map");
        main.pc=elf.entry;main.gpr[2]=elf.toc;main.gpr[1]=Memory::initial_sp;
        main.gpr[7]=CellTls::thread;main.gpr[8]=elf.tls->va;main.gpr[9]=elf.tls->filesz;main.gpr[10]=elf.tls->memsz;
        main.gpr[12]=0x100000;check(!p->advance_to(1),"no injected time");
    }
};






struct Case {const char* name;U total,creates,reaped,retired,wcreates,wjoined,wretired,waits,woken,timeouts,pending,sleeps,completed,clock;Stop stop;};
constexpr Case cases[]={
 {"normal",1699,3,3,229,1,1,77,3,3,0,0,2,2,2000000,Stop::guest_exit},
 {"overflow-poster",1708,3,3,229,1,1,86,3,3,0,0,2,2,2000000,Stop::guest_exit},
 {"poster-capacity",1643,3,1,177,1,1,77,3,1,0,2,1,1,1000000,Stop::model_limit},
 {"poster-live-capacity",1436,3,0,151,1,0,36,3,0,0,3,0,0,0,Stop::model_limit},
 {"bad-arg",1364,3,0,151,0,0,0,3,0,0,3,0,0,0,Stop::model_limit},
 {"wrong-flags",1364,3,0,151,0,0,0,3,0,0,3,0,0,0,Stop::model_limit},
 {"before-third-wait",1177,3,0,134,0,0,0,2,0,0,2,0,0,0,Stop::model_limit},
 {"before-third-create",1104,2,0,98,0,0,0,2,0,0,2,0,0,0,Stop::model_limit},
 {"peer-wake",1404,3,1,177,0,0,0,3,1,0,2,1,1,1000000,Stop::model_limit},
 {"short-third",1357,3,0,148,0,0,0,3,0,0,3,0,0,0,Stop::model_limit},
 {"elapsed-deadline",1369,3,0,151,0,0,0,3,0,0,3,1,1,1000000,Stop::model_limit},
 {"aliased-output",1365,3,0,151,0,0,0,3,0,0,3,0,0,0,Stop::model_limit},
 {"aliased-descriptor",1391,3,0,165,0,0,0,3,0,0,3,0,0,0,Stop::model_limit},
 {"aliased-name",1391,3,0,165,0,0,0,3,0,0,3,0,0,0,Stop::model_limit},
 {"main-exit-live",1398,3,0,151,1,0,17,3,0,0,3,0,0,0,Stop::model_limit},
 {"poster-raw",1464,3,0,165,1,0,67,3,1,0,2,1,1,1000000,Stop::model_limit},
 {"poster-bad-tp",1486,3,0,176,1,0,78,3,1,0,2,1,1,1000000,Stop::model_limit},
 {"poster-bad-join-output",1404,3,0,151,1,0,20,3,0,0,3,0,0,0,Stop::model_limit},
 {"poster-wrong-join",1402,3,0,151,1,0,19,3,0,0,3,0,0,0,Stop::model_limit},
 {"poster-deadlock",1460,3,1,180,1,0,48,4,0,1,3,0,0,900000000,Stop::model_limit}
};
constexpr std::array<std::size_t,3> slots{0,6,7};
int main(int argc,char** argv)try{
 if(argc!=std::size(cases)+1)return 2;
 for(std::size_t n=0;n<std::size(cases);++n){
  const auto& c=cases[n];const std::string_view mode=c.name;
  for(U slice:{1,7,1000}){
   Fixture f(argv[n+1]);auto& p=*f.p;Lv2Result r{};U total=0;bool saw_second_join=false,saw_poster=false,saw_poster_sleep=false,saw_poster_wake=false,saw_poster_post=false,saw_poster_join=false;U created=0,waited=0,reaped=0;
   do {
    auto before=*p.thread_pair_stats();auto old=*p.thread_pair_reuse_stats();auto seq=*p.sequential_join_stats();auto sem=*p.semaphore_stats();auto wave_before=*p.thread_pair_wave_stats();auto sleep_before=*p.thread_pair_sleep_stats();auto clock=p.clock_us();auto pending=p.semaphore_waiters();
    const auto first_before=p.semaphore_wait_probe(1),second_before=p.semaphore_wait_probe(7),third_before=p.semaphore_wait_probe(8);
    r=p.run(f.main,f.mem,slice);total+=r.cpu.retired;check(total<5000,"bounded progress");
    auto st=*p.thread_pair_stats();auto ds=*p.thread_pair_reuse_stats();auto sq=*p.sequential_join_stats();auto now=*p.semaphore_stats();auto wave=*p.thread_pair_wave_stats();auto slept=*p.thread_pair_sleep_stats();
    if(slice==1&&sq.joined>seq.joined){saw_second_join=true;check(st.joins==2&&sq.id==0x100000d&&!f.mem.covers(Memory::worker_stack_at(0),1)&&!f.mem.covers(Memory::worker_tls_at(0),1),"actual second join frees mapping");}
    if(slice==1&&ds.creates>old.creates){
      ++created;check(created<=3,"bounded generations");const auto slot=slots[created-1];
      check(saw_second_join&&ds.creates==created&&ds.last_id==0x100000d+created&&ds.last_slot==slot&&st.creates==before.creates+1&&f.mem.read(0x23020,8)==0x1000002&&f.mem.read(0x23070,8)==0x100000d&&f.mem.read(0x230a0,8)==0x100000e,"fresh detached generation after two genuine reaps");
      check_slot(f.mem,slot,true);check(f.mem.read(tls_addr(slot),8)==0x1234&&f.mem.read(tls_addr(slot)+8,8)==0,"new generation pristine TLS");
      if(created>=2)check(first_before&&p.semaphore_wait_probe(1)==first_before&&p.semaphore_waiters()==pending&&p.clock_us()==clock,"first actual wait preserved");
      if(created==3)check(second_before&&p.semaphore_wait_probe(7)==second_before&&p.semaphore_waiters()==2&&f.mem.read(0x23440,8)==0x1000010,"both ordered waits preserved");
    }
    if(slice==1&&wave.creates>wave_before.creates){
      check(!saw_poster&&created==3&&waited==3&&wave.creates==1&&wave.id==0x1000011&&wave.slot==9&&st.creates==before.creates+1&&p.thread_pair_wave_live()&&p.thread_pair_detached_count()==3&&p.clock_us()==clock&&p.semaphore_waiters()==3&&f.mem.read(0x23448,8)==0x1000011,"fresh actual poster after three waits");
      check(first_before&&second_before&&third_before&&p.semaphore_wait_probe(1)==first_before&&p.semaphore_wait_probe(7)==second_before&&p.semaphore_wait_probe(8)==third_before,"three exact waits retained");
      for(std::size_t i=0;i<3;++i){check_slot(f.mem,slots[i],true);check(f.mem.read(tls_addr(slots[i]),8)==0x7777+i&&f.mem.read(tls_addr(slots[i])+8,8)==0x8888+i,"peer TLS unchanged");}
      check_slot(f.mem,9,true);check(f.mem.read(tls_addr(9),8)==0x1234&&f.mem.read(tls_addr(9)+8,8)==0,"poster starts pristine TLS");
      for(std::size_t i:{1,2,3,4,5,8})check_slot(f.mem,i,false);
      saw_poster=true;
    }
    if(slice==1&&now.enqueued>sem.enqueued){
      check(p.semaphore_waiters()==pending+1&&p.clock_us()==clock&&p.semaphores()[0].value==0,"actual pending wait");++waited;
      const auto probe=p.semaphore_wait_probe(st.last_context);check(bool(probe),"actual saved wait");
      if(st.last_context==8)check(probe->thread_id==0x1000010&&probe->timeout==(mode=="short-third"?100ull:900000000ull)&&probe->deadline==clock+probe->timeout,"actual guest long/short third timeout");
      if(st.last_context==10)check(mode=="poster-deadlock"&&probe->thread_id==0x1000011&&!probe->deadline&&!probe->timeout,"poster actual indefinite wait, not fabricated post");
    }
    if(slice==1&&slept.enqueued>sleep_before.enqueued&&slept.last_caller==0x1000011){
      check(saw_poster&&!saw_poster_sleep&&slept.last_seconds==1&&slept.last_deadline==1000000&&clock==0&&p.semaphore_waiters()==3,"actual 1s poster sleep registration");saw_poster_sleep=true;
    }
    if(slice==1&&slept.completed>sleep_before.completed&&p.clock_us()==1000000&&saw_poster_sleep&&!saw_poster_wake){
      check(p.thread_pair_main_waiting()&&p.semaphore_waiters()==3&&p.semaphore_wait_probe(1)==first_before&&p.semaphore_wait_probe(7)==second_before&&p.semaphore_wait_probe(8)==third_before,"actual poster wake at virtual deadline, peers pending");saw_poster_wake=true;
    }
    if(slice==1&&now.woken>sem.woken){
      const U delta=now.woken-sem.woken;check(p.semaphore_waiters()+delta==pending&&p.clock_us()==clock&&p.semaphores()[0].value==0,"actual post consumes credit");
      if(st.last_context==10){
       check(saw_poster_wake&&!saw_poster_post&&now.woken==1&&delta==1&&clock==1000000&&!p.semaphore_wait_probe(1)&&p.semaphore_wait_probe(7)==second_before&&p.semaphore_wait_probe(8)==third_before,"actual poster wakes first FIFO only");saw_poster_post=true;
      }
    }
    if(slice==1&&now.timeouts>sem.timeouts){
      check(mode=="poster-deadlock"&&p.clock_us()==900000000&&p.semaphore_waiters()+now.timeouts-sem.timeouts==pending&&!p.semaphore_wait_probe(8)&&p.semaphore_wait_probe(1)==first_before&&p.semaphore_wait_probe(7)==second_before,"real long timeout during poster deadlock");
    }
    if(slice==1&&wave.joined>wave_before.joined){
      check(saw_poster_post&&!saw_poster_join&&wave.joined==1&&wave.id==0x1000011&&wave.exit_value==0x95&&st.joins==before.joins+1&&st.exits==before.exits+1&&f.mem.read(0x23450,8)==0x95&&!p.thread_pair_wave_live(),"actual poster wrapper exit and join publishes result");
      check_slot(f.mem,9,false);saw_poster_join=true;
    }
    if(slice==1&&ds.reaped>old.reaped){
      ++reaped;const auto slot=ds.last_reaped_slot;const auto it=std::find(slots.begin(),slots.end(),slot);
      check(it!=slots.end(),"known detached slot");const auto index=static_cast<U>(it-slots.begin());
      check(ds.last_reaped_id==0x100000e + index&&st.joins==before.joins&&st.exits==before.exits+1&&p.thread_pair_exit_stats()->last_value==0x65+index*0x10,"actual detached wrapper reaps without invented join");
      check_slot(f.mem,slot,false);
      for(std::size_t i=0;i<created;++i)if(slots[i]!=slot&&f.mem.covers(Memory::worker_stack_at(slots[i]),1))check(f.mem.read(tls_addr(slots[i]),8)==0x7777+i,"peer TLS survived reap");
    }
   }while(r.cpu.reason==Stop::budget);
   auto st=*p.thread_pair_stats();auto ds=*p.thread_pair_reuse_stats();auto se=*p.semaphore_stats();auto wave=*p.thread_pair_wave_stats();auto slept=*p.thread_pair_sleep_stats();
   check(r.cpu.reason==c.stop&&total==c.total&&ds.creates==c.creates&&ds.reaped==c.reaped&&ds.retired==c.retired&&wave.creates==c.wcreates&&wave.joined==c.wjoined&&wave.retired==c.wretired&&se.enqueued==c.waits&&se.woken==c.woken&&se.timeouts==c.timeouts&&p.semaphore_waiters()==c.pending&&slept.enqueued==c.sleeps&&slept.completed==c.completed&&p.clock_us()==c.clock,"exact state");
   check(st.joins==2+c.wjoined&&st.exits==2+c.reaped+c.wjoined&&ds.last_id==0x100000d+c.creates&&p.thread_pair_detached_count()==c.creates-c.reaped,"real join and identity counts");
   if(mode=="poster-deadlock")check(se.deadlocks==1,"genuine all-blocked deadlock");
   if(mode=="poster-wrong-join")check(f.mem.read(0x23358,8)==0,"detached identity did not publish join output");
   if(c.wcreates)check(wave.id==0x1000011&&f.mem.read(0x23448,8)==0x1000011,"returned poster ID preserved");
   else check(!f.mem.read(0x23448,8),"refused poster did not publish ID");
   check(f.mem.read(0x23450,8)==(c.wjoined?0x95ull:0ull),"actual join result only after wrapper");
   if(mode=="aliased-output")check(f.mem.read(tls_addr(7),8)==0x7779&&f.mem.read(tls_addr(7)+8,8)==0x888a&&p.last_pair_create_probe()->id_out==tls_addr(7),"alias output refusal preserved third TLS");
   if(mode=="aliased-descriptor"||mode=="aliased-name"){
      const U stack=Memory::worker_stack_at(7);check(f.mem.read(stack,8)==0x1b50000008640ull&&f.mem.read(stack+8,8)==0x706f737400000000ull,"alias descriptor/name preserved");
      check(mode=="aliased-descriptor"?p.last_pair_create_probe()->descriptor==stack:p.last_pair_create_probe()->name==stack+8,"genuine valid mapped alias attempted");
   }
   if(mode=="poster-bad-join-output")check(f.main.gpr[4]==Memory::worker_stack_at(9)&&p.thread_pair_wave_live(),"genuine invalid join output and live poster");
   if(c.stop==Stop::guest_exit)check(!p.semaphore_waiters()&&p.semaphores().empty(),"actual guest exit cleanup");
   check_slot(f.mem,0,p.thread_pair_worker_live());check_slot(f.mem,6,p.thread_pair_detached_second_live());check_slot(f.mem,7,p.thread_pair_detached_third_live());check_slot(f.mem,9,p.thread_pair_wave_live());
   if(slice==1)check(created==c.creates&&reaped==c.reaped&&waited==c.waits&&saw_poster==bool(c.wcreates)&&saw_poster_join==bool(c.wjoined),"actual lifetime/wait events observed");
  }
 }
 {
  // Actual saved main join tampered only after its valid request was registered.
  Fixture f(argv[1]);auto& p=*f.p;Lv2Result r{};
  for(U i=0;i<3000&&!(p.thread_pair_wave_live()&&p.thread_pair_main_waiting()&&p.thread_pair_sleep_waiters());++i){r=p.run(f.main,f.mem,1);check(r.cpu.reason==Stop::budget,"reach actual poster sleep and main join");}
  check(p.thread_pair_wave_live()&&p.thread_pair_main_waiting()&&p.thread_pair_sleep_waiters()==1&&f.main.gpr[3]==0x1000011&&f.main.gpr[4]==0x23450,"actual saved poster join");
  f.main.gpr[4]=Memory::worker_stack_at(9);
  do{r=p.run(f.main,f.mem,1);}while(r.cpu.reason==Stop::budget);
  check(r.cpu.reason==Stop::model_limit&&p.thread_pair_wave_stats()->joined==0&&p.thread_pair_stats()->joins==2&&p.thread_pair_wave_live()&&!f.mem.read(0x23450,8)&&p.thread_pair_exit_stats()->completed==2,"corrupted saved join refused before poster TLS or result publication");
  check_slot(f.mem,9,true);check(f.mem.read(tls_addr(9),8)==0x777a,"poster TLS intact after refused wrapper");
 }
 std::cout<<"semaphore poster joinable PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
