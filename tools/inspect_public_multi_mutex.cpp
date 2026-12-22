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
    if(!p.enable_thread_multi_mutex() || !p.imports().bind(data,mem,true).empty() || !mem.map_main_stack())throw std::runtime_error("profile");
    cpu.pc=elf.entry;cpu.gpr[1]=Memory::initial_sp;cpu.gpr[2]=elf.toc;cpu.gpr[7]=CellTls::thread;
    cpu.gpr[8]=elf.tls->va;cpu.gpr[9]=elf.tls->filesz;cpu.gpr[10]=elf.tls->memsz;cpu.gpr[11]=elf.environment;cpu.gpr[12]=0x100000;
    const std::array<std::string_view,1> args{filename};if(!install_entry_arguments(cpu,mem,args,{}))throw std::runtime_error("argv");

    Lv2Result r{};std::uint64_t total=0;std::size_t enqueued=0,reaped=0,transfers=0,exits=0;
    do{
        auto before=*p.thread_pair_mutex_stats();auto old=p.thread_pair_mutex_waiters();
        auto owner=mem.read(0x20920,4);auto clock=p.clock_us();auto ds=*p.thread_pair_reuse_stats();auto xs=*p.thread_pair_exit_stats();
        r=p.run(cpu,mem,1);total+=r.cpu.retired;
        auto now=*p.thread_pair_mutex_stats();auto multi=*p.thread_pair_multi_mutex_stats();auto after=*p.thread_pair_reuse_stats();
        if(now.enqueued>before.enqueued){
            if(now.enqueued!=before.enqueued+1 || p.thread_pair_stats()->last_context!=7+enqueued || p.thread_pair_mutex_waiters()!=old+1 || mem.read(0x20920+4,4)!=old+1 || owner!=0x1000008 || mem.read(0x20920,4)!=owner)
                throw std::runtime_error("actual queue insertion differs");
            ++enqueued;
        }
        if(now.transfers>before.transfers){
            if(now.transfers!=before.transfers+1 || multi.last_owner!=owner || multi.last_woken!=0x1000009+transfers || mem.read(0x20920,4)!=multi.last_woken || mem.read(0x20920+4,4)!=old-1 || multi.last_remaining!=old-1 || p.clock_us()!=clock)
                throw std::runtime_error("actual ownership transfer differs");
            ++transfers;
        }
        if(after.reaped>ds.reaped){
            auto slot=static_cast<std::size_t>(after.last_reaped_slot);
            if(after.reaped!=ds.reaped+1 || mem.covers(Memory::worker_stack_at(slot),1) || mem.covers(Memory::worker_tls_at(slot),1))
                throw std::runtime_error("actual detached cleanup differs");
            ++reaped;
        }
        if(p.thread_pair_exit_stats()->completed>xs.completed)++exits;
        if(total>5000000)throw std::runtime_error("budget");
    }while(r.cpu.reason==Stop::budget);
    auto st=*p.thread_pair_stats();auto m=*p.thread_pair_mutex_stats();auto multi=*p.thread_pair_multi_mutex_stats();auto f=*p.thread_pair_flag_stats();auto w=*p.thread_pair_wave_stats();
    if(r.cpu.reason!=Stop::unhandled_syscall || r.syscall!=988 || r.cpu.pc!=0x11af8 || total!=251991 || st.main_retired!=213617 || st.worker_retired!=28471 || st.creates!=11 || st.joins!=2 || st.exits!=11 || st.blocked_joins!=2 || st.identities!=264 ||
       enqueued!=3 || transfers!=3 || reaped!=4 || exits!=11 || multi.peak_waiters!=3 || multi.partial_transfers!=2 || m.creates!=10 || m.locks!=54 || m.unlocks!=54 || m.timeouts || p.thread_pair_mutex_waiters() ||
       f.enqueued!=17 || f.set_woken!=14 || f.cancel_woken!=2 || f.timeouts!=1 || p.thread_pair_flag_waiters() || !p.event_flags().empty() || p.clock_us()!=7000001 || p.thread_pair_sleep_waiters() || p.thread_pair_sleep_stats()->completed!=7 || p.import_calls()!=408 ||
       w.joined!=1 || w.retired!=5483 || w.exit_value || p.thread_pair_wave_live() || p.thread_pair_detached_live() || p.thread_pair_orphan_zombies()!=5 || p.thread_pair_zombie_stats()->process_reaps || p.thread_pair_main_waiting())
        throw std::runtime_error("actual terminal state differs");
    for(std::size_t s=0;s<10;++s){
        if(mem.covers(Memory::worker_stack_at(s),1)!=(s>=1&&s<=5) || mem.covers(Memory::worker_tls_at(s),1))throw std::runtime_error("actual zombie/reaped maps differ");
    }
    for(const auto& q:p.lwmutex_queues())if(mem.read(q.control,4)!=UINT32_MAX || mem.read(q.control+4,4))throw std::runtime_error("unreleased mutex");
    std::cout<<"stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<std::setw(8)<<std::setfill('0')<<r.cpu.opcode<<std::dec<<" retired="<<total<<'\n';
    std::cout<<"actual three mutex waiters and transfers, two partial transfers; four detached reaps, eleven wrapper exits, two joins; five zombies retained, no process exit; raw syscall "<<r.syscall<<'\n';
    constexpr char hex[]="0123456789abcdef";std::cout<<"tty_hex=";
    for(auto byte:p.tty()){if(byte.channel!=0)throw std::runtime_error("TTY channel");std::cout<<hex[byte.value>>4]<<hex[byte.value&15];}
    std::cout<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
