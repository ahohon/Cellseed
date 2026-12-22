// Actual detached generation, fresh ID and reaped-slot TLS isolation.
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
        check(p->enable_thread_detached_reuse()&&p->thread_pair_reuse_stats(),"enable detached profile");
        check(!p->enable_thread_sibling_sync()&&!p->enable_thread_nested_sync()&&!p->enable_event_flags(true,true,true)&&
            !p->enable_large_tty()&&!p->enable_ram_output()&&!p->enable_rsx_resources(),"isolated profiles");
        check(p->imports().bind(bytes,mem,true).empty()&&mem.map_main_stack(),"bind/map");
        main.pc=elf.entry;main.gpr[2]=elf.toc;main.gpr[1]=Memory::initial_sp;
        main.gpr[7]=CellTls::thread;main.gpr[8]=elf.tls->va;main.gpr[9]=elf.tls->filesz;main.gpr[10]=elf.tls->memsz;
        main.gpr[12]=0x100000;check(!p->advance_to(1),"no injected time");
    }
};
struct Case {const char* mode;U total,creates,joins,exits,pending,orphan_joins,process_reaps,reuse_creates,reuse_reaped,reuse_retired,live,sleep,clock;Stop stop;};
constexpr Case cases[]={
    {"fresh-reuse",1263,8,1,8,0,0,5,2,2,148,0,2,2000000,Stop::guest_exit},
    {"live-capacity",1094,7,1,6,5,0,0,1,0,30,1,0,0,Stop::model_limit},
    {"old-master-id",1062,7,1,6,5,0,0,1,0,14,1,0,0,Stop::model_limit},
    {"stale-first-id",1186,8,1,7,5,0,0,2,1,88,1,1,1000000,Stop::model_limit},
    {"join-detached",1062,7,1,6,5,0,0,1,0,14,1,0,0,Stop::model_limit},
    {"raw-detached",1109,7,1,6,5,0,0,1,0,64,1,0,0,Stop::model_limit},
    {"foreign-zombie-join",1102,7,1,6,5,0,0,1,0,57,1,0,0,Stop::model_limit},
    {"wrong-flags",1034,6,1,6,5,0,0,0,0,0,0,0,0,Stop::model_limit},
    {"reuse-limit",1530,10,1,10,5,0,0,4,4,296,0,4,4000000,Stop::model_limit},
    {"orphan-join-live",1150,7,2,7,0,1,4,1,1,74,0,1,1000000,Stop::guest_exit},
    {"main-exit-live",1056,7,1,6,5,0,0,1,0,11,1,0,0,Stop::model_limit},
    {"invalid-tp",1120,7,1,6,5,0,0,1,0,75,1,0,0,Stop::model_limit},
    {"child-create",1118,7,1,6,5,0,0,1,0,73,1,0,0,Stop::model_limit},
};
constexpr U data=0x23000;
int main(int argc,char** argv)try{
    if(argc!=std::size(cases)+1)return 2;
    for(std::size_t i=0;i<std::size(cases);++i){
        const auto& c=cases[i];std::string_view mode=c.mode;
        for(U slice:{1,7,1000}){
            Fixture f(argv[i+1]);auto& p=*f.p;U total=0;Lv2Result r{};
            U observed_creates=0,observed_reaps=0;
            do{
                auto old=*p.thread_pair_stats();auto ds=*p.thread_pair_reuse_stats();auto clock=p.clock_us();
                r=p.run(f.main,f.mem,slice);total+=r.cpu.retired;
                check(total<=3000,"bounded progress");
                auto now=*p.thread_pair_stats();auto after=*p.thread_pair_reuse_stats();
                if(slice==1 && after.creates>ds.creates){
                    ++observed_creates;check(after.creates==ds.creates+1&&now.creates==old.creates+1&&after.last_id==0x1000007+after.creates&&p.thread_pair_detached_live(),"fresh actual generation");
                    check(ds.reaped==ds.creates&&p.clock_us()==clock,"reuse only prior reaped slot, no time mutation");
                    check_slot(f.mem,0,true);check(f.mem.read(tls_addr(0),8)==0x1234&&f.mem.read(tls_addr(0)+8,8)==0,"new generation actual pristine TLS");
                    check(f.mem.read(data+0x390+8*(after.creates-1),8)==after.last_id,"actual returned fresh ID");
                    for(std::size_t s=1;s<6;++s){check(f.mem.covers(Memory::worker_stack_at(s),1)&&!f.mem.covers(Memory::worker_tls_at(s),1),"old zombie stacks not overwritten");}
                }
                if(slice==1 && after.reaped>ds.reaped){
                    ++observed_reaps;check(after.reaped==ds.reaped+1&&after.last_reaped_id==after.last_id&&now.exits==old.exits+1&&now.joins==old.joins,"actual detached wrapper exit, no fake join");
                    check(!p.thread_pair_detached_live()&&p.clock_us()==clock,"detached no longer runnable, no invented time");
                    check_slot(f.mem,0,false);
                }
            }while(r.cpu.reason==Stop::budget);
            const auto st=*p.thread_pair_stats();const auto zs=*p.thread_pair_zombie_stats();const auto ds=*p.thread_pair_reuse_stats();
            check(r.cpu.reason==c.stop&&total==c.total&&st.creates==c.creates&&st.joins==c.joins&&st.exits==c.exits,"actual exact result");
            check(zs.master_exits==1&&zs.orphan_joins==c.orphan_joins&&zs.process_reaps==c.process_reaps&&p.thread_pair_orphan_zombies()==c.pending,"actual zombie counters");
            check(ds.creates==c.reuse_creates&&ds.reaped==c.reuse_reaped&&ds.retired==c.reuse_retired&&p.thread_pair_detached_live()==bool(c.live),"actual detached counts");
            check(ds.last_id==(c.reuse_creates?0x1000007+c.reuse_creates:0)&&ds.last_reaped_id==(c.reuse_reaped?0x1000007+c.reuse_reaped:0),"no recycled logical ID");
            const U pending=mode=="raw-detached"||mode=="foreign-zombie-join"||mode=="invalid-tp"||mode=="child-create";
            check(p.clock_us()==c.clock&&p.thread_pair_sleep_stats()->completed==c.sleep&&p.thread_pair_sleep_stats()->enqueued==c.sleep+pending&&p.thread_pair_sleep_waiters()==pending,"actual virtual sleeps");
            check(st.main_retired+st.worker_retired+st.nested_retired+st.sibling_retired+st.third_sibling_retired+st.fourth_sibling_retired+st.fifth_sibling_retired==total,"seven retirement counters");
            if(slice==1)check(observed_creates==c.reuse_creates&&observed_reaps==c.reuse_reaped,"actual lifetime transitions individually observed");
            if(c.stop==Stop::guest_exit){for(std::size_t s=0;s<6;++s)check_slot(f.mem,s,false);}
            else{
                std::size_t mapped=0;
                for(std::size_t s=1;s<6;++s){if(f.mem.covers(Memory::worker_stack_at(s),1))++mapped;check(!f.mem.covers(Memory::worker_tls_at(s),1),"old zombie TLS remains released");}
                check(mapped==c.pending,"old zombie stack count exact");
                check_slot(f.mem,0,bool(c.live));
            }
            if(mode=="old-master-id"||mode=="join-detached"||mode=="stale-first-id"||mode=="foreign-zombie-join")
                check(st.joins==1&&p.thread_pair_detached_live()&&zs.orphan_joins==0&&zs.process_reaps==0,"invalid/stale join no cleanup or publication");
            if(mode=="reuse-limit")check(f.mem.read(data+0x390+4*8,8)==0,"capacity rejection no new identity write");
            if(mode=="wrong-flags")check(f.mem.read(data+0x390,8)==0,"wrong flag rejection no identity write");
            if(mode=="main-exit-live")check(zs.process_reaps==0&&p.thread_pair_orphan_zombies()==5,"actual process exit refused while new child live");
        }
    }
    std::cout<<"lv2 detached reuse checks="<<checks<<" PASS\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
