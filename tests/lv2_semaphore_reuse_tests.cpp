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
        check(p->enable_thread_semaphore_reuse()&&p->sequential_join_stats(),"enable joinable wave profile");
        check(!p->enable_thread_sibling_sync()&&!p->enable_thread_nested_sync()&&!p->enable_event_flags(true,true,true)&&
            !p->enable_large_tty()&&!p->enable_ram_output()&&!p->enable_rsx_resources(),"isolated profiles");
        check(p->imports().bind(bytes,mem,true).empty()&&mem.map_main_stack(),"bind/map");
        main.pc=elf.entry;main.gpr[2]=elf.toc;main.gpr[1]=Memory::initial_sp;
        main.gpr[7]=CellTls::thread;main.gpr[8]=elf.tls->va;main.gpr[9]=elf.tls->filesz;main.gpr[10]=elf.tls->memsz;
        main.gpr[12]=0x100000;check(!p->advance_to(1),"no injected time");
    }
};


struct Case {const char* name;U total,creates,joins,blocked,exits,seq_creates,seq_joins,seq_retired,seq_live;Stop stop;};
constexpr Case cases[]={
 {"normal",620,2,2,2,2,1,1,212,0,Stop::guest_exit},{"after-exit",1521,2,2,1,2,1,1,212,0,Stop::guest_exit},
 {"stale-join",413,2,1,1,1,1,0,19,1,Stop::model_limit},{"second-raw",596,2,1,2,1,1,0,202,1,Stop::model_limit},
 {"first-raw",365,1,1,1,1,0,0,0,0,Stop::model_limit},{"third-capacity",633,2,2,2,2,1,1,212,0,Stop::model_limit},
 {"before-join",144,1,0,0,0,0,0,0,0,Stop::model_limit},{"nested-before",628,2,2,2,2,0,0,0,0,Stop::model_limit},
 {"second-invalid-tp",607,2,1,2,1,1,0,213,1,Stop::model_limit},{"detached-refusal",375,1,1,1,1,0,0,0,0,Stop::model_limit},
 {"foreign-join",441,2,1,2,1,1,0,47,1,Stop::model_limit}};
int main(int argc,char** argv)try{
 if(argc!=std::size(cases)+1)return 2;
 for(std::size_t n=0;n<std::size(cases);++n){
  const auto& c=cases[n];
  for(U slice:{1,7,1000}){
   Fixture f(argv[n+1]);auto& p=*f.p;Lv2Result r{};U total=0;bool saw_first_join=false,saw_second=false,saw_zombie=false;
   do {
    auto before=*p.thread_pair_stats();auto old=*p.sequential_join_stats();auto xs=*p.thread_pair_exit_stats();
    r=p.run(f.main,f.mem,slice);total+=r.cpu.retired;check(total<5000,"bounded progress");
    auto st=*p.thread_pair_stats();auto sq=*p.sequential_join_stats();auto ex=*p.thread_pair_exit_stats();
    if(slice==1&&st.joins>before.joins&&!old.creates&&st.last_context==1){
      saw_first_join=true;check(!f.mem.covers(Memory::worker_stack_at(0),1)&&!f.mem.covers(Memory::worker_tls_at(0),1),"actual first join frees original mapping");
    }
    if(slice==1&&sq.creates>old.creates){
      saw_second=true;check(saw_first_join&&sq.id==0x100000d&&st.creates==before.creates+1&&f.mem.read(0x23020,8)==0x1000002&&f.mem.read(0x23070,8)==0x100000d,"real fresh identity after actual reap");
      check_slot(f.mem,0,true);check(f.mem.read(tls_addr(0),8)==0x1234&&f.mem.read(tls_addr(0)+8,8)==0,"new generation pristine TLS");
      for(std::size_t i=1;i<10;++i)check_slot(f.mem,i,false);
    }
    if(slice==1&&ex.completed>xs.completed&&ex.last_caller==0x100000d){
      check(ex.last_value==0x55&&!f.mem.covers(Memory::worker_tls_at(0),1),"second actual wrapper released TLS");
      if(sq.joined==old.joined){saw_zombie=true;check(f.mem.covers(Memory::worker_stack_at(0),1),"unjoined second stack retained");}
    }
    if(slice==1&&sq.joined>old.joined){
      check(sq.exit_value==0x55&&st.joins==before.joins+1&&f.mem.read(0x23078,8)==0x55,"actual returned exit value to main");
      check_slot(f.mem,0,false);
    }
   }while(r.cpu.reason==Stop::budget);
   auto st=*p.thread_pair_stats();auto sq=*p.sequential_join_stats();
   check(r.cpu.reason==c.stop&&total==c.total&&st.creates==c.creates&&st.joins==c.joins&&st.blocked_joins==c.blocked&&st.exits==c.exits&&sq.creates==c.seq_creates&&sq.joined==c.seq_joins&&sq.retired==c.seq_retired&&p.sequential_join_live()==bool(c.seq_live),"exact trace");
   check(sq.id==(c.seq_creates?0x100000d:0)&&sq.exit_value==(c.seq_joins?0x55:0),"actual generation/value");
   if(n==2||n==10)check(f.mem.read(0x23320,8)==0,"stale identity did not publish join output");
   if(n==5)check(f.mem.read(0x23070,8)==0x100000d,"third creation did not overwrite returned ID");
   if(n==3||n==8||n==10||n==2)check_slot(f.mem,0,true);
   if(slice==1&&c.seq_creates)check(saw_second&&(saw_zombie==(n==1)),"actual reuse and exit ordering");
  }
 }
 {
  Fixture f(argv[1]);auto& p=*f.p;Lv2Result r{};
  for(U i=0;i<2000&&(!p.sequential_join_stats()->creates||!p.thread_pair_main_waiting());++i){r=p.run(f.main,f.mem,1);check(r.cpu.reason==Stop::budget,"reach actual second pending join");}
  check(p.sequential_join_stats()->creates==1&&p.thread_pair_main_waiting()&&f.main.gpr[3]==0x100000d&&f.main.gpr[4]==0x23078,"actual second pending join");
  f.main.gpr[4]=0x23080;
  do{r=p.run(f.main,f.mem,1);}while(r.cpu.reason==Stop::budget);
  check(r.cpu.reason==Stop::model_limit&&p.sequential_join_stats()->joined==0&&p.thread_pair_stats()->joins==1&&p.thread_pair_exit_stats()->completed==1&&f.mem.read(0x23078,8)==0xaaaabbbbccccddddull,"corrupt pending join no mutation");
  check_slot(f.mem,0,true);
 }
 std::cout<<"semaphore reuse PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
