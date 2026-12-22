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
    if(!proc.enable_event_flags(true) || !proc.imports().bind(data,mem,true).empty() || !mem.map_main_stack())throw std::runtime_error("cannot initialize observer profile");
    cpu.pc=elf.entry;cpu.gpr[1]=Memory::initial_sp;cpu.gpr[2]=elf.toc;cpu.gpr[7]=CellTls::thread;cpu.gpr[8]=elf.tls->va;cpu.gpr[9]=elf.tls->filesz;cpu.gpr[10]=elf.tls->memsz;cpu.gpr[11]=elf.environment;cpu.gpr[12]=0x100000;
    const std::array<std::string_view,1> args{file};if(!install_entry_arguments(cpu,mem,args,{}))throw std::runtime_error("argv");
    constexpr std::array<std::uint64_t,4> codes{0,0xffffffff8001000dull,0xffffffff8001000dull,0xffffffff80010002ull};
    std::uint64_t total=0;std::size_t creates=0;Lv2Result result{};
    while(total<100000){
        std::uint32_t opcode=0;const bool create=mem.fetch32(cpu.pc,opcode)&&opcode==0x44000002&&cpu.gpr[11]==82;
        const auto out=cpu.gpr[3],attr=cpu.gpr[4],init=cpu.gpr[5];
        const bool valid=mem.valid_output(out,4);const auto before=valid?mem.read(out,4):0;
        if(create){
            if(creates>=codes.size())throw std::runtime_error("unexpected additional create");
            std::cout<<"event.create before="<<total<<" out=0x"<<std::hex<<out<<" attr=0x"<<attr<<" initial=0x"<<init<<std::dec<<'\n';
            if(creates==0){if(total!=2712 || !valid || mem.data_prefix(attr,32,false)!=32 || mem.read(attr,4)!=2 || mem.read(attr+4,4)!=0x200 || mem.read(attr+8,8) || mem.read(attr+16,4) || mem.read(attr+20,4)!=0x20000 || init)throw std::runtime_error("unexpected public create attributes");}
        }
        const bool wait=opcode==0x44000002&&cpu.gpr[11]==85;
        const auto args_before=cpu.gpr;
        const auto result_ptr=cpu.gpr[6];
        const auto before_wait=wait&&mem.valid_output(result_ptr,8)?mem.read(result_ptr,8):0;
        if(wait && (total!=25052 || cpu.gpr[3]!=proc.event_flags()[0].id || cpu.gpr[4]!=1 || cpu.gpr[5]!=1 || !mem.valid_output(result_ptr,8) || cpu.gpr[7]!=1 || proc.event_flags()[0].pattern!=0))throw std::runtime_error("unexpected timed wait");
        result=proc.run(cpu,mem,1);total+=result.cpu.retired;
        if(wait){
            if(result.cpu.reason!=Stop::model_limit || result.syscall!=85 || cpu.gpr!=args_before || mem.read(result_ptr,8)!=before_wait || proc.event_flags()[0].pattern!=0 || proc.event_flag_stats().waits || proc.event_flag_stats().trywaits || proc.event_flag_stats().trywait_busy)throw std::runtime_error("timed wait rollback differs");
            std::cout<<"event.wait rollback mask=1 mode=1 timeout_us=1 pattern=0 result_unchanged=1 registers_unchanged=1\n";
        }
        if(create){
            if(result.cpu.reason!=Stop::budget || result.cpu.retired!=1 || cpu.gpr[3]!=codes[creates])throw std::runtime_error("create status differs");
            const auto objects=proc.event_flags();
            if(objects.size()!=1 || objects[0].pattern!=0 || objects[0].protocol!=2 || objects[0].type!=0x20000 || proc.event_flag_stats().creates!=1)throw std::runtime_error("event state differs");
            if(creates==0){if(!valid || mem.read(out,4)!=objects[0].id)throw std::runtime_error("missing real ID write");}
            else if(valid && mem.read(out,4)!=before)throw std::runtime_error("error mutated output");
            std::cout<<"event.create after="<<total<<" rc=0x"<<std::hex<<cpu.gpr[3]<<" live_id=0x"<<objects[0].id<<std::dec<<'\n';++creates;
        }
        if(result.cpu.reason!=Stop::budget)break;
        if(result.cpu.retired!=1)throw std::runtime_error("step failed");
    }
    if(creates!=4 || result.cpu.reason!=Stop::model_limit || result.syscall!=85 || total!=25053)throw std::runtime_error("unexpected natural stop");
    std::cout<<"stop="<<name(result.cpu.reason)<<" pc=0x"<<std::hex<<result.cpu.pc<<" opcode=0x"<<std::setw(8)<<std::setfill('0')<<result.cpu.opcode<<std::dec<<" retired="<<total<<'\n';
    std::cout<<"event.blocked_syscall="<<result.syscall<<'\n';
    constexpr char hex[]="0123456789abcdef";std::cout<<"tty_hex=";
    for(auto byte:proc.tty()){if(byte.channel!=0)throw std::runtime_error("unexpected TTY channel");std::cout<<hex[byte.value>>4]<<hex[byte.value&15];}
    std::cout<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
