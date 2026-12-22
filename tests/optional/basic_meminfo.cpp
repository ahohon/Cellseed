#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <cstdlib>
using namespace cellseed;
#define CHECK(b) do{if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary|std::ios::ate);CHECK(in && in.tellg()==89100);in.seekg(0);
    std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    Memory mem(1u<<25);auto elf=load_elf(b,mem,{false,true});CHECK(elf && elf.tls);
    Ppu p;p.pc=elf.entry;p.gpr[2]=elf.toc;p.gpr[11]=elf.environment;
    p.gpr[7]=CellTls::thread;p.gpr[8]=elf.tls->va;p.gpr[9]=elf.tls->filesz;p.gpr[10]=elf.tls->memsz;
    Lv2Process proc(elf.tls);CHECK(proc.imports().bind(b,mem,true).empty());CHECK(mem.map_main_stack());
    p.gpr[1]=Memory::initial_sp;std::array<std::string_view,1> args{"basic.ppu.elf"};
    CHECK(install_entry_arguments(p,mem,args,{}));auto r=proc.run(p,mem,123);
    CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==123 && p.pc==0x172d8 && p.gpr[11]==352);
    auto out=p.gpr[3];CHECK(out==p.gpr[1]+116 && (out&7)==4);r=proc.run(p,mem,1);
    CHECK(r.cpu.retired==1 && r.cpu.reason==Stop::budget && p.pc==0x172dc && !p.gpr[3]);
    CHECK(mem.read(out,4)==0x400000 && mem.read(out+4,4)==0x400000);
    r=proc.run(p,mem,2);CHECK(r.cpu.reason==Stop::budget && p.pc==0x172e4 && p.gpr[0]==0x400000);
    std::cout<<"entry=original out=r1+116 total=0x"<<std::hex<<mem.read(out,4)<<" available=0x"<<mem.read(out+4,4)
        <<" next_pc=0x"<<p.pc<<" consumed_available_r0=0x"<<p.gpr[0]<<" syscall_rc=0 retired=126\n";
}
