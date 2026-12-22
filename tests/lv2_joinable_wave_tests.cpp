// Actual final joinable guest wave after four detached creations.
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
        check(p->enable_thread_joinable_wave()&&p->thread_pair_wave_stats(),"enable joinable wave profile");
        check(!p->enable_thread_sibling_sync()&&!p->enable_thread_nested_sync()&&!p->enable_event_flags(true,true,true)&&
            !p->enable_large_tty()&&!p->enable_ram_output()&&!p->enable_rsx_resources(),"isolated profiles");
        check(p->imports().bind(bytes,mem,true).empty()&&mem.map_main_stack(),"bind/map");
        main.pc=elf.entry;main.gpr[2]=elf.toc;main.gpr[1]=Memory::initial_sp;
        main.gpr[7]=CellTls::thread;main.gpr[8]=elf.tls->va;main.gpr[9]=elf.tls->filesz;main.gpr[10]=elf.tls->memsz;
        main.gpr[12]=0x100000;check(!p->advance_to(1),"no injected time");
    }
};
struct Case {const char* mode;U total,creates,joins,exits,pending,process_reaps,reuse_creates,reuse_reaped,reuse_retired,reuse_live,active,second_live,second_retired,third_live,third_retired,fourth_live,fourth_retired,wave_creates,wave_joined,wave_retired,wave_live,wave_slot,tail_retired,wave_id,wave_value,enqueued,sleep,sleep_pending,clock,flag_pending,flag_enqueued,flag_woken,flag_cancel,flag_timeouts;Stop stop;};
constexpr Case cases[]={
    {"wave-normal",2632,11,2,11,0,5,4,4,924,0,0,0,231,0,231,0,231,1,1,141,0,9,141,16777228,175,1,1,0,1000000,0,0,0,0,0,Stop::guest_exit},
    {"wave-cancel",2838,11,2,11,0,5,4,4,960,0,0,0,231,0,249,0,249,1,1,283,0,9,283,16777228,175,2,2,0,2000000,0,2,0,2,0,Stop::guest_exit},
    {"wave-after-detached",2637,11,2,11,0,5,4,4,924,0,0,0,231,0,231,0,231,1,1,141,0,0,0,16777228,175,2,2,0,2000000,0,0,0,0,0,Stop::guest_exit},
    {"wave-join-after-exit",3083,11,2,11,0,5,4,4,924,0,0,0,231,0,231,0,231,1,1,141,0,9,141,16777228,175,1,1,0,1000000,0,0,0,0,0,Stop::guest_exit},
    {"wave-capacity",1660,11,1,6,5,0,4,0,420,1,4,1,120,1,90,1,60,1,0,30,1,9,30,16777228,0,0,0,0,0,0,0,0,0,0,Stop::model_limit},
    {"wave-early",1330,9,1,6,5,0,3,0,180,1,3,1,60,1,30,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,Stop::model_limit},
    {"wave-detached-refuse",1480,10,1,6,5,0,4,0,300,1,4,1,90,1,60,1,30,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,Stop::model_limit},
    {"wave-stale-master",1564,11,1,6,5,0,4,0,356,1,4,1,104,1,74,1,44,1,0,14,1,9,14,16777228,0,0,0,0,0,0,0,0,0,0,Stop::model_limit},
    {"wave-stale-detached",2199,11,2,9,5,0,4,2,854,1,2,0,231,1,211,1,181,1,1,141,0,9,141,16777228,175,0,0,0,0,0,0,0,0,0,Stop::model_limit},
    {"wave-foreign",1662,11,1,6,5,0,4,0,436,1,4,1,124,1,94,1,64,1,0,33,1,9,33,16777228,0,0,0,0,0,0,0,0,0,0,Stop::model_limit},
    {"wave-invalid-tp",2171,11,1,8,5,0,4,2,836,1,2,0,231,1,202,1,172,1,0,142,1,9,142,16777228,0,0,0,0,0,0,0,0,0,0,Stop::model_limit},
    {"wave-join-other-output",1570,11,1,6,5,0,4,0,360,1,4,1,105,1,75,1,45,1,0,15,1,9,15,16777228,0,0,0,0,0,0,0,0,0,0,Stop::model_limit},
};
constexpr U data=0x23000;
int main(int argc,char** argv)try{
    if(argc!=std::size(cases)+1)return 2;
    for(std::size_t i=0;i<std::size(cases);++i){
        const auto& c=cases[i];std::string_view mode=c.mode;
        for(U slice:{1,7,1000}){
            Fixture f(argv[i+1]);auto& p=*f.p;U total=0;Lv2Result r{};
            std::array<U,10> active{};U wave_slot=9;
            bool saw_wave=false,saw_join=false,saw_zombie=false,saw_cancel=false;
            do{
                auto old=*p.thread_pair_stats();auto ds=*p.thread_pair_reuse_stats();auto ws=*p.thread_pair_wave_stats();auto xs=*p.thread_pair_exit_stats();auto clock=p.clock_us();auto old_flags=*p.thread_pair_flag_stats();
                r=p.run(f.main,f.mem,slice);total+=r.cpu.retired;
                check(total<=4000,"bounded progress");
                auto now=*p.thread_pair_stats();auto after=*p.thread_pair_reuse_stats();auto w=*p.thread_pair_wave_stats();auto x=*p.thread_pair_exit_stats();auto flags=*p.thread_pair_flag_stats();
                if(slice==1 && after.creates>ds.creates){
                    auto s=static_cast<std::size_t>(after.last_slot);check(!active[s]&&after.last_id==0x1000007+after.creates,"actual detached fresh ID");
                    active[s]=after.last_id;check_slot(f.mem,s,true);
                }
                if(slice==1 && after.reaped>ds.reaped){
                    auto s=static_cast<std::size_t>(after.last_reaped_slot);check(active[s]==after.last_reaped_id&&now.joins==old.joins,"actual detached exit, no fake join");active[s]=0;check_slot(f.mem,s,false);
                }
                if(slice==1 && w.creates>ws.creates){
                    saw_wave=true;wave_slot=w.slot;check(w.id==0x100000c&&after.creates==4&&now.creates==old.creates+1&&!active[wave_slot]&&p.clock_us()==clock,"actual only final joinable generation after four detached");
                    check(wave_slot==(mode=="wave-after-detached"?0:9),"actual free or newly necessary physical slot");
                    check_slot(f.mem,wave_slot,true);check(f.mem.read(tls_addr(wave_slot),8)==0x1234&&f.mem.read(tls_addr(wave_slot)+8,8)==0,"actual pristine TLS");
                    check(f.mem.read(data+0x460,8)==0x100000c,"actual new returned ID");
                    for(std::size_t s=1;s<6;++s)check(f.mem.covers(Memory::worker_stack_at(s),1)&&!f.mem.covers(Memory::worker_tls_at(s),1),"five original zombies remain");
                }
                if(slice==1 && x.completed>xs.completed&&x.last_caller==0x100000c){
                    check(now.exits==old.exits+1&&x.last_value==0xaf&&!f.mem.covers(Memory::worker_tls_at(wave_slot),1),"actual joinable wrapper TLS release and full status");
                    if(w.joined==ws.joined){saw_zombie=true;check(f.mem.covers(Memory::worker_stack_at(wave_slot),1),"unjoined wave stack remains");}
                    else check(!f.mem.covers(Memory::worker_stack_at(wave_slot),1),"pending join reaps actual wave stack");
                }
                if(slice==1 && w.joined>ws.joined){
                    saw_join=true;check(w.joined==1&&now.joins==old.joins+1&&w.exit_value==0xaf&&f.mem.read(data+0x530,8)==0xaf,"actual main target join publishes real return value");
                    check_slot(f.mem,wave_slot,false);
                }
                if(slice==1 && flags.cancel_woken>old_flags.cancel_woken){
                    saw_cancel=true;check(now.last_context==10&&flags.cancel_woken-old_flags.cancel_woken==2&&p.thread_pair_flag_waiters()==0&&p.clock_us()==clock,"actual wave cancels two genuine waits, no virtual time");
                    check(f.mem.read(data+0x588,8)==4&&f.mem.read(data+0x590,8)==4&&f.mem.read(data+0x580,4)==2,"actual cancel result and count");
                }
            }while(r.cpu.reason==Stop::budget);
            const auto st=*p.thread_pair_stats();const auto zs=*p.thread_pair_zombie_stats();const auto ds=*p.thread_pair_reuse_stats();const auto w=*p.thread_pair_wave_stats();
            check(r.cpu.reason==c.stop&&total==c.total&&st.creates==c.creates&&st.joins==c.joins&&st.exits==c.exits,"actual exact result");
            check(zs.master_exits==1&&zs.orphan_joins==0&&zs.process_reaps==c.process_reaps&&p.thread_pair_orphan_zombies()==c.pending,"actual zombie counters");
            check(ds.creates==c.reuse_creates&&ds.reaped==c.reuse_reaped&&ds.retired==c.reuse_retired&&p.thread_pair_detached_live()==bool(c.reuse_live),"actual detached counts");
            check(w.creates==c.wave_creates&&w.joined==c.wave_joined&&w.retired==c.wave_retired&&p.thread_pair_wave_live()==bool(c.wave_live)&&w.slot==c.wave_slot&&w.id==c.wave_id&&w.exit_value==c.wave_value&&st.wave_tail_retired==c.tail_retired,"exact joinable generation and result");
            check(p.clock_us()==c.clock&&p.thread_pair_sleep_stats()->completed==c.sleep&&p.thread_pair_sleep_stats()->enqueued==c.enqueued&&p.thread_pair_sleep_waiters()==c.sleep_pending,"actual virtual sleeps");
            const auto fl=*p.thread_pair_flag_stats();check(p.thread_pair_flag_waiters()==c.flag_pending&&fl.enqueued==c.flag_enqueued&&fl.set_woken==c.flag_woken&&fl.cancel_woken==c.flag_cancel&&fl.timeouts==c.flag_timeouts,"actual flag stats");
            check(st.main_retired+st.worker_retired+st.nested_retired+st.sibling_retired+st.third_sibling_retired+st.fourth_sibling_retired+st.fifth_sibling_retired+st.detached_second_retired+st.detached_third_retired+st.detached_fourth_retired+st.wave_tail_retired==total,"eleven retirement counters");
            if(slice==1){check(saw_wave==bool(c.wave_creates)&&saw_join==bool(c.wave_joined)&&saw_cancel==bool(c.flag_cancel),"actual wave and cancel observations");if(mode=="wave-join-after-exit")check(saw_zombie,"actual unjoined wave stack before real join");}
            if(c.stop==Stop::guest_exit){for(std::size_t s=0;s<10;++s)check_slot(f.mem,s,false);}
            else{for(std::size_t s=1;s<6;++s)check(f.mem.covers(Memory::worker_stack_at(s),1)&&!f.mem.covers(Memory::worker_tls_at(s),1),"old five zombies preserved");if(c.wave_live)check_slot(f.mem,c.wave_slot,true);}
            if(mode=="wave-capacity")check(f.mem.read(data+0x468,8)==0,"second joinable create does not publish ID");
            if(mode=="wave-early"||mode=="wave-detached-refuse")check(f.mem.read(data+0x460,8)==0,"refused create does not publish ID");
            if(mode=="wave-normal"&&slice==1){
                Fixture t(argv[i+1]);auto& q=*t.p;
                for(U k=0;k<4000&&!(q.thread_pair_wave_stats()->creates==1&&q.thread_pair_main_waiting());++k)
                    check(q.run(t.main,t.mem,1).cpu.reason==Stop::budget,"real joinable creation and pending join");
                check(q.thread_pair_wave_live()&&t.main.gpr[3]==0x100000c&&t.main.gpr[4]==data+0x530,"actual main saved join");
                const U dirty=t.mem.read(data+0x530,8),other=t.mem.read(data+0x538,8);
                t.main.gpr[4]=data+0x538;auto fail=q.run(t.main,t.mem,4000);
                check(fail.cpu.reason==Stop::model_limit&&q.thread_pair_wave_stats()->joined==0&&q.thread_pair_wave_live(),"bad saved main join refuses before wave exit");
                check(t.mem.covers(Memory::worker_stack_at(9),1)&&t.mem.covers(Memory::worker_tls_at(9),1)&&t.mem.read(data+0x530,8)==dirty&&t.mem.read(data+0x538,8)==other,"no partial join or TLS release");
            }
        }
    }
    std::cout<<"lv2 joinable wave checks="<<checks<<" PASS\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
