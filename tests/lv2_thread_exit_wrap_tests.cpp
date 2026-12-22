// Actual user-mode thread exits, separate TLS/stack lifetime, transactional joins.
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
    Memory mem(32u<<20);check(mem.map_main_stack()&&mem.enable_sixth_worker_slot(),"explicit capacity");
    for(std::size_t s=0;s<6;++s){check(mem.map_worker_thread(image,16,s),"map");check_slot(mem,s,true);}
    for(std::size_t s=0;s<6;++s){
        check(!mem.reap_worker_stack(s),"can't reap active TLS");
        check(mem.release_worker_tls(s)&&!mem.release_worker_tls(s),"release once");
        check(!mem.covers(Memory::worker_tls_at(s),1)&&mem.covers(Memory::worker_stack_at(s),4096),"stack remains but TLS gone");
        check(!mem.map_worker_thread(image,16,s)&&!mem.free_worker_thread(s),"no reuse or ambiguous full release");
        check(mem.reap_worker_stack(s)&&!mem.reap_worker_stack(s),"actual stack reap");check_slot(mem,s,false);
    }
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
        check(p->enable_thread_fifth_sibling_exit()&&p->thread_pair_exit_stats(),"enable wrapper profile");
        check(!p->enable_thread_sibling_sync()&&!p->enable_thread_nested_sync()&&!p->enable_event_flags(true,true,true)&&
            !p->enable_large_tty()&&!p->enable_ram_output()&&!p->enable_rsx_resources(),"isolated profiles");
        check(p->imports().bind(bytes,mem,true).empty()&&mem.map_main_stack(),"bind/map");
        main.pc=elf.entry;main.gpr[2]=elf.toc;main.gpr[1]=Memory::initial_sp;
        main.gpr[7]=CellTls::thread;main.gpr[8]=elf.tls->va;main.gpr[9]=elf.tls->filesz;main.gpr[10]=elf.tls->memsz;
        main.gpr[12]=0x100000;check(!p->advance_to(1),"no injected time");
    }
};
struct Case {const char* mode;U total,creates,joins,exits,attempts,completed;Stop stop;};
constexpr Case cases[]={
    {"all-wrapper",776,6,6,6,6,6,Stop::guest_exit},
    {"reverse-wrapper",776,6,6,6,6,6,Stop::guest_exit},
    {"mixed-raw",726,6,6,6,1,1,Stop::guest_exit},
    {"wide-value",786,6,6,6,6,6,Stop::guest_exit},
    {"bad-tp",637,6,0,4,1,0,Stop::model_limit},
    {"parent-early",581,6,0,3,1,0,Stop::model_limit},
    {"main-wrapper",75,0,0,0,1,0,Stop::model_limit},
    {"registration-refused",76,0,0,0,0,0,Stop::unhandled_import},
    {"private-wait",1025,6,0,3,1,0,Stop::model_limit},
    {"mutex-owner",687,6,0,4,1,0,Stop::model_limit},
    {"tls-after-exit",947,6,0,5,2,2,Stop::memory},
};
constexpr U data=0x23000;
int main(int argc,char** argv)try{
    if(argc!=std::size(cases)+1)return 2;
    memory_slots();
    for(std::size_t i=0;i<std::size(cases);++i){
        const auto& c=cases[i];std::string_view mode=c.mode;
        for(U slice:{1,7,1000}){
            Fixture f(argv[i+1]);auto& p=*f.p;U total=0;Lv2Result r{};
            bool saw_unjoined=false,saw_immediate_join=false,saw_wide=false;
            do{
                auto old=*p.thread_pair_stats();auto xs=*p.thread_pair_exit_stats();
                r=p.run(f.main,f.mem,slice);total+=r.cpu.retired;
                check(total<=2000,"bounded progress");
                auto now=*p.thread_pair_stats();auto after=*p.thread_pair_exit_stats();
                if(slice==1 && after.completed>xs.completed){
                    check(after.attempts==xs.attempts+1&&after.completed==xs.completed+1&&now.exits==old.exits+1,"one actual wrapper transaction");
                    auto s=static_cast<std::size_t>(after.last_caller-0x1000002);
                    check(s<6&&after.last_tp==Memory::worker_tp_at(s),"actual own TLS");
                    check(!f.mem.covers(Memory::worker_tls_at(s),1),"release TLS in wrapper before join");
                    bool immediate=now.joins==old.joins+1;
                    check(f.mem.covers(Memory::worker_stack_at(s),1)==!immediate,"reap stack only by actual join");
                    saw_immediate_join|=immediate;saw_unjoined|=!immediate;
                    if(mode=="wide-value"&&s==5){check(after.last_value==0x1234567887654321ull,"full u64 argument");saw_wide=true;}
                }
                if(slice==1 && now.exits>old.exits && after.completed==xs.completed){
                    const auto s=static_cast<std::size_t>(now.last_context-1);
                    if(now.joins==old.joins){check(f.mem.covers(Memory::worker_tls_at(s),1)&&f.mem.covers(Memory::worker_stack_at(s),1),"raw exit old map lifetime");}
                }
            }while(r.cpu.reason==Stop::budget);
            const auto st=*p.thread_pair_stats();const auto xs=*p.thread_pair_exit_stats();
            check(r.cpu.reason==c.stop&&total==c.total&&st.creates==c.creates&&st.joins==c.joins&&st.exits==c.exits,"actual exact result");
            check(xs.attempts==c.attempts&&xs.completed==c.completed,"actual wrapper counters");
            check(st.main_retired+st.worker_retired+st.nested_retired+st.sibling_retired+st.third_sibling_retired+st.fourth_sibling_retired+st.fifth_sibling_retired==total,"seven retirement counters");
            if(c.stop==Stop::guest_exit){for(std::size_t s=0;s<6;++s)check_slot(f.mem,s,false);}
            if(slice==1&&(mode=="all-wrapper"||mode=="wide-value"))check(saw_unjoined&&saw_immediate_join,"both genuine exit/join orderings");
            if(slice==1&&mode=="wide-value")check(saw_wide,"actual u64 wrapper not truncated");
            if(mode=="bad-tp"||mode=="mutex-owner"||mode=="private-wait"){
                check(f.mem.covers(Memory::worker_tls_at(5),1)&&f.mem.covers(Memory::worker_stack_at(5),1),"failed wrapper preserves actual maps");
                check(f.mem.read(tls_addr(5),8)==0x5559,"real child TLS untouched");
            }
            if(mode=="mutex-owner")check(f.mem.read(data+0x140,4)==0x1000007&&p.thread_pair_mutex_stats()->locks==1,"failed exit preserves actual mutex owner");
            if(mode=="private-wait")check(p.thread_pair_flag_waiters()==1&&p.thread_pair_flag_stats()->set_woken==0,"failed exit preserves actual waiter");
            if(mode=="parent-early")check(f.mem.covers(Memory::worker_tls_at(0),1)&&f.mem.covers(Memory::worker_stack_at(0),1),"failed parent exit retains own maps");
            if(mode=="tls-after-exit"){
                check(!f.mem.covers(Memory::worker_tls_at(1),1)&&f.mem.covers(Memory::worker_stack_at(1),1),"actual guest read of released TLS fails, stack retained");
            }
            if(mode=="all-wrapper"&&slice==1){
                Fixture t(argv[i+1]);auto& q=*t.p;
                for(U k=0;k<2000&&q.thread_pair_stats()->joins!=5;++k)
                    check(q.run(t.main,t.mem,1).cpu.reason==Stop::budget,"real join sequence");
                check(q.thread_pair_stats()->joins==5&&q.thread_pair_main_waiting()&&q.thread_pair_exit_stats()->completed==5&&t.main.gpr[4]==data+0x28,"master actual children joined, main pending");
                U dirty=t.mem.read(data+0x28,8),other=t.mem.read(data+0x30,8);
                t.main.gpr[4]=data+0x30;
                auto fail=q.run(t.main,t.mem,1000);
                check(fail.cpu.reason==Stop::model_limit&&q.thread_pair_exit_stats()->attempts==6&&q.thread_pair_exit_stats()->completed==5&&q.thread_pair_stats()->exits==5&&q.thread_pair_stats()->joins==5,"bad saved join refuses wrapper before exit");
                check(t.mem.covers(Memory::worker_stack_at(0),1)&&t.mem.covers(Memory::worker_tls_at(0),1)&&t.mem.read(data+0x28,8)==dirty&&t.mem.read(data+0x30,8)==other,"no partial TLS release or publication");
            }
        }
    }
    std::cout<<"lv2 thread exit wrapper checks="<<checks<<" PASS\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
