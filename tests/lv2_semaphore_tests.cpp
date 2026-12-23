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
        check(p->enable_thread_semaphores()&&p->semaphore_stats(),"enable joinable wave profile");
        check(!p->enable_thread_sibling_sync()&&!p->enable_thread_nested_sync()&&!p->enable_event_flags(true,true,true)&&
            !p->enable_large_tty()&&!p->enable_ram_output()&&!p->enable_rsx_resources(),"isolated profiles");
        check(p->imports().bind(bytes,mem,true).empty()&&mem.map_main_stack(),"bind/map");
        main.pc=elf.entry;main.gpr[2]=elf.toc;main.gpr[1]=Memory::initial_sp;
        main.gpr[7]=CellTls::thread;main.gpr[8]=elf.tls->va;main.gpr[9]=elf.tls->filesz;main.gpr[10]=elf.tls->memsz;
        main.gpr[12]=0x100000;check(!p->advance_to(1),"no injected time");
    }
};


struct Case {const char* name;U total,enqueued,woken,timeouts,clock,creates,destroys,reaped,posts,acquired,deadlocks;Stop stop;};
constexpr Case cases[]={
 {"fifo",1598,3,3,0,0,1,1,0,3,4,0,Stop::guest_exit},{"priority",1598,3,3,0,0,1,1,0,3,4,0,Stop::guest_exit},
 {"multi-post",1572,3,3,0,0,1,1,0,2,6,0,Stop::guest_exit},{"timeout-all",1562,3,0,3,1000000,1,1,0,0,1,0,Stop::guest_exit},
 {"timeout-one",1596,3,2,1,1000000,1,1,0,2,3,0,Stop::guest_exit},{"atomic-post",2446,4,4,0,0,1,1,0,1,5,0,Stop::guest_exit},
 {"atomic-timeout",2467,4,0,4,1000000,1,1,0,0,1,0,Stop::guest_exit},{"priority-main",2317,4,0,0,0,1,0,0,0,1,0,Stop::model_limit},
 {"deadlock",1427,4,0,0,900000000,1,0,0,0,1,1,Stop::model_limit},{"capacity",608,0,0,0,0,32,0,0,0,1,0,Stop::model_limit},
 {"process-reap",1559,3,3,0,0,1,0,1,3,4,0,Stop::guest_exit}};
int main(int argc,char** argv)try{
 if(argc!=std::size(cases)+1)return 2;
 for(std::size_t n=0;n<std::size(cases);++n){
  const auto& c=cases[n];
  for(U slice:{1,7,1000}){
   Fixture f(argv[n+1]);auto& p=*f.p;Lv2Result r{};U total=0;bool saw_multi=false,saw_excess=false;
   do {
    auto before=*p.semaphore_stats();auto old=p.semaphore_waiters();auto clock=p.clock_us();
    r=p.run(f.main,f.mem,slice);total+=r.cpu.retired;check(total<5000,"bounded progress");
    auto now=*p.semaphore_stats();
    if(slice==1&&now.woken>before.woken){
     check(p.semaphore_waiters()+now.woken-before.woken==old&&now.posts==before.posts+1&&p.clock_us()==clock,"atomic actual post wake");
     if(n==2&&now.woken==2){check(p.semaphores()[0].value==0&&p.semaphore_waiters()==1,"two real wakes consume both credits");saw_multi=true;}
     if(n==2&&now.woken==3){check(p.semaphores()[0].value==2&&p.semaphore_waiters()==0,"excess credit after final real wake");saw_excess=true;}
    }
    if(slice==1&&now.timeouts>before.timeouts)check(p.semaphores()[0].value==0&&p.semaphore_waiters()+now.timeouts-before.timeouts==old&&p.clock_us()==100,"actual timeout batch");
    for(const auto& sem:p.semaphores())check(sem.value>=0&&sem.value<=sem.maximum,"bounded value");
   }while(r.cpu.reason==Stop::budget);
   auto st=*p.semaphore_stats();
   check(r.cpu.reason==c.stop&&total==c.total&&st.enqueued==c.enqueued&&st.woken==c.woken&&st.timeouts==c.timeouts&&p.clock_us()==c.clock&&st.creates==c.creates&&st.destroys==c.destroys&&st.reaped==c.reaped&&st.posts==c.posts&&st.acquired==c.acquired&&st.deadlocks==c.deadlocks,"exact final trace");
   if(c.stop==Stop::guest_exit){
    check(!p.semaphore_waiters()&&p.semaphores().empty(),"real process cleanup");
    for(std::size_t s=0;s<4;++s)check_slot(f.mem,s,false);
   }else if(n==9){check(p.semaphores().size()==32&&f.mem.read(0x23338,4)==0x96000020&&!p.semaphore_waiters(),"capacity preserves actual IDs/output");}
   else check(p.semaphore_waiters()==4&&p.semaphores().size()==1&&p.semaphores()[0].value==0&&!st.woken&&!st.timeouts,"no fabricated wait completion");
   if(slice==1&&n==2)check(saw_multi&&saw_excess,"both batch transitions observed");
  }
 }
 for(std::size_t n:{5u,6u}){
  Fixture f(argv[n+1]);auto& p=*f.p;Lv2Result r{};
  for(U i=0;i<5000&&p.semaphore_waiters()!=4;++i){r=p.run(f.main,f.mem,1);check(r.cpu.reason==Stop::budget,"reach real wait queue");}
  check(p.semaphore_waiters()==4&&f.main.gpr[3]==0x96000001&&f.main.gpr[11]==92,"actual main pending request");
  f.main.gpr[4]^=1;
  do{r=p.run(f.main,f.mem,1);}while(r.cpu.reason==Stop::budget);
  auto st=*p.semaphore_stats();
  check(r.cpu.reason==Stop::model_limit&&p.semaphores()[0].value==0&&p.semaphore_waiters()==4&&!st.posts&&!st.woken&&!st.timeouts&&!p.clock_us(),"corrupt saved request fails atomically");
 }
 std::cout<<"semaphore PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
