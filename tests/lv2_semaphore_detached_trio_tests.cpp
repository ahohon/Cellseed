// Actual bounded three-detached semaphore waiting with genuine long deadline.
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
        check(p->enable_thread_semaphore_detached_trio()&&p->sequential_join_stats(),"enable semaphore detached trio profile");
        check(!p->enable_thread_sibling_sync()&&!p->enable_thread_nested_sync()&&!p->enable_event_flags(true,true,true)&&
            !p->enable_large_tty()&&!p->enable_ram_output()&&!p->enable_rsx_resources(),"isolated profiles");
        check(p->imports().bind(bytes,mem,true).empty()&&mem.map_main_stack(),"bind/map");
        main.pc=elf.entry;main.gpr[2]=elf.toc;main.gpr[1]=Memory::initial_sp;
        main.gpr[7]=CellTls::thread;main.gpr[8]=elf.tls->va;main.gpr[9]=elf.tls->filesz;main.gpr[10]=elf.tls->memsz;
        main.gpr[12]=0x100000;check(!p->advance_to(1),"no injected time");
    }
};





struct Case {const char* name;U total,creates,reaped,retired,second_retired,third_retired,waits,woken,timeouts,pending,clock;Stop stop;};
constexpr Case cases[]={
 {"fifo",1480,3,3,229,75,79,3,3,0,0,3000000,Stop::guest_exit},
 {"batch",1443,3,3,229,75,79,3,3,0,0,1000000,Stop::guest_exit},
 {"overflow",1452,3,3,229,75,79,3,3,0,0,1000000,Stop::guest_exit},
 {"deadline",1604,3,3,232,75,82,3,2,1,0,901000000,Stop::guest_exit},
 {"deadline-before",1451,3,3,229,75,79,3,3,0,0,900000000,Stop::guest_exit},
 {"deadlock",1369,3,1,180,49,82,4,0,1,3,900000000,Stop::model_limit},
 {"fourth-capacity",1359,3,0,151,49,53,3,0,0,3,0,Stop::model_limit},
 {"after-reap",1457,3,3,229,75,79,3,3,0,0,1000000,Stop::model_limit},
 {"join-third",1341,3,0,151,49,53,3,0,0,3,0,Stop::model_limit},
 {"joinable-refusal",1099,2,0,98,49,0,2,0,0,2,0,Stop::model_limit},
 {"second-not-waiting",912,2,0,81,32,0,1,0,0,1,0,Stop::model_limit},
 {"first-reaped",1139,2,1,124,49,0,2,1,0,1,1000000,Stop::model_limit},
 {"first-timed",1099,2,0,98,49,0,2,0,0,2,0,Stop::model_limit},
 {"second-timed",1099,2,0,98,49,0,2,0,0,2,0,Stop::model_limit},
 {"different-semaphore",1109,2,0,98,49,0,2,0,0,2,0,Stop::model_limit},
 {"aliased-output",1100,2,0,98,49,0,2,0,0,2,0,Stop::model_limit},
 {"aliased-descriptor",1130,2,0,113,64,0,2,0,0,2,0,Stop::model_limit},
 {"aliased-name",1130,2,0,113,64,0,2,0,0,2,0,Stop::model_limit},
 {"main-exit-live",1339,3,0,151,49,53,3,0,0,3,0,Stop::model_limit},
 {"third-invalid-tp",1424,3,2,230,75,80,3,3,0,0,0,Stop::model_limit},
 {"third-raw-exit",1393,3,0,199,65,69,3,3,0,0,0,Stop::model_limit},
 {"main-timeout",1452,3,3,229,75,79,4,3,1,0,1000100,Stop::guest_exit}
};
constexpr std::array<std::size_t,3> slots{0,6,7};
int main(int argc,char** argv)try{
 if(argc!=std::size(cases)+1)return 2;
 for(std::size_t n=0;n<std::size(cases);++n){
  const auto& c=cases[n];const std::string_view mode=c.name;
  for(U slice:{1,7,1000}){
   Fixture f(argv[n+1]);auto& p=*f.p;Lv2Result r{};U total=0;bool saw_second_join=false;U created=0,waited=0,reaped=0;
   do {
    auto before=*p.thread_pair_stats();auto old=*p.thread_pair_reuse_stats();auto seq=*p.sequential_join_stats();auto sem=*p.semaphore_stats();auto clock=p.clock_us();auto pending=p.semaphore_waiters();
    const auto first_before=p.semaphore_wait_probe(1),second_before=p.semaphore_wait_probe(7),third_before=p.semaphore_wait_probe(8);
    r=p.run(f.main,f.mem,slice);total+=r.cpu.retired;check(total<5000,"bounded progress");
    auto st=*p.thread_pair_stats();auto ds=*p.thread_pair_reuse_stats();auto sq=*p.sequential_join_stats();auto now=*p.semaphore_stats();
    if(slice==1&&sq.joined>seq.joined){saw_second_join=true;check(st.joins==2&&sq.id==0x100000d&&!f.mem.covers(Memory::worker_stack_at(0),1)&&!f.mem.covers(Memory::worker_tls_at(0),1),"actual second join frees mapping");}
    if(slice==1&&ds.creates>old.creates){
      ++created;check(created<=3,"bounded generations");const auto slot=slots[created-1];
      check(saw_second_join&&ds.creates==created&&ds.last_id==0x100000d+created&&ds.last_slot==slot&&st.creates==before.creates+1&&f.mem.read(0x23020,8)==0x1000002&&f.mem.read(0x23070,8)==0x100000d&&f.mem.read(0x230a0,8)==0x100000e,"fresh detached generation after two genuine reaps");
      check_slot(f.mem,slot,true);check(f.mem.read(tls_addr(slot),8)==0x1234&&f.mem.read(tls_addr(slot)+8,8)==0,"new generation pristine TLS");
      if(created>=2){
       check(p.thread_pair_worker_waiting()&&p.thread_pair_detached_second_live()&&p.thread_pair_detached_count()==created&&pending==created-1&&p.semaphore_waiters()==pending&&p.clock_us()==clock&&f.mem.read(0x230f8,8)==0x100000f,"second/third actual creation preserves prior waits");
       check_slot(f.mem,0,true);check(f.mem.read(tls_addr(0),8)==0x7777&&f.mem.read(tls_addr(0)+8,8)==0x8888&&p.semaphore_wait_probe(1)==first_before&&first_before,"first worker TLS and wait preserved");
      }
      if(created==3){
       check(p.thread_pair_detached_third_live()&&f.mem.read(0x23440,8)==0x1000010&&p.semaphore_wait_probe(7)==second_before&&second_before&&first_before->semaphore_id==second_before->semaphore_id&&!first_before->timeout&&!second_before->timeout&&first_before->sequence<second_before->sequence,"two actual ordered indefinite waits preserved");
       check_slot(f.mem,6,true);check(f.mem.read(tls_addr(6),8)==0x7778&&f.mem.read(tls_addr(6)+8,8)==0x8889,"second worker TLS preserved");
      }
      for(std::size_t i=0;i<10;++i)if(std::find(slots.begin(),slots.begin()+static_cast<std::ptrdiff_t>(created),i)==slots.begin()+static_cast<std::ptrdiff_t>(created))check_slot(f.mem,i,false);
    }
    if(slice==1&&now.enqueued>sem.enqueued){
      check(p.semaphore_waiters()==pending+1&&p.clock_us()==clock&&p.semaphores()[0].value==0,"actual pending wait");
      if(st.last_context)++waited;
      const auto probe=p.semaphore_wait_probe(st.last_context);check(bool(probe),"actual saved wait");
      if(st.last_context==8){
       check(probe->thread_id==0x1000010&&probe->timeout==900000000&&probe->deadline==clock+900000000&&first_before&&second_before&&probe->semaphore_id==first_before->semaphore_id&&probe->sequence>second_before->sequence,"actual 900s third timeout from guest argument");
      }
      if(st.last_context==1||st.last_context==7)check(probe->timeout==(((mode=="first-timed"&&st.last_context==1)||(mode=="second-timed"&&st.last_context==7))?100ull:0ull),"actual prior timeout");
      if(st.last_context==0&&mode=="main-timeout")check(probe->timeout==100&&probe->deadline==clock+100,"actual main timeout");
    }
    if(slice==1&&now.woken>sem.woken){
      const U delta=now.woken-sem.woken;check(p.semaphore_waiters()+delta==pending&&p.clock_us()==clock&&p.semaphores()[0].value==0,"actual post consumes credit");
      if(mode=="fifo"&&now.woken==1)check(!p.semaphore_wait_probe(1)&&p.semaphore_wait_probe(7)==second_before&&p.semaphore_wait_probe(8)==third_before,"FIFO first wake leaves both pending");
      if(mode=="fifo"&&now.woken==2)check(!p.semaphore_wait_probe(7)&&p.semaphore_wait_probe(8)==third_before,"FIFO second wake leaves third pending");
      if(mode=="deadline-before")check(clock==899000000&&third_before&&third_before->deadline==900000000&&!p.semaphore_wait_probe(8),"actual post before timeout");
    }
    if(slice==1&&now.timeouts>sem.timeouts){
      check(p.semaphore_waiters()+now.timeouts-sem.timeouts==pending&&p.semaphores()[0].value==0,"actual timeout batch");
      if(mode=="deadline"||mode=="deadlock")check(p.clock_us()==900000000&&third_before&&third_before->deadline==900000000&&!p.semaphore_wait_probe(8)&&p.semaphore_wait_probe(1)==first_before&&p.semaphore_wait_probe(7)==second_before,"exact third virtual deadline, peers preserved");
      if(mode=="main-timeout")check(p.clock_us()==100&&!p.semaphore_wait_probe(0)&&p.semaphore_wait_probe(1)==first_before&&p.semaphore_wait_probe(7)==second_before&&p.semaphore_wait_probe(8)==third_before,"main timeout preserved all three peers");
    }
    if(slice==1&&ds.reaped>old.reaped){
      ++reaped;const auto slot=ds.last_reaped_slot;const auto it=std::find(slots.begin(),slots.end(),slot);
      check(it!=slots.end(),"known detached slot");const auto index=static_cast<U>(it-slots.begin());
      check(ds.last_reaped_id==0x100000e + index&&st.joins==before.joins&&st.exits==before.exits+1&&p.thread_pair_exit_stats()->last_value==0x65+index*0x10,"actual detached wrapper reaps without invented join");
      check_slot(f.mem,slot,false);
      for(std::size_t i=0;i<created;++i)if(slots[i]!=slot&&f.mem.covers(Memory::worker_stack_at(slots[i]),1)){
       check_slot(f.mem,slots[i],true);check(f.mem.read(tls_addr(slots[i]),8)==0x7777+i,"peer TLS survived reap");
      }
    }
   }while(r.cpu.reason==Stop::budget);
   auto st=*p.thread_pair_stats();auto ds=*p.thread_pair_reuse_stats();auto se=*p.semaphore_stats();
   check(r.cpu.reason==c.stop&&total==c.total&&ds.creates==c.creates&&ds.reaped==c.reaped&&ds.retired==c.retired&&st.detached_second_retired==c.second_retired&&st.detached_third_retired==c.third_retired&&se.enqueued==c.waits&&se.woken==c.woken&&se.timeouts==c.timeouts&&p.semaphore_waiters()==c.pending&&p.clock_us()==c.clock,"exact state");
   check(st.joins==2&&st.exits==2+c.reaped&&ds.last_id==0x100000d+c.creates&&p.thread_pair_detached_count()==c.creates-c.reaped,"real join and identity counts");
   if(mode=="deadlock")check(se.deadlocks==1,"genuine all-blocked deadlock");
   if(mode=="join-third")check(f.mem.read(0x23358,8)==0,"detached identity did not publish join output");
   if(c.creates==2)check(f.mem.read(0x23440,8)==0,"failed third create did not publish ID");
   if(c.creates==3)check(f.mem.read(0x23440,8)==0x1000010,"fourth refusal preserves third returned ID");
   if(mode=="different-semaphore")check(p.semaphore_wait_probe(1)&&p.semaphore_wait_probe(7)&&p.semaphore_wait_probe(1)->semaphore_id!=p.semaphore_wait_probe(7)->semaphore_id,"different actual semaphore cannot admit third");
   if(mode=="aliased-output")check(f.mem.read(tls_addr(6),8)==0x7778&&f.mem.read(tls_addr(6)+8,8)==0x8889&&p.last_pair_create_probe()->id_out==tls_addr(6),"alias output refusal preserved second TLS");
   if(mode=="aliased-descriptor"||mode=="aliased-name"){
      const U stack=Memory::worker_stack_at(6);check(f.mem.read(stack,8)==0x1ad0000008640ull&&f.mem.read(stack+8,8)==0x7468697264000000ull,"alias descriptor/name preserved");
      check(mode=="aliased-descriptor"?p.last_pair_create_probe()->descriptor==stack:p.last_pair_create_probe()->name==stack+8,"genuine valid mapped alias attempted");
   }
   if(c.stop==Stop::guest_exit)check(!p.semaphore_waiters()&&p.semaphores().empty(),"actual guest exit cleanup");
   check_slot(f.mem,0,p.thread_pair_worker_live());check_slot(f.mem,6,p.thread_pair_detached_second_live());check_slot(f.mem,7,p.thread_pair_detached_third_live());
   if(slice==1)check(created==c.creates&&reaped==c.reaped&&waited==c.waits-((mode=="deadlock"||mode=="main-timeout")?1:0),"actual lifetime/wait events observed");
  }
 }
 {
  Fixture f(argv[22]);auto& p=*f.p;Lv2Result r{};
  for(U i=0;i<3000&&p.semaphore_waiters()!=4;++i){r=p.run(f.main,f.mem,1);check(r.cpu.reason==Stop::budget,"reach actual mixed wait queue");}
  check(p.semaphore_waiters()==4&&p.thread_pair_main_waiting()&&f.main.gpr[11]==92&&f.main.gpr[4]==100,"actual main wait");
  const auto p1=p.semaphore_wait_probe(1),p2=p.semaphore_wait_probe(7),p3=p.semaphore_wait_probe(8);
  f.main.gpr[4]=101;
  do{r=p.run(f.main,f.mem,1);}while(r.cpu.reason==Stop::budget);
  check(r.cpu.reason==Stop::model_limit&&p.semaphore_waiters()==4&&p.semaphore_stats()->timeouts==0&&p.semaphore_stats()->woken==0&&!p.clock_us()&&p.thread_pair_reuse_stats()->reaped==0&&p.semaphore_wait_probe(1)==p1&&p.semaphore_wait_probe(7)==p2&&p.semaphore_wait_probe(8)==p3,"corrupt wait refused before time or reap");
  check_slot(f.mem,0,true);check_slot(f.mem,6,true);check_slot(f.mem,7,true);
 }
 std::cout<<"semaphore detached trio PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
