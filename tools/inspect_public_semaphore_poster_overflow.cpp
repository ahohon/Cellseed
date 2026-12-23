// Actual pinned homebrew execution through the bounded third overflow-poster profile.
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
    if(!p.enable_thread_semaphore_poster_overflow() || !p.imports().bind(data,mem,true).empty() || !mem.map_main_stack())throw std::runtime_error("profile");
    cpu.pc=elf.entry;cpu.gpr[1]=Memory::initial_sp;cpu.gpr[2]=elf.toc;cpu.gpr[7]=CellTls::thread;
    cpu.gpr[8]=elf.tls->va;cpu.gpr[9]=elf.tls->filesz;cpu.gpr[10]=elf.tls->memsz;cpu.gpr[11]=elf.environment;cpu.gpr[12]=0x100000;
    const std::array<std::string_view,1> args{filename};if(!install_entry_arguments(cpu,mem,args,{}))throw std::runtime_error("argv");




    Lv2Result r{};std::uint64_t total=0;std::size_t joined=0;unsigned saw_detached=0,saw_wait=0;unsigned saw_poster=0,saw_poster_sleep=0,saw_poster_wake=0,saw_posts=0,saw_reaps=0,saw_overflow=0;
    do{
        auto op=*p.thread_pair_stats();auto old=*p.thread_pair_reuse_stats();auto sem=*p.semaphore_stats();auto clock=p.clock_us();auto wave_before=*p.thread_pair_wave_stats();auto sleep_before=*p.thread_pair_sleep_stats();
        const auto first_before=p.semaphore_wait_probe(1),second_before=p.semaphore_wait_probe(7),third_before=p.semaphore_wait_probe(8);
        const bool poster_mapping_before=mem.covers(Memory::worker_stack_at(9),1)||mem.covers(Memory::worker_tls_at(9),1);
        const bool first_mapping_before=mem.covers(Memory::worker_stack_at(0),1)||mem.covers(Memory::worker_tls_at(0),1);
        r=p.run(cpu,mem,1);total+=r.cpu.retired;
        auto pair=*p.thread_pair_stats();auto ds=*p.thread_pair_reuse_stats();auto now=*p.semaphore_stats();
        if(pair.joins>op.joins){
            const auto slot=joined<2?0u:9u;
            if(pair.joins!=joined+1||mem.covers(Memory::worker_stack_at(slot),1)||mem.covers(Memory::worker_tls_at(slot),1))throw std::runtime_error("real join reaping differs");
            if(joined>=2 && (saw_poster!=joined-1||p.thread_pair_wave_stats()->joined!=joined-1||p.thread_pair_wave_stats()->exit_value||p.thread_pair_wave_live()))throw std::runtime_error("actual poster join or exit result differs");
            ++joined;
        }
        if(ds.creates>old.creates){
            const auto next=++saw_detached;const auto slot=next==1||next==4?0u:next==2?6u:7u;
            const auto id=next==4?0x1000013ull:0x100000dull+next;
            if(joined!=(next==4?4u:2u)||ds.last_id!=id||ds.last_slot!=slot||!mem.covers(Memory::worker_stack_at(slot),1)||!mem.covers(Memory::worker_tls_at(slot),1)||pair.creates!=op.creates+1||p.clock_us()!=clock)
                throw std::runtime_error("actual fresh detached slot reuse differs");
            if(next==2 && (saw_wait!=1||!p.thread_pair_worker_waiting()||p.semaphore_waiters()!=1||!mem.covers(Memory::worker_stack_at(0),1)||!mem.covers(Memory::worker_tls_at(0),1)))
                throw std::runtime_error("first genuine wait or mapping lost at second creation");
            if(next==3 && (saw_wait!=2||p.semaphore_waiters()!=2||p.semaphore_wait_probe(1)!=first_before||p.semaphore_wait_probe(7)!=second_before||
                !mem.covers(Memory::worker_stack_at(0),1)||!mem.covers(Memory::worker_tls_at(0),1)||!mem.covers(Memory::worker_stack_at(6),1)||!mem.covers(Memory::worker_tls_at(6),1)))
                throw std::runtime_error("both genuine waits or mappings not preserved at third creation");
            if(next==4 && (saw_wait!=3||saw_posts!=2||saw_reaps!=3||saw_poster!=2||first_before||second_before||third_before||first_mapping_before||poster_mapping_before||
                p.semaphore_waiters()!=0||clock!=6000001||p.thread_pair_detached_count()!=1||p.thread_pair_wave_live()))
                throw std::runtime_error("final detached created before actual prior reaps or last sleep");
        }
        if(ds.creates&&now.enqueued>sem.enqueued){
            const auto next=++saw_wait;const auto context=next==1||next==4?1u:next==2?7u:8u;
            if(saw_detached<next||pair.last_context!=context||p.semaphore_waiters()!=(next==4?1u:next)||p.semaphores()[0].value||p.clock_us()!=clock)
                throw std::runtime_error("actual detached semaphore registration differs");
            const auto probe=p.semaphore_wait_probe(pair.last_context);
            if(!probe||probe->thread_id!=(next==4?0x1000013ull:0x100000dull+next)||probe->semaphore_id!=p.semaphores()[0].id||
               probe->timeout!=(next==3?900000000ull:0ull)||probe->deadline!=(next==3?std::optional<std::uint64_t>{clock+900000000ull}:std::nullopt))
                throw std::runtime_error("actual saved wait timeout differs");
        }
        const auto wave=*p.thread_pair_wave_stats();const auto slept=*p.thread_pair_sleep_stats();
        if(wave.creates>wave_before.creates){
            const auto next=++saw_poster;
            const auto expected_clock=next==1?1ull:next==2?3000001ull:6000001ull;
            if(next==3){
                if(joined!=4||saw_wait!=4||wave.id!=0x1000014||wave.slot!=9||
                   wave.joined!=2||poster_mapping_before||p.clock_us()!=clock||clock!=expected_clock||
                   !p.thread_pair_wave_live()||p.semaphore_waiters()!=1||
                   !mem.covers(Memory::worker_stack_at(9),1)||!mem.covers(Memory::worker_tls_at(9),1)||
                   p.semaphore_wait_probe(1)!=first_before||!first_before||first_before->thread_id!=0x1000013)
                    throw std::runtime_error("third poster must preserve final actual wait and remap reaped slot");
            }else{
            if(next>2||joined!=next+1||saw_wait!=3||wave.id!=0x1000010+next||wave.slot!=9||wave.creates!=next||
               wave.joined!=next-1||poster_mapping_before||p.clock_us()!=clock||clock!=expected_clock||
               !p.thread_pair_wave_live()||p.semaphore_waiters()!=4-next||!mem.covers(Memory::worker_stack_at(9),1)||!mem.covers(Memory::worker_tls_at(9),1)||
               p.semaphore_wait_probe(1)!=first_before||p.semaphore_wait_probe(7)!=second_before||p.semaphore_wait_probe(8)!=third_before)
                throw std::runtime_error("fresh actual poster mapping or preserved waits differ");
            if(next==2 && (saw_posts!=1||saw_reaps!=1||first_before||!second_before||!third_before||
                third_before->deadline!=900000001ull||mem.covers(Memory::worker_stack_at(0),1)||mem.covers(Memory::worker_tls_at(0),1)))
                throw std::runtime_error("second poster did not follow real prior join/reap");
            }
        }
        if(slept.enqueued>sleep_before.enqueued&&(slept.last_caller==0x1000011||slept.last_caller==0x1000012||slept.last_caller==0x1000014)){
            const auto next=++saw_poster_sleep;
            if(saw_poster!=next||slept.last_caller!=(next==3?0x1000014:0x1000010+next)||slept.last_seconds!=1||
                slept.last_deadline!=(next==1?1000001ull:next==2?4000001ull:7000001ull)||p.clock_us()!=(next==1?1ull:next==2?3000001ull:6000001ull)||p.semaphore_waiters()!=4-next)
                throw std::runtime_error("actual poster sleep registration differs");
        }
        if(slept.completed>sleep_before.completed&&(p.clock_us()==1000001||p.clock_us()==4000001||p.clock_us()==7000001)){
            const auto next=++saw_poster_wake;
            if(saw_poster_sleep!=next||!p.thread_pair_main_waiting()||p.semaphore_waiters()!=4-next||
                p.semaphore_wait_probe(1)!=first_before||p.semaphore_wait_probe(7)!=second_before||p.semaphore_wait_probe(8)!=third_before)
                throw std::runtime_error("actual poster sleep completion differs");
        }
        if(now.post_busy>sem.post_busy && wave.creates==3){
            if(++saw_overflow!=1||now.post_busy!=sem.post_busy+1||now.last_busy_caller!=0x1000014||
               now.last_busy_amount!=30||pair.last_context!=10||p.clock_us()!=7000001||!first_before||
               p.semaphore_wait_probe(1)!=first_before||p.semaphore_waiters()!=1||
               now.posts!=sem.posts||now.woken!=sem.woken||now.acquired!=sem.acquired||p.semaphores()[0].value)
                throw std::runtime_error("actual rejected overflow post not atomic");
        }
        if(now.woken>sem.woken){
            const auto next=++saw_posts;
            if(saw_poster_wake!=next||now.woken-sem.woken!=next||now.posts!=next||pair.last_context!=10||
                p.clock_us()!=(next==1?1000001ull:next==2?4000001ull:7000001ull)||p.semaphore_wait_probe(1))
                throw std::runtime_error("actual post caller, clock or amount differs");
            if(next==1 && (p.semaphore_waiters()!=2||p.semaphore_wait_probe(7)!=second_before||p.semaphore_wait_probe(8)!=third_before))
                throw std::runtime_error("actual first post did not wake exact FIFO waiter");
            if(next==2 && (p.semaphore_waiters()!=0||p.semaphore_wait_probe(7)||p.semaphore_wait_probe(8)||!second_before||!third_before))
                throw std::runtime_error("actual second post did not wake both remaining waiters");
        }
        if(ds.reaped>old.reaped){
            const auto next=++saw_reaps;const auto slot=next==1?0u:next==2?6u:7u;
            if(ds.reaped!=next||ds.last_reaped_id!=0x100000d+next||ds.last_reaped_slot!=slot||
               mem.covers(Memory::worker_stack_at(slot),1)||mem.covers(Memory::worker_tls_at(slot),1)||p.semaphore_waiters()!=(next==1?2u:0u))
                throw std::runtime_error("actual detached wrapper reap differs");
        }
        if(total>5000000)throw std::runtime_error("budget");
    }while(r.cpu.reason==Stop::budget);
    auto st=*p.thread_pair_stats();auto se=*p.semaphore_stats();auto ds=*p.thread_pair_reuse_stats();auto sq=*p.sequential_join_stats();
    const auto wave=*p.thread_pair_wave_stats();const auto slept=*p.thread_pair_sleep_stats();
    if(joined!=5||saw_detached!=4||saw_wait!=4||saw_poster!=3||saw_poster_sleep!=3||saw_poster_wake!=3||saw_posts!=2||saw_reaps!=3||saw_overflow!=1||
       r.cpu.reason!=Stop::unhandled_syscall||r.cpu.pc!=0x115c8||r.syscall!=988||total!=195399||
       st.main_retired!=191746||st.worker_retired!=1228||st.detached_second_retired!=1079||st.detached_third_retired!=1079||
       st.creates!=9||st.joins!=5||st.exits!=8||st.blocked_joins!=5||st.identities!=196||
       wave.creates!=3||wave.joined!=3||wave.retired!=267||wave.id!=0x1000014||wave.exit_value||wave.slot!=9||p.thread_pair_wave_live()||
       slept.enqueued!=6||slept.completed!=6||slept.last_caller!=1||slept.last_seconds!=2||slept.last_deadline!=9000001||
       se.creates!=2||se.destroys!=1||se.gets!=6||se.acquired!=5||se.try_busy!=1||se.posts!=2||se.enqueued!=5||se.woken!=3||se.timeouts!=1||
       p.semaphore_waiters()!=1||p.semaphores().size()!=1||p.semaphores()[0].value||p.semaphores()[0].maximum!=2||p.clock_us()!=9000001||
       sq.creates!=1||sq.joined!=1||sq.retired!=53||sq.id!=0x100000d||sq.exit_value||p.sequential_join_live()||p.thread_pair_exit_stats()->completed!=8||
       ds.creates!=4||ds.reaped!=3||ds.retired!=3277||ds.last_id!=0x1000013||ds.last_slot!=0||p.thread_pair_detached_count()!=1||!p.semaphore_wait_probe(1)||p.semaphore_wait_probe(1)->thread_id!=0x1000013||p.semaphore_wait_probe(1)->timeout||p.semaphore_wait_probe(1)->deadline)
        throw std::runtime_error("actual terminal state differs");
    for(std::size_t slot=0;slot<Memory::worker_slots;++slot)
        if(mem.covers(Memory::worker_stack_at(slot),1)!=(slot==0)||mem.covers(Memory::worker_tls_at(slot),1)!=(slot==0))
            throw std::runtime_error("actual final mapping or completed worker mapping differs");
    const auto* accepted=p.last_pair_accepted_create();const auto* requested=p.last_pair_create_probe();
    if(!accepted||!requested||accepted->caller!=1||requested->caller!=1||accepted->priority!=1500||requested->priority!=1500||accepted->stack_bytes!=4096||requested->stack_bytes!=4096||
       accepted->flags!=1||requested->flags!=1||accepted->argument!=30||requested->argument!=30||accepted->descriptor!=0x20078||requested->descriptor!=0x20078)
        throw std::runtime_error("actual completed overflow poster request differs");
    std::cout<<"stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<std::setw(8)<<std::setfill('0')<<r.cpu.opcode<<std::dec<<" retired="<<total<<'\n';
    std::cout<<"actual third poster ID0x1000014, one-second sleep, genuine post30 BUSY preserved detached wait0x1000013, wrapper exit/join and main two-second sleep, clock9000001us, raw988 remains unsupported\n";
    constexpr char hex[]="0123456789abcdef";std::cout<<"tty_hex=";
    for(auto byte:p.tty()){if(byte.channel!=0)throw std::runtime_error("TTY channel");std::cout<<hex[byte.value>>4]<<hex[byte.value&15];}
    std::cout<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
