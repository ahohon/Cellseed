#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <cstdlib>
using namespace cellseed;
#define CHECK(b) do{if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
int main(int argc,char** argv){
    CHECK(argc==3);std::ifstream in(argv[1],std::ios::binary|std::ios::ate);CHECK(in && in.tellg()==89100);in.seekg(0);
    std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    std::ifstream expected_in(argv[2],std::ios::binary|std::ios::ate);CHECK(expected_in && expected_in.tellg()==13);expected_in.seekg(0);
    const std::vector<std::uint8_t> expected{std::istreambuf_iterator<char>(expected_in),{}}; // comparison only, not guest data
    static_assert(Lv2Process::main_thread_id==CellTls::thread);
    Memory mem(1u<<25);auto elf=load_elf(b,mem,{false,true});CHECK(elf && elf.tls);
    Ppu p;p.pc=elf.entry;p.gpr[2]=elf.toc;p.gpr[11]=elf.environment;
    p.gpr[7]=CellTls::thread;p.gpr[8]=elf.tls->va;p.gpr[9]=elf.tls->filesz;p.gpr[10]=elf.tls->memsz;
    Lv2Process proc(elf.tls);CHECK(proc.imports().bind(b,mem,true).empty());CHECK(mem.map_main_stack());
    p.gpr[1]=Memory::initial_sp;std::array<std::string_view,1> args{"basic.ppu.elf"};
    CHECK(install_entry_arguments(p,mem,args,{}));auto r=proc.run(p,mem,2693);
    CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==2693 && p.pc==0x1ff0048 && proc.import_calls()==14);
    const auto out=p.gpr[3];CHECK(out==p.gpr[1]+112 && !(out&7));const auto before=mem.read(out,8);
    r=proc.run(p,mem,1);CHECK(r.cpu.reason==Stop::budget && p.pc==0x1ff004c && !p.gpr[3]);
    CHECK(mem.read(out,8)==1 && proc.import_calls()==15);
    std::cout<<"after guest instruction 2694: out=r1+112=0x"<<std::hex<<out<<" old=0x"<<before
             <<" new_BE64=0x"<<mem.read(out,8)<<" r3=0 imports="<<std::dec<<proc.import_calls()<<"\n";
    r=proc.run(p,mem,1);CHECK(r.cpu.reason==Stop::budget && p.pc==0x12800);
    r=proc.run(p,mem,100000-2695);
    std::vector<std::uint8_t> standard;for(const auto ch:proc.tty())if(ch.channel==0)standard.push_back(ch.value);
    std::cout<<"observed stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<r.cpu.opcode<<std::dec
             <<" retired="<<(2695+r.cpu.retired)<<" imports="<<proc.import_calls()<<" all_tty="<<proc.tty().size()
             <<" stdout_channel0="<<standard.size()<<" expected="<<expected.size()<<" exact_byte_match="<<(standard==expected)<<"\n";
}
