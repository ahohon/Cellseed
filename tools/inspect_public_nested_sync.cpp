// Actual pinned homebrew execution through the production nested sync profile.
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
    if(!p.enable_thread_nested_sync() || !p.imports().bind(data,mem,true).empty() || !mem.map_main_stack())throw std::runtime_error("profile");
    cpu.pc=elf.entry;cpu.gpr[1]=Memory::initial_sp;cpu.gpr[2]=elf.toc;cpu.gpr[7]=CellTls::thread;
    cpu.gpr[8]=elf.tls->va;cpu.gpr[9]=elf.tls->filesz;cpu.gpr[10]=elf.tls->memsz;cpu.gpr[11]=elf.environment;cpu.gpr[12]=0x100000;
    const std::array<std::string_view,1> args{filename};if(!install_entry_arguments(cpu,mem,args,{}))throw std::runtime_error("argv");
    const auto r=p.run(cpu,mem,5000000);
    const auto st=*p.thread_pair_stats();const auto lock=*p.thread_pair_mutex_stats();const auto flags=*p.thread_pair_flag_stats();
    if(r.cpu.reason!=Stop::model_limit || r.cpu.pc!=0x1ff0028 || r.cpu.detail!=0x24a1ea07 ||
       r.cpu.retired!=176327 || st.main_retired!=175326 || st.worker_retired!=963 || st.nested_retired!=38 || st.last_context!=1 || st.creates!=2 ||
       st.joins || st.blocked_joins!=1 || st.exits || st.identities!=169 || !p.thread_pair_worker_live() || !p.thread_pair_nested_live() || p.thread_pair_worker_waiting() ||
       !p.thread_pair_main_waiting() || lock.creates!=10 || lock.locks!=35 || lock.unlocks!=35 ||
       p.thread_pair_mutex_waiters() || p.thread_pair_flag_waiters() || flags.enqueued!=1 || flags.timeouts!=1 ||
       p.event_flags().size()!=2 || p.clock_us()!=1 || p.import_calls()!=256)
        throw std::runtime_error("unexpected original stop/state");
    if(!mem.covers(Memory::worker_stack_begin,1) || !mem.covers(Memory::worker_tls_base,1) || !mem.covers(Memory::worker_stack_at(1),1) || !mem.covers(Memory::worker_tls_at(1),1))
        throw std::runtime_error("worker maps absent");
    std::cout<<"stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"
             <<std::setw(8)<<std::setfill('0')<<r.cpu.opcode<<std::dec<<" retired="<<r.cpu.retired<<'\n';
    std::cout<<"prx.fault=sysPrxForUser:0x"<<std::hex<<r.cpu.detail<<std::dec<<'\n';
    std::cout<<"pair main="<<st.main_retired<<" worker="<<st.worker_retired<<" creates="<<st.creates
             <<" blocked_joins="<<st.blocked_joins<<" joins="<<st.joins<<" exits="<<st.exits<<" live_worker=1 nested="<<st.nested_retired<<" nested_live=1 last_context="<<st.last_context<<'\n';
    constexpr char hex[]="0123456789abcdef";std::cout<<"tty_hex=";
    for(auto byte:p.tty()){
        if(byte.channel!=0)throw std::runtime_error("unexpected TTY channel");
        std::cout<<hex[byte.value>>4]<<hex[byte.value&15];
    }
    std::cout<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
