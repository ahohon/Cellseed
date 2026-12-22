// Four real concurrent detached slots and fresh-ID generation reuse.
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
        check(p->enable_thread_detached_quartet()&&p->thread_pair_detached_quartet_enabled(),"enable detached profile");
        check(!p->enable_thread_sibling_sync()&&!p->enable_thread_nested_sync()&&!p->enable_event_flags(true,true,true)&&
            !p->enable_large_tty()&&!p->enable_ram_output()&&!p->enable_rsx_resources(),"isolated profiles");
        check(p->imports().bind(bytes,mem,true).empty()&&mem.map_main_stack(),"bind/map");
        main.pc=elf.entry;main.gpr[2]=elf.toc;main.gpr[1]=Memory::initial_sp;
        main.gpr[7]=CellTls::thread;main.gpr[8]=elf.tls->va;main.gpr[9]=elf.tls->filesz;main.gpr[10]=elf.tls->memsz;
        main.gpr[12]=0x100000;check(!p->advance_to(1),"no injected time");
    }
};
struct Case {const char* mode;U total,creates,joins,exits,pending,process_reaps,reuse_creates,reuse_reaped,reuse_retired,live,lastid,lastreaped,active,second_live,second_retired,last_slot,last_reaped_slot,third_live,third_retired,fourth_live,fourth_retired,enqueued,sleep,sleep_pending,clock,flag_pending,flag_enqueued,flag_woken,flag_cancel,flag_timeouts,mutex_creates,mutex_locks,mutex_unlocks,mutex_pending,mutex_enqueued,mutex_transfers,mutex_reaped;Stop stop;};
constexpr Case cases[]={
    {"quartet-exit",2445,10,1,10,0,5,4,4,932,0,16777227,16777227,0,0,233,8,8,0,233,0,233,1,1,0,1000000,0,0,0,0,0,0,0,0,0,0,0,0,Stop::guest_exit},
    {"quartet-capacity",1478,10,1,6,5,0,4,0,300,1,16777227,0,4,1,90,8,0,1,60,1,30,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,Stop::model_limit},
    {"joinable-capacity",1478,10,1,6,5,0,4,0,300,1,16777227,0,4,1,90,8,0,1,60,1,30,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,Stop::model_limit},
    {"stale-master",1398,10,1,6,5,0,4,0,236,1,16777227,0,4,1,74,8,0,1,44,1,14,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,Stop::model_limit},
    {"detached-join-fourth",1398,10,1,6,5,0,4,0,236,1,16777227,0,4,1,74,8,0,1,44,1,14,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,Stop::model_limit},
    {"fourth-foreign-join",1595,10,1,6,5,0,4,0,436,1,16777227,0,4,1,124,8,0,1,94,1,64,1,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,Stop::model_limit},
    {"fourth-invalid-tp",2092,10,1,9,5,0,4,3,933,1,16777227,16777226,1,0,233,8,7,0,233,1,234,1,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,Stop::model_limit},
    {"fourth-raw",2081,10,1,9,5,0,4,3,922,1,16777227,16777226,1,0,233,8,7,0,233,1,223,1,0,1,0,0,0,0,0,0,0,0,0,0,0,0,0,Stop::model_limit},
    {"main-exit-live",1383,10,1,6,5,0,4,0,224,1,16777227,0,4,1,71,8,0,1,41,1,11,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,Stop::model_limit},
    {"pair-flag",2683,10,1,10,0,5,4,4,964,0,16777227,16777227,0,0,233,8,8,0,249,0,249,1,1,0,1000000,0,2,2,0,0,0,0,0,0,0,0,0,Stop::guest_exit},
    {"pair-cancel",2691,10,1,10,0,5,4,4,968,0,16777227,16777227,0,0,233,8,8,0,251,0,251,1,1,0,1000000,0,2,0,2,0,0,0,0,0,0,0,0,Stop::guest_exit},
    {"pair-timeout",2506,10,1,10,0,5,4,4,968,0,16777227,16777227,0,0,233,8,8,0,251,0,251,1,1,0,1000000,0,2,0,0,2,0,0,0,0,0,0,0,Stop::guest_exit},
    {"mutex-transfer",2786,10,1,10,0,5,4,4,1245,0,16777227,16777227,0,0,233,8,8,0,233,0,293,1,1,0,1000000,0,0,0,0,0,1,2,2,0,1,1,1,Stop::guest_exit},
    {"mutex-owner-exit",2151,10,1,9,5,0,4,3,964,1,16777227,16777226,1,0,233,8,7,0,233,1,265,1,0,1,0,0,0,0,0,0,1,1,0,0,0,0,0,Stop::model_limit},
};
constexpr U data=0x23000;
void memory_capacity(){
    std::array<std::uint8_t,8> image{1,2,3,4,5,6,7,8};
    {Memory old(32u<<20);check(old.map_main_stack()&&old.enable_eighth_worker_slot(),"old capacity");check(!old.map_worker_thread(image,16,8),"old extra slot denied");}
    Memory m(32u<<20);check(m.map_main_stack()&&m.enable_ninth_worker_slot()&&!m.enable_ninth_worker_slot(),"explicit extra slot");
    check(m.map_worker_thread(image,16,0)&&m.map_worker_thread(image,16,8),"two actual maps");
    check_slot(m,0,true);check_slot(m,8,true);m.write(tls_addr(0),8,42);m.write(tls_addr(8),8,77);
    check(m.read(tls_addr(0),8)==42&&m.read(tls_addr(8),8)==77,"independent actual TLS");
}
int main(int argc,char** argv)try{
    if(argc!=std::size(cases)+1)return 2;
    memory_capacity();
    for(std::size_t i=0;i<std::size(cases);++i){
        const auto& c=cases[i];std::string_view mode=c.mode;
        for(U slice:{1,7,1000}){
            Fixture f(argv[i+1]);auto& p=*f.p;U total=0;Lv2Result r{};
            U observed_creates=0,observed_reaps=0;std::array<U,9> active{};
            bool saw_quartet=false,saw_flag=false,saw_completion=false,saw_mutex_wait=false,saw_transfer=false;
            do{
                auto old=*p.thread_pair_stats();auto ds=*p.thread_pair_reuse_stats();auto clock=p.clock_us();auto old_flags=*p.thread_pair_flag_stats();auto old_mutex=*p.thread_pair_mutex_stats();
                r=p.run(f.main,f.mem,slice);total+=r.cpu.retired;
                check(total<=4000,"bounded progress");
                auto now=*p.thread_pair_stats();auto after=*p.thread_pair_reuse_stats();auto flags=*p.thread_pair_flag_stats();auto mutex=*p.thread_pair_mutex_stats();
                if(slice==1 && after.creates>ds.creates){
                    ++observed_creates;auto slot=static_cast<std::size_t>(after.last_slot);
                    check(slot==0||slot==6||slot==7||slot==8,"only admitted physical detached slots");
                    check(!active[slot]&&after.creates==ds.creates+1&&now.creates==old.creates+1&&after.last_id==0x1000007+after.creates,"fresh actual generation in free slot");
                    check(slot==(after.creates==1?0:after.creates+4),"actual disjoint physical slots for four live generations");
                    active[slot]=after.last_id;
                    check(p.clock_us()==clock,"create does not advance virtual time");check_slot(f.mem,slot,true);
                    check(f.mem.read(tls_addr(slot),8)==0x1234&&f.mem.read(tls_addr(slot)+8,8)==0,"new generation actual pristine TLS");
                    check(f.mem.read(data+0x440+8*(after.creates-1),8)==after.last_id,"actual returned fresh ID");
                    for(std::size_t s=1;s<6;++s)check(f.mem.covers(Memory::worker_stack_at(s),1)&&!f.mem.covers(Memory::worker_tls_at(s),1),"old zombie stacks not overwritten");
                }
                if(slice==1 && after.reaped>ds.reaped){
                    ++observed_reaps;auto slot=static_cast<std::size_t>(after.last_reaped_slot);
                    check(active[slot]&&active[slot]==after.last_reaped_id&&after.reaped==ds.reaped+1&&now.exits==old.exits+1&&now.joins==old.joins,"actual named detached wrapper exit, no fake join");
                    active[slot]=0;check_slot(f.mem,slot,false);
                    for(auto other:{0u,6u,7u,8u})if(active[other])check_slot(f.mem,other,true);
                    check(p.clock_us()==clock,"cleanup does not advance virtual time");
                }
                if(slice==1 && active[0]&&active[6]&&active[7]&&active[8]){saw_quartet=true;check(p.thread_pair_detached_count()==4,"four active detached IDs");}
                if(slice==1 && flags.enqueued>old_flags.enqueued){
                    saw_flag=true;check((now.last_context==8||now.last_context==9)&&p.thread_pair_flag_waiters()==flags.enqueued&&f.mem.read(data+0x588,8)==0x1234&&f.mem.read(data+0x590,8)==0x1234,"actual two waits registered without publishing");
                }
                if(slice==1 && (flags.set_woken>old_flags.set_woken||flags.cancel_woken>old_flags.cancel_woken||flags.timeouts>old_flags.timeouts)){
                    saw_completion=true;check(p.thread_pair_flag_waiters()==0&&flags.set_woken+flags.cancel_woken+flags.timeouts==2,"two actual wait completions in transaction");
                    for(U a:{data+0x588,data+0x590})check(f.mem.read(a,8)==(mode=="pair-cancel"?4:mode=="pair-timeout"?0:1),"actual wait result snapshots");
                    if(mode=="pair-timeout")check(clock==0&&p.clock_us()==100,"actual earliest timeout deadline");
                    else check(p.clock_us()==clock,"set/cancel no artificial time");
                }
                if(slice==1 && mutex.enqueued>old_mutex.enqueued){
                    saw_mutex_wait=true;check(now.last_context==9&&p.thread_pair_mutex_waiters()==1&&f.mem.read(data+0x140,4)==0x1000008&&f.mem.read(data+0x144,4)==1,"actual fourth guest mutex waiter and first owner");
                }
                if(slice==1 && mutex.transfers>old_mutex.transfers){
                    saw_transfer=true;check(now.last_context==1&&p.thread_pair_mutex_waiters()==0&&f.mem.read(data+0x140,4)==0x100000b&&f.mem.read(data+0x144,4)==0,"actual unlock transfers owner to fourth ID");
                }

            }while(r.cpu.reason==Stop::budget);
            const auto st=*p.thread_pair_stats();const auto zs=*p.thread_pair_zombie_stats();const auto ds=*p.thread_pair_reuse_stats();
            check(r.cpu.reason==c.stop&&total==c.total&&st.creates==c.creates&&st.joins==c.joins&&st.exits==c.exits,"actual exact result");
            check(zs.master_exits==1&&zs.orphan_joins==0&&zs.process_reaps==c.process_reaps&&p.thread_pair_orphan_zombies()==c.pending,"actual zombie counters");
            check(ds.creates==c.reuse_creates&&ds.reaped==c.reuse_reaped&&ds.retired==c.reuse_retired&&p.thread_pair_detached_live()==bool(c.live),"actual detached counts");
            check(ds.last_id==c.lastid&&ds.last_reaped_id==c.lastreaped&&ds.last_slot==c.last_slot&&ds.last_reaped_slot==c.last_reaped_slot,"fresh ID / exact physical generation order");
            check(p.thread_pair_detached_count()==c.active&&p.thread_pair_detached_second_live()==bool(c.second_live)&&st.detached_second_retired==c.second_retired&&p.thread_pair_detached_third_live()==bool(c.third_live)&&st.detached_third_retired==c.third_retired&&p.thread_pair_detached_fourth_live()==bool(c.fourth_live)&&st.detached_fourth_retired==c.fourth_retired,"exact extra slot state");
            check(p.clock_us()==c.clock&&p.thread_pair_sleep_stats()->completed==c.sleep&&p.thread_pair_sleep_stats()->enqueued==c.enqueued&&p.thread_pair_sleep_waiters()==c.sleep_pending,"actual virtual sleeps");
            check(st.main_retired+st.worker_retired+st.nested_retired+st.sibling_retired+st.third_sibling_retired+st.fourth_sibling_retired+st.fifth_sibling_retired+st.detached_second_retired+st.detached_third_retired+st.detached_fourth_retired==total,"ten retirement counters");
            if(slice==1)check(observed_creates==c.reuse_creates&&observed_reaps==c.reuse_reaped&&saw_quartet&&saw_flag==bool(c.flag_enqueued)&&saw_completion==bool(c.flag_woken+c.flag_cancel+c.flag_timeouts)&&saw_mutex_wait==bool(c.mutex_enqueued)&&saw_transfer==bool(c.mutex_transfers),"actual lifetime and queue transitions individually observed");
            const auto fl=*p.thread_pair_flag_stats();check(p.thread_pair_flag_waiters()==c.flag_pending&&fl.enqueued==c.flag_enqueued&&fl.set_woken==c.flag_woken&&fl.cancel_woken==c.flag_cancel&&fl.timeouts==c.flag_timeouts,"actual flag stats");
            const auto mu=*p.thread_pair_mutex_stats();check(mu.creates==c.mutex_creates&&mu.locks==c.mutex_locks&&mu.unlocks==c.mutex_unlocks&&p.thread_pair_mutex_waiters()==c.mutex_pending&&mu.enqueued==c.mutex_enqueued&&mu.transfers==c.mutex_transfers&&mu.reaped==c.mutex_reaped,"actual mutex stats");
            if(c.stop==Stop::guest_exit){for(std::size_t s=0;s<9;++s)check_slot(f.mem,s,false);}
            else{
                for(std::size_t s=1;s<6;++s)check(f.mem.covers(Memory::worker_stack_at(s),1)&&!f.mem.covers(Memory::worker_tls_at(s),1),"all original zombies remain");
                check_slot(f.mem,0,c.active>c.second_live+c.third_live+c.fourth_live);check_slot(f.mem,6,bool(c.second_live));check_slot(f.mem,7,bool(c.third_live));check_slot(f.mem,8,bool(c.fourth_live));
            }
            if((mode=="quartet-capacity"||mode=="joinable-capacity"))check(f.mem.read(data+0x460,8)==0,"capacity rejection no new identity write");
            if(mode.starts_with("stale-")||mode=="fourth-foreign-join")check(st.joins==1&&zs.orphan_joins==0&&zs.process_reaps==0,"invalid creator/stale join no cleanup");
        }
    }
    std::cout<<"lv2 detached quartet checks="<<checks<<" PASS\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
