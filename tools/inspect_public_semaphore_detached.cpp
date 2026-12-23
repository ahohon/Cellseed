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
    if(!p.enable_thread_semaphore_detached() || !p.imports().bind(data,mem,true).empty() || !mem.map_main_stack())throw std::runtime_error("profile");
    cpu.pc=elf.entry;cpu.gpr[1]=Memory::initial_sp;cpu.gpr[2]=elf.toc;cpu.gpr[7]=CellTls::thread;
    cpu.gpr[8]=elf.tls->va;cpu.gpr[9]=elf.tls->filesz;cpu.gpr[10]=elf.tls->memsz;cpu.gpr[11]=elf.environment;cpu.gpr[12]=0x100000;
    const std::array<std::string_view,1> args{filename};if(!install_entry_arguments(cpu,mem,args,{}))throw std::runtime_error("argv");




    Lv2Result r{};std::uint64_t total=0;std::size_t joined=0;bool saw_detached=false,saw_wait=false;
    do{
        auto op=*p.thread_pair_stats();auto old=*p.thread_pair_reuse_stats();auto sem=*p.semaphore_stats();auto clock=p.clock_us();
        r=p.run(cpu,mem,1);total+=r.cpu.retired;
        auto pair=*p.thread_pair_stats();auto ds=*p.thread_pair_reuse_stats();auto now=*p.semaphore_stats();
        if(pair.joins>op.joins){
            if(pair.joins!=joined+1||mem.covers(Memory::worker_stack_at(0),1)||mem.covers(Memory::worker_tls_at(0),1))throw std::runtime_error("real join reaping differs");
            ++joined;
        }
        if(ds.creates>old.creates){
            if(joined!=2||ds.last_id!=0x100000e||ds.last_slot||!mem.covers(Memory::worker_stack_at(0),1)||!mem.covers(Memory::worker_tls_at(0),1)||pair.creates!=op.creates+1||p.clock_us()!=clock)
                throw std::runtime_error("actual fresh detached slot reuse differs");
            saw_detached=true;
        }
        if(ds.creates&&now.enqueued>sem.enqueued){
            if(!saw_detached||pair.last_context!=1||p.semaphore_waiters()!=1||p.semaphores()[0].value||p.clock_us()!=clock)
                throw std::runtime_error("actual detached semaphore registration differs");
            saw_wait=true;
        }
        if(total>5000000)throw std::runtime_error("budget");
    }while(r.cpu.reason==Stop::budget);
    auto st=*p.thread_pair_stats();auto se=*p.semaphore_stats();auto ds=*p.thread_pair_reuse_stats();auto sq=*p.sequential_join_stats();
    if(joined!=2||!saw_detached||!saw_wait||r.cpu.reason!=Stop::model_limit||r.cpu.pc!=0x1ff0028||r.cpu.detail!=0x24a1ea07||total!=178454||
       st.main_retired!=178305||st.worker_retired!=149||st.creates!=3||st.joins!=2||st.exits!=2||st.blocked_joins!=2||st.identities!=169||se.creates!=2||se.destroys!=1||se.gets!=3||se.acquired!=2||se.try_busy!=1||se.posts||se.enqueued!=2||se.woken||se.timeouts!=1||p.semaphore_waiters()!=1||p.semaphores().size()!=1||p.semaphores()[0].value||p.semaphores()[0].maximum!=2||p.clock_us()!=1||
       sq.creates!=1||sq.joined!=1||sq.retired!=53||sq.id!=0x100000d||sq.exit_value||p.sequential_join_live()||p.thread_pair_exit_stats()->completed!=2||
       ds.creates!=1||ds.reaped||ds.retired!=40||ds.last_id!=0x100000e||ds.last_slot||!p.thread_pair_detached_live()||!mem.covers(Memory::worker_stack_at(0),1)||!mem.covers(Memory::worker_tls_at(0),1))
        throw std::runtime_error("actual terminal state differs");
    const auto* accepted=p.last_pair_accepted_create();const auto* requested=p.last_pair_create_probe();
    if(!accepted||!requested||accepted->caller!=1||requested->caller!=1||accepted->priority!=1500||requested->priority!=1500||accepted->stack_bytes!=4096||requested->stack_bytes!=4096||accepted->flags||requested->flags||accepted->argument||requested->argument||accepted->descriptor!=0x20090||requested->descriptor!=0x20090)
        throw std::runtime_error("actual next detached request differs");
    std::cout<<"stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<std::setw(8)<<std::setfill('0')<<r.cpu.opcode<<std::dec<<" retired="<<total<<'\n';
    std::cout<<"actual first detached ID0x100000e, 40 retired, one real semaphore wait pending, no virtual time advance; second detached descriptor 0x"<<std::hex<<requested->descriptor<<" id_out=0x"<<requested->id_out<<" name=0x"<<requested->name<<std::dec<<'\n';
    constexpr char hex[]="0123456789abcdef";std::cout<<"tty_hex=";
    for(auto byte:p.tty()){if(byte.channel!=0)throw std::runtime_error("TTY channel");std::cout<<hex[byte.value>>4]<<hex[byte.value&15];}
    std::cout<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
