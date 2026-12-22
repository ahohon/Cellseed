// Read-only trace of the pinned public event flag ELF. No thread creation,
// waiter or return injection. The Python verifier pins the input identity.
#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <array>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
using namespace cellseed;
int main(int argc,char**) try{
    if(argc!=1)throw std::runtime_error("expected pinned sys_event_flag.ppu.elf in current directory");
    constexpr std::string_view file="sys_event_flag.ppu.elf";
    std::ifstream in("sys_event_flag.ppu.elf",std::ios::binary|std::ios::ate);
    if(!in || in.tellg()!=93304)throw std::runtime_error("invalid pinned ELF size");
    std::vector<std::uint8_t> data(93304);in.seekg(0);
    if(!in.read(reinterpret_cast<char*>(data.data()),static_cast<std::streamsize>(data.size())))throw std::runtime_error("short ELF read");
    Memory mem(32u<<20);auto elf=load_elf(data,mem,{.cell_thread=true});if(!elf || !elf.tls)throw std::runtime_error("invalid compact TLS image");
    Ppu cpu;Lv2Process proc(elf.tls);
    if(!proc.enable_event_flags(true,true,true) || !proc.imports().bind(data,mem,true).empty() || !mem.map_main_stack())throw std::runtime_error("cannot initialize observer profile");
    cpu.pc=elf.entry;cpu.gpr[1]=Memory::initial_sp;cpu.gpr[2]=elf.toc;cpu.gpr[7]=CellTls::thread;cpu.gpr[8]=elf.tls->va;cpu.gpr[9]=elf.tls->filesz;cpu.gpr[10]=elf.tls->memsz;cpu.gpr[11]=elf.environment;cpu.gpr[12]=0x100000;
    const std::array<std::string_view,1> args{file};if(!install_entry_arguments(cpu,mem,args,{}))throw std::runtime_error("argv");
    constexpr std::array<std::uint64_t,6> codes{0,0xffffffff8001000dull,0xffffffff8001000dull,0xffffffff80010002ull,0,0};
    std::uint64_t total=0;std::size_t creates=0,cancels=0;Lv2Result result{};
    while(total<200000){
        std::uint32_t opcode=0;const bool create=mem.fetch32(cpu.pc,opcode)&&opcode==0x44000002&&cpu.gpr[11]==82;
        const auto out=cpu.gpr[3],attr=cpu.gpr[4],init=cpu.gpr[5];
        const bool valid=mem.valid_output(out,4);const auto before=valid?mem.read(out,4):0;
        if(create){
            if(creates>=codes.size())throw std::runtime_error("unexpected additional create");
            std::cout<<"event.create before="<<total<<" out=0x"<<std::hex<<out<<" attr=0x"<<attr<<" initial=0x"<<init<<std::dec<<'\n';
            if(creates==0){if(total!=2712 || !valid || mem.data_prefix(attr,32,false)!=32 || mem.read(attr,4)!=2 || mem.read(attr+4,4)!=0x200 || mem.read(attr+8,8) || mem.read(attr+16,4) || mem.read(attr+20,4)!=0x20000 || init)throw std::runtime_error("unexpected public create attributes");}
        }
        const bool first_wait=opcode==0x44000002&&cpu.gpr[11]==85&&total==25052;
        const auto args_before=cpu.gpr;
        const auto result_ptr=cpu.gpr[6];
        const auto before_wait=first_wait&&mem.valid_output(result_ptr,8)?mem.read(result_ptr,8):0;
        if(first_wait && (cpu.gpr[3]!=proc.event_flags()[0].id || cpu.gpr[4]!=1 || cpu.gpr[5]!=1 || !mem.valid_output(result_ptr,8) || cpu.gpr[7]!=1 || proc.event_flags()[0].pattern!=0 || proc.clock_us()!=0))throw std::runtime_error("unexpected timed wait");
        const bool cancel=opcode==0x44000002&&cpu.gpr[11]==132;
        if(cancel && (proc.event_flags().size()!=1 || cpu.gpr[3]==proc.event_flags()[0].id || cpu.gpr[4] || proc.wake_us() || proc.event_flags()[0].pattern))throw std::runtime_error("unexpected cancel arguments");
        if(const auto* imp=proc.imports().at_trap(cpu.pc);imp && imp->nid==0x24a1ea07 && imp->library=="sysPrxForUser"){
            const auto& g=cpu.gpr;
            if(total!=175294 || !mem.valid_output(g[3],8) || (g[4]&3) || mem.data_prefix(g[4],8,false)!=8 || !proc.imports().callback_target(mem.read(g[4],4)) || !proc.tls_ready() || !mem.nul_within(g[9],mem.data_prefix(g[9],64,false)))throw std::runtime_error("unexpected real thread create ABI");
            std::cout<<"thread.create trap out=0x"<<std::hex<<g[3]<<" desc=0x"<<g[4]<<" entry=0x"<<mem.read(g[4],4)<<" toc=0x"<<mem.read(g[4]+4,4)<<" arg=0x"<<g[5]<<" tls=0x"<<g[13]<<std::dec<<" priority="<<g[6]<<" stack="<<g[7]<<" flags="<<g[8]<<'\n';
        }
        result=proc.run(cpu,mem,1);total+=result.cpu.retired;
        if(cancel){
            auto expected=args_before;expected[3]=0xffffffff80010005ull;
            if(result.cpu.reason!=Stop::budget || result.cpu.retired!=1 || cpu.gpr!=expected || proc.event_flags().size()!=1 || proc.event_flags()[0].pattern || proc.event_flag_stats().cancels || proc.wake_us())throw std::runtime_error("cancel error rollback differs");
            std::cout<<"event.cancel after="<<total<<" id=0x"<<std::hex<<args_before[3]<<" rc=0x"<<cpu.gpr[3]<<std::dec<<" count_ptr=0 pattern=0 live=1\n";++cancels;
        }
        if(first_wait){
            if(result.cpu.reason!=Stop::timer_wait || result.syscall!=85 || cpu.gpr!=args_before || mem.read(result_ptr,8)!=before_wait || proc.event_flags()[0].pattern!=0 || proc.wake_us()!=1 || proc.event_flag_stats().timed_waits!=1 || proc.event_flag_stats().timeouts)throw std::runtime_error("wait registration differs");
            const auto poll=proc.run(cpu,mem,1);
            if(poll.cpu.reason!=Stop::timer_wait || poll.cpu.retired!=0 || mem.read(result_ptr,8)!=before_wait || cpu.gpr!=args_before || proc.clock_us()!=0)throw std::runtime_error("premature timeout");
            if(!proc.advance_to(1))throw std::runtime_error("clock advance");
            result=proc.run(cpu,mem,0);
            if(result.cpu.reason!=Stop::budget || result.cpu.retired || cpu.gpr[3]!=0xffffffff8001000bull || mem.read(result_ptr,8)!=0 || proc.event_flags()[0].pattern || proc.wake_us() || proc.event_flag_stats().timeouts!=1)throw std::runtime_error("timeout completion differs");
            auto expected=args_before;expected[3]=0xffffffff8001000bull;if(cpu.gpr!=expected)throw std::runtime_error("timeout changed unrelated registers");
            std::cout<<"event.wait registered=25053 early_poll_retired=0 deadline_us=1 completed_us=1 rc=0x8001000b result=0 pattern=0 registers_preserved=1\n";
            continue;
        }
        if(create){
            if(result.cpu.reason!=Stop::budget || result.cpu.retired!=1 || cpu.gpr[3]!=codes[creates])throw std::runtime_error("create status differs");
            const auto objects=proc.event_flags();
            const auto prior_success=creates==5?2u:1u;
            const auto expect_live=creates==5?2u:1u;
            if(objects.size()!=expect_live || proc.event_flag_stats().creates!=(creates>=4?prior_success+1:1))throw std::runtime_error("event state differs");
            for(const auto& f:objects)if(f.pattern || f.protocol!=2 || f.type!=0x20000)throw std::runtime_error("unexpected flag state");
            if(codes[creates]==0){if(!valid || mem.read(out,4)!=objects.back().id)throw std::runtime_error("missing real ID write");}
            else if(valid && mem.read(out,4)!=before)throw std::runtime_error("error mutated output");
            std::cout<<"event.create after="<<total<<" rc=0x"<<std::hex<<cpu.gpr[3]<<" live_id=0x"<<objects.back().id<<std::dec<<'\n';++creates;
        }
        if(result.cpu.reason!=Stop::budget)break;
        if(result.cpu.retired!=1)throw std::runtime_error("step failed");
    }
    if(creates!=6 || cancels!=2 || result.cpu.reason!=Stop::unhandled_import || result.cpu.detail!=0x24a1ea07 || total!=175295 || proc.clock_us()!=1 || proc.event_flag_stats().timeouts!=1)throw std::runtime_error("unexpected natural stop");
    std::cout<<"stop="<<name(result.cpu.reason)<<" pc=0x"<<std::hex<<result.cpu.pc<<" opcode=0x"<<std::setw(8)<<std::setfill('0')<<result.cpu.opcode<<std::dec<<" retired="<<total<<'\n';
    std::cout<<"prx.unhandled=sysPrxForUser:0x"<<std::hex<<result.cpu.detail<<std::dec<<'\n';
    constexpr char hex[]="0123456789abcdef";std::cout<<"tty_hex=";
    for(auto byte:proc.tty()){if(byte.channel!=0)throw std::runtime_error("unexpected TTY channel");std::cout<<hex[byte.value>>4]<<hex[byte.value&15];}
    std::cout<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
