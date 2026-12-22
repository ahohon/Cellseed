// Verify actual four-PPU contexts: two siblings with a common parent,
// target-ID indexed joins, separate memory slots and bounded refusal.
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
constexpr U id1=0x1000002,id2=0x1000003,id3=0x1000004,dirty_main_join=0x8877665544332211ull;
constexpr U dirty_first_join=0xaaaabbbbccccddddull,dirty_second_join=0x1234432112344321ull;
constexpr U dirty_sibling_id=0x777788889999aaaaull;
constexpr U parent_join1=Memory::worker_stack_at(0)+Memory::worker_stack_bytes-0x70-0x80+0x20;
constexpr U parent_join2=parent_join1+8,parent_flag=parent_join1+0x18;
constexpr U tls_addr(std::size_t slot){return Memory::worker_tls_at(slot)+Memory::worker_tls_system;}
void check_slot(Memory& m,std::size_t slot,bool live){
    const U stack=Memory::worker_stack_at(slot),tls=Memory::worker_tls_at(slot);std::uint32_t op=0;
    check(m.covers(stack,1)==live && m.covers(tls,1)==live,"slot actual liveness");
    check(!m.covers(stack-1,1)&&!m.covers(stack+Memory::worker_stack_bytes,1)&&
          !m.covers(tls-1,1)&&!m.fetch32(stack,op)&&!m.fetch32(tls,op),"slot actual NX/guards");
    if(live)check(m.data_prefix(stack,8192,true)==4096 && !m.covers(stack+4092,8) && !m.valid_output(stack+4092,8),"stack bounded");
}
void memory_slots(){
    Memory mem(32u<<20);const std::array<std::uint8_t,8> image{1,2,3,4,5,6,7,8};
    check(mem.map_main_stack(),"main map");
    check(!mem.map_worker_thread(image,16,2)&&!mem.free_worker_thread(2),"default two-worker capacity preserved");
    check(mem.enable_third_worker_slot()&&!mem.enable_third_worker_slot(),"explicit third slot enable");
    const auto quota=mem.user_memory_size();
    check(!mem.map_worker_thread(image,16,3)&&!mem.free_worker_thread(3),"fourth child not admitted");
    for(std::size_t i=0;i<3;++i){
        check(mem.map_worker_thread(image,16,i),"map actual independent slot");check_slot(mem,i,true);
        check(mem.read(tls_addr(i),8)==0x0102030405060708ull && mem.read(tls_addr(i)+8,8)==0,"pristine");
        mem.write(tls_addr(i),8,i+1);mem.write(Memory::worker_stack_at(i),8,0x1234+i);
    }
    for(std::size_t i=0;i<3;++i)
        check(mem.read(tls_addr(i),8)==i+1 && mem.read(Memory::worker_stack_at(i),8)==0x1234+i,"no alias among three slots");
    check(mem.free_worker_thread(1)&&!mem.free_worker_thread(1),"first sibling release");
    check_slot(mem,1,false);check_slot(mem,0,true);check_slot(mem,2,true);
    check(mem.read(tls_addr(0),8)==1 && mem.read(tls_addr(2),8)==3,"sibling release no collateral");
    check(mem.map_worker_thread(image,16,1)&&mem.read(tls_addr(1),8)==0x0102030405060708ull,"fresh slot remap");
    for(std::size_t i=0;i<3;++i){check(mem.free_worker_thread(i),"release slot");check_slot(mem,i,false);}
    check(mem.user_memory_size().total==quota.total&&mem.user_memory_size().available==quota.available,"quota unchanged");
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
        check(p->enable_thread_sibling_sync()&&p->thread_pair_sibling_enabled(),"enable fourth context");
        check(!p->enable_thread_nested_sync()&&!p->enable_thread_pair_sync()&&!p->enable_event_flags(true,true,true)&&
            !p->enable_large_tty()&&!p->enable_ram_output()&&!p->enable_rsx_resources(),"isolated profiles");
        check(p->imports().bind(bytes,mem,true).empty() && mem.map_main_stack(),"bind/map");
        main.pc=elf.entry;main.gpr[2]=elf.toc;main.gpr[1]=Memory::initial_sp;
        main.gpr[7]=CellTls::thread;main.gpr[8]=elf.tls->va;main.gpr[9]=elf.tls->filesz;main.gpr[10]=elf.tls->memsz;
        main.gpr[12]=0x100000;check(!p->advance_to(1),"no injected time");
    }
};
struct Case {
    const char* name;
    U retired,main,worker,nested,sibling,creates,blocked,ids,exits,last;
    bool main_wait,worker_wait;
    Stop stop;
};
constexpr Case cases[]={
    {"second-first",506,123,153,107,123,3,2,4,3,0,false,false,Stop::guest_exit},
    {"first-first",506,123,153,107,123,3,3,4,3,0,false,false,Stop::guest_exit},
    {"sibling-fault",441,97,118,107,119,3,2,4,1,3,true,true,Stop::unsupported},
    {"bad-priority",233,97,106,30,0,2,1,2,0,1,true,false,Stop::model_limit},
    {"bad-descriptor",233,97,106,30,0,2,1,2,0,1,true,false,Stop::model_limit},
    {"detached",233,97,106,30,0,2,1,2,0,1,true,false,Stop::model_limit},
    {"third-sibling",323,97,136,60,30,3,1,3,0,1,true,false,Stop::model_limit},
    {"foreign-join",360,198,114,39,9,3,0,3,0,0,false,false,Stop::model_limit},
    {"parent-early-exit",266,97,117,41,11,3,1,3,0,1,true,false,Stop::model_limit},
    {"join-other-output",272,97,119,43,13,3,1,3,0,1,true,false,Stop::model_limit},
    {"sibling-foreign-join",383,97,118,99,69,3,2,4,0,3,true,true,Stop::model_limit},
    {"stack-fault",378,97,118,97,66,3,2,4,0,3,true,true,Stop::memory},
    {"flag-wake",548,123,189,107,129,3,2,4,3,0,false,false,Stop::guest_exit},
    {"mutex-transfer",778,123,368,107,180,3,2,4,3,0,false,false,Stop::guest_exit},
};
int main(int argc,char** argv)try{
    if(argc!=std::size(cases)+1)return 2;
    memory_slots();
    for(std::size_t i=0;i<std::size(cases);++i){
        const auto& c=cases[i];std::string_view mode=c.name;const bool first_first=mode=="first-first";
        for(U slice:{1,7,1000}){
            Fixture f(argv[i+1]);auto& p=*f.p;
            U total=0;Lv2Result r{};
            bool saw_unjoined_first_exit=false,saw_child_order=false,saw_flag_wake=false,saw_mutex_transfer=false;
            do{
                const auto before=*p.thread_pair_stats();
                const auto flag_before=*p.thread_pair_flag_stats();const auto lock_before=*p.thread_pair_mutex_stats();
                r=p.run(f.main,f.mem,slice);total+=r.cpu.retired;
                check(total<=1800,"bounded progress");
                const auto after=*p.thread_pair_stats();
                if(slice==1){
                    if(after.creates>before.creates){
                        const auto slot=static_cast<std::size_t>(after.creates-1);check_slot(f.mem,slot,true);
                        check(f.mem.read(tls_addr(slot),8)==0x1234&&f.mem.read(tls_addr(slot)+8,8)==0,"actual pristine TLS");
                        const auto* req=p.last_pair_accepted_create();check(req && req->priority==(slot==2?1501u:1500u) &&
                              req->argument==(slot==0?0x42u:slot==1?0x50u:0x60u)&&req->stack_bytes==4096&&req->flags==1&&
                              req->caller==(slot==0?1u:id1),"actual accepted request");
                        if(slot>0)check(f.mem.read(tls_addr(0),8)==0x2222 && f.mem.read(tls_addr(0)+8,8)==0x4444 &&
                              f.mem.read(parent_join1,8)==0x1234 && f.mem.read(parent_join2,8)==0x4321,"parent TLS and dirty distinct stack outputs");
                        if(slot==2)check_slot(f.mem,1,true);
                        auto poll=p.run(f.main,f.mem,0);check(poll.cpu.reason==Stop::budget && poll.cpu.retired==0,"zero budget");
                        Ppu foreign{};check(p.run(foreign,f.mem,1).cpu.reason==Stop::model_limit,"foreign refusal");
                    }
                    if(after.exits>before.exits && after.exits==1 && after.joins==0){
                        check(p.thread_pair_nested_live() && p.thread_pair_sibling_live() && p.thread_pair_worker_live(),"different exited sibling retained");
                        check_slot(f.mem,1,true);check_slot(f.mem,2,true);
                        check(f.mem.read(parent_join1,8)==0x1234&&f.mem.read(parent_join2,8)==0x4321,"wrong sibling exit no join result");
                        saw_unjoined_first_exit=true;
                    }
                    if(after.joins>before.joins && after.joins==1){
                        check(p.thread_pair_worker_live()&&p.thread_pair_main_waiting(),"parent and main still separate");
                        if(first_first){
                            check(!p.thread_pair_nested_live() && p.thread_pair_sibling_live() &&
                                  f.mem.read(parent_join1,8)==0x55 && f.mem.read(parent_join2,8)==0x4321,"first target actual join");
                            check_slot(f.mem,1,false);check_slot(f.mem,2,true);
                        }else{
                            check(p.thread_pair_nested_live() && !p.thread_pair_sibling_live() &&
                                  f.mem.read(parent_join1,8)==0x1234 && f.mem.read(parent_join2,8)==0x65,"second target actual join");
                            check_slot(f.mem,1,true);check_slot(f.mem,2,false);
                        }
                        check_slot(f.mem,0,true);check(f.mem.read(0x23028,8)==dirty_main_join,"main not joined early");
                        saw_child_order=true;
                    }
                    if(after.joins>before.joins && after.joins==2){
                        check(!p.thread_pair_nested_live()&&!p.thread_pair_sibling_live()&&p.thread_pair_worker_live(),"both children joined");
                        check_slot(f.mem,1,false);check_slot(f.mem,2,false);check_slot(f.mem,0,true);
                        check(f.mem.read(parent_join1,8)==0x55&&f.mem.read(parent_join2,8)==0x65,"distinct actual sibling results");
                    }
                    if(after.joins>before.joins && after.joins==3){
                        check_slot(f.mem,0,false);check(f.mem.read(0x23028,8)==0x47,"actual main join last");
                    }
                    if(p.thread_pair_flag_stats()->set_woken>flag_before.set_woken){
                        check(mode=="flag-wake"&&after.last_context==3&&!p.thread_pair_worker_waiting()&&p.thread_pair_main_waiting()&&
                              f.mem.read(parent_flag,8)==1 && p.thread_pair_flag_waiters()==0,"actual fourth-context flag wake");
                        saw_flag_wake=true;
                    }
                    if(p.thread_pair_mutex_stats()->transfers>lock_before.transfers){
                        check(mode=="mutex-transfer"&&after.last_context==1&&f.mem.read(0x23100,4)==id3&&
                              f.mem.read(0x23104,4)==0&&p.thread_pair_mutex_waiters()==0,"actual fourth-context mutex transfer");
                        saw_mutex_transfer=true;
                    }
                }
            }while(r.cpu.reason==Stop::budget);
            check(r.cpu.reason==c.stop && total==c.retired,"terminal reason/count");
            const auto stats=*p.thread_pair_stats();const bool success=c.stop==Stop::guest_exit;
            check(stats.main_retired==c.main && stats.worker_retired==c.worker && stats.nested_retired==c.nested &&
                  stats.sibling_retired==c.sibling && stats.last_context==c.last && stats.creates==c.creates &&
                  stats.blocked_joins==c.blocked && stats.identities==c.ids && stats.exits==c.exits,"actual context totals");
            check(p.thread_pair_main_waiting()==c.main_wait&&p.thread_pair_worker_waiting()==c.worker_wait,"actual blocking state");
            check(f.mem.read(0x23060,8)==1&&f.mem.read(0x23068,8)==id1&&f.mem.read(0x23070,8)==id2,"actual first IDs");
            check(f.mem.read(CellTls::data,8)==0x1111&&f.mem.read(CellTls::data+8,8)==0x3333,"main TLS untouched");
            const auto* actual=p.last_pair_create_probe();const auto* accepted=p.last_pair_accepted_create();
            check(actual&&accepted&&actual->caller==id1&&actual->stack_bytes==4096&&accepted->stack_bytes==4096&&
                  accepted->argument==(c.creates==3?0x60u:0x50u)&&accepted->priority==(c.creates==3?1501u:1500u),"actual last creation record");
            if(mode=="bad-priority")check(actual->priority==1500&&accepted->priority==1500&&actual->id_out==0x230a0,"actual invalid sibling priority record");
            if(mode=="detached")check(actual->flags==0&&accepted->flags==1,"actual refused flags");
            if(mode=="third-sibling")check(actual->priority==1502&&f.mem.read(0x230e0,8)==0xdeadbeefcafef00dull,"capacity refusal output");
            if(success){
                check(r.exit_status==0&&stats.joins==3&&!p.thread_pair_worker_live()&&!p.thread_pair_nested_live()&&!p.thread_pair_sibling_live(),"actual full joined lifecycle");
                for(std::size_t slot=0;slot<3;++slot)check_slot(f.mem,slot,false);
                check(f.mem.read(0x23028,8)==0x47&&f.mem.read(0x23078,8)==0x55&&f.mem.read(0x230d0,8)==0x65&&
                      f.mem.read(0x23098,8)==0x5555&&f.mem.read(0x230c8,8)==0x7777&&f.mem.read(0x23090,8)==id2&&
                      f.mem.read(0x230a8,8)==id3&&f.mem.read(0x230b0,4)==1500&&f.mem.read(0x230b4,4)==1501,"actual sibling results/identities/priority");
                if(slice==1)check(saw_child_order,"observed target ID join order");
            }else{
                check(stats.joins==0&&p.thread_pair_worker_live()&&p.thread_pair_nested_live()&&p.thread_pair_sibling_live()==(c.creates==3)&&
                      f.mem.read(0x23028,8)==dirty_main_join&&f.mem.read(0x23078,8)==dirty_first_join&&f.mem.read(0x230d0,8)==dirty_second_join,"no fabricated joins");
                check_slot(f.mem,0,true);check_slot(f.mem,1,true);check_slot(f.mem,2,c.creates==3);
                check(f.mem.read(0x230a0,8)==(c.creates==3?id3:dirty_sibling_id)&&
                      f.mem.read(parent_join1,8)==0x1234&&f.mem.read(parent_join2,8)==0x4321,"actual sibling ID or dirty output and pending stack results");
                if(mode=="sibling-fault")check(stats.exits==1&&p.thread_pair_nested_live()&&p.thread_pair_sibling_live(),"other exited sibling not reaped");
                if(mode=="join-other-output")check(f.mem.read(Memory::worker_stack_at(1)+8,8)==0,"other sibling output untouched");
            }
            if(mode=="flag-wake"){
                check(p.thread_pair_flag_stats()->set_woken==1&&p.event_flags().empty(),"fourth-context flag lifecycle");
                if(slice==1)check(saw_flag_wake,"observed actual flag wake");
            }
            if(mode=="mutex-transfer"){
                check(p.thread_pair_mutex_stats()->transfers==1&&p.lwmutex_queues().empty()&&f.mem.read(0x23100,4)==0xfffffffe,"fourth-context mutex lifecycle");
                if(slice==1)check(saw_mutex_transfer,"observed actual mutex transfer");
            }
            if(slice==1 && (mode=="second-first"||mode=="sibling-fault"||mode=="flag-wake"||mode=="mutex-transfer"))
                check(saw_unjoined_first_exit,"observed unrelated sibling exit no publication");
            const auto repeat=p.run(f.main,f.mem,1);check(repeat.cpu.reason==c.stop&&repeat.cpu.retired==0,"stable terminal");
        }
    }
    std::cout<<"lv2 sibling thread memory/scheduler checks="<<checks<<" PASS\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
