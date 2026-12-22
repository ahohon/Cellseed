#include "cellseed/lv2.hpp"
#include <iostream>
#include <stdexcept>
using namespace cellseed;
namespace {
void require(bool ok,const char* why){if(!ok) throw std::runtime_error(why);}
void mapped_memory() {
    constexpr auto low=Memory::stack_begin,top=Memory::stack_end,sp=Memory::initial_sp;
    Memory m(32u<<20);std::uint32_t instruction=123;
    require(m.covers(0,4) && !m.covers(sp,8),"stack or null guard active before startup");
    const auto heap=m.allocate_pages(0x10000,0x10000);require(heap==0x30000000,"heap");
    m.write(heap,4,0x1234);m.write(0x1fd1000,4,5);m.write(0x1ff0000,4,6);
    require(m.map_main_stack() && !(sp&15) && top-sp==112 && m.covers(low,top-low),"stack");
    require(!m.covers(0,4) && !m.covers(4095,2) && m.covers(4096,1) && !m.fetch32(0,instruction),"null page");
    require(m.read(sp,8)==0 && m.read(top-8,8)==0 && m.read(low,8)==0,"fresh stack");
    require(!m.covers(low-1,2) && !m.covers(top-1,2) && !m.covers(top,1) &&
            !m.covers(UINT64_MAX,8) && !m.covers(low,UINT64_MAX),"guard overflow");
    require(m.covers(top,0) && !m.valid_output(top,4) && !m.valid_output(top-1,4) &&
            m.valid_output(low,4) && m.valid_output(top-8,8) && !m.valid_output(sp+1,8),"output permissions");
    require(m.data_prefix(low,top-low,false)==top-low && m.data_prefix(top-2,8,true)==2 &&
            !m.data_prefix(top,1,false) && !m.data_prefix(low-1,2,true) &&
            !m.data_prefix(1,1,false),"TTY/libc stack access or guard");
    m.write(top-2,2,0x4100);
    require(m.nul_within(top-2,2)==1 && !m.nul_within(top-2,3),"string bounds on stack");
    m.write(top-2,2,0);
    m.write(sp,8,UINT64_MAX);m.write(low,8,222);
    require(!m.copy_from(low,m,top-4,8) && m.read(low,8)==222,"partial read");
    require(!m.copy_from(top-4,m,sp,8) && !m.read(top-4,4),"partial write");
    require(m.copy_from(sp,m,heap,4) && m.read(sp,4)==0x1234,"heap to stack");
    require(!m.map_main_stack() && m.read(sp,4)==0x1234 && !m.free_pages(low),"repeat mapping/heap free");
    require(m.read(0x1fd1000,4)==5 && m.read(0x1ff0000,4)==6 && m.free_pages(heap),"TLS/import/heap overlap");
    m.write(low,4,0x60000000);require(!m.fetch32(low,instruction) && instruction==123,"NX fetch");
    Ppu p;p.pc=low;require(p.run(m,1).reason==Stop::memory && p.pc==low,"executed stack");
    // stdu must not update r1 if its 8-byte write faults below the stack.
    p.pc=0x10000;p.gpr[1]=low;m.write(p.pc,4,0xf821ff91);const auto r=p.run(m,1);
    require(r.reason==Stop::memory && r.retired==0 && p.gpr[1]==low && m.read(low,4)==0x60000000,"partial fault");
}
void arguments() {
    using SV=std::string_view;
    Memory m(32u<<20);Ppu p;p.gpr[1]=Memory::initial_sp;
    const std::array<SV,2> args{"app",""}, env{"A=hello","B=world"};
    require(!install_entry_arguments(p,m,args,env),"arguments outside mapped stack");
    require(m.map_main_stack(),"stack");
    auto fresh=p;for(std::size_t i=0;i<32;++i) if(i!=1) fresh.gpr[i]=0x1234+i;
    fresh.lr=0x123;fresh.ctr=0xaabbccdd;fresh.xer=0xc0000044;fresh.cr=0xabcdef12;
    const auto top=Memory::stack_end;
    // Refuse malformed/oversize input without changing registers or guest bytes.
    std::string huge(1025,'X'),one_k(1024,'x');
    std::array<SV,4> bad_total{one_k,one_k,one_k,one_k};std::array<SV,33> many{};
    const std::array<SV,1> nul{SV("a\0b",3)},large{huge};
    p=fresh;m.write(top-8,8,UINT64_MAX);m.write(top-256,8,UINT64_MAX);
    for(std::span<const SV> invalid:{std::span<const SV>(nul),std::span<const SV>(large),
                                     std::span<const SV>(bad_total),std::span<const SV>(many)}) {
        require(!install_entry_arguments(p,m,args,invalid) && p.gpr==fresh.gpr &&
                m.read(top-8,8)==UINT64_MAX && m.read(top-256,8)==UINT64_MAX,"failed update");
    }
    require(install_entry_arguments(p,m,args,env),"valid arguments");
    const auto base=p.gpr[4],ev=p.gpr[5];
    require(p.gpr[3]==2 && p.gpr[6]==2 && base==p.gpr[1]+112 && !(base%16) && ev==base+24,"startup registers");
    require(!m.read(base+16,8) && !m.read(ev+16,8) && !m.read(p.gpr[1],8),"terminating pointers/back chain");
    for(unsigned i=0;i<4;++i) {
        const auto text=i<2?args[i]:env[i-2];
        const auto slot=i<2?base+8*i:ev+8*(i-2);
        const auto ptr=m.read(slot,8);
        require(ptr>=ev+24 && ptr<top && !(ptr%16) && !m.read(slot,4) && m.read(slot+4,4)==ptr,
                "pointer must be aligned BE-u64, low word at +4, into real stack bytes");
        for(std::size_t k=0;k<text.size();++k) require(m.read(ptr+k,1)==static_cast<unsigned char>(text[k]),"wrong string");
        require(!m.read(ptr+text.size(),1),"missing NUL");
    }
    for(unsigned i=0;i<32;++i) if(i!=1 && !(i>=3&&i<=6)) require(p.gpr[i]==fresh.gpr[i],"clobbered register");
    require(p.cr==fresh.cr && p.xer==fresh.xer && p.lr==fresh.lr && p.ctr==fresh.ctr,"clobbered control");
    const auto old=p;require(!install_entry_arguments(p,m,args,{}) && p.gpr==old.gpr,"repeat installation");
    Memory empty(32u<<20);require(empty.map_main_stack(),"empty stack");p=fresh;
    require(install_entry_arguments(p,empty,{},{}),"empty vectors");
    require(!p.gpr[3] && !p.gpr[6] && p.gpr[4]==top-16 && p.gpr[5]==top-8 &&
            !empty.read(p.gpr[4],8) && !empty.read(p.gpr[5],8) && (p.gpr[1]%16==0),"invalid empty arrays");
}
}
int main(){try{mapped_memory();arguments();std::cout<<"bounded stack, protected pages, heap isolation, NX and stdu atomicity passed\n";}
catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
