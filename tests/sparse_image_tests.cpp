#include "cellseed/cpu.hpp"
#include <cstdlib>
#include <iostream>
#include <stdexcept>
using namespace cellseed;
unsigned checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
int main(){
    Memory m(1u<<25),other(256u*1024u);
    constexpr std::uint32_t ro=0x10000000,rw=0x10010000;
    m.write(0x10000,4,0xaabbccddu);
    auto region=[](std::uint32_t base,bool writable,unsigned size){
        return SparseImageRegion{base,writable,std::vector<std::uint8_t>(size,0x5a)};
    };
    CHECK(!m.install_sparse_image({region(ro,true,0)}));
    CHECK(!m.install_sparse_image({region(ro+1,true,16)}));
    CHECK(!m.install_sparse_image({region(ro-0x10000,true,16)}));
    CHECK(!m.install_sparse_image({region(Memory::sparse_image_end,true,16)}));
    CHECK(!m.install_sparse_image({region(rw,true,16),region(ro,false,16)}));
    CHECK(!m.install_sparse_image({region(ro,false,0x10001),region(rw,true,16)}));
    CHECK(!m.has_sparse_image() && !m.covers(ro,1) && m.read(0x10000,4)==0xaabbccddu);
    CHECK(m.install_sparse_image({region(ro,false,16),region(rw,true,32)}));
    CHECK(m.has_sparse_image() && m.size()==(1u<<25) && m.matches_sparse_image(ro,16,false) &&
        m.matches_sparse_image(rw,32,true) && !m.matches_sparse_image(rw,16,true) &&
        !m.matches_sparse_image(ro,16,true));
    CHECK(!m.install_sparse_image({region(ro,false,16)}));
    CHECK(m.read(ro,4)==0x5a5a5a5au && m.read(rw,4)==0x5a5a5a5au);
    CHECK(m.covers(ro,16) && m.covers(ro+16,0) && !m.covers(ro+16,1) && !m.covers(ro+12,8));
    CHECK(!m.covers(ro,0x10020) && !m.covers(ro+0x8000,1));
    CHECK(m.data_prefix(ro+4,99,false)==12 && m.data_prefix(ro,16,true)==0 &&
        m.data_prefix(rw,99,true)==32 && m.data_prefix(ro+16,1,false)==0);
    CHECK(!m.valid_output(ro,4) && m.valid_output(rw,4) && !m.valid_output(rw+32,4));
    std::uint32_t word=0;CHECK(!m.fetch32(ro,word) && !m.fetch32(rw,word));
    auto refusals=0;
    try{m.write(ro,4,0);}catch(const std::out_of_range&){++refusals;}
    try{m.clear(ro,16);}catch(const std::out_of_range&){++refusals;}
    const std::array<std::uint8_t,4> zero{};
    try{m.copy(ro,zero);}catch(const std::out_of_range&){++refusals;}
    CHECK(refusals==3 && m.read(ro,4)==0x5a5a5a5au);
    CHECK(!m.copy_from(ro,m,rw,4) && !m.copy_from(rw,other,0,4) && !other.copy_from(0,m,ro,4));
    CHECK(m.copy_from(rw,m,ro,4) && m.read(rw,4)==m.read(ro,4));
    m.write(rw,4,0x01234567u);CHECK(m.read(rw,4)==0x01234567u);
    CHECK(m.copy_from(0x10000,m,rw,4) && m.read(0x10000,4)==0x01234567u);
    m.clear(rw,32);CHECK(m.read(rw,8)==0 && m.read(rw+24,8)==0 && m.nul_within(rw,32)==0);
    CHECK(m.user_memory_size().total==4u*1024*1024 && m.map_main_stack());
    const auto p=m.allocate_pages(0x10000,0x10000);CHECK(p==0x30000000u && m.covers(p,0x10000) &&
        m.covers(ro,16) && m.covers(rw,32));
    // Existing PPU interpreter catches Memory's out_of_range and reports
    // guest memory fault, rather than a host exception or partial store.
    m.write(0x10000,4,0xf8640000u); // std r3,0(r4)
    Ppu cpu;cpu.pc=0x10000;cpu.gpr[3]=0x1122334455667788ull;cpu.gpr[4]=ro;
    auto r=cpu.step(m);CHECK(r.reason==Stop::memory && r.retired==0 && m.read(ro,8)==0x5a5a5a5a5a5a5a5aull);
    cpu.gpr[4]=rw;cpu.pc=0x10000;r=cpu.step(m);
    CHECK(r.reason==Stop::running && r.retired==1 && m.read(rw,8)==0x1122334455667788ull);

    std::cout<<"bounded sparse static image memory checks="<<checks<<" default size unchanged\n";
}
