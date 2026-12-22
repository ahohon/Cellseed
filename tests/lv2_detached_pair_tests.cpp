// Two real concurrent detached slots and fresh-ID generation reuse.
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
        check(p->enable_thread_detached_pair()&&p->thread_pair_detached_pair_enabled(),"enable detached profile");
        check(!p->enable_thread_sibling_sync()&&!p->enable_thread_nested_sync()&&!p->enable_event_flags(true,true,true)&&
            !p->enable_large_tty()&&!p->enable_ram_output()&&!p->enable_rsx_resources(),"isolated profiles");
        check(p->imports().bind(bytes,mem,true).empty()&&mem.map_main_stack(),"bind/map");
        main.pc=elf.entry;main.gpr[2]=elf.toc;main.gpr[1]=Memory::initial_sp;
        main.gpr[7]=CellTls::thread;main.gpr[8]=elf.tls->va;main.gpr[9]=elf.tls->filesz;main.gpr[10]=elf.tls->memsz;
        main.gpr[12]=0x100000;check(!p->advance_to(1),"no injected time");
    }
};
struct Case {const char* mode;U total,creates,joins,exits,pending,process_reaps,reuse_creates,reuse_reaped,reuse_retired,live,lastid,lastreaped,active,second_live,second_retired,last_slot,last_reaped_slot,enqueued,sleep,sleep_pending,clock;Stop stop;};
constexpr Case cases[]={
    {"pair-exit",1581,8,1,8,0,5,2,2,164,0,16777225,16777225,0,0,82,6,6,1,1,0,1000000,Stop::guest_exit},
    {"pair-capacity",1196,8,1,6,5,0,2,0,90,1,16777225,0,2,1,30,6,0,0,0,0,0,Stop::model_limit},
    {"reuse-first",2044,9,1,9,0,5,3,3,251,0,16777226,16777225,0,0,87,0,6,2,2,0,1000000,Stop::guest_exit},
    {"reuse-second",2074,9,1,9,0,5,3,3,251,0,16777226,16777224,0,0,164,6,0,2,2,0,1000000,Stop::guest_exit},
    {"stale-first",1611,9,1,7,5,0,3,1,157,1,16777226,16777224,2,1,61,0,0,1,0,1,0,Stop::model_limit},
    {"stale-second",1641,9,1,7,5,0,3,1,157,1,16777226,16777225,2,1,96,6,6,1,0,1,0,Stop::model_limit},
    {"foreign-join",1233,8,1,7,5,0,2,1,146,1,16777225,16777224,1,1,64,6,0,1,0,1,0,Stop::model_limit},
    {"second-invalid-tp",1252,8,1,7,5,0,2,1,165,1,16777225,16777224,1,1,83,6,0,1,0,1,0,Stop::model_limit},
    {"second-raw",1241,8,1,7,5,0,2,1,154,1,16777225,16777224,1,1,72,6,0,1,0,1,0,Stop::model_limit},
    {"main-exit-live",1139,8,1,6,5,0,2,0,52,1,16777225,0,2,1,11,6,0,0,0,0,0,Stop::model_limit},
};
constexpr U data=0x23000;
void memory_capacity(){
    std::array<std::uint8_t,8> image{1,2,3,4,5,6,7,8};
    {Memory old(32u<<20);check(old.map_main_stack()&&old.enable_sixth_worker_slot(),"old capacity");check(!old.map_worker_thread(image,16,6),"old extra slot denied");}
    Memory m(32u<<20);check(m.map_main_stack()&&m.enable_seventh_worker_slot()&&!m.enable_seventh_worker_slot(),"explicit extra slot");
    check(m.map_worker_thread(image,16,0)&&m.map_worker_thread(image,16,6),"two actual maps");
    check_slot(m,0,true);check_slot(m,6,true);m.write(tls_addr(0),8,42);m.write(tls_addr(6),8,77);
    check(m.read(tls_addr(0),8)==42&&m.read(tls_addr(6),8)==77,"independent actual TLS");
}
int main(int argc,char** argv)try{
    if(argc!=std::size(cases)+1)return 2;
    memory_capacity();
    for(std::size_t i=0;i<std::size(cases);++i){
        const auto& c=cases[i];std::string_view mode=c.mode;
        for(U slice:{1,7,1000}){
            Fixture f(argv[i+1]);auto& p=*f.p;U total=0;Lv2Result r{};
            U observed_creates=0,observed_reaps=0;std::array<U,7> active{};
            bool saw_pair=false;
            do{
                auto old=*p.thread_pair_stats();auto ds=*p.thread_pair_reuse_stats();auto clock=p.clock_us();
                r=p.run(f.main,f.mem,slice);total+=r.cpu.retired;
                check(total<=4000,"bounded progress");
                auto now=*p.thread_pair_stats();auto after=*p.thread_pair_reuse_stats();
                if(slice==1 && after.creates>ds.creates){
                    ++observed_creates;auto slot=static_cast<std::size_t>(after.last_slot);
                    check(slot==0||slot==6,"only admitted physical detached slots");
                    check(!active[slot]&&after.creates==ds.creates+1&&now.creates==old.creates+1&&after.last_id==0x1000007+after.creates,"fresh actual generation in free slot");
                    if(after.creates==3)check((mode.ends_with("first")?slot==0:slot==6)&&active[slot==0?6:0],"reused only actually freed slot while other remains live");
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
                    const auto other=slot==0?6u:0u;if(active[other])check_slot(f.mem,other,true);
                    check(p.clock_us()==clock,"cleanup does not advance virtual time");
                }
                if(slice==1 && active[0]&&active[6]){saw_pair=true;check(p.thread_pair_detached_count()==2,"two actual active detached IDs");}
            }while(r.cpu.reason==Stop::budget);
            const auto st=*p.thread_pair_stats();const auto zs=*p.thread_pair_zombie_stats();const auto ds=*p.thread_pair_reuse_stats();
            check(r.cpu.reason==c.stop&&total==c.total&&st.creates==c.creates&&st.joins==c.joins&&st.exits==c.exits,"actual exact result");
            check(zs.master_exits==1&&zs.orphan_joins==0&&zs.process_reaps==c.process_reaps&&p.thread_pair_orphan_zombies()==c.pending,"actual zombie counters");
            check(ds.creates==c.reuse_creates&&ds.reaped==c.reuse_reaped&&ds.retired==c.reuse_retired&&p.thread_pair_detached_live()==bool(c.live),"actual detached counts");
            check(ds.last_id==c.lastid&&ds.last_reaped_id==c.lastreaped&&ds.last_slot==c.last_slot&&ds.last_reaped_slot==c.last_reaped_slot,"fresh ID / exact physical generation order");
            check(p.thread_pair_detached_count()==c.active&&p.thread_pair_detached_second_live()==bool(c.second_live)&&st.detached_second_retired==c.second_retired,"exact second slot state");
            check(p.clock_us()==c.clock&&p.thread_pair_sleep_stats()->completed==c.sleep&&p.thread_pair_sleep_stats()->enqueued==c.enqueued&&p.thread_pair_sleep_waiters()==c.sleep_pending,"actual virtual sleeps");
            check(st.main_retired+st.worker_retired+st.nested_retired+st.sibling_retired+st.third_sibling_retired+st.fourth_sibling_retired+st.fifth_sibling_retired+st.detached_second_retired==total,"eight retirement counters");
            if(slice==1)check(observed_creates==c.reuse_creates&&observed_reaps==c.reuse_reaped&&saw_pair,"actual lifetime transitions and pair concurrency observed");
            if(c.stop==Stop::guest_exit){for(std::size_t s=0;s<7;++s)check_slot(f.mem,s,false);}
            else{
                for(std::size_t s=1;s<6;++s)check(f.mem.covers(Memory::worker_stack_at(s),1)&&!f.mem.covers(Memory::worker_tls_at(s),1),"all original zombies remain");
                check_slot(f.mem,0,c.active>c.second_live);check_slot(f.mem,6,bool(c.second_live));
            }
            if(mode=="pair-capacity")check(f.mem.read(data+0x450,8)==0,"capacity rejection no new identity write");
            if(mode.starts_with("stale-")||mode=="foreign-join")check(st.joins==1&&zs.orphan_joins==0&&zs.process_reaps==0,"invalid creator/stale join no cleanup");
        }
    }
    std::cout<<"lv2 detached pair checks="<<checks<<" PASS\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
