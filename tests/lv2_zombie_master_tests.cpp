// Genuine master exit, actual zombie joins and guest process teardown.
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
        check(p->enable_thread_fifth_sibling_zombies()&&p->thread_pair_zombie_stats(),"enable zombie profile");
        check(!p->enable_thread_sibling_sync()&&!p->enable_thread_nested_sync()&&!p->enable_event_flags(true,true,true)&&
            !p->enable_large_tty()&&!p->enable_ram_output()&&!p->enable_rsx_resources(),"isolated profiles");
        check(p->imports().bind(bytes,mem,true).empty()&&mem.map_main_stack(),"bind/map");
        main.pc=elf.entry;main.gpr[2]=elf.toc;main.gpr[1]=Memory::initial_sp;
        main.gpr[7]=CellTls::thread;main.gpr[8]=elf.tls->va;main.gpr[9]=elf.tls->filesz;main.gpr[10]=elf.tls->memsz;
        main.gpr[12]=0x100000;check(!p->advance_to(1),"no injected time");
    }
};
struct Case {const char* mode;U total,creates,joins,exits,master_exits,pending,orphan_joins,process_reaps;Stop stop;};
constexpr Case cases[]={
    {"orphan-preserve",1028,6,1,6,1,5,0,0,Stop::model_limit},
    {"orphan-join",1064,6,6,6,1,0,5,0,Stop::guest_exit},
    {"orphan-teardown",1009,6,1,6,1,0,0,5,Stop::guest_exit},
    {"orphan-partial",1031,6,3,6,1,0,2,3,Stop::guest_exit},
    {"orphan-unknown",1012,6,1,6,1,5,0,0,Stop::model_limit},
    {"orphan-output",1014,6,1,6,1,5,0,0,Stop::model_limit},
    {"orphan-double",1023,6,2,6,1,4,1,0,Stop::model_limit},
    {"orphan-before-master",1613,6,0,5,0,0,0,0,Stop::model_limit},
    {"live-child",638,6,0,3,0,0,0,0,Stop::model_limit},
    {"raw-child",985,6,0,5,0,0,0,0,Stop::model_limit},
};
constexpr U data=0x23000;
int main(int argc,char** argv)try{
    if(argc!=std::size(cases)+1)return 2;
    for(std::size_t i=0;i<std::size(cases);++i){
        const auto& c=cases[i];std::string_view mode=c.mode;
        for(U slice:{1,7,1000}){
            Fixture f(argv[i+1]);auto& p=*f.p;U total=0;Lv2Result r{};
            bool saw_master=false;
            do{
                auto old=*p.thread_pair_stats();auto zs=*p.thread_pair_zombie_stats();
                const auto old_arg=f.main.gpr[3],out=f.main.gpr[4];
                r=p.run(f.main,f.mem,slice);total+=r.cpu.retired;
                check(total<=3000,"bounded progress");
                auto now=*p.thread_pair_stats();auto after=*p.thread_pair_zombie_stats();
                if(slice==1 && after.master_exits>zs.master_exits){
                    saw_master=true;check(after.master_exits==1&&now.exits==6&&old.exits==5&&now.joins==1&&old.joins==0,"one genuine master exit and actual pending join");
                    check(p.thread_pair_orphan_zombies()==5&&!p.thread_pair_worker_live(),"master reaped, actual zombies preserved");
                    check_slot(f.mem,0,false);
                    for(std::size_t s=1;s<6;++s)check(f.mem.covers(Memory::worker_stack_at(s),4096)&&!f.mem.covers(Memory::worker_tls_at(s),1),"five actual zombie stacks still mapped");
                    check(f.mem.read(data+0x28,8)==0x47,"actual main join value");
                }
                if(slice==1 && after.orphan_joins>zs.orphan_joins){
                    check(now.joins==old.joins+1&&now.exits==old.exits&&after.orphan_joins==zs.orphan_joins+1,"one real orphan join, no fake exit");
                    auto s=static_cast<std::size_t>(old_arg-0x1000002);
                    check(s>0&&s<6&&f.mem.read(out,8)==0x45+s*16,"actual requested zombie status");
                    check_slot(f.mem,s,false);
                    check(p.thread_pair_orphan_zombies()==5-after.orphan_joins,"actual remaining zombies");
                }
                if(slice==1 && after.process_reaps>zs.process_reaps){
                    check(r.cpu.reason==Stop::guest_exit&&now.joins==old.joins&&now.exits==old.exits&&p.thread_pair_orphan_zombies()==0,"process reaps only at genuine guest process exit");
                    for(std::size_t s=0;s<6;++s)check_slot(f.mem,s,false);
                }
            }while(r.cpu.reason==Stop::budget);
            const auto st=*p.thread_pair_stats();const auto zs=*p.thread_pair_zombie_stats();
            check(r.cpu.reason==c.stop&&total==c.total&&st.creates==c.creates&&st.joins==c.joins&&st.exits==c.exits,"actual exact result");
            check(zs.master_exits==c.master_exits&&zs.orphan_joins==c.orphan_joins&&zs.process_reaps==c.process_reaps&&p.thread_pair_orphan_zombies()==c.pending,"actual zombie counters");
            check(st.main_retired+st.worker_retired+st.nested_retired+st.sibling_retired+st.third_sibling_retired+st.fourth_sibling_retired+st.fifth_sibling_retired==total,"seven retirement counters");
            if(slice==1)check(saw_master==bool(c.master_exits),"genuine master transition observed");
            if(c.stop==Stop::guest_exit){for(std::size_t s=0;s<6;++s)check_slot(f.mem,s,false);}
            if(c.pending){
                check_slot(f.mem,0,false);std::size_t mapped=0;
                for(std::size_t s=1;s<6;++s){if(f.mem.covers(Memory::worker_stack_at(s),1))++mapped;check(!f.mem.covers(Memory::worker_tls_at(s),1),"zombie TLS released");}
                check(mapped==c.pending,"remaining stack maps exact");
            }
            if(mode=="orphan-preserve"){
                const auto* req=p.last_pair_create_probe();check(req&&req->caller==1&&req->argument==0x42&&req->priority==1500&&req->flags==1&&req->stack_bytes==4096,"actual fresh request refused, no ID reuse");
            }
            if(mode=="live-child"||mode=="raw-child")check(f.mem.covers(Memory::worker_tls_at(0),1)&&f.mem.covers(Memory::worker_stack_at(0),1),"failed master exit preserves maps");
            if(mode=="raw-child")check(f.mem.covers(Memory::worker_tls_at(5),1),"raw child TLS remains, unsupported orphan type refused");
            if(mode=="orphan-before-master")check(st.exits==5&&st.joins==0&&f.mem.covers(Memory::worker_tls_at(0),1),"not-yet-orphan child join refused");
            if(mode=="orphan-preserve"&&slice==1){
                Fixture t(argv[i+1]);auto& q=*t.p;
                for(U k=0;k<3000&&q.thread_pair_exit_stats()->completed!=5;++k)
                    check(q.run(t.main,t.mem,1).cpu.reason==Stop::budget,"real child exit sequence");
                check(q.thread_pair_exit_stats()->completed==5&&q.thread_pair_main_waiting()&&t.main.gpr[4]==data+0x28,"master actual children exited, main pending");
                U dirty=t.mem.read(data+0x28,8),other=t.mem.read(data+0x30,8);
                t.main.gpr[4]=data+0x30;
                auto fail=q.run(t.main,t.mem,3000);
                check(fail.cpu.reason==Stop::model_limit&&q.thread_pair_exit_stats()->attempts==6&&q.thread_pair_exit_stats()->completed==5&&q.thread_pair_stats()->exits==5&&q.thread_pair_stats()->joins==0&&q.thread_pair_zombie_stats()->master_exits==0,"bad saved join refuses master wrapper before exit");
                check(t.mem.covers(Memory::worker_stack_at(0),1)&&t.mem.covers(Memory::worker_tls_at(0),1)&&t.mem.read(data+0x28,8)==dirty&&t.mem.read(data+0x30,8)==other,"no partial master release or publication");
                for(std::size_t s=1;s<6;++s)check(t.mem.covers(Memory::worker_stack_at(s),1)&&!t.mem.covers(Memory::worker_tls_at(s),1),"all previous real zombies remain");
            }
            if(mode=="orphan-teardown"&&slice==1){
                Fixture t(argv[i+1]);auto& q=*t.p;
                for(U k=0;k<3000&&q.thread_pair_orphan_zombies()!=5;++k)
                    check(q.run(t.main,t.mem,1).cpu.reason==Stop::budget,"real pending zombies");
                check(q.thread_pair_stats()->joins==1&&q.thread_pair_orphan_zombies()==5&&t.mem.reap_worker_stack(5),"observer invalidates last zombie map");
                auto fail=q.run(t.main,t.mem,3000);
                check(fail.cpu.reason==Stop::model_limit&&q.thread_pair_zombie_stats()->process_reaps==0&&q.thread_pair_stats()->joins==1,"atomic teardown refuses invalid final zombie before releasing earlier maps");
                for(std::size_t s=1;s<5;++s)check(t.mem.covers(Memory::worker_stack_at(s),1),"earlier actual zombies preserved");
            }
        }
    }
    std::cout<<"lv2 zombie master checks="<<checks<<" PASS\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
