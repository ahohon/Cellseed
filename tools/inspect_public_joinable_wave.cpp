// Actual pinned homebrew execution through the production fifth-sibling sync profile.
// No injected guest registers beyond common loader/ABI startup.
#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
using namespace cellseed;
int main(int argc,char**)try{
    if(argc!=1)throw std::runtime_error("expected pinned ELF in working directory");
    constexpr std::string_view filename="sys_event_flag.ppu.elf";
    std::ifstream in("sys_event_flag.ppu.elf",std::ios::binary|std::ios::ate);
    if(!in || in.tellg()!=93304)throw std::runtime_error("unexpected ELF size");
    std::vector<std::uint8_t> data(93304);in.seekg(0);
    if(!in.read(reinterpret_cast<char*>(data.data()),static_cast<std::streamsize>(data.size())))throw std::runtime_error("read");
    Memory mem(32u<<20);auto elf=load_elf(data,mem,{.cell_thread=true});
    if(!elf || !elf.tls)throw std::runtime_error("load");
    Ppu cpu{};Lv2Process p(elf.tls);
    if(!p.enable_thread_joinable_wave() || !p.imports().bind(data,mem,true).empty() || !mem.map_main_stack())throw std::runtime_error("profile");
    cpu.pc=elf.entry;cpu.gpr[1]=Memory::initial_sp;cpu.gpr[2]=elf.toc;cpu.gpr[7]=CellTls::thread;
    cpu.gpr[8]=elf.tls->va;cpu.gpr[9]=elf.tls->filesz;cpu.gpr[10]=elf.tls->memsz;cpu.gpr[11]=elf.environment;cpu.gpr[12]=0x100000;
    const std::array<std::string_view,1> args{filename};if(!install_entry_arguments(cpu,mem,args,{}))throw std::runtime_error("argv");
    Lv2Result r{};std::uint64_t total=0;std::size_t completed=0;bool saw_third_wait=false,saw_fourth_wait=false,saw_mutex_wait=false,saw_cancel=false;
    do{
        const auto before=p.thread_pair_flag_stats()->enqueued;const auto before_cancel=p.thread_pair_flag_stats()->cancel_woken;const auto before_mutex=p.thread_pair_mutex_stats()->enqueued;
        r=p.run(cpu,mem,1);total+=r.cpu.retired;
        if(p.thread_pair_reuse_stats()->creates>=3 && p.thread_pair_flag_stats()->enqueued>before){
            if(p.thread_pair_stats()->last_context==8 && p.thread_pair_flag_waiters()==1)saw_third_wait=true;
            else if(p.thread_pair_stats()->last_context==9 && p.thread_pair_flag_waiters()==2)saw_fourth_wait=true;
            else throw std::runtime_error("actual guest wait order differs");
        }
        if(p.thread_pair_flag_stats()->cancel_woken>before_cancel){
            if(p.thread_pair_stats()->last_context!=10 || p.thread_pair_flag_stats()->cancel_woken-before_cancel!=2 || p.thread_pair_flag_waiters())throw std::runtime_error("actual cancel publication differs");
            saw_cancel=true;
        }
        if(p.thread_pair_reuse_stats()->creates>=3 && p.thread_pair_mutex_stats()->enqueued>before_mutex){
            if(p.thread_pair_stats()->last_context!=7 || p.thread_pair_mutex_waiters()!=1)throw std::runtime_error("actual mutex waiter differs");
            saw_mutex_wait=true;
        }
        const auto* xs=p.thread_pair_exit_stats();
        if(xs && xs->completed>completed){
            const bool master=completed==5;const auto slot=master?0:completed+1;
            if(xs->completed!=completed+1 || xs->last_caller!=(master?0x1000002:0x1000003+completed) || xs->last_value ||
               xs->last_tp!=Memory::worker_tp_at(slot) || mem.covers(Memory::worker_tls_at(slot),1) ||
               mem.covers(Memory::worker_stack_at(slot),1)==master)throw std::runtime_error("actual wrapper transaction differs");
            ++completed;
        }
        if(total>5000000)throw std::runtime_error("bounded execution");
    }while(r.cpu.reason==Stop::budget);
    r.cpu.retired=total;
    if(completed!=6 || !saw_third_wait || !saw_fourth_wait || !saw_mutex_wait || !saw_cancel)throw std::runtime_error("missing actual individual wrapper exits");
    const auto st=*p.thread_pair_stats();const auto lock=*p.thread_pair_mutex_stats();const auto flags=*p.thread_pair_flag_stats();
    if(r.cpu.reason!=Stop::model_limit || r.cpu.pc!=0x1ff0008 || r.cpu.detail!=0x1573dc3f || r.cpu.opcode!=0x44000002 ||
       r.cpu.retired!=242804 || st.main_retired!=213505 || st.worker_retired!=27804 || st.nested_retired!=214 ||
       st.sibling_retired!=214 || st.third_sibling_retired!=214 || st.fourth_sibling_retired!=214 || st.fifth_sibling_retired!=214 || st.detached_second_retired!=116 || st.detached_third_retired!=123 || st.detached_fourth_retired!=122 || st.wave_tail_retired!=64 ||
       st.last_context!=8 || st.creates!=11 || st.joins!=1 || st.blocked_joins!=2 || st.exits!=6 || st.identities!=248 ||
       !p.thread_pair_worker_live() || !p.thread_pair_nested_live() || !p.thread_pair_sibling_live() ||
       !p.thread_pair_third_sibling_live() || !p.thread_pair_fourth_sibling_live() || !p.thread_pair_fifth_sibling_live() ||
       p.thread_pair_worker_waiting() || !p.thread_pair_main_waiting() || lock.creates!=10 || lock.locks!=50 || lock.unlocks!=49 ||
       p.thread_pair_mutex_waiters()!=1 || p.thread_pair_flag_waiters()!=0 || flags.enqueued!=17 || flags.set_woken!=14 ||
       flags.cancel_woken!=2 || flags.timeouts!=1 || p.event_flags().size()!=2 || p.clock_us()!=6000001 || p.import_calls()!=380)
        throw std::runtime_error("unexpected original stop/state after wrapper");
    if(!mem.covers(Memory::worker_stack_begin,1) || !mem.covers(Memory::worker_tls_base,1) || !mem.covers(Memory::worker_stack_at(1),1) || mem.covers(Memory::worker_tls_at(1),1) || !mem.covers(Memory::worker_stack_at(2),1) || mem.covers(Memory::worker_tls_at(2),1) || !mem.covers(Memory::worker_stack_at(3),1) || mem.covers(Memory::worker_tls_at(3),1) || !mem.covers(Memory::worker_stack_at(4),1) || mem.covers(Memory::worker_tls_at(4),1) || !mem.covers(Memory::worker_stack_at(5),1) || mem.covers(Memory::worker_tls_at(5),1))
        throw std::runtime_error("worker maps absent");
    std::cout<<"stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"
             <<std::setw(8)<<std::setfill('0')<<r.cpu.opcode<<std::dec<<" retired="<<r.cpu.retired<<'\n';
    std::cout<<"pair main="<<st.main_retired<<" worker="<<st.worker_retired<<" creates="<<st.creates
             <<" blocked_joins="<<st.blocked_joins<<" joins="<<st.joins<<" exits="<<st.exits<<" live_worker=1 nested="<<st.nested_retired<<" nested_live=1 sibling="<<st.sibling_retired<<" sibling_live=1 third="<<st.third_sibling_retired<<" third_live=1 fourth="<<st.fourth_sibling_retired<<" fourth_live=1 fifth="<<st.fifth_sibling_retired<<" fifth_live=1 last_context="<<st.last_context<<'\n';
    const auto* accepted=p.last_pair_accepted_create();const auto* requested=p.last_pair_create_probe();
    if(!accepted || !requested || accepted->caller!=1 || requested->caller!=1 ||
       accepted->argument!=0 || requested->argument!=0 || accepted->priority!=1500 || requested->priority!=1500 ||
       accepted->stack_bytes!=4096 || requested->stack_bytes!=4096 || accepted->flags!=1 || requested->flags!=1 ||
       accepted->id_out!=0xd0100d60 || accepted->descriptor!=0x20078 || accepted->name!=0x1c020 ||
       requested->id_out!=0xd0100d60 || requested->descriptor!=0x20078 || requested->name!=0x1c020)
        throw std::runtime_error("unexpected actual sibling request args");
    const auto print_req=[](std::string_view label,const PpuCreateProbe& a){
        std::cout<<label<<" caller=0x"<<std::hex<<a.caller<<" id_out=0x"<<a.id_out<<" descriptor=0x"<<a.descriptor
                 <<" arg=0x"<<a.argument<<" name=0x"<<a.name<<std::dec<<" priority="<<a.priority
                 <<" stack="<<a.stack_bytes<<" flags="<<a.flags<<'\n';
    };
    print_req("accepted_create",*accepted);print_req("last_create",*requested);
    const auto* sleep=p.thread_pair_sleep_stats();
    if(!sleep || sleep->enqueued!=7 || sleep->completed!=6 || sleep->immediate || p.thread_pair_sleep_waiters()!=1 ||
       sleep->last_caller!=0x100000c || sleep->last_seconds!=1 || sleep->last_deadline!=7000001)
        throw std::runtime_error("actual sleep registration differs");
    std::cout<<"sleep caller=0x"<<std::hex<<sleep->last_caller<<std::dec
             <<" seconds="<<sleep->last_seconds<<" deadline_us="<<sleep->last_deadline
             <<" pending="<<p.thread_pair_sleep_waiters()<<" completed="<<sleep->completed
             <<" virtual_us="<<p.clock_us()<<'\n';
    std::cout<<"flag_waiters="<<p.thread_pair_flag_waiters()<<" enqueued="<<flags.enqueued<<" set_woken="<<flags.set_woken<<" cancel_woken="<<flags.cancel_woken<<'\n';
    const auto* xs=p.thread_pair_exit_stats();
    if(!xs || xs->attempts!=6 || xs->completed!=6 || xs->last_caller!=0x1000002 || xs->last_value || xs->last_tp!=Memory::worker_tp_at(0))throw std::runtime_error("wrapper exit probe differs");
    std::cout<<"wrapper attempts="<<xs->attempts<<" completed="<<xs->completed<<" caller=0x"<<std::hex<<xs->last_caller<<" value=0x"<<xs->last_value<<" tls_tp=0x"<<xs->last_tp<<std::dec<<'\n';
    const auto* z=p.thread_pair_zombie_stats();
    if(!z || z->master_exits!=1 || z->orphan_joins || z->process_reaps || p.thread_pair_orphan_zombies()!=5)throw std::runtime_error("actual zombie lifetime differs");
    std::cout<<"zombies master_exits="<<z->master_exits<<" pending="<<p.thread_pair_orphan_zombies()<<" orphan_joins="<<z->orphan_joins<<" process_reaps="<<z->process_reaps<<'\n';
    const auto* reuse=p.thread_pair_reuse_stats();
    if(!reuse || reuse->creates!=4 || reuse->reaped || reuse->retired!=686 || reuse->last_id!=0x100000b || reuse->last_reaped_id || !p.thread_pair_detached_live() || mem.read(0xd0100d60,8)!=0x100000c || reuse->last_slot!=8 || p.thread_pair_detached_count()!=4 || !p.thread_pair_detached_fourth_live() || !mem.covers(Memory::worker_stack_at(8),1) || !mem.covers(Memory::worker_tls_at(8),1) || !p.thread_pair_detached_third_live() || !mem.covers(Memory::worker_stack_at(7),1) || !mem.covers(Memory::worker_tls_at(7),1) || !p.thread_pair_detached_second_live() || !mem.covers(Memory::worker_stack_at(6),1) || !mem.covers(Memory::worker_tls_at(6),1))throw std::runtime_error("actual detached reuse differs");
    std::cout<<"detached creates="<<reuse->creates<<" reaped="<<reuse->reaped<<" retired="<<reuse->retired<<" live="<<p.thread_pair_detached_live()<<" last_id=0x"<<std::hex<<reuse->last_id<<" last_reaped_id=0x"<<reuse->last_reaped_id<<std::dec<<'\n';
    std::cout<<"detached_pair active="<<p.thread_pair_detached_count()<<" second_live="<<p.thread_pair_detached_second_live()<<" second_retired="<<st.detached_second_retired<<" last_slot="<<reuse->last_slot<<" last_reaped_slot="<<reuse->last_reaped_slot<<'\n';
    std::cout<<"detached_trio active="<<p.thread_pair_detached_count()<<" third_live="<<p.thread_pair_detached_third_live()<<" third_retired="<<st.detached_third_retired<<'\n';
    std::size_t held=0;
    for(const auto& m:p.lwmutex_queues()){auto owner=mem.read(m.control,4);if(owner!=UINT32_MAX){
        if(owner!=0x1000008 || m.control!=0x20920 || mem.read(m.control+4,4)!=1)throw std::runtime_error("actual held mutex identity differs");
        ++held;std::cout<<"actual_mutex_owner=0x"<<std::hex<<owner<<" control=0x"<<m.control<<std::dec<<'\n';}}
    if(held!=1)throw std::runtime_error("actual held mutex count differs");
    std::cout<<"detached_quartet active="<<p.thread_pair_detached_count()<<" fourth_live="<<p.thread_pair_detached_fourth_live()<<" fourth_retired="<<st.detached_fourth_retired<<'\n';
    std::cout<<"actual_mutex_waiter=0x1000009 waiters="<<p.thread_pair_mutex_waiters()<<'\n';
    const auto* wave=p.thread_pair_wave_stats();
    if(!wave || wave->creates!=1 || wave->joined || wave->retired!=64 || wave->id!=0x100000c || wave->slot!=9 || !p.thread_pair_wave_live() || !mem.covers(Memory::worker_stack_at(9),1) || !mem.covers(Memory::worker_tls_at(9),1) || cpu.gpr[3]!=0x100000c || cpu.gpr[4]!=0xd0100d58)throw std::runtime_error("actual joinable worker or pending join differs");
    std::cout<<"joinable_wave creates="<<wave->creates<<" joined="<<wave->joined<<" retired="<<wave->retired<<" live="<<p.thread_pair_wave_live()<<" id=0x"<<std::hex<<wave->id<<" exit_value=0x"<<wave->exit_value<<std::dec<<" slot="<<wave->slot<<" tail_retired="<<st.wave_tail_retired<<'\n';
    std::cout<<"pending_join id=0x"<<std::hex<<cpu.gpr[3]<<" output=0x"<<cpu.gpr[4]<<std::dec<<'\n';
    constexpr char hex[]="0123456789abcdef";std::cout<<"tty_hex=";
    for(auto byte:p.tty()){
        if(byte.channel!=0)throw std::runtime_error("unexpected TTY channel");
        std::cout<<hex[byte.value>>4]<<hex[byte.value&15];
    }
    std::cout<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
