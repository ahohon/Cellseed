// Read-only observation of the pinned, public basic.ppu.elf. The invoking
// Makefile target verifies its SHA-256; it is not distributed with Cellseed.
#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <array>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string_view>
using namespace cellseed;
int main(int argc,char** argv) {
    if(argc!=2) return 2;
    std::ifstream in(argv[1],std::ios::binary|std::ios::ate);
    if(!in || in.tellg()!=89100) return 2;
    in.seekg(0);
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in),{}};
    Memory mem(32u*1024u*1024u);
    const auto elf=load_elf(bytes,mem,{false,true});
    if(!elf || !elf.tls) return 1;
    Ppu cpu; cpu.pc=elf.entry; cpu.gpr[2]=elf.toc; cpu.gpr[11]=elf.environment;
    cpu.gpr[7]=CellTls::thread;cpu.gpr[8]=elf.tls->va;cpu.gpr[9]=elf.tls->filesz;cpu.gpr[10]=elf.tls->memsz;
    Lv2Process proc(elf.tls);
    if(!proc.imports().bind(bytes,mem,true).empty() || !mem.map_main_stack()) return 1;
    cpu.gpr[1]=Memory::initial_sp;
    const std::array<std::string_view,1> args{"basic.ppu.elf"};
    if(!install_entry_arguments(cpu,mem,args,{})) return 1;
    // Only the normal CLI initial registers above. Do not write a PC, guest
    // register, guest input bytes or return value at any observation boundary.
    const auto step=[&](unsigned n,std::uint64_t next){
        auto r=proc.run(cpu,mem,n);
        return r.cpu.retired==n && r.cpu.reason==Stop::budget && cpu.pc==next && proc.tty().empty();
    };
    if(!step(2653,0x10630) || !step(1,0x10634) || !step(6,0x10ef8)) return 1;
    constexpr char expected[]="Hello World!";
    const auto arg=cpu.gpr[3]; if(arg!=0x18928 || !mem.covers(arg,sizeof(expected))) return 1;
    for(std::size_t i=0;i<sizeof(expected);++i)
        if(mem.read(arg+i,1)!=static_cast<unsigned char>(expected[i])) return 1;
    std::cout<<"natural: entered main(2653), executed its prologue, entered puts(2660); "
                "r3=0x18928, 12 text bytes and a NUL match; guest TTY still empty\n";
    return 0;
}
