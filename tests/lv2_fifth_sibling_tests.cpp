// Seven actual PPU contexts and atomic multi-wait flag transactions.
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

void memory_slots(){
    std::array<std::uint8_t,8> image{1,2,3,4,5,6,7,8};
    {Memory old(32u<<20);check(old.map_main_stack()&&old.enable_fifth_worker_slot(),"old fifth slot");
     check(old.map_worker_thread(image,16,4)&&!old.map_worker_thread(image,16,5),"old capacity");}
    Memory m(32u<<20);check(m.map_main_stack()&&m.enable_sixth_worker_slot()&&!m.enable_sixth_worker_slot(),"explicit capacity");
    for(std::size_t i=0;i<6;++i){
        check(m.map_worker_thread(image,16,i),"map actual independent slot");check_slot(m,i,true);
        check(m.read(tls_addr(i),8)==0x0102030405060708ull&&m.read(tls_addr(i)+8,8)==0,"pristine");
        m.write(tls_addr(i),8,i+1);m.write(Memory::worker_stack_at(i),8,0x1234+i);
    }
    check(!m.map_worker_thread(image,16,6),"seventh slot rejected");
    for(std::size_t i=0;i<6;++i)check(m.read(tls_addr(i),8)==i+1&&m.read(Memory::worker_stack_at(i),8)==0x1234+i,"no alias");
    for(std::size_t i=0;i<6;++i){check(m.free_worker_thread(i),"release");check_slot(m,i,false);}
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
        check(p->enable_thread_fifth_sibling_sync()&&p->thread_pair_fifth_sibling_enabled(),"enable seventh context");
        check(!p->enable_thread_sibling_sync()&&!p->enable_thread_nested_sync()&&!p->enable_event_flags(true,true,true)&&
            !p->enable_large_tty()&&!p->enable_ram_output()&&!p->enable_rsx_resources(),"isolated profiles");
        check(p->imports().bind(bytes,mem,true).empty()&&mem.map_main_stack(),"bind/map");
        main.pc=elf.entry;main.gpr[2]=elf.toc;main.gpr[1]=Memory::initial_sp;
        main.gpr[7]=CellTls::thread;main.gpr[8]=elf.tls->va;main.gpr[9]=elf.tls->filesz;main.gpr[10]=elf.tls->memsz;
        main.gpr[12]=0x100000;check(!p->advance_to(1),"no injected time");
    }
};
struct Case {const char* name; U total,creates,joins,enqueued,wakes,cancels,pending,timeouts,sleeps,clock;Stop stop;};
constexpr Case cases[]={
    {"fifth-first",719,6,6,0,0,0,0,0,0,0,Stop::guest_exit},
    {"first-first",719,6,6,0,0,0,0,0,0,0,Stop::guest_exit},
    {"bad-priority",518,5,0,0,0,0,0,0,0,0,Stop::model_limit},
    {"sixth-refuse",611,6,0,0,0,0,0,0,0,0,Stop::model_limit},
    {"fifth-fault",626,6,0,0,0,0,0,0,0,0,Stop::unsupported},
    {"stack-fault",628,6,0,0,0,0,0,0,0,0,Stop::memory},
    {"fifo",1282,6,6,2,2,0,0,0,0,0,Stop::guest_exit},
    {"priority",1282,6,6,2,2,0,0,0,0,0,Stop::guest_exit},
    {"set-all",945,6,6,5,5,0,0,0,0,0,Stop::guest_exit},
    {"cancel-all",959,6,6,5,0,5,0,0,0,0,Stop::guest_exit},
    {"cancel-alias",770,6,0,5,0,0,5,0,0,0,Stop::model_limit},
    {"single",1263,6,6,1,1,0,0,0,0,0,Stop::guest_exit},
    {"atomic-set",1306,6,6,6,6,0,0,0,0,0,Stop::guest_exit},
    {"atomic-cancel",1322,6,6,6,0,6,0,0,0,0,Stop::guest_exit},
    {"output-alias",1067,6,0,1,0,0,1,0,0,0,Stop::model_limit},
    {"priority-main",1122,6,0,6,0,0,6,0,0,0,Stop::model_limit},
    {"timeout-all",949,6,6,5,0,0,0,5,0,100,Stop::guest_exit},
    {"atomic-timeout",1312,6,6,6,0,0,0,6,0,100,Stop::guest_exit},
    {"sleep-last",724,6,6,0,0,0,0,0,1,1000000,Stop::guest_exit},
};
constexpr U data=0x23000;
int main(int argc,char** argv)try{
    if(argc!=std::size(cases)+1)return 2;
    memory_slots();
    for(std::size_t i=0;i<std::size(cases);++i){
        const auto& c=cases[i];std::string_view mode=c.name;
        for(U slice:{1,7,1000}){
            Fixture f(argv[i+1]);auto& p=*f.p;U total=0;Lv2Result r{};
            bool saw_first=false;bool saw_sleep=false,saw_timeouts=false;
            do{
                auto old=*p.thread_pair_stats();auto flags=*p.thread_pair_flag_stats();const auto old_sleep=*p.thread_pair_sleep_stats();const auto old_clock=p.clock_us();
                r=p.run(f.main,f.mem,slice);total+=r.cpu.retired;
                check(total<=2000,"bounded progress");
                auto now=*p.thread_pair_stats();auto after=*p.thread_pair_flag_stats();const auto sleep=*p.thread_pair_sleep_stats();
                if(slice==1 && now.creates>old.creates){
                    auto s=static_cast<std::size_t>(now.creates-1);check_slot(f.mem,s,true);
                    const auto* req=p.last_pair_accepted_create();
                    check(req&&req->priority==(s<=1?1500u:1499u+s)&&req->argument==(s?0x40u+16*s:0x42u)&&req->stack_bytes==4096&&req->flags==1&&req->caller==(s?0x1000002u:1u),"actual guest create");
                    check(f.mem.read(tls_addr(s),8)==0x1234&&f.mem.read(tls_addr(s)+8,8)==0,"pristine child TLS");
                }
                if(slice==1 && sleep.enqueued>old_sleep.enqueued){
                    check(mode=="sleep-last"&&sleep.last_caller==0x1000007&&sleep.last_deadline==1000000&&p.clock_us()==old_clock&&p.thread_pair_sleep_waiters()==1,"real newest guest sleep registration");
                    check(p.run(f.main,f.mem,0).cpu.reason==Stop::budget&&p.clock_us()==old_clock&&!p.advance_to(old_clock+1),"reject fictitious time");
                }
                if(slice==1 && sleep.completed>old_sleep.completed){
                    saw_sleep=true;check(p.clock_us()==1000000&&old_clock==0&&p.thread_pair_sleep_waiters()==0,"actual newest child deadline");
                }
                if(slice==1 && after.timeouts>flags.timeouts){
                    saw_timeouts=true;check(old_clock==0&&p.clock_us()==100&&after.timeouts==c.timeouts&&p.thread_pair_flag_waiters()==0,"all actual due deadlines atomically complete");
                    for(U n=0;n<5;++n)check(f.mem.read(data+0x280+8*n,8)==0,"actual timeout pattern");
                }
                if(slice==1 && after.enqueued>flags.enqueued){
                    check(after.enqueued==flags.enqueued+1,"single registration per instruction");
                    check(after.set_woken==flags.set_woken&&after.cancel_woken==flags.cancel_woken,"registration no fake wake");
                    if(mode=="fifo"||mode=="priority"){
                        check(f.mem.read(data+0x288,8)==0x1234&&f.mem.read(data+0x280,8)==0x1234,"pending outputs untouched");
                        if(after.enqueued==1)check(f.mem.read(data+0x244,4)==1&&f.mem.read(data+0x240,4)==0,"second sibling truly arrived before first");
                    }
                    if(mode.starts_with("atomic-")&&after.enqueued==6)
                        check(f.main.gpr[6]==data+0x2b0&&p.thread_pair_main_waiting(),"main actually last waiter");
                }
                if(slice==1 && after.set_woken>flags.set_woken && (mode=="fifo"||mode=="priority")&&!saw_first){
                    saw_first=true;check(after.set_woken==1&&p.thread_pair_flag_waiters()==1,"only one clear waiter satisfied");
                    check(f.mem.read(data+0x280,8)==(mode=="priority"?1:0x1234)&&f.mem.read(data+0x288,8)==(mode=="fifo"?1:0x1234),"actual FIFO versus priority publication");
                    check(p.event_flags().size()==1&&p.event_flags()[0].pattern==0,"actual clear bits");
                }
                if(slice==1 && (mode=="set-all"||mode=="cancel-all")&&(after.set_woken>flags.set_woken||after.cancel_woken>flags.cancel_woken)){
                    check(p.thread_pair_flag_waiters()==0,"all actual waiters removed");
                    for(U n=0;n<5;++n)check(f.mem.read(data+0x280+8*n,8)==(mode=="set-all"?1:4),"same transaction snapshots");
                }
            }while(r.cpu.reason==Stop::budget);
            auto st=*p.thread_pair_stats();auto fl=*p.thread_pair_flag_stats();
            check(r.cpu.reason==c.stop&&total==c.total&&st.creates==c.creates&&st.joins==c.joins,"exact outcome");
            check(st.main_retired+st.worker_retired+st.nested_retired+st.sibling_retired+st.third_sibling_retired+st.fourth_sibling_retired+st.fifth_sibling_retired==total,"seven retirement counters");
            check(fl.enqueued==c.enqueued&&fl.set_woken==c.wakes&&fl.cancel_woken==c.cancels&&fl.timeouts==c.timeouts&&p.thread_pair_sleep_stats()->completed==c.sleeps&&p.clock_us()==c.clock&&p.thread_pair_flag_waiters()==c.pending,"exact queue state");
            if(slice==1){check(saw_sleep==bool(c.sleeps)&&saw_timeouts==bool(c.timeouts),"actual completion observation");}
            if(c.stop==Stop::guest_exit){check(st.exits==6,"actual guest exits");for(std::size_t s=0;s<6;++s)check_slot(f.mem,s,false);}
            if(mode=="cancel-alias"){check(p.event_flags()[0].pattern==4,"alias cancel no pattern change");for(U n=0;n<5;++n)check(f.mem.read(data+0x280+8*n,8)==0x1234,"no partial cancellation");}
            if(mode=="priority-main"){check(p.event_flags()[0].pattern==0,"unknown priority refusal preserves pattern");for(U n=0;n<5;++n)check(f.mem.read(data+0x280+8*n,8)==0x1234,"unknown priority refusal preserves outputs");check(f.mem.read(data+0x2b0,8)==0x1234,"main output unchanged");}
            if(mode=="output-alias")check(f.mem.read(data+0x288,8)==0x1234,"pending alias unchanged");
            if(mode.starts_with("atomic-")&&slice==1){
                Fixture t(argv[i+1]);auto& q=*t.p;
                for(U k=0;k<2000&&q.thread_pair_flag_waiters()!=6;++k)
                    check(q.run(t.main,t.mem,1).cpu.reason==Stop::budget,"real pending context sequence");
                check(q.thread_pair_flag_waiters()==6&&t.main.gpr[6]==data+0x2b0,"six actual waits before tamper");
                t.main.gpr[6]=data+0x2b8; // observer-induced invalid saved request; not a guest behavior claim
                auto failed=q.run(t.main,t.mem,2000);
                check(failed.cpu.reason==Stop::model_limit&&q.thread_pair_flag_waiters()==6,"transaction refused atomically");
                check(q.thread_pair_flag_stats()->set_woken==0&&q.thread_pair_flag_stats()->cancel_woken==0&&q.thread_pair_flag_stats()->timeouts==0&&q.clock_us()==0&&q.event_flag_stats().sets==0&&q.event_flag_stats().cancels==0,"no wake stats or mutation");
                check(q.event_flags().size()==1&&q.event_flags()[0].pattern==(mode=="atomic-cancel"?4:0),"pattern unchanged");
                for(U n=0;n<5;++n)check(t.mem.read(data+0x280+8*n,8)==0x1234,"earlier valid waiters untouched");
                check(t.mem.read(data+0x2b0,8)==0x1234&&t.mem.read(data+0x2c0,8)==0x1234,"main result/cancel count untouched");
            }
        }
    }
    std::cout<<"lv2 fifth sibling memory/scheduler checks="<<checks<<" PASS\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
