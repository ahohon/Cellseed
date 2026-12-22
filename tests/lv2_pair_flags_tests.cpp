// Real Lv2Process proof with owned ELF vectors; inspect actual guest memory
// at queue registration, wake/cancel/timeout, and terminal state.
#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
using namespace cellseed;
using U=std::uint64_t;
std::size_t checks=0;
void check(bool v,const char* label){++checks;if(!v)throw std::runtime_error(label);}
constexpr U dirty=0x1122334455667788ull,dirty_main=0x9988776655443322ull,dirty_join=0x8877665544332211ull;
struct Fixture {
    Memory mem{32u<<20};
    Ppu main{};
    std::vector<std::uint8_t> bytes;
    ElfResult elf;
    std::unique_ptr<Lv2Process> p;
    explicit Fixture(const char* path){
        std::ifstream in(path,std::ios::binary);
        bytes.assign(std::istreambuf_iterator<char>{in},{});
        elf=load_elf(bytes,mem,{.cell_thread=true});
        check(bool(elf) && bool(elf.tls),"load");
        p=std::make_unique<Lv2Process>(elf.tls);
        check(p->enable_thread_pair_events(),"events enabled");
        check(!p->enable_thread_pair()&&!p->enable_thread_pair_events()&&!p->enable_event_flags(true,true,true)&&
            !p->enable_large_tty()&&!p->enable_ram_output()&&!p->enable_rsx_resources(),"isolated profiles");
        check(p->imports().bind(bytes,mem,true).empty() && mem.map_main_stack(),"bind/map");
        main.pc=elf.entry;main.gpr[2]=elf.toc;main.gpr[1]=Memory::initial_sp;
        main.gpr[7]=CellTls::thread;main.gpr[8]=elf.tls->va;main.gpr[9]=elf.tls->filesz;main.gpr[10]=elf.tls->memsz;
        main.gpr[12]=0x100000;
        check(!p->advance_to(1),"no injected time");
    }
};
struct Case {
    const char* name;
    U retired,main,worker,enqueued,set_woken,cancel_woken,timeouts,deadlocks,clock,worker_result,main_result,pattern;
    Stop stop;
};
constexpr Case cases[]={
    {"wake",246,192,54,1,1,0,0,0,0,14,dirty_main,12,Stop::guest_exit},
    {"cancel",271,214,57,1,0,1,0,0,0,8,dirty_main,8,Stop::guest_exit},
    {"timeout",235,178,57,1,0,0,1,0,7,12,dirty_main,12,Stop::guest_exit},
    {"deadlock",194,149,45,1,0,0,0,1,0,dirty,dirty_main,4,Stop::model_limit},
    {"single",262,208,54,1,1,0,0,0,0,14,0,12,Stop::guest_exit},
    {"dual",255,198,57,2,0,1,1,0,3,4,4,4,Stop::guest_exit},
    {"reverse",201,134,67,1,1,0,0,0,0,dirty,6,4,Stop::guest_exit},
    {"reverse-fault",159,101,58,1,0,0,0,0,0,dirty,dirty_main,4,Stop::unsupported},
    {"bad-output",226,172,54,0,0,0,0,0,0,dirty,dirty_main,4,Stop::guest_exit},
    {"dual-timeout",245,188,57,2,0,0,2,0,7,4,4,4,Stop::guest_exit},
    {"dual-alias",197,152,45,1,0,0,0,0,0,dirty,dirty_main,4,Stop::model_limit},
    {"cancel-alias",194,149,45,1,0,0,0,0,0,dirty,dirty_main,4,Stop::model_limit},
    {"and-clear-all",232,178,54,1,1,0,0,0,0,6,dirty_main,0,Stop::guest_exit},
    {"immediate",288,234,54,1,1,0,0,0,0,14,0,12,Stop::guest_exit},
    {"exit-reap",241,187,54,1,1,0,0,0,0,14,dirty_main,12,Stop::guest_exit},
};
int main(int argc,char** argv)try{
    if(argc!=std::size(cases)+1)return 2;
    for(std::size_t i=0;i<std::size(cases);++i){
        const auto& c=cases[i];std::string_view mode=c.name;
        for(U slice:{1,7,1000}){
            Fixture f(argv[i+1]);auto& p=*f.p;
            U total=0;Lv2Result r{};
            std::size_t max_waiters=0;bool saw_unrelated=false,saw_cancel=false;
            do{
                const auto before=*p.thread_pair_flag_stats();const auto prior_waiters=p.thread_pair_flag_waiters();
                const auto previous_clock=p.clock_us();const auto before_sets=p.event_flag_stats().sets;const auto before_clears=p.event_flag_stats().clears;
                r=p.run(f.main,f.mem,slice);total+=r.cpu.retired;
                check(total<=1000,"bounded progress");
                const auto after=*p.thread_pair_flag_stats();
                max_waiters=std::max(max_waiters,p.thread_pair_flag_waiters());
                if(slice==1){
                    if(after.enqueued>before.enqueued){
                        check(p.thread_pair_flag_waiters()==prior_waiters+1,"registration actual waiting context");
                        if(mode.starts_with("reverse") || after.enqueued==2)
                            check(f.mem.read(0x230b0,8)==dirty_main,"main result unchanged on enqueue");
                        else check(f.mem.read(0x23098,8)==dirty,"worker result unchanged on enqueue");
                        check(p.clock_us()==0,"no elapsed clock just enqueue");
                        auto poll=p.run(f.main,f.mem,0);check(poll.cpu.reason==Stop::budget && poll.cpu.retired==0,"zero budget preserves pending");
                        Ppu foreign{};check(p.run(foreign,f.mem,1).cpu.reason==Stop::model_limit,"foreign context refused");
                        check(p.thread_pair_flag_waiters()==prior_waiters+1,"no foreign wake");
                        check(!p.advance_to(1),"external clock denied while pending");
                    }
                    if(p.event_flag_stats().sets>before_sets && after.set_woken==before.set_woken &&
                       (mode=="wake" || mode=="single" || mode=="immediate" || mode=="exit-reap" || mode=="cancel" || mode=="timeout")){
                        check(p.thread_pair_flag_waiters()==1 && f.mem.read(0x23098,8)==dirty &&
                              p.event_flags().size()==1 && p.event_flags()[0].pattern==12,"unrelated set leaves wait");
                        saw_unrelated=true;
                    }
                    if(p.event_flag_stats().clears>before_clears){
                        check(mode=="cancel" && p.thread_pair_flag_waiters()==1 &&
                              f.mem.read(0x23098,8)==dirty && p.event_flags()[0].pattern==8,"clear pending pattern without wake");
                    }
                    if(after.set_woken>before.set_woken){
                        check(prior_waiters==1 && p.thread_pair_flag_waiters()==0 &&
                              p.event_flags().size()==1 && p.event_flags()[0].pattern==c.pattern,"set commits exact clear and wakes owner");
                        check(f.mem.read(mode=="reverse"?0x230b0:0x23098,8)==(mode=="reverse"?6:c.worker_result),"actual set snapshot");
                    }
                    if(after.cancel_woken>before.cancel_woken){
                        check(prior_waiters==1 && p.thread_pair_flag_waiters()==0 && f.mem.read(0x23098,8)==c.worker_result &&
                              f.mem.read(0x230a8,4)==1 && p.event_flags()[0].pattern==c.pattern,"cancel exact count/snapshot");
                        saw_cancel=true;
                    }
                    if(after.timeouts>before.timeouts){
                        check(previous_clock==0 && p.clock_us()==c.clock && prior_waiters>=1,"deadline only advances blocked contexts");
                        check(p.event_flags()[0].pattern==c.pattern && p.thread_pair_flag_waiters()==prior_waiters-(after.timeouts-before.timeouts),"timeout removes real pending owner(s)");
                        if(mode=="timeout" || mode=="dual-timeout")check(f.mem.read(0x23098,8)==c.worker_result,"worker timeout snapshot");
                        if(mode=="dual" || mode=="dual-timeout")check(f.mem.read(0x230b0,8)==4,"main timeout snapshot");
                    }
                }
            }while(r.cpu.reason==Stop::budget);
            check(r.cpu.reason==c.stop && total==c.retired,"terminal reason/count");
            const auto stats=*p.thread_pair_stats();const auto flags=*p.thread_pair_flag_stats();
            check(stats.main_retired==c.main && stats.worker_retired==c.worker && stats.identities==2 && stats.creates==1,"actual context totals");
            check(flags.enqueued==c.enqueued && flags.set_woken==c.set_woken && flags.cancel_woken==c.cancel_woken &&
                  flags.timeouts==c.timeouts && flags.deadlocks==c.deadlocks && p.clock_us()==c.clock,"actual flag totals");
            check(f.mem.read(0x23098,8)==c.worker_result && f.mem.read(0x230b0,8)==c.main_result,"actual result bytes");
            check(f.mem.read(0x23060,8)==1 && f.mem.read(0x23068,8)==0x1000002,"actual identities");
            if(c.stop==Stop::guest_exit){
                check(r.exit_status==0 && stats.exits==1 && stats.joins==1 && f.mem.read(0x23028,8)==0x47,"true join and exit");
                check(!p.thread_pair_worker_live() && p.thread_pair_flag_waiters()==0 && p.event_flags().empty(),"joined/reaped");
                check(!f.mem.covers(Memory::worker_stack_begin,1)&&!f.mem.covers(Memory::worker_tls_base,1),"worker mappings gone");
                check(f.mem.read(0x230b8,8)==c.pattern,"actual get pattern");
                if(mode=="exit-reap")check(p.event_flag_stats().reaped==1 && p.event_flag_stats().destroys==0,"exit cleanup");
                else check(p.event_flag_stats().destroys==1,"actual destroy");
                const U status=mode=="cancel"||mode=="dual"?0xffffffff80010013ull:mode=="timeout"||mode=="dual-timeout"?0xffffffff8001000bull:mode=="bad-output"?0xffffffff8001000dull:0;
                if(mode!="reverse")check(f.mem.read(0x230a0,8)==status,"actual worker returned status");
                if(mode=="immediate")check(p.event_flag_stats().trywaits==1 && p.event_flag_stats().trywait_busy==1,"trywait result counters");
            }else{
                check(stats.joins==0 && stats.exits==0 && p.thread_pair_worker_live() &&
                      p.thread_pair_flag_waiters()==1 && f.mem.read(0x23028,8)==dirty_join,"no fabricated wake/join");
                check(p.event_flags().size()==1 && p.event_flags()[0].pattern==c.pattern,"no mutation on refusal");
            }
            if(slice==1){
                check(max_waiters==c.enqueued,"maximum simultaneously queued");
                if(mode=="wake"||mode=="single"||mode=="immediate"||mode=="exit-reap"||mode=="cancel"||mode=="timeout")check(saw_unrelated,"unrelated set independently observed");
                if(c.cancel_woken)check(saw_cancel,"cancel independently observed");
            }
            const auto repeated=p.run(f.main,f.mem,1);
            check(repeated.cpu.reason==c.stop && repeated.cpu.retired==0,"stable terminal");
        }
    }
    // Main waits, then externally corrupt its expected syscall argument:
    // worker must refuse set atomically, not rewrite main's result or flag.
    Fixture t(argv[7]);
    while(t.p->thread_pair_flag_waiters()==0){
        auto r=t.p->run(t.main,t.mem,1);check(r.cpu.reason==Stop::budget,"reach actual main wait");
    }
    t.main.gpr[7]=123;const auto r=t.p->run(t.main,t.mem,1000);
    check(r.cpu.reason==Stop::model_limit && t.mem.read(0x230b0,8)==dirty_main &&
          t.p->event_flags()[0].pattern==4 && t.p->thread_pair_flag_waiters()==1 &&
          t.p->thread_pair_flag_stats()->set_woken==0,"tampered pending wake rollback");
    // Two equal deadlines: corrupt one saved owner. The other valid waiter
    // must not be completed, and virtual time must not advance, on refusal.
    Fixture d(argv[10]);
    while(d.p->thread_pair_flag_waiters()<2){
        auto tick=d.p->run(d.main,d.mem,1);check(tick.cpu.reason==Stop::budget,"reach two actual pending deadlines");
    }
    check(d.p->clock_us()==0,"clock before due pair");
    d.main.gpr[6]=0x123;
    const auto rejected=d.p->run(d.main,d.mem,1000);
    check(rejected.cpu.reason==Stop::model_limit && rejected.cpu.retired==0 && d.p->clock_us()==0 &&
          d.p->thread_pair_flag_waiters()==2 && d.p->thread_pair_flag_stats()->timeouts==0 &&
          d.mem.read(0x23098,8)==dirty && d.mem.read(0x230b0,8)==dirty_main &&
          d.p->event_flags()[0].pattern==4,"simultaneous deadline rollback");
    std::cout<<"lv2 pair flags memory/scheduler checks="<<checks<<" PASS\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
