#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <iostream>

using namespace cellseed;
using U=std::uint64_t;
#define CHECK(b) do{if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
struct T {
    Memory m{0x1000}; Lv2Process proc; Ppu p;
    T(){m.set_image_writable({{0x100,16}});m.write(0,4,0x44000002);}
    Lv2Result query(U out){p.pc=0;p.gpr[11]=352;p.gpr[3]=out;return proc.run(p,m,1);}
    void verify(U out,U total,U left) {
        const auto r=query(out);CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1 && p.gpr[3]==0);
        CHECK(m.read(out,4)==total && m.read(out+4,4)==left);
    }
};
constexpr U page=65536, total=64*page;
void live_accounting_counts_interior_pages() {
    T t;t.m.write(0x100,4,0x01020304);t.m.write(0x10c,4,0xfeedface);
    t.verify(0x104,total,total);
    const auto a=t.m.allocate_pages(3*page,page),b=t.m.allocate_pages(16*page,16*page);
    CHECK(a && b);t.verify(0x104,total,total-19*page);CHECK(!t.m.free_pages(a+page));
    CHECK(!t.m.allocate_pages(100*page,page));t.verify(0x104,total,total-19*page);
    CHECK(t.m.free_pages(a));t.verify(0x104,total,total-16*page);
    CHECK(t.m.free_pages(b));t.verify(0x104,total,total);
    CHECK(t.m.read(0x100,4)==0x01020304 && t.m.read(0x10c,4)==0xfeedface);
}
void fragmented_free_bytes_not_largest_run_and_high_heap_output() {
    T t;std::array<std::uint32_t,64> addresses{};
    for(auto& a:addresses){a=t.m.allocate_pages(page,page);CHECK(a);}
    t.verify(addresses[1]+4,total,0);
    for(unsigned i=0;i<64;i+=2)CHECK(t.m.free_pages(addresses[i]));
    CHECK(!t.m.allocate_pages(2*page,page));
    t.verify(addresses[1]+page-8,total,total/2);
    t.verify(0x104,total,total/2);
}
void invalid_output_is_not_partially_written() {
    for(unsigned which=0;which<8;++which) {
        T t;t.m.write(0x108,8,0x67dc96f13525bc99ull);const auto a=t.m.allocate_pages(page,page);CHECK(a);
        t.m.write(a+page-4,4,0xfe25ab99);U out=0x10c;
        switch(which){case 0: break;case 1:out=0;break;case 2:out=0x105;break;
        case 3:out=0x104+(U{1}<<32);break; case 4:out=a+page-4;break;
        case 5:out=UINT64_MAX;break;case 6:out=0x80;t.m.set_image_readable({{0x80,8}});break;
        case 7:CHECK(t.m.free_pages(a));out=a;break;}
        const auto r=t.query(out);CHECK(r.cpu.reason==Stop::memory && r.syscall==352 && t.p.gpr[3]==out);
        CHECK(t.m.read(0x108,8)==0x67dc96f13525bc99ull);
        if(which!=7)CHECK(t.m.read(a+page-4,4)==0xfe25ab99);
        CHECK(t.proc.run(t.p,t.m,10).cpu.retired==0);
    }
}
int main(){live_accounting_counts_interior_pages();fragmented_free_bytes_not_largest_run_and_high_heap_output();
           invalid_output_is_not_partially_written();std::cout<<"3/3 LV2 memory-budget cases passed\n";}
