// Actual bounded second joinable poster reuses only genuinely reaped slot.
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
        check(p->enable_thread_semaphore_poster_second()&&p->sequential_join_stats(),"enable semaphore poster second profile");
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
 {"normal",1734,3,3,229,2,2,158,3,3,0,0,4,4,6000000,Stop::guest_exit},
 {"overflow-second",1743,3,3,229,2,2,167,3,3,0,0,4,4,6000000,Stop::guest_exit},
 {"second-capacity",1747,3,3,229,2,2,158,3,3,0,0,4,4,6000000,Stop::model_limit},
 {"second-live-capacity",1618,3,1,177,2,1,115,3,1,0,2,2,2,3000000,Stop::model_limit},
 {"before-first-join",1442,3,0,151,1,0,36,3,0,0,3,0,0,0,Stop::model_limit},
 {"before-first-reap",1537,3,0,168,1,1,79,4,1,0,3,2,2,3000000,Stop::model_limit},
 {"wrong-elapsed",1546,3,1,177,1,1,79,3,1,0,2,2,2,2000000,Stop::model_limit},
 {"too-late",1546,3,1,177,1,1,79,3,1,0,2,2,2,4000000,Stop::model_limit},
 {"wrong-arg",1546,3,1,177,1,1,79,3,1,0,2,2,2,3000000,Stop::model_limit},
 {"wrong-flags",1546,3,1,177,1,1,79,3,1,0,2,2,2,3000000,Stop::model_limit},
 {"different-descriptor",1546,3,1,177,1,1,79,3,1,0,2,2,2,3000000,Stop::model_limit},
 {"peer-wake",1586,3,2,203,1,1,79,3,2,0,1,3,3,4000000,Stop::model_limit},
 {"aliased-output",1547,3,1,177,1,1,79,3,1,0,2,2,2,3000000,Stop::model_limit},
 {"aliased-descriptor",1573,3,1,191,1,1,79,3,1,0,2,2,2,3000000,Stop::model_limit},
 {"aliased-name",1573,3,1,191,1,1,79,3,1,0,2,2,2,3000000,Stop::model_limit},
 {"main-exit-live",1580,3,1,177,2,1,96,3,1,0,2,2,2,3000000,Stop::model_limit},
 {"second-raw",1662,3,1,205,2,1,148,3,3,0,0,3,3,4000000,Stop::model_limit},
 {"second-bad-tp",1695,3,1,227,2,1,159,3,3,0,0,3,3,4000000,Stop::model_limit},
 {"second-bad-join-output",1586,3,1,177,2,1,99,3,1,0,2,2,2,3000000,Stop::model_limit},
 {"second-wrong-join",1584,3,1,177,2,1,98,3,1,0,2,2,2,3000000,Stop::model_limit},
 {"second-deadlock",1644,3,2,206,2,1,129,4,1,1,2,2,2,900000000,Stop::model_limit}
};
constexpr std::array<std::size_t,3> slots{0,6,7};
int main(int argc,char** argv)try{
 if(argc!=std::size(cases)+1)return 2;
 for(std::size_t n=0;n<std::size(cases);++n){
  const auto& c=cases[n];const std::string_view mode=c.name;
  for(U slice:{1,7,1000}){
   Fixture f(argv[n+1]);auto& p=*f.p;Lv2Result r{};U total=0;bool saw_second_join=false;U poster_creates=0,poster_sleeps=0,poster_wakes=0,poster_posts=0,poster_joins=0,created=0,waited=0,reaped=0;
   do {
    auto before=*p.thread_pair_stats();auto old=*p.thread_pair_reuse_stats();auto seq=*p.sequential_join_stats();auto sem=*p.semaphore_stats();auto wave_before=*p.thread_pair_wave_stats();auto sleep_before=*p.thread_pair_sleep_stats();auto clock=p.clock_us();auto pending=p.semaphore_waiters();
    const auto first_before=p.semaphore_wait_probe(1),second_before=p.semaphore_wait_probe(7),third_before=p.semaphore_wait_probe(8);
    const bool old_poster_mapping=f.mem.covers(Memory::worker_stack_at(9),1)||f.mem.covers(Memory::worker_tls_at(9),1);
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
      const U next=++poster_creates;check(next<=2&&created==3&&waited==3&&wave.creates==next&&wave.id==0x1000010+next&&wave.slot==9&&st.creates==before.creates+1&&p.thread_pair_wave_live()&&!old_poster_mapping&&p.clock_us()==clock&&p.semaphore_waiters()==4-next&&f.mem.read(next==1?0x23448:0x23460,8)==wave.id,"fresh poster in genuinely unmapped slot");
      check(p.semaphore_wait_probe(1)==first_before&&p.semaphore_wait_probe(7)==second_before&&p.semaphore_wait_probe(8)==third_before,"exact wait requests retained");
      if(next==1){
       check(!wave_before.creates&&first_before&&second_before&&third_before&&p.thread_pair_detached_count()==3&&clock==0,"first poster after three waits");
       check_slot(f.mem,0,true);check(f.mem.read(tls_addr(0),8)==0x7777,"first peer TLS unchanged");
      }else{
       check(wave_before.creates==1&&wave_before.joined==1&&poster_joins==1&&poster_posts==1&&reaped==1&&clock==3000000&&
          !first_before&&second_before&&third_before&&third_before->deadline==900000000&&p.thread_pair_detached_count()==2&&f.mem.read(0x23448,8)==0x1000011&&f.mem.read(0x23450,8)==0x95,"second poster only after real prior join/reap and exact elapsed time");
       check_slot(f.mem,0,false);
      }
      for(std::size_t i=1;i<3;++i){check_slot(f.mem,slots[i],true);check(f.mem.read(tls_addr(slots[i]),8)==0x7777+i&&f.mem.read(tls_addr(slots[i])+8,8)==0x8888+i,"remaining peer TLS unchanged");}
      check_slot(f.mem,9,true);check(f.mem.read(tls_addr(9),8)==0x1234&&f.mem.read(tls_addr(9)+8,8)==0,"reused poster mapping starts pristine TLS");
    }
    if(slice==1&&now.enqueued>sem.enqueued){
      check(p.semaphore_waiters()==pending+1&&p.clock_us()==clock&&p.semaphores()[0].value==0,"actual pending wait");++waited;
      const auto probe=p.semaphore_wait_probe(st.last_context);check(bool(probe),"actual saved wait");
      if(st.last_context==8)check(probe->thread_id==0x1000010&&probe->timeout==900000000&&probe->deadline==clock+probe->timeout,"actual guest long third timeout");
      if(st.last_context==10)check(mode=="second-deadlock"&&probe->thread_id==0x1000012&&!probe->deadline&&!probe->timeout,"second poster actual indefinite wait, not fabricated post");
      if(st.last_context==1&&waited==4)check(mode=="before-first-reap"&&clock==1000000&&probe->thread_id==0x100000e&&!probe->deadline,"first waiter genuinely waits again without reaping");
    }
    if(slice==1&&slept.enqueued>sleep_before.enqueued&&(slept.last_caller==0x1000011||slept.last_caller==0x1000012)){
      const U next=++poster_sleeps;
      check(poster_creates==next&&slept.last_caller==0x1000010+next&&slept.last_seconds==1&&slept.last_deadline==(next==1?1000000ull:4000000ull)&&clock==(next==1?0ull:3000000ull)&&p.semaphore_waiters()==4-next,"actual 1s poster sleep registration");
    }
    if(slice==1&&slept.completed>sleep_before.completed&&((p.clock_us()==1000000&&poster_wakes==0)||(p.clock_us()==4000000&&poster_wakes==1&&poster_sleeps==2))){
      const U next=++poster_wakes;
      check(poster_sleeps==next&&p.thread_pair_main_waiting()&&p.semaphore_waiters()==4-next&&p.semaphore_wait_probe(1)==first_before&&p.semaphore_wait_probe(7)==second_before&&p.semaphore_wait_probe(8)==third_before,"actual poster wake at virtual deadline, peers pending");
    }
    if(slice==1&&now.woken>sem.woken){
      const U delta=now.woken-sem.woken;check(p.semaphore_waiters()+delta==pending&&p.clock_us()==clock&&p.semaphores()[0].value==0,"actual post consumes credit");
      if(st.last_context==10){
       const U next=++poster_posts;
       check(poster_wakes==next&&delta==next&&clock==(next==1?1000000ull:4000000ull)&&!p.semaphore_wait_probe(1),"actual poster wakes correct count");
       if(next==1)check(p.semaphore_wait_probe(7)==second_before&&p.semaphore_wait_probe(8)==third_before,"first FIFO only, preserve other two");
       else check(next==2&&second_before&&third_before&&!p.semaphore_wait_probe(7)&&!p.semaphore_wait_probe(8),"second poster wakes both remaining FIFO waiters");
      }
    }
    if(slice==1&&now.timeouts>sem.timeouts){
      check(mode=="second-deadlock"&&p.clock_us()==900000000&&p.semaphore_waiters()+now.timeouts-sem.timeouts==pending&&!p.semaphore_wait_probe(8)&&p.semaphore_wait_probe(7)==second_before,"real long timeout during second poster deadlock");
    }
    if(slice==1&&wave.joined>wave_before.joined){
      const U next=++poster_joins;check(poster_posts==next&&wave.joined==next&&wave.id==0x1000010+next&&wave.exit_value==0x94+next&&st.joins==before.joins+1&&st.exits==before.exits+1&&f.mem.read(next==1?0x23450:0x23468,8)==wave.exit_value&&!p.thread_pair_wave_live(),"actual distinct poster wrapper exit and join publishes result");
      check_slot(f.mem,9,false);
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
   if(mode=="second-deadlock")check(se.deadlocks==1,"genuine all-blocked deadlock");
   if(mode=="second-wrong-join")check(f.mem.read(0x23358,8)==0,"detached identity did not publish join output");
   if(mode=="before-first-reap")check(p.semaphore_wait_probe(1)&&p.semaphore_wait_probe(7)&&p.semaphore_wait_probe(8)&&p.semaphore_wait_probe(1)->sequence>p.semaphore_wait_probe(8)->sequence&&ds.reaped==0&&p.clock_us()==3000000,"real still-live first generation refuses second poster even at proper clock");
   if(mode=="different-descriptor")check(p.last_pair_create_probe()->descriptor==0x23418&&p.last_pair_accepted_create()->descriptor==0x23410&&f.mem.read(0x23418,8)==f.mem.read(0x23410,8),"same bytes but different descriptor refused");
   check(wave.id==0x1000010+c.wcreates&&f.mem.read(0x23448,8)==0x1000011,"returned first poster ID preserved");
   check(f.mem.read(0x23460,8)==(c.wcreates==2?0x1000012ull:0ull),"refused second/third poster never publishes ID");
   check(f.mem.read(0x23450,8)==(c.wjoined>=1?0x95ull:0ull)&&f.mem.read(0x23468,8)==(c.wjoined==2?0x96ull:0ull),"distinct actual join results only after wrapper");
   if(mode=="aliased-output")check(f.mem.read(tls_addr(7),8)==0x7779&&f.mem.read(tls_addr(7)+8,8)==0x888a&&p.last_pair_create_probe()->id_out==tls_addr(7),"alias output refusal preserved third TLS");
   if(mode=="aliased-descriptor"||mode=="aliased-name"){
      const U stack=Memory::worker_stack_at(7);check(f.mem.read(stack,8)==0x1b50000008640ull&&f.mem.read(stack+8,8)==0x706f737400000000ull,"alias descriptor/name preserved");
      check(mode=="aliased-descriptor"?p.last_pair_create_probe()->descriptor==stack:p.last_pair_create_probe()->name==stack+8,"genuine valid mapped alias attempted");
   }
   if(mode=="second-bad-join-output")check(f.main.gpr[4]==Memory::worker_stack_at(9)&&p.thread_pair_wave_live(),"genuine invalid join output and live second poster");
   if(c.stop==Stop::guest_exit)check(!p.semaphore_waiters()&&p.semaphores().empty(),"actual guest exit cleanup");
   check_slot(f.mem,0,p.thread_pair_worker_live());check_slot(f.mem,6,p.thread_pair_detached_second_live());check_slot(f.mem,7,p.thread_pair_detached_third_live());check_slot(f.mem,9,p.thread_pair_wave_live());
   if(slice==1)check(created==c.creates&&reaped==c.reaped&&waited==c.waits&&poster_creates==c.wcreates&&poster_joins==c.wjoined,"actual lifetime/wait events observed");
  }
 }
 {
  Fixture f(argv[1]);auto& p=*f.p;Lv2Result r{};
  for(U i=0;i<4000&&!(p.thread_pair_wave_stats()->creates==2&&p.thread_pair_wave_live()&&p.thread_pair_main_waiting()&&p.thread_pair_sleep_waiters());++i){r=p.run(f.main,f.mem,1);check(r.cpu.reason==Stop::budget,"reach actual second poster sleep and main join");}
  check(p.thread_pair_wave_stats()->creates==2&&p.thread_pair_wave_live()&&p.thread_pair_main_waiting()&&p.thread_pair_sleep_waiters()==1&&f.main.gpr[3]==0x1000012&&f.main.gpr[4]==0x23468,"actual saved second poster join");
  f.main.gpr[4]=Memory::worker_stack_at(9);
  do{r=p.run(f.main,f.mem,1);}while(r.cpu.reason==Stop::budget);
  check(r.cpu.reason==Stop::model_limit&&p.thread_pair_wave_stats()->joined==1&&p.thread_pair_stats()->joins==3&&p.thread_pair_wave_live()&&!f.mem.read(0x23468,8)&&f.mem.read(0x23450,8)==0x95,"corrupted saved second join refused before TLS or result publication");
  check_slot(f.mem,9,true);check(f.mem.read(tls_addr(9),8)==0x777b,"second poster TLS intact after refused wrapper");
 }
 std::cout<<"semaphore poster second PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
