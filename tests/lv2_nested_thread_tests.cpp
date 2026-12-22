// Actual nested worker and parent-specific join; inspect real guest outputs,
// independently mapped stack/TLS slots, scheduler progress and refusal state.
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
constexpr U id1=0x1000002,id2=0x1000003,dirty_join=0x8877665544332211ull;
constexpr U dirty_nested_id=0x1111222233334444ull,dirty_nested_join=0xaaaabbbbccccddddull;
constexpr U parent_join_addr=Memory::worker_stack_at(0)+Memory::worker_stack_bytes-0x70-0x80+0x20;
constexpr U parent_flag_addr=parent_join_addr+8;
constexpr U tls_addr(std::size_t slot){return Memory::worker_tls_at(slot)+Memory::worker_tls_system;}
void check_slot(Memory& m,std::size_t slot,bool live){
    const U stack=Memory::worker_stack_at(slot),tls=Memory::worker_tls_at(slot);
    std::uint32_t opcode=0;
    check(m.covers(stack,1)==live && m.covers(tls,1)==live,"slot live maps");
    check(!m.covers(stack-1,1)&&!m.covers(stack+Memory::worker_stack_bytes,1)&&
          !m.covers(tls-1,1)&&!m.fetch32(stack,opcode)&&!m.fetch32(tls,opcode),"slot NX/guards");
    if(live)check(m.data_prefix(stack,8192,true)==4096 && !m.covers(stack+4092,8) &&
                  !m.valid_output(stack+4092,8),"bounded slot stack");
}
void memory_slots(){
    Memory mem(32u<<20);const std::array<std::uint8_t,8> image{1,2,3,4,5,6,7,8};
    check(!mem.map_worker_thread(image,16,1)&&!mem.free_worker_thread(1),"slot requires main map");
    check(mem.map_main_stack(),"main map");const auto quota=mem.user_memory_size();
    check(!mem.map_worker_thread(image,16,2)&&!mem.free_worker_thread(2),"slot capacity");
    check(mem.map_worker_thread(image,16,0)&&mem.map_worker_thread(image,16,1),"two real mappings");
    check_slot(mem,0,true);check_slot(mem,1,true);
    for(std::size_t i=0;i<2;++i){
        check(mem.read(tls_addr(i),8)==0x0102030405060708ull && mem.read(tls_addr(i)+8,8)==0 &&
              mem.data_prefix(Memory::worker_tls_at(i),8192,true)==0x40,"independent pristine TLS");
        for(unsigned j=0;j<0x30;++j)check(mem.read(Memory::worker_tls_at(i)+j,1)==0,"system area zero");
    }
    mem.write(tls_addr(0),8,0x1111);mem.write(tls_addr(1),8,0x2222);
    mem.write(Memory::worker_stack_at(0),8,0x3333);mem.write(Memory::worker_stack_at(1),8,0x4444);
    check(!mem.map_worker_thread(image,16,1)&&mem.read(tls_addr(1),8)==0x2222,"slot duplication rollback");
    check(mem.read(tls_addr(0),8)==0x1111 && mem.read(Memory::worker_stack_at(0),8)==0x3333,"no alias slot zero");
    check(mem.free_worker_thread(1)&&!mem.free_worker_thread(1),"nested reap");
    check_slot(mem,1,false);check_slot(mem,0,true);
    check(mem.read(tls_addr(0),8)==0x1111 && mem.read(Memory::worker_stack_at(0),8)==0x3333,"nested reap preserves parent");
    check(mem.map_worker_thread(image,16,1)&&mem.read(tls_addr(1),8)==0x0102030405060708ull &&
          mem.read(tls_addr(1)+8,8)==0 && mem.read(Memory::worker_stack_at(1),8)==0,"nested remap pristine");
    check(mem.free_worker_thread(0)&&mem.free_worker_thread(1),"separate reaps");
    check_slot(mem,0,false);check_slot(mem,1,false);
    check(mem.user_memory_size().total==quota.total && mem.user_memory_size().available==quota.available,"no worker heap charge");
    check(Memory::worker_tp_at(0)!=Memory::worker_tp_at(1),"distinct TP");
}
struct Fixture {
    Memory mem{32u<<20};Ppu main{};
    std::vector<std::uint8_t> bytes;ElfResult elf;
    std::unique_ptr<Lv2Process> p;
    explicit Fixture(const char* path){
        std::ifstream in(path,std::ios::binary);bytes.assign(std::istreambuf_iterator<char>{in},{});
        elf=load_elf(bytes,mem,{.cell_thread=true});
        check(bool(elf)&&bool(elf.tls),"load");
        p=std::make_unique<Lv2Process>(elf.tls);
        check(p->enable_thread_nested_sync() && p->thread_pair_nested_enabled(),"enable third context");
        check(!p->enable_thread_pair()&&!p->enable_thread_pair_sync()&&!p->enable_event_flags(true,true,true)&&
            !p->enable_large_tty()&&!p->enable_ram_output()&&!p->enable_rsx_resources(),"isolated profiles");
        check(p->imports().bind(bytes,mem,true).empty() && mem.map_main_stack(),"bind/map");
        main.pc=elf.entry;main.gpr[2]=elf.toc;main.gpr[1]=Memory::initial_sp;
        main.gpr[7]=CellTls::thread;main.gpr[8]=elf.tls->va;main.gpr[9]=elf.tls->filesz;main.gpr[10]=elf.tls->memsz;
        main.gpr[12]=0x100000;check(!p->advance_to(1),"no injected time");
    }
};
struct Case {
    const char* name;
    U retired,main,worker,nested,creates,blocked,ids,last;
    bool main_wait,worker_wait;
    Stop stop;
};
constexpr Case cases[]={
    {"normal",331,117,107,107,2,2,3,0,false,false,Stop::guest_exit},
    {"early-exit",453,117,257,79,2,1,3,0,false,false,Stop::guest_exit},
    {"nested-fault",286,97,86,103,2,2,3,2,true,true,Stop::unsupported},
    {"bad-descriptor",171,97,74,0,1,1,2,1,true,false,Stop::model_limit},
    {"detached",171,97,74,0,1,1,2,1,true,false,Stop::model_limit},
    {"foreign-join",254,165,81,8,2,0,2,0,false,false,Stop::model_limit},
    {"parent-early-exit",193,97,85,11,2,1,2,1,true,false,Stop::model_limit},
    {"third-level",268,97,86,85,2,2,3,2,true,true,Stop::model_limit},
    {"sibling",231,97,104,30,2,1,2,1,true,false,Stop::model_limit},
    {"join-output",197,97,87,13,2,1,2,1,true,false,Stop::model_limit},
    {"nested-foreign-join",251,97,86,68,2,2,3,2,true,true,Stop::model_limit},
    {"stack-fault",248,97,86,65,2,2,3,2,true,true,Stop::memory},
    {"flag-wake",364,117,134,113,2,2,3,0,false,false,Stop::guest_exit},
    {"mutex-transfer",599,117,318,164,2,2,3,0,false,false,Stop::guest_exit},
    {"flag-two-refuse",169,109,60,0,1,0,2,1,true,false,Stop::model_limit},
};
int main(int argc,char** argv)try{
    if(argc!=std::size(cases)+1)return 2;
    memory_slots();
    for(std::size_t i=0;i<std::size(cases);++i){
        const auto& c=cases[i];std::string_view mode=c.name;
        for(U slice:{1,7,1000}){
            Fixture f(argv[i+1]);auto& p=*f.p;
            U total=0;Lv2Result r{};
            bool saw_nested_join=false,saw_early_exit=false,saw_flag_wake=false,saw_mutex_transfer=false;
            do{
                const auto before=*p.thread_pair_stats();
                const auto flag_before=*p.thread_pair_flag_stats();const auto lock_before=*p.thread_pair_mutex_stats();
                r=p.run(f.main,f.mem,slice);total+=r.cpu.retired;
                check(total<=1500,"bounded progress");
                const auto after=*p.thread_pair_stats();
                if(slice==1){
                    if(after.creates>before.creates){
                        const auto slot=static_cast<std::size_t>(after.creates-1);
                        check_slot(f.mem,slot,true);
                        check(f.mem.read(tls_addr(slot),8)==0x1234 && f.mem.read(tls_addr(slot)+8,8)==0,"pristine actual child TLS");
                        check(f.mem.read(CellTls::data,8)==0x1111 && f.mem.read(CellTls::data+8,8)==0x3333,"main TLS independent");
                        if(slot==1){
                            check_slot(f.mem,0,true);
                            check(f.mem.read(tls_addr(0),8)==0x2222 && f.mem.read(tls_addr(0)+8,8)==0x4444,"nested copied template not parent modifications");
                            check(f.mem.read(0x23070,8)==id2 && f.mem.read(parent_join_addr,8)==0x1234,"actual child ID and dirty parent stack result");
                        }
                        auto poll=p.run(f.main,f.mem,0);check(poll.cpu.reason==Stop::budget && poll.cpu.retired==0,"zero budget preserves");
                        Ppu foreign{};check(p.run(foreign,f.mem,1).cpu.reason==Stop::model_limit,"foreign context refused");
                        check(p.thread_pair_stats()->creates==after.creates,"foreign not creating");
                    }
                    if(after.exits>before.exits && after.joins==before.joins && after.exits==1){
                        check(p.thread_pair_nested_live() && p.thread_pair_worker_live(),"exited nested remains live until join");
                        check_slot(f.mem,1,true);saw_early_exit=true;
                    }
                    if(after.joins>before.joins && after.joins==1){
                        check(!p.thread_pair_nested_live() && p.thread_pair_worker_live() && p.thread_pair_main_waiting(),"nested join not parent/main completion");
                        check_slot(f.mem,1,false);check_slot(f.mem,0,true);
                        check(f.mem.read(parent_join_addr,8)==0x55 && f.mem.read(0x23028,8)==dirty_join,"actual nested result only in parent stack");
                        saw_nested_join=true;
                    }
                    if(after.joins>before.joins && after.joins==2){
                        check(!p.thread_pair_nested_live() && !p.thread_pair_worker_live(),"both joined");
                        check_slot(f.mem,0,false);check_slot(f.mem,1,false);
                        check(f.mem.read(0x23028,8)==0x47 && f.mem.read(0x23078,8)==0x55,"main published actual result");
                    }
                    if(p.thread_pair_flag_stats()->set_woken>flag_before.set_woken){
                        check(mode=="flag-wake" && after.last_context==2 && !p.thread_pair_worker_waiting() &&
                              p.thread_pair_main_waiting() && f.mem.read(parent_flag_addr,8)==1 &&
                              p.thread_pair_flag_waiters()==0 && p.event_flags()[0].pattern==0,"actual nested-to-parent flag wake");
                        saw_flag_wake=true;
                    }
                    if(p.thread_pair_mutex_stats()->transfers>lock_before.transfers){
                        check(mode=="mutex-transfer" && after.last_context==1 && f.mem.read(0x230b8,4)==id2 &&
                              f.mem.read(0x230bc,4)==0 && p.thread_pair_mutex_waiters()==0,"actual owner transfer to nested context");
                        saw_mutex_transfer=true;
                    }
                }
            }while(r.cpu.reason==Stop::budget);
            check(r.cpu.reason==c.stop && total==c.retired,"terminal reason/count");
            const auto stats=*p.thread_pair_stats();
            check(stats.main_retired==c.main && stats.worker_retired==c.worker && stats.nested_retired==c.nested &&
                  stats.last_context==c.last && stats.creates==c.creates &&
                  stats.blocked_joins==c.blocked && stats.identities==c.ids,"actual context totals");
            check(p.thread_pair_main_waiting()==c.main_wait && p.thread_pair_worker_waiting()==c.worker_wait,"actual join/flag waits");
            check(f.mem.read(0x23060,8)==1 && f.mem.read(0x23068,8)==id1,"first actual IDs");
            check(f.mem.read(CellTls::data,8)==0x1111 && f.mem.read(CellTls::data+8,8)==0x3333,"main TLS preserved");
            if(c.stop==Stop::guest_exit){
                check(r.exit_status==0 && stats.exits==2 && stats.joins==2 && !p.thread_pair_worker_live() && !p.thread_pair_nested_live(),"actual guest lifecycle");
                check_slot(f.mem,0,false);check_slot(f.mem,1,false);
                check(f.mem.read(0x23028,8)==0x47 && f.mem.read(0x23078,8)==0x55 &&
                      f.mem.read(0x23098,8)==0x5555 && f.mem.read(0x23090,8)==id2 && f.mem.read(0x230b0,4)==1500,"actual nested outputs");
                if(slice==1){check(saw_nested_join,"observed parent-specific join");if(mode=="early-exit")check(saw_early_exit,"actual exited child immediate join");}
            }else{
                check(stats.joins==0 && stats.exits==0 && p.thread_pair_worker_live() &&
                      f.mem.read(0x23028,8)==dirty_join && f.mem.read(0x23078,8)==dirty_nested_join,"no fabricated joins");
                check_slot(f.mem,0,true);
                check(p.thread_pair_nested_live()==(c.creates==2),"nested state on failure");
                check_slot(f.mem,1,c.creates==2);
                check(f.mem.read(0x23070,8)==(c.creates==2?id2:dirty_nested_id),"nested create ID or dirty output");
                if(mode!="flag-two-refuse")
                    check(f.mem.read(parent_join_addr,8)==0x1234,"uncompleted parent join unchanged");
                if(c.ids==3)check(f.mem.read(0x23090,8)==id2 && f.mem.read(tls_addr(1),8)==0x5555 &&
                      f.mem.read(tls_addr(1)+8,8)==0x6666,"actual nested TLS retained");
                if(mode=="third-level" || mode=="sibling")check(f.mem.read(0x230a0,8)==0x777788889999aaaauLL,"over-capacity output unchanged");
                if(mode=="join-output")check(f.mem.read(Memory::worker_stack_at(1)+8,8)==0,"no output into reaped stack");
            }
            if(mode=="flag-wake"){
                check(p.thread_pair_flag_stats()->set_woken==1 && p.event_flags().empty(),"actual nested flag lifecycle");
                if(slice==1)check(saw_flag_wake,"observed actual flag wake");
            }
            if(mode=="mutex-transfer"){
                check(p.thread_pair_mutex_stats()->transfers==1 && p.lwmutex_queues().empty() && f.mem.read(0x230b8,4)==0xfffffffe &&
                      f.mem.read(0x230cc,4)==0xcafef00d,"actual nested mutex lifecycle");
                if(slice==1)check(saw_mutex_transfer,"observed actual mutex transfer");
            }
            if(mode=="flag-two-refuse")check(p.thread_pair_flag_waiters()==1 && p.thread_pair_flag_stats()->enqueued==1 &&
                  f.mem.read(0x230e0,8)==0x9988776655443322ull,"second unproven wait refusal");
            const auto repeat=p.run(f.main,f.mem,1);check(repeat.cpu.reason==c.stop && repeat.cpu.retired==0,"stable terminal");
        }
    }
    Fixture t(argv[1]);
    while(!t.p->thread_pair_main_waiting()){
        const auto tick=t.p->run(t.main,t.mem,1);check(tick.cpu.reason==Stop::budget,"reach actual main join");
    }
    t.main.gpr[4]=0x123;const auto rejected=t.p->run(t.main,t.mem,1000);
    check(rejected.cpu.reason==Stop::model_limit && t.p->thread_pair_stats()->exits==2 &&
          t.p->thread_pair_stats()->joins==1 && t.p->thread_pair_worker_live() && !t.p->thread_pair_nested_live() &&
          t.mem.read(0x23028,8)==dirty_join && t.mem.read(0x23078,8)==0x55,"tampered parent join no fabricated reap");
    check_slot(t.mem,0,true);check_slot(t.mem,1,false);
    std::cout<<"lv2 nested thread memory/scheduler checks="<<checks<<" PASS\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
