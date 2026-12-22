#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <cstdlib>
using namespace cellseed;
#define CHECK(x) do {if(!(x)){std::cerr<<__LINE__<<": " #x "\n";std::abort();}}while(false)
int main(int argc,char**argv){
    // This optional *verification* executable is for the pinned 89,100-byte
    // public fixture only. Verify its SHA-256 as documented before running it.
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary|std::ios::ate);
    CHECK(in.good() && in.tellg()==89100);in.seekg(0);
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in),{}};
    Memory mem(1u<<25);auto elf=load_elf(bytes,mem,{false,true});CHECK(elf && elf.tls);
    Lv2Process proc(elf.tls);CHECK(proc.imports().bind(bytes,mem,true).empty());CHECK(mem.map_main_stack());
    Ppu p;p.pc=0x172b0;p.gpr[1]=Memory::initial_sp;p.gpr[2]=elf.toc;
    p.gpr[3]=Memory::initial_sp-0x40;const auto ctrl=p.gpr[3];
    // Load the historical allocator attribute pointer from the unmodified ELF TOC,
    // just as lwz r4,-32432(r2) preceding this call does.
    const auto attr=mem.read(elf.toc-32432,4);p.gpr[4]=attr;
    const auto policy=mem.read(attr,4), recursion=mem.read(attr+4,4);
    std::cout<<"profile=isolated-call-site not-a-boot start=0x"<<std::hex<<p.pc
             <<" target=0x18788 attr=0x"<<attr<<" protocol="<<policy<<" recursion=0x"<<recursion<<std::endl;
    CHECK(mem.read(p.pc,4)==0x480014d9 && proc.imports().count()==12);
    auto r=proc.run(p,mem,12);
    std::cout<<"stop="<<name(r.cpu.reason)<<" next=0x"<<std::hex<<p.pc<<" r3=0x"<<p.gpr[3]
             <<" saved-toc=0x"<<p.gpr[2]<<" owner-and-waiters=0x"<<mem.read(ctrl,8)
             <<" attributes=0x"<<mem.read(ctrl+8,4)<<" id=0x"<<mem.read(ctrl+16,4)
             <<" retired="<<std::dec<<r.cpu.retired<<" import_calls="<<proc.import_calls()
             <<" queues="<<proc.lwmutex_queues().size()<<" candidates="<<proc.imports().known_count(true)<<"/12"<<std::endl;
    CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==12 && p.pc==0x172b8 && proc.import_calls()==1 && !p.gpr[3]);
    CHECK(proc.imports().known_count(true)>=3 && proc.lwmutex_queues().size()==1 && p.gpr[2]==elf.toc);
    CHECK(mem.read(ctrl,8)==0xffffffff00000000ull && mem.read(ctrl+8,4)==(policy|recursion));
    CHECK(mem.read(ctrl+16,4)==proc.lwmutex_queues().front().id);
}
