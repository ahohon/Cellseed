// Read-only observer for the pinned public VPU fixture. The Python verifier
// authenticates ELF and expected bytes before invoking this local tool.
// Compare the actual captured bytes against a bounded reference prefix; never
// dump a multi-megabyte TTY or inject/flush guest output.
#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <array>
#include <algorithm>
#include <charconv>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>
using namespace cellseed;
int main(int argc,char** argv) try {
    if(argc!=2)throw std::runtime_error("expected instruction budget (pinned local inputs)");
    const std::string_view arg=argv[1];std::uint64_t budget=0;
    auto [end,error]=std::from_chars(arg.data(),arg.data()+arg.size(),budget);
    if(error!=std::errc{} || end!=arg.data()+arg.size() || !budget || budget>3'000'000'000ull)
        throw std::runtime_error("observer budget must be 1..3000000000");
    constexpr std::string_view file="ppu_vpu.ppu.elf";
    constexpr std::size_t elf_size=156812,expected_size=11757642;
    std::ifstream in("ppu_vpu.ppu.elf",std::ios::binary|std::ios::ate);
    if(!in || in.tellg()!=static_cast<std::streamoff>(elf_size))throw std::runtime_error("invalid pinned ELF size");
    std::vector<std::uint8_t> data(elf_size);in.seekg(0);
    if(!in.read(reinterpret_cast<char*>(data.data()),static_cast<std::streamsize>(data.size())))throw std::runtime_error("short ELF read");
    std::ifstream expected("ppu_vpu.expected",std::ios::binary|std::ios::ate);
    if(!expected || expected.tellg()!=static_cast<std::streamoff>(expected_size))throw std::runtime_error("invalid reference size");
    expected.seekg(0);
    Memory mem(32u<<20);auto elf=load_elf(data,mem,{.cell_thread=true});
    if(!elf || !elf.tls)throw std::runtime_error("invalid compact TLS image");
    Ppu cpu;Lv2Process proc(elf.tls);
    if(!proc.enable_ram_output() || !proc.enable_large_tty() || !proc.imports().bind(data,mem,true).empty() || !mem.map_main_stack())
        throw std::runtime_error("cannot initialize observer profile");
    cpu.pc=elf.entry;cpu.gpr[1]=Memory::initial_sp;cpu.gpr[2]=elf.toc;cpu.gpr[7]=CellTls::thread;
    cpu.gpr[8]=elf.tls->va;cpu.gpr[9]=elf.tls->filesz;cpu.gpr[10]=elf.tls->memsz;cpu.gpr[11]=elf.environment;cpu.gpr[12]=0x100000;
    const std::array<std::string_view,1> args{file};
    if(!install_entry_arguments(cpu,mem,args,{}))throw std::runtime_error("argv");
    auto result=proc.run(cpu,mem,budget);auto total=result.cpu.retired;
    while(result.cpu.reason==Stop::timer_wait && total<budget){auto wake=proc.wake_us();if(!wake || !proc.advance_to(*wake))throw std::runtime_error("virtual clock");result=proc.run(cpu,mem,budget-total);total+=result.cpu.retired;}
    std::cout<<"stop="<<name(result.cpu.reason)<<" pc=0x"<<std::hex<<result.cpu.pc<<" opcode=0x"<<std::setw(8)<<std::setfill('0')<<result.cpu.opcode<<std::dec<<" retired="<<total<<'\n';
    if(result.cpu.reason==Stop::guest_exit)std::cout<<"lv2.exit_status="<<result.exit_status<<'\n';
    if(result.cpu.reason==Stop::unhandled_syscall)std::cout<<"lv2.unhandled_id="<<result.syscall<<'\n';
    if(result.cpu.reason==Stop::model_limit&&result.syscall==403)std::cout<<"lv2.tty.limit_bytes="<<proc.tty_capacity()<<'\n';
    proc.ram_output()->print_capture(std::cout,false);
    const auto tty=proc.tty();if(tty.size()>expected_size)throw std::runtime_error("more TTY bytes than reference");
    std::array<std::uint8_t,65536> ref{};
    for(std::size_t pos=0;pos<tty.size();){
        const auto n=std::min(ref.size(),tty.size()-pos);
        if(!expected.read(reinterpret_cast<char*>(ref.data()),static_cast<std::streamsize>(n)))throw std::runtime_error("short reference read");
        for(std::size_t j=0;j<n;++j)if(tty[pos+j].channel!=0 || tty[pos+j].value!=ref[j]){
            std::cerr<<"TTY prefix differs at offset "<<pos+j<<'\n';return 1;
        }
        pos+=n;
    }
    std::cout<<"tty.matched_prefix_bytes="<<tty.size()<<" expected="<<expected_size<<" channel=0 capacity="<<proc.tty_capacity()<<'\n';
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
