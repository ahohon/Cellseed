// Actual bounded two-detached semaphore waiting, waking and lifetime.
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
        check(p->enable_thread_semaphore_detached_pair()&&p->sequential_join_stats(),"enable semaphore detached pair profile");
        check(!p->enable_thread_sibling_sync()&&!p->enable_thread_nested_sync()&&!p->enable_event_flags(true,true,true)&&
            !p->enable_large_tty()&&!p->enable_ram_output()&&!p->enable_rsx_resources(),"isolated profiles");
        check(p->imports().bind(bytes,mem,true).empty()&&mem.map_main_stack(),"bind/map");
        main.pc=elf.entry;main.gpr[2]=elf.toc;main.gpr[1]=Memory::initial_sp;
        main.gpr[7]=CellTls::thread;main.gpr[8]=elf.tls->va;main.gpr[9]=elf.tls->filesz;main.gpr[10]=elf.tls->memsz;
        main.gpr[12]=0x100000;check(!p->advance_to(1),"no injected time");
    }
};




struct Case {const char* name;U total,creates,reaped,retired,second_retired,waits,woken,timeouts,pending,clock;Stop stop;};
constexpr Case cases[]={
 {"normal",1164,2,2,150,75,2,2,0,0,2000000,Stop::guest_exit},
 {"batch",1147,2,2,150,75,2,2,0,0,1000000,Stop::guest_exit},
 {"overflow",1156,2,2,150,75,2,2,0,0,1000000,Stop::guest_exit},
 {"timeout",1147,2,2,156,78,2,0,2,0,1000000,Stop::guest_exit},
 {"mixed-timeout",1158,2,2,153,75,2,1,1,0,2000000,Stop::guest_exit},
 {"deadlock",1073,2,0,98,49,3,0,0,3,0,Stop::model_limit},
 {"third-capacity",1091,2,0,98,49,2,0,0,2,0,Stop::model_limit},
 {"after-reap",1160,2,2,150,75,2,2,0,0,1000000,Stop::model_limit},
 {"join-second",1074,2,0,98,49,2,0,0,2,0,Stop::model_limit},
 {"joinable-refusal",842,1,0,49,0,1,0,0,1,0,Stop::model_limit},
 {"first-not-waiting",653,1,0,30,0,0,0,0,0,0,Stop::model_limit},
 {"first-reaped",882,1,1,75,0,1,1,0,0,1000000,Stop::model_limit},
 {"aliased-output",843,1,0,49,0,1,0,0,1,0,Stop::model_limit},
 {"aliased-descriptor",873,1,0,64,0,1,0,0,1,0,Stop::model_limit},
 {"aliased-name",873,1,0,64,0,1,0,0,1,0,Stop::model_limit},
 {"main-exit-live",1072,2,0,98,49,2,0,0,2,0,Stop::model_limit},
 {"second-invalid-tp",1131,2,1,151,76,2,2,0,0,0,Stop::model_limit},
 {"second-raw-exit",1110,2,0,130,65,2,2,0,0,0,Stop::model_limit},
 {"main-timeout",1156,2,2,156,78,3,0,3,0,1000100,Stop::guest_exit}
};
int main(int argc,char** argv)try{
 if(argc!=std::size(cases)+1)return 2;
 for(std::size_t n=0;n<std::size(cases);++n){
  const auto& c=cases[n];const std::string_view mode=c.name;
  for(U slice:{1,7,1000}){
   Fixture f(argv[n+1]);auto& p=*f.p;Lv2Result r{};U total=0;bool saw_second_join=false;U created=0,waited=0,reaped=0;
   do {
    auto before=*p.thread_pair_stats();auto old=*p.thread_pair_reuse_stats();auto seq=*p.sequential_join_stats();auto sem=*p.semaphore_stats();auto clock=p.clock_us();auto pending=p.semaphore_waiters();
    r=p.run(f.main,f.mem,slice);total+=r.cpu.retired;check(total<5000,"bounded progress");
    auto st=*p.thread_pair_stats();auto ds=*p.thread_pair_reuse_stats();auto sq=*p.sequential_join_stats();auto now=*p.semaphore_stats();
    if(slice==1&&sq.joined>seq.joined){saw_second_join=true;check(st.joins==2&&sq.id==0x100000d&&!f.mem.covers(Memory::worker_stack_at(0),1)&&!f.mem.covers(Memory::worker_tls_at(0),1),"actual second join frees mapping");}
    if(slice==1&&ds.creates>old.creates){
      ++created;const auto slot=created==1?0u:6u;
      check(saw_second_join&&ds.creates==created&&ds.last_id==0x100000d+created&&ds.last_slot==slot&&st.creates==before.creates+1&&f.mem.read(0x23020,8)==0x1000002&&f.mem.read(0x23070,8)==0x100000d&&f.mem.read(0x230a0,8)==0x100000e,"fresh detached generation after two genuine reaps");
      check_slot(f.mem,slot,true);check(f.mem.read(tls_addr(slot),8)==0x1234&&f.mem.read(tls_addr(slot)+8,8)==0,"new generation pristine TLS");
      if(created==2){
       check(p.thread_pair_worker_waiting()&&p.thread_pair_detached_second_live()&&p.thread_pair_detached_count()==2&&pending==1&&p.semaphore_waiters()==1&&p.clock_us()==clock&&f.mem.read(0x230f8,8)==0x100000f,"second actual creation preserves first wait");
       check_slot(f.mem,0,true);check(f.mem.read(tls_addr(0),8)==0x7777&&f.mem.read(tls_addr(0)+8,8)==0x8888,"first worker TLS preserved");
      }
      for(std::size_t i=1;i<10;++i)if(i!=slot)check_slot(f.mem,i,false);
    }
    if(slice==1&&now.enqueued>sem.enqueued){
      check(p.semaphore_waiters()==pending+1&&p.clock_us()==clock&&p.semaphores()[0].value==0,"actual pending wait");
      if(st.last_context)++waited;
    }
    if(slice==1&&now.woken>sem.woken){
      const U delta=now.woken-sem.woken;check(p.semaphore_waiters()+delta==pending&&p.clock_us()==clock&&p.semaphores()[0].value==0,"actual post consumes credit");
      if(mode=="normal"&&now.woken==1)check(delta==1&&p.thread_pair_worker_live()&&p.thread_pair_detached_second_live()&&p.semaphore_waiters()==1,"FIFO single wake leaves second pending");
    }
    if(slice==1&&now.timeouts>sem.timeouts)check(p.semaphore_waiters()+now.timeouts-sem.timeouts==pending&&p.clock_us()==100&&p.semaphores()[0].value==0,"actual timeout batch");
    if(slice==1&&ds.reaped>old.reaped){
      ++reaped;const auto slot=ds.last_reaped_slot;
      check((slot==0||slot==6)&&ds.last_reaped_id==(slot==0?0x100000e:0x100000f)&&st.joins==before.joins&&st.exits==before.exits+1&&p.thread_pair_exit_stats()->last_value==(slot==0?0x65:0x75),"actual detached wrapper reaps without invented join");
      check_slot(f.mem,slot,false);
      if(reaped==1&&c.creates==2){const auto other=slot?0u:6u;check_slot(f.mem,other,true);check(f.mem.read(tls_addr(other),8)==(other?0x7778:0x7777),"peer TLS survived first reap");}
    }
   }while(r.cpu.reason==Stop::budget);
   auto st=*p.thread_pair_stats();auto ds=*p.thread_pair_reuse_stats();auto se=*p.semaphore_stats();
   check(r.cpu.reason==c.stop&&total==c.total&&ds.creates==c.creates&&ds.reaped==c.reaped&&ds.retired==c.retired&&st.detached_second_retired==c.second_retired&&se.enqueued==c.waits&&se.woken==c.woken&&se.timeouts==c.timeouts&&p.semaphore_waiters()==c.pending&&p.clock_us()==c.clock,"exact state");
   check(st.joins==2&&st.exits==2+c.reaped&&ds.last_id==0x100000d+c.creates&&p.thread_pair_detached_count()==c.creates-c.reaped,"real join and identity counts");
   if(mode=="deadlock")check(se.deadlocks==1,"genuine all-blocked deadlock");
   if(mode=="join-second")check(f.mem.read(0x23358,8)==0,"detached identity did not publish join output");
   if(c.creates==1)check(f.mem.read(0x230f8,8)==0x1122334455667788ull,"failed second create did not publish ID");
   if(c.creates==2)check(f.mem.read(0x230f8,8)==0x100000f,"third refusal preserves second returned ID");
   if(mode=="aliased-output")check(f.mem.read(tls_addr(0),8)==0x7777&&f.mem.read(tls_addr(0)+8,8)==0x8888&&p.last_pair_create_probe()->id_out==tls_addr(0),"alias output refusal preserved first TLS");
   if(mode=="aliased-descriptor"||mode=="aliased-name"){
      const U stack=Memory::worker_stack_at(0);check(f.mem.read(stack,8)==0x1aa0000008640ull&&f.mem.read(stack+8,8)==0x7365636f6e640000ull,"alias descriptor/name preserved");
      check(mode=="aliased-descriptor"?p.last_pair_create_probe()->descriptor==stack:p.last_pair_create_probe()->name==stack+8,"genuine valid mapped alias attempted");
   }
   if(c.stop==Stop::guest_exit)check(!p.semaphore_waiters()&&p.semaphores().empty(),"actual guest exit cleanup");
   check_slot(f.mem,0,p.thread_pair_worker_live());check_slot(f.mem,6,p.thread_pair_detached_second_live());
   if(slice==1)check(created==c.creates&&reaped==c.reaped&&waited==c.waits-((mode=="deadlock"||mode=="main-timeout")?1:0),"actual lifetime/wait events observed");
  }
 }
 {
  Fixture f(argv[19]);auto& p=*f.p;Lv2Result r{};
  for(U i=0;i<2000&&p.semaphore_waiters()!=3;++i){r=p.run(f.main,f.mem,1);check(r.cpu.reason==Stop::budget,"reach actual mixed wait queue");}
  check(p.semaphore_waiters()==3&&p.thread_pair_main_waiting()&&f.main.gpr[11]==92&&f.main.gpr[4]==100,"actual main wait");
  f.main.gpr[4]=101;
  do{r=p.run(f.main,f.mem,1);}while(r.cpu.reason==Stop::budget);
  check(r.cpu.reason==Stop::model_limit&&p.semaphore_waiters()==3&&p.semaphore_stats()->timeouts==0&&p.semaphore_stats()->woken==0&&!p.clock_us()&&p.thread_pair_reuse_stats()->reaped==0,"corrupt wait refused before time or reap");
  check_slot(f.mem,0,true);check_slot(f.mem,6,true);
 }
 std::cout<<"semaphore detached pair PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
