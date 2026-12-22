#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>

using namespace cellseed;
#define CHECK(b) do{if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
using Bytes=std::vector<std::uint8_t>;
void be(Bytes& b,std::size_t p,std::uint32_t x){
    for(int i=3;i>=0;--i){b.at(p+static_cast<std::size_t>(i))=static_cast<std::uint8_t>(x); x>>=8;}
}
void atomic_rejection(Bytes b) {
    // Third input entry alone is invalid. No write to the preceding valid slots,
    // descriptors or to the object registering HLE entries is allowed.
    be(b,0x308,0x23008);
    Memory m(1u<<25); CHECK(load_elf(b,m)); PrxImports pi;
    m.write(PrxImports::arena,8,0xaaaa5555ff00cc99ull);
    const auto old0=m.read(0x23000,8),old2=m.read(0x23008,4);
    CHECK(!pi.bind(b,m).empty()); CHECK(pi.count()==0 && pi.at_trap(PrxImports::arena+8)==nullptr);
    CHECK(m.read(0x23000,8)==old0 && m.read(0x23008,4)==old2);
    CHECK(m.read(PrxImports::arena,8)==0xaaaa5555ff00cc99ull);
}
void descriptors_and_exact_trap_pc(const Bytes& b) {
    Memory m(1u<<25); CHECK(load_elf(b,m)); PrxImports pi;
    CHECK(pi.bind(b,m).empty() && pi.count()==3 && pi.known_count()==1);
    const auto d=m.read(0x23008,4),entry=m.read(d,4);
    CHECK(m.read(d+4,4)==0 && m.read(entry,4)==0x44000002 && m.read(entry+4,4)==0x4e800020);
    CHECK(pi.at_trap(entry) && pi.at_trap(entry)->virtual_time());
    CHECK(pi.at_trap(entry+4)==nullptr && pi.at_trap(entry-8)==nullptr && pi.at_trap(UINT64_MAX)==nullptr);
    CHECK(!pi.at_trap(m.read(m.read(0x23000,4),4))->virtual_time());
    CHECK(!pi.bind(b,m).empty() && m.read(0x23008,4)==d); // no repeated patching
}
void traps_sticky_clock_narrows_and_raw_sc_unchanged(const Bytes& b) {
    Memory m(1u<<25); CHECK(load_elf(b,m)); Ppu p; Lv2Process proc;
    CHECK(proc.imports().bind(b,m).empty());
    p.pc=m.read(m.read(0x23008,4),4); p.gpr[3]=0x1234; p.gpr[11]=3;
    CHECK(proc.advance_to(UINT64_MAX));
    auto r=proc.run(p,m,1);
    CHECK(r.cpu.reason==Stop::model_limit && r.cpu.retired==1 && p.gpr[3]==0x1234);
    CHECK(proc.run(p,m,8).cpu.retired==0 && proc.import_calls()==1);
    Lv2Process unknown;
    // Without registering this PC it is an ordinary sc, not a reserved syscall ID.
    p.pc=PrxImports::arena+8; p.gpr[11]=811;
    CHECK(unknown.run(p,m,1).cpu.reason==Stop::unhandled_syscall);
}
int main(int argc,char** argv){
    CHECK(argc==2); std::ifstream f(argv[1],std::ios::binary);CHECK(f.good());
    Bytes b{std::istreambuf_iterator<char>(f),{}};
    atomic_rejection(b); descriptors_and_exact_trap_pc(b); traps_sticky_clock_narrows_and_raw_sc_unchanged(b);
    std::cout<<"3/3 PRX runtime unit cases passed\n";
}
