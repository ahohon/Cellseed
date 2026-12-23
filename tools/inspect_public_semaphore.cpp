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
    constexpr std::string_view filename="sys_semaphore.ppu.elf";
    std::ifstream in("sys_semaphore.ppu.elf",std::ios::binary|std::ios::ate);
    if(!in || in.tellg()!=91384)throw std::runtime_error("unexpected ELF size");
    std::vector<std::uint8_t> data(91384);in.seekg(0);
    if(!in.read(reinterpret_cast<char*>(data.data()),static_cast<std::streamsize>(data.size())))throw std::runtime_error("read");
    Memory mem(32u<<20);auto elf=load_elf(data,mem,{.cell_thread=true});
    if(!elf || !elf.tls)throw std::runtime_error("load");
    Ppu cpu{};Lv2Process p(elf.tls);
    if(!p.enable_thread_semaphores() || !p.imports().bind(data,mem,true).empty() || !mem.map_main_stack())throw std::runtime_error("profile");
    cpu.pc=elf.entry;cpu.gpr[1]=Memory::initial_sp;cpu.gpr[2]=elf.toc;cpu.gpr[7]=CellTls::thread;
    cpu.gpr[8]=elf.tls->va;cpu.gpr[9]=elf.tls->filesz;cpu.gpr[10]=elf.tls->memsz;cpu.gpr[11]=elf.environment;cpu.gpr[12]=0x100000;
    const std::array<std::string_view,1> args{filename};if(!install_entry_arguments(cpu,mem,args,{}))throw std::runtime_error("argv");


    Lv2Result r{};std::uint64_t total=0;bool saw_wait=false,saw_timeout=false,saw_acquire=false,saw_join=false;
    do{
        auto old=*p.semaphore_stats();auto oldpair=*p.thread_pair_stats();auto clock=p.clock_us();
        r=p.run(cpu,mem,1);total+=r.cpu.retired;
        auto now=*p.semaphore_stats();auto pair=*p.thread_pair_stats();
        if(now.enqueued>old.enqueued){
            if(now.enqueued!=1||p.semaphore_waiters()!=1||!p.thread_pair_main_waiting()||p.clock_us()!=clock||p.semaphores()[0].value)throw std::runtime_error("real main wait registration differs");
            saw_wait=true;
        }
        if(now.timeouts>old.timeouts){
            if(!saw_wait||now.timeouts!=1||p.semaphore_waiters()||p.clock_us()!=1||p.semaphores()[0].value)throw std::runtime_error("actual timeout differs");
            saw_timeout=true;
        }
        if(now.acquired>old.acquired){
            if(now.acquired!=1||pair.last_context!=1||p.semaphores().size()!=1||p.semaphores()[0].value!=1||p.clock_us()!=clock)throw std::runtime_error("actual worker acquisition differs");
            saw_acquire=true;
        }
        if(pair.joins>oldpair.joins){
            if(!saw_acquire||pair.joins!=1||p.thread_pair_main_waiting()||mem.covers(Memory::worker_stack_at(0),1)||mem.covers(Memory::worker_tls_at(0),1))throw std::runtime_error("actual worker join differs");
            saw_join=true;
        }
        if(total>5000000)throw std::runtime_error("budget");
    }while(r.cpu.reason==Stop::budget);
    auto st=*p.thread_pair_stats();auto se=*p.semaphore_stats();
    if(!saw_wait||!saw_timeout||!saw_acquire||!saw_join||r.cpu.reason!=Stop::model_limit||r.cpu.pc!=0x1ff0028||r.cpu.detail!=0x24a1ea07||total!=172218||
       st.main_retired!=172162||st.worker_retired!=56||st.creates!=1||st.joins!=1||st.exits!=1||st.blocked_joins!=1||st.identities!=159||se.creates!=2||se.destroys!=1||se.gets!=2||se.acquired!=1||se.try_busy!=1||se.posts||se.enqueued!=1||se.woken||se.timeouts!=1||p.semaphore_waiters()||p.semaphores().size()!=1||p.semaphores()[0].value!=1||p.semaphores()[0].maximum!=2||p.clock_us()!=1)
        throw std::runtime_error("actual terminal state differs");
    const auto* accepted=p.last_pair_accepted_create();const auto* requested=p.last_pair_create_probe();
    if(!accepted||!requested||accepted->caller!=1||requested->caller!=1||accepted->priority!=1500||requested->priority!=1500||accepted->stack_bytes!=4096||requested->stack_bytes!=4096||accepted->flags!=1||requested->flags!=1||accepted->argument||requested->argument||accepted->descriptor==requested->descriptor)
        throw std::runtime_error("actual second distinct joinable request differs");
    std::cout<<"stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<std::setw(8)<<std::setfill('0')<<r.cpu.opcode<<std::dec<<" retired="<<total<<'\n';
    std::cout<<"actual semaphore error validation, one main timeout at virtual microsecond 1, worker acquisition 2->1, wrapper exit and join, next distinct joinable refused; descriptors 0x"<<std::hex<<accepted->descriptor<<" -> 0x"<<requested->descriptor<<std::dec<<'\n';
    constexpr char hex[]="0123456789abcdef";std::cout<<"tty_hex=";
    for(auto byte:p.tty()){if(byte.channel!=0)throw std::runtime_error("TTY channel");std::cout<<hex[byte.value>>4]<<hex[byte.value&15];}
    std::cout<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
