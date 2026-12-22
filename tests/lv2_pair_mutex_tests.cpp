// Verify actual guest control words and admitted context lifecycle for the
// production two-PPU mutex profile using only locally generated ELF inputs.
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
constexpr U free_owner=0xffffffff,dead_owner=0xfffffffe,worker_id=0x1000002,dirty_join=0x8877665544332211ull;
struct Fixture {
    Memory mem{32u<<20};
    Ppu main{};
    std::vector<std::uint8_t> bytes;ElfResult elf;
    std::unique_ptr<Lv2Process> p;
    explicit Fixture(const char* path){
        std::ifstream in(path,std::ios::binary);bytes.assign(std::istreambuf_iterator<char>{in},{});
        elf=load_elf(bytes,mem,{.cell_thread=true});
        check(bool(elf)&&bool(elf.tls),"load");
        p=std::make_unique<Lv2Process>(elf.tls);
        check(p->enable_thread_pair_sync(),"enable");
        check(!p->enable_thread_pair()&&!p->enable_thread_pair_events()&&!p->enable_event_flags(true,true,true)&&
            !p->enable_large_tty()&&!p->enable_ram_output()&&!p->enable_rsx_resources(),"isolated profiles");
        check(p->imports().bind(bytes,mem,true).empty() && mem.map_main_stack(),"bind/map");
        main.pc=elf.entry;main.gpr[2]=elf.toc;main.gpr[1]=Memory::initial_sp;
        main.gpr[7]=CellTls::thread;main.gpr[8]=elf.tls->va;main.gpr[9]=elf.tls->filesz;main.gpr[10]=elf.tls->memsz;
        main.gpr[12]=0x100000;check(!p->advance_to(1),"no injected time");
    }
};
struct Case {
    const char* name;
    U retired,main,worker,creates,locks,unlocks,destroys,enqueued,transfers,timeouts,deadlocks,errors,reaped,live,owner,waiters,clock;
    Stop stop;
};
constexpr Case cases[]={
    {"handoff",473,350,123,1,2,2,1,1,1,0,0,1,0,0,dead_owner,0,0,Stop::guest_exit},
    {"recursive",531,408,123,1,3,3,1,1,1,0,0,1,0,0,dead_owner,0,0,Stop::guest_exit},
    {"nonrecursive",505,382,123,1,2,2,1,1,1,0,0,2,0,0,dead_owner,0,0,Stop::guest_exit},
    {"timeout",409,311,98,1,1,1,1,1,0,1,0,1,0,0,dead_owner,0,5,Stop::guest_exit},
    {"deadlock",392,285,107,2,2,0,0,2,0,0,1,0,0,2,1,1,0,Stop::model_limit},
    {"reverse",420,267,153,1,2,2,1,1,1,0,0,0,0,0,dead_owner,0,0,Stop::guest_exit},
    {"worker-held-exit",400,300,100,1,2,1,0,1,1,0,0,1,0,1,worker_id,0,0,Stop::model_limit},
    {"main-held-exit",194,156,38,1,1,0,0,0,0,0,0,0,0,1,1,0,0,Stop::model_limit},
    {"reap",442,319,123,1,2,2,0,1,1,0,0,1,1,0,free_owner,0,0,Stop::guest_exit},
    {"forged",102,102,0,1,0,0,0,0,0,0,0,0,0,1,free_owner,0,0,Stop::model_limit},
    {"mixed",458,335,123,1,2,2,1,1,1,0,0,1,0,0,dead_owner,0,3,Stop::guest_exit},
    {"mixed-equal",427,335,92,1,1,1,1,1,0,1,0,1,0,0,dead_owner,0,5,Stop::guest_exit},
    {"priority",495,362,133,1,2,2,1,1,1,0,0,1,0,0,dead_owner,0,0,Stop::guest_exit},
    {"priority-bad",214,174,40,1,1,0,0,0,0,0,0,0,0,1,1,0,0,Stop::memory},
};
int main(int argc,char** argv)try{
    if(argc!=std::size(cases)+1)return 2;
    for(std::size_t i=0;i<std::size(cases);++i){
        const auto& c=cases[i];std::string_view mode=c.name;
        for(U slice:{1,7,1000}){
            Fixture f(argv[i+1]);auto& p=*f.p;
            U total=0;Lv2Result r{};
            std::size_t max_waiters=0;bool partial_recursion=false,mixed_deadline=false;
            do{
                const auto before=*p.thread_pair_mutex_stats();
                const auto prior_waiters=p.thread_pair_mutex_waiters(),prior_flag_waiters=p.thread_pair_flag_waiters();
                const auto prior_flags=*p.thread_pair_flag_stats();
                const auto previous_clock=p.clock_us();
                const auto lock_before=f.mem.read(0x23070,8),depth_before=f.mem.read(0x2307c,4);
                r=p.run(f.main,f.mem,slice);total+=r.cpu.retired;
                check(total<=1500,"bounded progress");
                const auto after=*p.thread_pair_mutex_stats();
                max_waiters=std::max(max_waiters,p.thread_pair_mutex_waiters());
                if(slice==1){
                    if(after.enqueued>before.enqueued){
                        check(p.thread_pair_mutex_waiters()==prior_waiters+1,"real queue ownership");
                        if(mode=="deadlock" && after.enqueued==2)
                            check(f.mem.read(0x23098,4)==worker_id && f.mem.read(0x2309c,4)==1,"second control queued");
                        else check(f.mem.read(0x23070,4)==(mode=="reverse"?worker_id:1) && f.mem.read(0x23074,4)==1,"first actual waiter word");
                        check(p.clock_us()==0,"no elapsed time on registration");
                        auto poll=p.run(f.main,f.mem,0);check(poll.cpu.reason==Stop::budget && poll.cpu.retired==0,"zero budget preserves pending");
                        Ppu foreign{};check(p.run(foreign,f.mem,1).cpu.reason==Stop::model_limit,"foreign context refused");
                        check(p.thread_pair_mutex_waiters()==prior_waiters+1 && !p.advance_to(1),"no injected wake or time");
                    }
                    if(after.owner_errors>before.owner_errors){
                        check(f.mem.read(0x23070,8)==lock_before && f.mem.read(0x2307c,4)==depth_before,"non-owner/self-deadlock no mutation");
                    }
                    if(mode=="recursive" && prior_waiters && depth_before==1 &&
                       after.unlocks>before.unlocks && after.transfers==before.transfers){
                        check(f.mem.read(0x23070,4)==1 && f.mem.read(0x23074,4)==1 &&
                              f.mem.read(0x2307c,4)==0 && p.thread_pair_mutex_waiters()==1,"partial recursive release preserves wait");
                        partial_recursion=true;
                    }
                    if(after.transfers>before.transfers){
                        check(prior_waiters==1 && p.thread_pair_mutex_waiters()==0 &&
                              f.mem.read(0x23070,4)==(mode=="reverse"?1:worker_id) &&
                              f.mem.read(0x23074,4)==0 && f.mem.read(0x2307c,4)==0,"atomic actual owner transfer");
                    }
                    if(after.timeouts>before.timeouts){
                        check(previous_clock==0 && p.clock_us()==5 && prior_waiters==1 &&
                              p.thread_pair_mutex_waiters()==0 && f.mem.read(0x23070,4)==1 &&
                              f.mem.read(0x23074,4)==0,"timeout removes only waiter, not owner");
                    }
                    if(mode.starts_with("mixed") && p.thread_pair_flag_stats()->timeouts>prior_flags.timeouts){
                        check(prior_waiters==1 && prior_flag_waiters==1 && p.clock_us()==c.clock &&
                              p.thread_pair_flag_waiters()==0 && f.mem.read(0x230d8,8)==0,"mixed deadline actual flag result");
                        check(p.thread_pair_mutex_waiters()==(mode=="mixed"?1u:0u),"earliest mixed vs simultaneous deadlines");
                        mixed_deadline=true;
                    }
                }
            }while(r.cpu.reason==Stop::budget);
            check(r.cpu.reason==c.stop && total==c.retired,"terminal reason/count");
            const auto stats=*p.thread_pair_stats();const auto lock=*p.thread_pair_mutex_stats();
            check(stats.main_retired==c.main && stats.worker_retired==c.worker,"actual context totals");
            check(lock.creates==c.creates && lock.locks==c.locks && lock.unlocks==c.unlocks &&
                  lock.destroys==c.destroys && lock.enqueued==c.enqueued && lock.transfers==c.transfers &&
                  lock.timeouts==c.timeouts && lock.deadlocks==c.deadlocks && lock.owner_errors==c.errors &&
                  lock.reaped==c.reaped && p.lwmutex_queues().size()==c.live && p.clock_us()==c.clock,"actual mutex totals");
            check(f.mem.read(0x23070,4)==c.owner && f.mem.read(0x23074,4)==c.waiters && f.mem.read(0x2307c,4)==0 &&
                  f.mem.read(0x23084,4)==0xcafef00d,"actual control words and untouched padding");
            if(mode=="deadlock")
                check(f.mem.read(0x23098,4)==worker_id && f.mem.read(0x2309c,4)==1 &&
                      f.mem.read(0x230ac,4)==0xdeadbeef && p.thread_pair_mutex_waiters()==2,"cross lock deadlock untouched");
            if(mode=="forged")check(f.mem.read(0x23080,4)==0x12345678 && !stats.creates,"forged queue not admitted");
            if(mode=="priority")check(f.mem.read(0x230d8,4)==1500,"actual requested priority");
            if(mode=="priority-bad")check(f.mem.read(0x230d8,8)==0xabcdef0123456789ull,"priority invalid output untouched");
            if(c.stop==Stop::guest_exit || mode=="main-held-exit"){
                check(stats.exits==1 && stats.joins==1 && f.mem.read(0x23028,8)==0x47 && !p.thread_pair_worker_live(),"actual worker joined");
                check(!f.mem.covers(Memory::worker_stack_begin,1)&&!f.mem.covers(Memory::worker_tls_base,1),"worker mappings reaped");
                if(c.stop==Stop::guest_exit)check(r.exit_status==0 && p.lwmutex_queues().empty(),"actual clean process exit");
            }else check(stats.joins==0 && stats.exits==0 && f.mem.read(0x23028,8)==dirty_join,"no fabricated worker exit/join");
            if(mode=="worker-held-exit")check(p.thread_pair_worker_live() && p.thread_pair_main_waiting(),"held worker exit refusal");
            if(mode.starts_with("mixed"))
                check(p.thread_pair_flag_stats()->timeouts==1 && p.event_flags().empty() && f.mem.read(0x230d8,8)==0,"mixed flag actual timeout");
            if(slice==1){
                check(max_waiters==c.enqueued,"maximum simultaneously queued");
                if(mode=="recursive")check(partial_recursion,"partial recursion observed");
                if(mode.starts_with("mixed"))check(mixed_deadline,"mixed deadline observed");
            }
            const auto repeat=p.run(f.main,f.mem,1);check(repeat.cpu.reason==c.stop && repeat.cpu.retired==0,"stable terminal");
        }
    }
    Fixture t(argv[6]); // reverse: main waiter, child owner
    while(!t.p->thread_pair_mutex_waiters()){
        auto r=t.p->run(t.main,t.mem,1);check(r.cpu.reason==Stop::budget,"reach actual main mutex wait");
    }
    t.main.gpr[4]=123;const auto rejected=t.p->run(t.main,t.mem,1000);
    check(rejected.cpu.reason==Stop::model_limit && t.mem.read(0x23070,4)==worker_id &&
          t.mem.read(0x23074,4)==1 && t.p->thread_pair_mutex_waiters()==1 &&
          t.p->thread_pair_mutex_stats()->transfers==0,"tampered waiter transfer rollback");
    Fixture d(argv[12]); // simultaneous flag and mutex deadline
    while(!d.p->thread_pair_mutex_waiters() || !d.p->thread_pair_flag_waiters()){
        auto tick=d.p->run(d.main,d.mem,1);check(tick.cpu.reason==Stop::budget,"reach mixed pending deadlines");
    }
    d.main.gpr[6]=0x123;const auto blocked=d.p->run(d.main,d.mem,1000);
    check(blocked.cpu.reason==Stop::model_limit && blocked.cpu.retired==0 && d.p->clock_us()==0 &&
          d.p->thread_pair_mutex_waiters()==1 && d.p->thread_pair_flag_waiters()==1 &&
          d.p->thread_pair_mutex_stats()->timeouts==0 && d.p->thread_pair_flag_stats()->timeouts==0 &&
          d.mem.read(0x23070,4)==1 && d.mem.read(0x23074,4)==1 &&
          d.mem.read(0x230d8,8)==0xabcdef0123456789ull,"mixed simultaneous deadline rollback");
    std::cout<<"lv2 pair mutex memory/scheduler checks="<<checks<<" PASS\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
