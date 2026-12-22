#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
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
    CHECK(install_entry_arguments(p,mem,args,{}));auto r=proc.run(p,mem,2653);CHECK(r.cpu.reason==Stop::budget && p.pc==0x10630);
    // Isolated call only, NOT normal program flow: after unmodified startup,
    // execute the original _Once_dtor with the original TOC and live queue.
    const auto ret=p.pc,sp=p.gpr[1],toc=p.gpr[2],imports=proc.import_calls();
    const auto in_use=proc.lwmutex_queues();std::vector<LwMutexQueue> queues{in_use.begin(),in_use.end()};
    const auto obj=mem.read(toc-32592,4),id=mem.read(obj+16,4);
    CHECK(std::count_if(queues.begin(),queues.end(),[&](const auto& q){return q.control==obj && q.id==id;})==1);
    std::array<std::uint8_t,24> expected{};for(unsigned i=0;i<24;++i)expected[i]=static_cast<std::uint8_t>(mem.read(obj+i,1));
    CHECK(mem.read(obj,4)==UINT32_MAX && !mem.read(obj+4,4));expected[3]=0xfe;
    p.pc=0x128b4;p.lr=ret;unsigned steps=0;
    for(;steps<100 && p.pc!=ret;++steps){r=proc.run(p,mem,1);CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1);}
    CHECK(steps<100 && p.pc==ret && p.gpr[1]==sp && p.gpr[2]==toc && !p.gpr[3] && proc.import_calls()==imports+1);
    const auto rest=proc.lwmutex_queues();CHECK(rest.size()+1==queues.size());
    for(const auto& q:queues) if(q.control!=obj) CHECK(std::count_if(rest.begin(),rest.end(),[&](const auto& a){
        return a.control==q.control && a.id==q.id && a.attribute==q.attribute && a.name_be==q.name_be;})==1);
    for(unsigned i=0;i<24;++i)CHECK(mem.read(obj+i,1)==expected[i]);
    std::cout<<"after 2653 natural steps at main, ISOLATED _Once_dtor steps="<<steps<<" guest_ctrl=0x"<<std::hex<<obj
             <<" opaque_id=0x"<<id<<" owner_after=0x"<<mem.read(obj,4)<<" back_pc=0x"<<p.pc
             <<std::dec<<" real_queues="<<queues.size()<<"->"<<rest.size()<<" preserved_sp_toc=1 stdout="<<proc.tty().size()<<"\n";
}
