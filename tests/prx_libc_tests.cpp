#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>

using namespace cellseed;
using U=std::uint64_t;
using Bytes=std::vector<std::uint8_t>;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": " #x "\n";std::abort();}}while(false)
struct Test {
    Memory m{1u<<25}; Lv2Process proc; Ppu p;
    Test(const Bytes& b){CHECK(load_elf(b,m)); CHECK(proc.imports().bind(b,m).empty());}
    Result call(unsigned index,U a,U src=0,U n=0) {
        p.gpr[3]=a; p.gpr[4]=src; p.gpr[5]=n;
        p.pc=m.read(m.read(0x23000+4*index,4),4);
        return proc.run(p,m,1).cpu;
    }
    void ok(unsigned index,U a,U src,U n,U expected){
        CHECK(call(index,a,src,n).reason==Stop::budget && p.gpr[3]==expected);
    }
};
void overlap_both_directions_randomized(const Bytes& b){
    Test h(b); const auto a=h.m.allocate_pages(65536,65536);CHECK(a);
    Bytes v(64);for(unsigned i=0;i<v.size();++i)v[i]=static_cast<std::uint8_t>(i*31+1);
    h.m.copy(a,v);
    unsigned seed=16391;
    auto random=[&](){seed=1664525u*seed+1013904223;return seed>>8;};
    for(unsigned k=0;k<200;++k) {
        const auto n=random()%32,src=random()%(64-n),dst=random()%(64-n);
        const Bytes snapshot=v;
        std::copy_n(snapshot.begin()+src,n,v.begin()+dst);
        h.ok(1,a+dst,a+src,n,a+dst);
        for(unsigned i=0;i<v.size();++i)CHECK(h.m.read(a+i,1)==v[i]);
    }
    h.ok(1,a,a,8,a);
    CHECK(h.call(0,a,a,1).reason==Stop::model_limit);
}
void copy_never_writes_a_prefix_on_failure(const Bytes& b){
    for(unsigned which=0;which<8;++which) {
        Test h(b);auto first=h.m.allocate_pages(65536,65536);CHECK(first);
        h.m.write(first+65532,4,0xcacacaca);h.m.write(0x23020,8,0xdeadbeefdeadbeefull);
        U dst=0x23020,src=first+65532,n=8;
        switch(which){
        case 0: break; // source ends in a hole
        case 1: dst=first+65532;src=0x23020;break; // destination ends in a hole
        case 2: dst=0x181e0;src=0x23020;break; // RX not writable
        case 3: dst=0x23020;src=0x18090+0x100000000ull;break; // no truncation
        case 4: dst=PrxImports::arena;src=0x23020;break; // no HLE self-patching
        case 5: dst=0x23020;src=1;break; // flat but unmapped
        case 6: dst=0;src=first; n=0;break; // policy for NULL, zero length
        case 7: dst=first;src=0;n=0;break;
        }
        CHECK(h.call(1,dst,src,n).reason==Stop::memory);
        CHECK(h.m.read(0x23020,8)==0xdeadbeefdeadbeefull && h.m.read(first+65532,4)==0xcacacaca);
        CHECK(h.m.read(0x181e0,4)==0x41424344 && h.p.gpr[3]==dst);
        CHECK(h.proc.run(h.p,h.m,9).cpu.retired==0);
    }
}
void adjacent_pages_and_freed_holes(const Bytes& b){
    Test h(b);auto a=h.m.allocate_pages(65536,65536);auto b2=h.m.allocate_pages(65536,65536);
    CHECK(a && b2==a+65536);
    h.ok(0,b2-3,0x181e0,6,b2-3);h.ok(2,b2-3,0,0,4);
    h.ok(1,0x23031,b2-3,5,0x23031);CHECK(h.m.read(0x23031,4)==0x41424344);
    h.ok(0,b2-1,b2,0,b2-1); // zero bytes with valid interior pointers
    h.ok(2,a,0,0,0); // empty string
    h.m.write(b2-1,1,'X');
    CHECK(h.m.free_pages(b2));CHECK(h.call(2,b2-1).reason==Stop::memory);
    CHECK(h.p.gpr[3]==b2-1);
}
void declared_image_permissions_and_boundary_nul(const Bytes& b){
    Test h(b); h.ok(2,0x181e0,0,0,4); // read-only constant source is legal
    h.m.write(0x23ffe,2,0x4100);
    h.ok(2,0x23ffe,0,0,1); // NUL at final accessible byte
    h.m.write(0x23fff,1,1);
    CHECK(h.call(2,0x23ffe).reason==Stop::memory);
    Test h2(b);CHECK(h2.call(2,0).reason==Stop::memory);
}
void per_call_and_process_limits(const Bytes& b){
    constexpr auto max=Lv2Process::libc_call_limit;
    { Test h(b);auto a=h.m.allocate_pages(2*max,65536);CHECK(a);
      h.m.copy(a,Bytes(max,'A'));h.m.write(a+max-1,1,0);
      h.ok(2,a,0,0,max-1); // includes terminator within cap
      h.m.write(a+max-1,1,'A');CHECK(h.call(2,a).reason==Stop::model_limit); }
    { Test h(b);auto a=h.m.allocate_pages(2*max,65536);CHECK(a);
      h.m.write(a,1,123);CHECK(h.call(0,a,a+max,max+1).reason==Stop::model_limit);
      CHECK(h.m.read(a,1)==123); }
    { Test h(b);auto a=h.m.allocate_pages(2*max,65536);CHECK(a);
      for(U k=0;k<Lv2Process::libc_process_limit/max;++k)h.ok(0,a,a+max,max,a);
      h.ok(0,a,a,0,a);
      CHECK(h.call(0,a,a+max,1).reason==Stop::model_limit); }
}
void adjacent_elf_permissions_and_large_arguments(const Bytes& b){
    Test h(b);
    h.m.set_image_readable({{0x23020,3},{0x23023,4}});
    h.m.set_image_writable({{0x23040,2},{0x23042,2},{0x23045,2}});
    h.m.write(0x23020,8,0x4142434445460000ull);
    h.ok(2,0x23020,0,0,6);h.ok(0,0x23040,0x23021,4,0x23040);
    CHECK(h.m.read(0x23040,4)==0x42434445);
    CHECK(h.call(1,0x23040,0x23020,5).reason==Stop::memory);
    CHECK(h.m.read(0x23040,4)==0x42434445);
    Test wide(b);CHECK(wide.call(0,0x23020,0x181e0,UINT64_MAX).reason==Stop::model_limit);
    Test adjacent(b);adjacent.ok(0,0x23024,0x23020,4,0x23024); // touching is not overlap
}
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary); CHECK(in.good());
    const Bytes b{std::istreambuf_iterator<char>(in),{}};
    overlap_both_directions_randomized(b);copy_never_writes_a_prefix_on_failure(b);
    adjacent_pages_and_freed_holes(b);declared_image_permissions_and_boundary_nul(b);
    per_call_and_process_limits(b);adjacent_elf_permissions_and_large_arguments(b);
    std::cout<<"6/6 PRX memory/string unit cases passed\n";
}
