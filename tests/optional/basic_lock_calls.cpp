#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <cstdlib>
using namespace cellseed;
#define CHECK(b) do{if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
int main(int argc,char** argv){
    CHECK(argc==2 || argc==3);std::ifstream in(argv[1],std::ios::binary|std::ios::ate);CHECK(in && in.tellg()==89100);in.seekg(0);
    std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    static_assert(Lv2Process::main_thread_id==CellTls::thread);
    Memory mem(1u<<25);auto elf=load_elf(b,mem,{false,true});CHECK(elf && elf.tls);
    Ppu p;p.pc=elf.entry;p.gpr[2]=elf.toc;p.gpr[11]=elf.environment;
    p.gpr[7]=CellTls::thread;p.gpr[8]=elf.tls->va;p.gpr[9]=elf.tls->filesz;p.gpr[10]=elf.tls->memsz;
    Lv2Process proc(elf.tls);CHECK(proc.imports().bind(b,mem,true).empty());CHECK(mem.map_main_stack());
    p.gpr[1]=Memory::initial_sp;std::array<std::string_view,1> args{"basic.ppu.elf"};
    CHECK(install_entry_arguments(p,mem,args,{}));
    if(argc==3) {
        CHECK(std::string_view(argv[2])=="--normal-301");
        const auto result=proc.run(p,mem,301);
        CHECK(result.cpu.reason==Stop::budget && result.cpu.retired==301 && p.pc==0x114d0);
        std::cout<<"natural: retired=301 PC=0x"<<std::hex<<p.pc<<std::dec<<" calls="<<proc.import_calls()
                 <<" queues="<<proc.lwmutex_queues().size()<<" TLS="<<proc.tls_ready()<<"\n";
        CHECK(proc.import_calls()==6 && proc.lwmutex_queues().size()==5 && proc.tls_ready());
        return 0;
    }
    auto r=proc.run(p,mem,222);
    CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==222 && p.pc==0x114ac && proc.import_calls()==4);
    // This is a separate original-call-site evidence mode, NOT further execution from entry.
    const auto obj=mem.read(elf.toc-32592,4); // original TOC reference used by _Once and _Once_ctor
    CHECK(mem.read(obj,4)==UINT32_MAX && mem.read(obj+4,4)==0 && mem.read(obj+12,4)==0);
    p.pc=0x12978;r=proc.run(p,mem,16);CHECK(r.cpu.reason==Stop::budget && !p.gpr[3] && p.pc==0x12990);
    CHECK(p.gpr[30]==obj && p.gpr[2]==elf.toc && mem.read(obj,4)==CellTls::thread && mem.read(obj+12,4)==0);
    std::cout<<"after actual original constructor and isolated lock call: address=0x"<<std::hex<<obj<<" owner="<<mem.read(obj,4)<<" id=0x"<<mem.read(obj+16,4)<<"\n";
    p.pc=0x129a0;r=proc.run(p,mem,14);CHECK(r.cpu.reason==Stop::budget && !p.gpr[3] && p.pc==0x129b0);
    CHECK(mem.read(obj,4)==UINT32_MAX && mem.read(obj+12,4)==0 && p.gpr[2]==elf.toc && proc.import_calls()==6);
    std::cout<<"after isolated original unlock call: owner=0x"<<std::hex<<mem.read(obj,4)<<" TOC=0x"<<p.gpr[2]<<" dispatches="<<std::dec<<proc.import_calls()<<"\n";
}
