// Five actual PPU contexts, independently mapped children, targeted joins,
// and the observed raw142 virtual-sleep path.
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
constexpr U id1=0x1000002,id2=0x1000003,id3=0x1000004,id4=0x1000005;
constexpr U dirty_main=0x8877665544332211ull,dirty_first=0xaaaabbbbccccddddull,dirty_second=0x1234432112344321ull,dirty_third_id=0x1122334455667788ull;
constexpr U j1=Memory::worker_stack_at(0)+Memory::worker_stack_bytes-0x70-0x80+0x20,j2=j1+8,j3=j1+16,flag_out=j1+24;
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
    {Memory old(32u<<20);check(old.map_main_stack()&&old.enable_third_worker_slot(),"old third-slot enable");
     check(old.map_worker_thread(image,16,2)&&!old.map_worker_thread(image,16,3),"old fourth-context capacity unchanged");
     check(old.free_worker_thread(2),"old slot release");}
    Memory mem(32u<<20);check(mem.map_main_stack(),"main map");
    check(!mem.map_worker_thread(image,16,2)&&!mem.free_worker_thread(2),"default two-worker capacity");
    check(mem.enable_fourth_worker_slot()&&!mem.enable_fourth_worker_slot(),"explicit fourth-worker slot");
    const auto quota=mem.user_memory_size();
    check(!mem.map_worker_thread(image,16,4)&&!mem.free_worker_thread(4),"slot capacity");
    for(std::size_t i=0;i<4;++i){
        check(mem.map_worker_thread(image,16,i),"map actual independent slot");check_slot(mem,i,true);
        check(mem.read(tls_addr(i),8)==0x0102030405060708ull&&mem.read(tls_addr(i)+8,8)==0,"pristine");
        mem.write(tls_addr(i),8,i+1);mem.write(Memory::worker_stack_at(i),8,0x1234+i);
    }
    for(std::size_t i=0;i<4;++i)check(mem.read(tls_addr(i),8)==i+1&&mem.read(Memory::worker_stack_at(i),8)==0x1234+i,"no alias");
    check(mem.free_worker_thread(2)&&!mem.free_worker_thread(2),"middle sibling release");
    check_slot(mem,2,false);check_slot(mem,0,true);check_slot(mem,1,true);check_slot(mem,3,true);
    check(mem.read(tls_addr(0),8)==1&&mem.read(tls_addr(1),8)==2&&mem.read(tls_addr(3),8)==4,"reap preserves other slots");
    check(mem.map_worker_thread(image,16,2)&&mem.read(tls_addr(2),8)==0x0102030405060708ull,"fresh remap");
    for(std::size_t i=0;i<4;++i){check(mem.free_worker_thread(i),"release");check_slot(mem,i,false);}
    check(mem.user_memory_size().total==quota.total&&mem.user_memory_size().available==quota.available,"quota unchanged");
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
        check(p->enable_thread_third_sibling_sync()&&p->thread_pair_third_sibling_enabled(),"enable fifth context");
        check(!p->enable_thread_sibling_sync()&&!p->enable_thread_nested_sync()&&!p->enable_event_flags(true,true,true)&&
            !p->enable_large_tty()&&!p->enable_ram_output()&&!p->enable_rsx_resources(),"isolated profiles");
        check(p->imports().bind(bytes,mem,true).empty()&&mem.map_main_stack(),"bind/map");
        main.pc=elf.entry;main.gpr[2]=elf.toc;main.gpr[1]=Memory::initial_sp;
        main.gpr[7]=CellTls::thread;main.gpr[8]=elf.tls->va;main.gpr[9]=elf.tls->filesz;main.gpr[10]=elf.tls->memsz;
        main.gpr[12]=0x100000;check(!p->advance_to(1),"no injected time");
    }
};
struct Case {
    const char* name;
    U retired,main,worker,nested,sibling,third,creates,blocked,ids,exits,last,sleeps,completions,immediate,clock;
    bool main_wait,worker_wait;
    Stop stop;
};
constexpr Case cases[]={
    {"third-first",710,132,208,107,123,140,4,2,5,4,0,0,0,0,0,false,false,Stop::guest_exit},
    {"first-first",710,132,208,107,123,140,4,4,5,4,0,0,0,0,0,false,false,Stop::guest_exit},
    {"third-fault",619,97,156,107,123,136,4,2,5,2,4,0,0,0,0,true,true,Stop::unsupported},
    {"bad-priority",331,97,144,60,30,0,3,1,3,0,1,0,0,0,0,true,false,Stop::model_limit},
    {"bad-descriptor",331,97,144,60,30,0,3,1,3,0,1,0,0,0,0,true,false,Stop::model_limit},
    {"detached",331,97,144,60,30,0,3,1,3,0,1,0,0,0,0,true,false,Stop::model_limit},
    {"fourth-sibling",451,97,174,90,60,30,4,1,4,0,1,0,0,0,0,true,false,Stop::model_limit},
    {"foreign-join",510,237,153,70,40,10,4,0,4,0,0,0,0,0,0,false,false,Stop::model_limit},
    {"parent-early-exit",375,97,155,71,41,11,4,1,4,0,1,0,0,0,0,true,false,Stop::model_limit},
    {"join-other-output",383,97,157,73,43,13,4,1,4,0,1,0,0,0,0,true,false,Stop::model_limit},
    {"third-foreign-join",532,97,156,107,101,71,4,2,5,1,4,0,0,0,0,true,true,Stop::model_limit},
    {"stack-fault",527,97,156,107,99,68,4,2,5,1,4,0,0,0,0,true,true,Stop::memory},
    {"flag-wake",752,132,244,107,123,146,4,2,5,4,0,0,0,0,0,false,false,Stop::guest_exit},
    {"mutex-transfer",985,132,426,107,123,197,4,2,5,4,0,0,0,0,0,false,false,Stop::guest_exit},
    {"timer-sleep",715,132,208,107,123,145,4,2,5,4,0,1,1,0,1000000,false,false,Stop::guest_exit},
    {"timer-zero",715,132,208,107,123,145,4,2,5,4,0,0,0,1,0,false,false,Stop::guest_exit},
    {"timer-limit",528,97,156,107,99,69,4,2,5,1,4,0,0,0,0,true,true,Stop::model_limit},
    {"timer-order",715,132,208,107,123,145,4,3,5,4,0,2,2,0,2000000,false,false,Stop::guest_exit},
    {"timer-same",715,132,208,107,123,145,4,2,5,4,0,2,2,0,1000000,false,false,Stop::guest_exit},
    {"main-sleep",715,137,208,107,123,140,4,1,5,4,0,1,1,0,1000000,false,false,Stop::guest_exit},
};
int main(int argc,char** argv)try{
    if(argc!=std::size(cases)+1)return 2;
    memory_slots();
    for(std::size_t i=0;i<std::size(cases);++i){
        const auto& c=cases[i];std::string_view mode=c.name;const bool first_first=mode=="first-first";
        for(U slice:{1,7,1000}){
            Fixture f(argv[i+1]);auto& p=*f.p;
            U total=0;Lv2Result r{};
            bool saw_unjoined_exit=false,saw_order=false,saw_flag=false,saw_mutex=false,saw_first_deadline=false,saw_same=false;
            do{
                const auto before=*p.thread_pair_stats();
                const auto old_flags=*p.thread_pair_flag_stats();const auto old_mutex=*p.thread_pair_mutex_stats();
                const auto old_sleep=*p.thread_pair_sleep_stats();const auto old_clock=p.clock_us();const auto pending=p.thread_pair_sleep_waiters();
                r=p.run(f.main,f.mem,slice);total+=r.cpu.retired;check(total<=2000,"bounded progress");
                const auto after=*p.thread_pair_stats();const auto sleep=*p.thread_pair_sleep_stats();
                if(slice==1){
                    if(after.creates>before.creates){
                        const auto slot=static_cast<std::size_t>(after.creates-1);check_slot(f.mem,slot,true);
                        check(f.mem.read(tls_addr(slot),8)==0x1234&&f.mem.read(tls_addr(slot)+8,8)==0,"actual pristine TLS");
                        const auto* req=p.last_pair_accepted_create();
                        check(req&&req->priority==(slot<=1?1500u:1499u+slot)&&
                              req->argument==(slot==0?0x42u:slot==1?0x50u:slot==2?0x60u:0x70u)&&
                              req->stack_bytes==4096&&req->flags==1&&req->caller==(slot==0?1u:id1),"actual accepted request");
                        if(slot>0)check(f.mem.read(tls_addr(0),8)==0x2222&&f.mem.read(tls_addr(0)+8,8)==0x4444&&
                              f.mem.read(j1,8)==0x1234&&f.mem.read(j2,8)==0x4321&&f.mem.read(j3,8)==0x6789,"parent TLS and dirty join outputs");
                        for(std::size_t s=0;s<slot;++s)check_slot(f.mem,s,true);
                    }
                    if(sleep.enqueued>old_sleep.enqueued){
                        check(p.thread_pair_sleep_waiters()==pending+1&&p.clock_us()==old_clock,"real sleep registration does not advance clock");
                        check(sleep.last_deadline==old_clock+sleep.last_seconds*1000000,"actual requested deadline");
                        const auto poll=p.run(f.main,f.mem,0);check(poll.cpu.reason==Stop::budget&&poll.cpu.retired==0&&p.clock_us()==old_clock,"zero budget no sleep wake");
                        Ppu foreign{};check(p.run(foreign,f.mem,1).cpu.reason==Stop::model_limit&&!p.advance_to(old_clock+1),"foreign/host time denied");
                    }
                    if(sleep.completed>old_sleep.completed){
                        check(p.clock_us()>old_clock&&r.cpu.retired==1&&pending>=sleep.completed-old_sleep.completed&&
                              p.thread_pair_sleep_waiters()==pending-(sleep.completed-old_sleep.completed),"real sleep wake not fake retired/time");
                        if(mode=="timer-order"&&p.clock_us()==1000000){
                            check(sleep.completed==1&&p.thread_pair_sleep_waiters()==1,"earliest sleep first");
                            saw_first_deadline=true;
                        }
                        if(mode=="timer-same"){
                            check(sleep.completed-old_sleep.completed==2&&p.clock_us()==1000000&&p.thread_pair_sleep_waiters()==0,"simultaneous actual sleep deadlines");
                            saw_same=true;
                        }
                    }else check(p.clock_us()==old_clock,"no invented clock while runnable");
                    if(after.exits>before.exits&&after.joins==0&&after.exits<=2){
                        check(p.thread_pair_nested_live()&&p.thread_pair_sibling_live()&&p.thread_pair_third_sibling_live()&&p.thread_pair_worker_live(),"different exited siblings retained");
                        check(f.mem.read(j1,8)==0x1234&&f.mem.read(j2,8)==0x4321&&f.mem.read(j3,8)==0x6789,"unmatched exits not joined");
                        saw_unjoined_exit=true;
                    }
                    if(after.joins>before.joins&&after.joins==1){
                        check(p.thread_pair_worker_live()&&f.mem.read(0x23028,8)==dirty_main,"main not joined early");
                        if(first_first){
                            check(!p.thread_pair_nested_live()&&p.thread_pair_sibling_live()&&p.thread_pair_third_sibling_live()&&
                                  f.mem.read(j1,8)==0x55&&f.mem.read(j2,8)==0x4321&&f.mem.read(j3,8)==0x6789,"first target actual join");
                            check_slot(f.mem,1,false);check_slot(f.mem,2,true);check_slot(f.mem,3,true);
                        }else{
                            check(p.thread_pair_nested_live()&&p.thread_pair_sibling_live()&&!p.thread_pair_third_sibling_live()&&
                                  f.mem.read(j1,8)==0x1234&&f.mem.read(j2,8)==0x4321&&f.mem.read(j3,8)==0x75,"third target actual join");
                            check_slot(f.mem,1,true);check_slot(f.mem,2,true);check_slot(f.mem,3,false);
                        }
                        saw_order=true;
                    }
                    if(after.joins>before.joins&&after.joins==2){
                        check(!p.thread_pair_sibling_live()&&p.thread_pair_worker_live()&&f.mem.read(j2,8)==0x65,"second sibling targeted join");
                        check_slot(f.mem,2,false);check_slot(f.mem,0,true);
                    }
                    if(after.joins>before.joins&&after.joins==3){
                        for(std::size_t slot=1;slot<4;++slot)check_slot(f.mem,slot,false);
                        check_slot(f.mem,0,true);
                        check(f.mem.read(j1,8)==0x55&&f.mem.read(j2,8)==0x65&&f.mem.read(j3,8)==0x75,"three actual stack results");
                    }
                    if(after.joins>before.joins&&after.joins==4)check_slot(f.mem,0,false);
                    if(p.thread_pair_flag_stats()->set_woken>old_flags.set_woken){
                        check(mode=="flag-wake"&&after.last_context==4&&!p.thread_pair_worker_waiting()&&p.thread_pair_main_waiting()&&
                              f.mem.read(flag_out,8)==1&&p.thread_pair_flag_waiters()==0,"actual fifth-context flag wake");saw_flag=true;
                    }
                    if(p.thread_pair_mutex_stats()->transfers>old_mutex.transfers){
                        check(mode=="mutex-transfer"&&after.last_context==1&&f.mem.read(0x23140,4)==id4&&
                              f.mem.read(0x23144,4)==0&&p.thread_pair_mutex_waiters()==0,"actual fifth-context mutex ownership");saw_mutex=true;
                    }
                }
            }while(r.cpu.reason==Stop::budget);
            check(r.cpu.reason==c.stop&&total==c.retired,"terminal reason/count");
            const auto stats=*p.thread_pair_stats();const auto sleep=*p.thread_pair_sleep_stats();const bool success=c.stop==Stop::guest_exit;
            check(stats.main_retired==c.main&&stats.worker_retired==c.worker&&stats.nested_retired==c.nested&&
                  stats.sibling_retired==c.sibling&&stats.third_sibling_retired==c.third&&stats.last_context==c.last&&stats.creates==c.creates&&
                  stats.blocked_joins==c.blocked&&stats.identities==c.ids&&stats.exits==c.exits,"actual context totals");
            check(sleep.enqueued==c.sleeps&&sleep.completed==c.completions&&sleep.immediate==c.immediate&&
                  p.thread_pair_sleep_waiters()==0&&p.clock_us()==c.clock,"actual virtual sleep totals");
            check(p.thread_pair_main_waiting()==c.main_wait&&p.thread_pair_worker_waiting()==c.worker_wait,"actual blocks");
            check(f.mem.read(0x23060,8)==1&&f.mem.read(0x23068,8)==id1&&f.mem.read(0x23070,8)==id2&&f.mem.read(0x230a0,8)==id3,"actual first IDs");
            check(f.mem.read(CellTls::data,8)==0x1111&&f.mem.read(CellTls::data+8,8)==0x3333,"main TLS preserved");
            const auto* req=p.last_pair_create_probe();const auto* accepted=p.last_pair_accepted_create();
            check(req&&accepted&&req->caller==id1&&req->stack_bytes==4096&&accepted->stack_bytes==4096&&
                  accepted->argument==(c.creates==4?0x70u:0x60u)&&accepted->priority==(c.creates==4?1502u:1501u),"actual last creation record");
            if(mode=="bad-priority")check(req->priority==1501&&req->id_out==0x230f8,"actual refused priority");
            if(mode=="detached")check(req->flags==0&&accepted->flags==1,"actual refused detached flags");
            if(mode=="fourth-sibling")check(req->priority==1503&&f.mem.read(0x23120,8)==0x9999,"capacity request output untouched");
            if(success){
                check(r.exit_status==0&&stats.joins==4&&!p.thread_pair_worker_live()&&!p.thread_pair_nested_live()&&!p.thread_pair_sibling_live()&&!p.thread_pair_third_sibling_live(),"actual full joined lifecycle");
                for(std::size_t slot=0;slot<4;++slot)check_slot(f.mem,slot,false);
                check(f.mem.read(0x23028,8)==0x47&&f.mem.read(0x23078,8)==0x55&&f.mem.read(0x230d0,8)==0x65&&f.mem.read(0x23118,8)==0x75&&
                      f.mem.read(0x23098,8)==0x5555&&f.mem.read(0x230c8,8)==0x7777&&f.mem.read(0x23110,8)==0x9999&&
                      f.mem.read(0x23090,8)==id2&&f.mem.read(0x230a8,8)==id3&&f.mem.read(0x23100,8)==id4&&
                      f.mem.read(0x230b0,4)==1500&&f.mem.read(0x230b4,4)==1501&&f.mem.read(0x23108,4)==1502,"actual identities/TLS-derived results/priority");
                if(slice==1)check(saw_order,"observed actual join order");
            }else{
                check(stats.joins==0&&p.thread_pair_worker_live()&&p.thread_pair_nested_live()&&p.thread_pair_sibling_live()&&
                      p.thread_pair_third_sibling_live()==(c.creates==4)&&f.mem.read(0x23028,8)==dirty_main&&f.mem.read(0x23078,8)==dirty_first&&
                      f.mem.read(0x230d0,8)==dirty_second&&f.mem.read(0x23118,8)==0x8888,"no fabricated joins");
                for(std::size_t slot=0;slot<3;++slot){check_slot(f.mem,slot,true);}
                check_slot(f.mem,3,c.creates==4);
                check(f.mem.read(0x230f8,8)==(c.creates==4?id4:dirty_third_id)&&f.mem.read(j1,8)==0x1234&&f.mem.read(j2,8)==0x4321&&f.mem.read(j3,8)==0x6789,"actual ID and dirty pending");
                if(mode=="join-other-output")check(f.mem.read(Memory::worker_stack_at(2)+8,8)==0,"other sibling output untouched");
            }
            if(mode=="flag-wake"){
                check(p.thread_pair_flag_stats()->set_woken==1&&p.event_flags().empty(),"actual flag lifecycle");
                if(slice==1)check(saw_flag,"observed fifth-context flag wake");
            }
            if(mode=="mutex-transfer"){
                check(p.thread_pair_mutex_stats()->transfers==1&&p.lwmutex_queues().empty()&&f.mem.read(0x23140,4)==0xfffffffe,"actual mutex lifecycle");
                if(slice==1)check(saw_mutex,"observed fifth-context transfer");
            }
            if(slice==1){
                if(mode=="third-first"||mode=="third-fault"||mode=="flag-wake"||mode=="mutex-transfer")check(saw_unjoined_exit,"observed unrelated child exit");
                if(mode=="timer-order")check(saw_first_deadline,"observed earliest deadline");
                if(mode=="timer-same")check(saw_same,"observed simultaneous deadlines");
            }
            const auto repeat=p.run(f.main,f.mem,1);check(repeat.cpu.reason==c.stop&&repeat.cpu.retired==0,"stable terminal");
        }
    }
    // Main really sleeps while the three descendants do their work.
    // External corruption of its saved seconds argument cannot force
    // virtual time to advance or a fabricated main completion.
    Fixture t(argv[20]);
    while(!t.p->thread_pair_sleep_waiters()){
        auto tick=t.p->run(t.main,t.mem,1);check(tick.cpu.reason==Stop::budget,"reach actual main sleep");
    }
    t.main.gpr[3]=2;const auto rejected=t.p->run(t.main,t.mem,1000);
    check(rejected.cpu.reason==Stop::model_limit&&t.p->clock_us()==0&&t.p->thread_pair_sleep_waiters()==1&&
          t.p->thread_pair_sleep_stats()->completed==0&&t.p->thread_pair_stats()->joins==3&&
          t.p->thread_pair_stats()->exits==4&&t.p->thread_pair_worker_live()&&t.mem.read(0x23028,8)==dirty_main,"sleep ownership refusal no fake deadline");
    std::cout<<"lv2 third sibling memory/scheduler checks="<<checks<<" PASS\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
