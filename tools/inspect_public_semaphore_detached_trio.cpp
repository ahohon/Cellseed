// Actual pinned homebrew execution through the detached semaphore trio profile.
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
    if(!p.enable_thread_semaphore_detached_trio() || !p.imports().bind(data,mem,true).empty() || !mem.map_main_stack())throw std::runtime_error("profile");
    cpu.pc=elf.entry;cpu.gpr[1]=Memory::initial_sp;cpu.gpr[2]=elf.toc;cpu.gpr[7]=CellTls::thread;
    cpu.gpr[8]=elf.tls->va;cpu.gpr[9]=elf.tls->filesz;cpu.gpr[10]=elf.tls->memsz;cpu.gpr[11]=elf.environment;cpu.gpr[12]=0x100000;
    const std::array<std::string_view,1> args{filename};if(!install_entry_arguments(cpu,mem,args,{}))throw std::runtime_error("argv");




    Lv2Result r{};std::uint64_t total=0;std::size_t joined=0;unsigned saw_detached=0,saw_wait=0;
    do{
        auto op=*p.thread_pair_stats();auto old=*p.thread_pair_reuse_stats();auto sem=*p.semaphore_stats();auto clock=p.clock_us();
        const auto first_before=p.semaphore_wait_probe(1),second_before=p.semaphore_wait_probe(7);
        r=p.run(cpu,mem,1);total+=r.cpu.retired;
        auto pair=*p.thread_pair_stats();auto ds=*p.thread_pair_reuse_stats();auto now=*p.semaphore_stats();
        if(pair.joins>op.joins){
            if(pair.joins!=joined+1||mem.covers(Memory::worker_stack_at(0),1)||mem.covers(Memory::worker_tls_at(0),1))throw std::runtime_error("real join reaping differs");
            ++joined;
        }
        if(ds.creates>old.creates){
            const auto next=++saw_detached;const auto slot=next==1?0u:next==2?6u:7u;
            if(joined!=2||ds.last_id!=0x100000d+next||ds.last_slot!=slot||!mem.covers(Memory::worker_stack_at(slot),1)||!mem.covers(Memory::worker_tls_at(slot),1)||pair.creates!=op.creates+1||p.clock_us()!=clock)
                throw std::runtime_error("actual fresh detached slot reuse differs");
            if(next==2 && (saw_wait!=1||!p.thread_pair_worker_waiting()||p.semaphore_waiters()!=1||!mem.covers(Memory::worker_stack_at(0),1)||!mem.covers(Memory::worker_tls_at(0),1)))
                throw std::runtime_error("first genuine wait or mapping lost at second creation");
            if(next==3 && (saw_wait!=2||p.semaphore_waiters()!=2||p.semaphore_wait_probe(1)!=first_before||p.semaphore_wait_probe(7)!=second_before||
                !mem.covers(Memory::worker_stack_at(0),1)||!mem.covers(Memory::worker_tls_at(0),1)||!mem.covers(Memory::worker_stack_at(6),1)||!mem.covers(Memory::worker_tls_at(6),1)))
                throw std::runtime_error("both genuine waits or mappings not preserved at third creation");
        }
        if(ds.creates&&now.enqueued>sem.enqueued){
            const auto next=++saw_wait;
            if(saw_detached<next||pair.last_context!=(next==1?1u:next==2?7u:8u)||p.semaphore_waiters()!=next||p.semaphores()[0].value||p.clock_us()!=clock)
                throw std::runtime_error("actual detached semaphore registration differs");
            const auto probe=p.semaphore_wait_probe(pair.last_context);
            if(!probe||probe->thread_id!=0x100000d+next||probe->semaphore_id!=p.semaphores()[0].id||
               probe->timeout!=(next==3?900000000ull:0ull)||probe->deadline!=(next==3?std::optional<std::uint64_t>{clock+900000000ull}:std::nullopt))
                throw std::runtime_error("actual saved wait timeout differs");
        }
        if(total>5000000)throw std::runtime_error("budget");
    }while(r.cpu.reason==Stop::budget);
    auto st=*p.thread_pair_stats();auto se=*p.semaphore_stats();auto ds=*p.thread_pair_reuse_stats();auto sq=*p.sequential_join_stats();
    if(joined!=2||saw_detached!=3||saw_wait!=3||r.cpu.reason!=Stop::model_limit||r.cpu.pc!=0x1ff0028||r.cpu.detail!=0x24a1ea07||total!=178641||
       st.main_retired!=178412||st.worker_retired!=149||st.detached_second_retired!=40||st.detached_third_retired!=40||st.creates!=5||st.joins!=2||st.exits!=2||st.blocked_joins!=2||st.identities!=169||se.creates!=2||se.destroys!=1||se.gets!=3||se.acquired!=2||se.try_busy!=1||se.posts||se.enqueued!=4||se.woken||se.timeouts!=1||p.semaphore_waiters()!=3||p.semaphores().size()!=1||p.semaphores()[0].value||p.semaphores()[0].maximum!=2||p.clock_us()!=1||
       sq.creates!=1||sq.joined!=1||sq.retired!=53||sq.id!=0x100000d||sq.exit_value||p.sequential_join_live()||p.thread_pair_exit_stats()->completed!=2||
       ds.creates!=3||ds.reaped||ds.retired!=120||ds.last_id!=0x1000010||ds.last_slot!=7||p.thread_pair_detached_count()!=3||!mem.covers(Memory::worker_stack_at(7),1)||!mem.covers(Memory::worker_tls_at(7),1)||!p.thread_pair_detached_second_live()||!mem.covers(Memory::worker_stack_at(6),1)||!mem.covers(Memory::worker_tls_at(6),1)||!mem.covers(Memory::worker_stack_at(0),1)||!mem.covers(Memory::worker_tls_at(0),1))
        throw std::runtime_error("actual terminal state differs");
    const auto* accepted=p.last_pair_accepted_create();const auto* requested=p.last_pair_create_probe();
    if(!accepted||!requested||accepted->caller!=1||requested->caller!=1||accepted->priority!=1500||requested->priority!=1500||accepted->stack_bytes!=4096||requested->stack_bytes!=4096||accepted->flags||requested->flags!=1||accepted->argument!=900000000ull||requested->argument!=1||accepted->descriptor!=0x20090||requested->descriptor!=0x20078||requested->id_out!=0xd0100d70||requested->name!=0x1b890)
        throw std::runtime_error("actual next detached request differs");
    std::cout<<"stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<std::setw(8)<<std::setfill('0')<<r.cpu.opcode<<std::dec<<" retired="<<total<<'\n';
    std::cout<<"actual first/second/third detached IDs0x100000e/0x100000f/0x1000010, 40 retired each, two indefinite waits and one real 900000000us wait deadline900000001, clock1us unchanged; next joinable descriptor 0x"<<std::hex<<requested->descriptor<<" id_out=0x"<<requested->id_out<<" name=0x"<<requested->name<<std::dec<<" argument="<<requested->argument<<'\n';
    constexpr char hex[]="0123456789abcdef";std::cout<<"tty_hex=";
    for(auto byte:p.tty()){if(byte.channel!=0)throw std::runtime_error("TTY channel");std::cout<<hex[byte.value>>4]<<hex[byte.value&15];}
    std::cout<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
