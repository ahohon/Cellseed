// Actual pinned homebrew execution through the bounded actual first joinable poster profile.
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
    if(!p.enable_thread_semaphore_poster_joinable() || !p.imports().bind(data,mem,true).empty() || !mem.map_main_stack())throw std::runtime_error("profile");
    cpu.pc=elf.entry;cpu.gpr[1]=Memory::initial_sp;cpu.gpr[2]=elf.toc;cpu.gpr[7]=CellTls::thread;
    cpu.gpr[8]=elf.tls->va;cpu.gpr[9]=elf.tls->filesz;cpu.gpr[10]=elf.tls->memsz;cpu.gpr[11]=elf.environment;cpu.gpr[12]=0x100000;
    const std::array<std::string_view,1> args{filename};if(!install_entry_arguments(cpu,mem,args,{}))throw std::runtime_error("argv");




    Lv2Result r{};std::uint64_t total=0;std::size_t joined=0;unsigned saw_detached=0,saw_wait=0;bool saw_poster=false,saw_poster_sleep=false,saw_poster_wake=false,saw_first_post=false,saw_first_reap=false;
    do{
        auto op=*p.thread_pair_stats();auto old=*p.thread_pair_reuse_stats();auto sem=*p.semaphore_stats();auto clock=p.clock_us();auto wave_before=*p.thread_pair_wave_stats();auto sleep_before=*p.thread_pair_sleep_stats();
        const auto first_before=p.semaphore_wait_probe(1),second_before=p.semaphore_wait_probe(7),third_before=p.semaphore_wait_probe(8);
        r=p.run(cpu,mem,1);total+=r.cpu.retired;
        auto pair=*p.thread_pair_stats();auto ds=*p.thread_pair_reuse_stats();auto now=*p.semaphore_stats();
        if(pair.joins>op.joins){
            const auto slot=joined<2?0u:9u;
            if(pair.joins!=joined+1||mem.covers(Memory::worker_stack_at(slot),1)||mem.covers(Memory::worker_tls_at(slot),1))throw std::runtime_error("real join reaping differs");
            if(joined==2 && (!saw_poster||p.thread_pair_wave_stats()->joined!=1||p.thread_pair_wave_stats()->exit_value||p.thread_pair_wave_live()))throw std::runtime_error("actual poster join or exit result differs");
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
        const auto wave=*p.thread_pair_wave_stats();const auto slept=*p.thread_pair_sleep_stats();
        if(wave.creates>wave_before.creates){
            if(saw_poster||joined!=2||saw_wait!=3||wave.id!=0x1000011||wave.slot!=9||wave.creates!=1||p.clock_us()!=clock||
               !p.thread_pair_wave_live()||p.semaphore_waiters()!=3||!mem.covers(Memory::worker_stack_at(9),1)||!mem.covers(Memory::worker_tls_at(9),1)||
               p.semaphore_wait_probe(1)!=first_before||p.semaphore_wait_probe(7)!=second_before||p.semaphore_wait_probe(8)!=third_before)
                throw std::runtime_error("fresh actual poster mapping or preserved waits differ");
            saw_poster=true;
        }
        if(slept.enqueued>sleep_before.enqueued&&slept.last_caller==0x1000011){
            if(!saw_poster||saw_poster_sleep||slept.last_seconds!=1||slept.last_deadline!=1000001||p.clock_us()!=1||p.semaphore_waiters()!=3)
                throw std::runtime_error("actual poster sleep registration differs");
            saw_poster_sleep=true;
        }
        if(slept.completed>sleep_before.completed&&p.clock_us()==1000001){
            if(!saw_poster_sleep||saw_poster_wake||!p.thread_pair_main_waiting()||p.semaphore_waiters()!=3||p.semaphore_wait_probe(1)!=first_before||p.semaphore_wait_probe(7)!=second_before||p.semaphore_wait_probe(8)!=third_before)
                throw std::runtime_error("actual poster sleep completion differs");
            saw_poster_wake=true;
        }
        if(now.woken>sem.woken){
            if(!saw_poster_wake||saw_first_post||now.woken!=1||now.posts!=1||pair.last_context!=10||p.clock_us()!=1000001||
                p.semaphore_wait_probe(1)||p.semaphore_waiters()!=2||p.semaphore_wait_probe(7)!=second_before||p.semaphore_wait_probe(8)!=third_before)
                throw std::runtime_error("actual first post did not wake exact FIFO waiter");
            saw_first_post=true;
        }
        if(ds.reaped>old.reaped){
            if(!saw_first_post||saw_first_reap||ds.reaped!=1||ds.last_reaped_id!=0x100000e||ds.last_reaped_slot||
               mem.covers(Memory::worker_stack_at(0),1)||mem.covers(Memory::worker_tls_at(0),1)||p.semaphore_waiters()!=2)
                throw std::runtime_error("actual first detached wrapper reap differs");
            saw_first_reap=true;
        }
        if(total>5000000)throw std::runtime_error("budget");
    }while(r.cpu.reason==Stop::budget);
    auto st=*p.thread_pair_stats();auto se=*p.semaphore_stats();auto ds=*p.thread_pair_reuse_stats();auto sq=*p.sequential_join_stats();
    const auto wave=*p.thread_pair_wave_stats();const auto slept=*p.thread_pair_sleep_stats();
    if(joined!=3||saw_detached!=3||saw_wait!=3||!saw_poster||!saw_poster_sleep||!saw_poster_wake||!saw_first_post||!saw_first_reap||
       r.cpu.reason!=Stop::model_limit||r.cpu.pc!=0x1ff0028||r.cpu.detail!=0x24a1ea07||total!=184201||
       st.main_retired!=182844||st.worker_retired!=1188||st.detached_second_retired!=40||st.detached_third_retired!=40||
       st.creates!=6||st.joins!=3||st.exits!=4||st.blocked_joins!=3||st.identities!=178||
       wave.creates!=1||wave.joined!=1||wave.retired!=89||wave.id!=0x1000011||wave.exit_value||wave.slot!=9||p.thread_pair_wave_live()||
       slept.enqueued!=2||slept.completed!=2||slept.last_caller!=1||slept.last_seconds!=2||slept.last_deadline!=3000001||
       se.creates!=2||se.destroys!=1||se.gets!=4||se.acquired!=3||se.try_busy!=1||se.posts!=1||se.enqueued!=4||se.woken!=1||se.timeouts!=1||
       p.semaphore_waiters()!=2||p.semaphores().size()!=1||p.semaphores()[0].value||p.semaphores()[0].maximum!=2||p.clock_us()!=3000001||
       sq.creates!=1||sq.joined!=1||sq.retired!=53||sq.id!=0x100000d||sq.exit_value||p.sequential_join_live()||p.thread_pair_exit_stats()->completed!=4||
       ds.creates!=3||ds.reaped!=1||ds.retired!=1159||ds.last_id!=0x1000010||ds.last_slot!=7||p.thread_pair_detached_count()!=2||
       mem.covers(Memory::worker_stack_at(9),1)||mem.covers(Memory::worker_tls_at(9),1)||mem.covers(Memory::worker_stack_at(0),1)||mem.covers(Memory::worker_tls_at(0),1)||
       !mem.covers(Memory::worker_stack_at(6),1)||!mem.covers(Memory::worker_tls_at(6),1)||!mem.covers(Memory::worker_stack_at(7),1)||!mem.covers(Memory::worker_tls_at(7),1)||
       p.semaphore_wait_probe(1)||!p.semaphore_wait_probe(7)||p.semaphore_wait_probe(7)->timeout||!p.semaphore_wait_probe(8)||p.semaphore_wait_probe(8)->timeout!=900000000ull||p.semaphore_wait_probe(8)->deadline!=900000001ull)
        throw std::runtime_error("actual terminal state differs");
    const auto* accepted=p.last_pair_accepted_create();const auto* requested=p.last_pair_create_probe();
    if(!accepted||!requested||accepted->caller!=1||requested->caller!=1||accepted->priority!=1500||requested->priority!=1500||accepted->stack_bytes!=4096||requested->stack_bytes!=4096||
       accepted->flags!=1||requested->flags!=1||accepted->argument!=1||requested->argument!=2||accepted->descriptor!=0x20078||requested->descriptor!=0x20078)
        throw std::runtime_error("actual next joinable request differs");
    std::cout<<"stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<std::setw(8)<<std::setfill('0')<<r.cpu.opcode<<std::dec<<" retired="<<total<<'\n';
    std::cout<<"actual poster ID0x1000011 retired89, real sleep1000000us, post1 wakes first FIFO waiter then actual joins/reaps; main sleep2s, clock3000001us, two peers pending; next joinable descriptor 0x"<<std::hex<<requested->descriptor<<" id_out=0x"<<requested->id_out<<" name=0x"<<requested->name<<std::dec<<" argument="<<requested->argument<<'\n';
    constexpr char hex[]="0123456789abcdef";std::cout<<"tty_hex=";
    for(auto byte:p.tty()){if(byte.channel!=0)throw std::runtime_error("TTY channel");std::cout<<hex[byte.value>>4]<<hex[byte.value&15];}
    std::cout<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
