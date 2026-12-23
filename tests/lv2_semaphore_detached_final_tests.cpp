// Actual bounded final detached generation following two posters and three genuine reaps.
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
        check(p->enable_thread_semaphore_detached_final()&&p->sequential_join_stats(),"enable semaphore final detached profile");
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
 {"normal",2034,4,4,308,2,2,158,4,4,0,0,5,5,7000000,Stop::guest_exit},
 {"overflow",2046,4,4,308,2,2,158,4,4,0,0,5,5,7000000,Stop::guest_exit},
 {"actual-boundary",2007,4,3,282,2,2,158,4,3,0,1,4,4,6000000,Stop::model_limit},
 {"capacity-live",2007,4,3,282,2,2,158,4,3,0,1,4,4,6000000,Stop::model_limit},
 {"capacity-reaped",2047,4,4,308,2,2,158,4,4,0,0,5,5,7000000,Stop::model_limit},
 {"before-second-join",1623,3,1,179,2,1,115,3,1,0,2,2,2,3000000,Stop::model_limit},
 {"before-second-reap",1744,3,2,222,2,2,158,4,3,0,1,4,4,6000000,Stop::model_limit},
 {"wrong-time",1753,3,3,231,2,2,158,3,3,0,0,4,4,5000000,Stop::model_limit},
 {"extra-sleep",1758,3,3,231,2,2,158,3,3,0,0,5,5,7000000,Stop::model_limit},
 {"wrong-arg",1753,3,3,231,2,2,158,3,3,0,0,4,4,6000000,Stop::model_limit},
 {"wrong-flags",1753,3,3,231,2,2,158,3,3,0,0,4,4,6000000,Stop::model_limit},
 {"bad-output",1754,3,3,231,2,2,158,3,3,0,0,4,4,6000000,Stop::model_limit},
 {"stale-first-join",1990,4,3,282,2,2,158,4,3,0,1,4,4,6000000,Stop::model_limit},
 {"stale-poster-join",1990,4,3,282,2,2,158,4,3,0,1,4,4,6000000,Stop::model_limit},
 {"new-detached-join",1990,4,3,282,2,2,158,4,3,0,1,4,4,6000000,Stop::model_limit},
 {"raw-exit",2010,4,3,298,2,2,158,4,4,0,0,5,4,6000000,Stop::model_limit},
 {"invalid-tp",2021,4,3,309,2,2,158,4,4,0,0,5,4,6000000,Stop::model_limit},
 {"deadlock",1989,4,3,282,2,2,158,5,3,0,2,4,4,6000000,Stop::model_limit},
 {"main-exit-live",1988,4,3,282,2,2,158,4,3,0,1,4,4,6000000,Stop::model_limit},
 {"main-timeout",2043,4,4,308,2,2,158,5,4,1,0,5,5,7000100,Stop::guest_exit}
};
constexpr std::array<std::size_t,3> slots{0,6,7};
int main(int argc,char** argv)try{
 if(argc!=std::size(cases)+1)return 2;
 for(std::size_t n=0;n<std::size(cases);++n){
  const auto& c=cases[n];const std::string_view mode=c.name;
  for(U slice:{1,7,1000}){
   Fixture f(argv[n+1]);auto& p=*f.p;Lv2Result r{};U total=0;bool saw_second_join=false,saw_final_wake=false;U poster_creates=0,poster_sleeps=0,poster_wakes=0,poster_posts=0,poster_joins=0,created=0,waited=0,reaped=0;
   do {
    auto before=*p.thread_pair_stats();auto old=*p.thread_pair_reuse_stats();auto seq=*p.sequential_join_stats();auto sem=*p.semaphore_stats();auto wave_before=*p.thread_pair_wave_stats();auto sleep_before=*p.thread_pair_sleep_stats();auto clock=p.clock_us();auto pending=p.semaphore_waiters();
    const auto first_before=p.semaphore_wait_probe(1),second_before=p.semaphore_wait_probe(7),third_before=p.semaphore_wait_probe(8);
    const bool old_poster_mapping=f.mem.covers(Memory::worker_stack_at(9),1)||f.mem.covers(Memory::worker_tls_at(9),1);
    const bool old_first_mapping=f.mem.covers(Memory::worker_stack_at(0),1)||f.mem.covers(Memory::worker_tls_at(0),1);
    r=p.run(f.main,f.mem,slice);total+=r.cpu.retired;check(total<5000,"bounded progress");
    auto st=*p.thread_pair_stats();auto ds=*p.thread_pair_reuse_stats();auto sq=*p.sequential_join_stats();auto now=*p.semaphore_stats();auto wave=*p.thread_pair_wave_stats();auto slept=*p.thread_pair_sleep_stats();
    if(slice==1&&sq.joined>seq.joined){saw_second_join=true;check(st.joins==2&&sq.id==0x100000d&&!f.mem.covers(Memory::worker_stack_at(0),1)&&!f.mem.covers(Memory::worker_tls_at(0),1),"actual second join frees mapping");}
    if(slice==1&&ds.creates>old.creates){
      ++created;check(created<=4,"bounded generations");const auto slot=created==4?0u:slots[created-1];
      const U id=created==4?0x1000013ull:0x100000dull+created;
      check(saw_second_join&&ds.creates==created&&ds.last_id==id&&ds.last_slot==slot&&st.creates==before.creates+1&&f.mem.read(0x23020,8)==0x1000002&&f.mem.read(0x23070,8)==0x100000d&&f.mem.read(0x230a0,8)==0x100000e,"fresh detached generation after genuine reaps");
      check_slot(f.mem,slot,true);check(f.mem.read(tls_addr(slot),8)==0x1234&&f.mem.read(tls_addr(slot)+8,8)==0,"new generation pristine TLS");
      if(created==2||created==3)check(first_before&&p.semaphore_wait_probe(1)==first_before&&p.semaphore_waiters()==pending&&p.clock_us()==clock,"first actual wait preserved");
      if(created==3)check(second_before&&p.semaphore_wait_probe(7)==second_before&&p.semaphore_waiters()==2&&f.mem.read(0x23440,8)==0x1000010,"both ordered waits preserved");
      if(created==4){
        check(poster_joins==2&&poster_posts==2&&reaped==3&&waited==3&&clock==6000000&&!pending&&!old_first_mapping&&!old_poster_mapping&&
          p.semaphore_waiters()==0&&p.thread_pair_detached_count()==1&&!p.thread_pair_wave_live()&&
          f.mem.read(0x23480,8)==0x1000013&&f.mem.read(0x230a0,8)==0x100000e&&f.mem.read(0x230f8,8)==0x100000f&&f.mem.read(0x23440,8)==0x1000010&&
          f.mem.read(0x23448,8)==0x1000011&&f.mem.read(0x23460,8)==0x1000012&&f.mem.read(0x23450,8)==0x95&&f.mem.read(0x23468,8)==0x96,
          "final fresh generation after all actual prior joins, reaps and sleep cycles");
        check(f.mem.read(Memory::worker_stack_at(0),8)==0,"remapped pristine stack");
        for(std::size_t i=1;i<Memory::worker_slots;++i)check_slot(f.mem,i,false);
      }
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
      if(st.last_context==8){
        if(waited==4)check(mode=="before-second-reap"&&probe->thread_id==0x1000010&&!probe->timeout&&!probe->deadline,"third waiter genuinely waits again instead of reaping");
        else check(probe->thread_id==0x1000010&&probe->timeout==900000000&&probe->deadline==clock+probe->timeout,"actual guest long third timeout");
      }
      if(st.last_context==1&&created==4)check(probe->thread_id==0x1000013&&!probe->timeout&&!probe->deadline&&clock==6000000&&p.semaphore_waiters()==1,"final actual indefinite wait");
      if(st.last_context==0&&mode=="main-timeout")check(probe->timeout==100&&probe->deadline==6000100,"actual finite main timeout");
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
      }else if(created==4){
        check(!saw_final_wake&&st.last_context==0&&delta==1&&first_before&&first_before->thread_id==0x1000013&&!p.semaphore_wait_probe(1),"actual main post wakes final generation only");
        saw_final_wake=true;
      }
    }
    if(slice==1&&now.timeouts>sem.timeouts){
      check(mode=="main-timeout"&&p.clock_us()==6000100&&p.semaphore_waiters()+now.timeouts-sem.timeouts==pending&&!p.semaphore_wait_probe(0)&&p.semaphore_wait_probe(1)==first_before,"real main timeout preserves final actual indefinite waiter");
    }
    if(slice==1&&wave.joined>wave_before.joined){
      const U next=++poster_joins;check(poster_posts==next&&wave.joined==next&&wave.id==0x1000010+next&&wave.exit_value==0x94+next&&st.joins==before.joins+1&&st.exits==before.exits+1&&f.mem.read(next==1?0x23450:0x23468,8)==wave.exit_value&&!p.thread_pair_wave_live(),"actual distinct poster wrapper exit and join publishes result");
      check_slot(f.mem,9,false);
    }
    if(slice==1&&ds.reaped>old.reaped){
      ++reaped;const auto slot=ds.last_reaped_slot;const auto it=std::find(slots.begin(),slots.end(),slot);
      check(it!=slots.end(),"known detached slot");const auto index=static_cast<U>(it-slots.begin());
      const bool final=ds.last_reaped_id==0x1000013;
      check((final?slot==0&&created==4&&saw_final_wake&&p.thread_pair_exit_stats()->last_value==0x97:
         ds.last_reaped_id==0x100000e + index&&p.thread_pair_exit_stats()->last_value==0x65+index*0x10)&&
        st.joins==before.joins&&st.exits==before.exits+1,"actual detached wrapper reaps without invented join");
      check_slot(f.mem,slot,false);
      if(!final)for(std::size_t i=0;i<std::min<U>(created,3);++i)if(slots[i]!=slot&&f.mem.covers(Memory::worker_stack_at(slots[i]),1))check(f.mem.read(tls_addr(slots[i]),8)==0x7777+i,"peer TLS survived reap");
    }
   }while(r.cpu.reason==Stop::budget);
   auto st=*p.thread_pair_stats();auto ds=*p.thread_pair_reuse_stats();auto se=*p.semaphore_stats();auto wave=*p.thread_pair_wave_stats();auto slept=*p.thread_pair_sleep_stats();
   check(r.cpu.reason==c.stop&&total==c.total&&ds.creates==c.creates&&ds.reaped==c.reaped&&ds.retired==c.retired&&wave.creates==c.wcreates&&wave.joined==c.wjoined&&wave.retired==c.wretired&&se.enqueued==c.waits&&se.woken==c.woken&&se.timeouts==c.timeouts&&p.semaphore_waiters()==c.pending&&slept.enqueued==c.sleeps&&slept.completed==c.completed&&p.clock_us()==c.clock,"exact state");
   check(st.joins==2+c.wjoined&&st.exits==2+c.reaped+c.wjoined&&ds.last_id==(c.creates==4?0x1000013ull:0x100000dull+c.creates)&&p.thread_pair_detached_count()==c.creates-c.reaped,"real join and identity counts");
   if(mode=="deadlock")check(se.deadlocks==1,"genuine all-blocked deadlock");
   if(mode=="stale-first-join"||mode=="stale-poster-join"||mode=="new-detached-join")check(f.mem.read(0x23498,8)==0,"detached/stale identity did not publish join output");
   if(mode=="before-second-reap")check(p.semaphore_wait_probe(8)&&p.semaphore_wait_probe(8)->thread_id==0x1000010&&!p.semaphore_wait_probe(8)->deadline&&ds.reaped==2&&p.clock_us()==6000000,"actual third generation still live even at proper clock");
   check(wave.id==0x1000012&&f.mem.read(0x23448,8)==0x1000011&&f.mem.read(0x23460,8)==0x1000012,"returned prior poster IDs preserved");
   check(f.mem.read(0x23450,8)==0x95&&f.mem.read(0x23468,8)==(c.wjoined==2?0x96ull:0ull),"actual prior join results");
   check(f.mem.read(0x23480,8)==(c.creates==4?0x1000013ull:0ull),"only admitted final generation publishes new ID");
   if(mode=="bad-output")check(!f.mem.covers(tls_addr(0),1)&&p.last_pair_create_probe()->id_out==tls_addr(0),"unmapped old TLS is not a valid new output");
   if(mode=="actual-boundary")check(p.last_pair_create_probe()->flags==1&&p.last_pair_create_probe()->argument==30&&!f.mem.read(0x234a0,8)&&p.semaphore_wait_probe(1)&&p.semaphore_wait_probe(1)->thread_id==0x1000013,"actual next overflow poster refused, waiter unchanged");
   if(c.stop==Stop::guest_exit)check(!p.semaphore_waiters()&&p.semaphores().empty(),"actual guest exit cleanup");
   check_slot(f.mem,0,p.thread_pair_worker_live());check_slot(f.mem,6,p.thread_pair_detached_second_live());check_slot(f.mem,7,p.thread_pair_detached_third_live());check_slot(f.mem,9,p.thread_pair_wave_live());
   if(slice==1)check(created==c.creates&&reaped==c.reaped&&waited==c.waits&&poster_creates==c.wcreates&&poster_joins==c.wjoined&&saw_final_wake==(c.creates==4&&c.woken==4),"actual lifetime/wait events observed");
  }
 }
 {
  Fixture f(argv[20]);auto& p=*f.p;Lv2Result r{};
  for(U i=0;i<4000&&!(p.thread_pair_reuse_stats()->creates==4&&p.thread_pair_main_waiting()&&p.semaphore_waiters()==2);++i){r=p.run(f.main,f.mem,1);check(r.cpu.reason==Stop::budget,"reach actual final wait and main finite wait");}
  check(p.thread_pair_reuse_stats()->creates==4&&p.thread_pair_main_waiting()&&p.semaphore_waiters()==2&&f.main.gpr[11]==92&&f.main.gpr[4]==100,"actual registered final and main waits");
  const auto pending=p.semaphore_wait_probe(1);f.main.gpr[4]=101;
  do{r=p.run(f.main,f.mem,1);}while(r.cpu.reason==Stop::budget);
  check(r.cpu.reason==Stop::model_limit&&p.semaphore_waiters()==2&&p.semaphore_stats()->timeouts==0&&p.semaphore_stats()->woken==3&&p.clock_us()==6000000&&p.thread_pair_reuse_stats()->reaped==3&&p.semaphore_wait_probe(1)==pending,"corrupted main timeout refuses before time or final reap");
  check_slot(f.mem,0,true);check(f.mem.read(tls_addr(0),8)==0x777d,"final waiter TLS intact after refused timeout");
 }
 std::cout<<"semaphore detached final PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
