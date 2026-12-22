#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>

using namespace cellseed;
using U=std::uint64_t;
using Bytes=std::vector<std::uint8_t>;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": " #x "\n";std::abort();}}while(false)
struct T {
    Memory m{1u<<25}; Lv2Process proc; Ppu p;
    T(const Bytes& b){CHECK(load_elf(b,m));CHECK(proc.imports().bind(b,m).empty());}
    Result call(unsigned index,U arg) {
        p.pc=m.read(m.read(0x23000+4*index,4),4);p.gpr[3]=arg;
        return proc.run(p,m,1).cpu;
    }
    void ok(unsigned index,U a){CHECK(call(index,a).reason==Stop::budget && p.gpr[3]==a);}
};
void bounded_first_registration(const Bytes& b) {
    T h(b);h.ok(0,0);h.ok(1,0);CHECK(h.proc.exitspawn_descriptors()[0]==0 && h.proc.exitspawn_descriptors()[1]==0);
    h.ok(1,0x181e8);h.ok(0,0x181e0);
    for(unsigned i=0;i<64;++i) {
        h.ok(0,i%2?0x181e8:UINT64_MAX);h.ok(1,i%2?0:0x181e0);
    }
    CHECK(h.proc.exitspawn_descriptors()[0]==0x181e0 && h.proc.exitspawn_descriptors()[1]==0x181e8);
    CHECK(h.m.read(0x181e0,8)==0x0001820000001234ull);
}
void rejects_bad_descriptor_or_target(const Bytes& b) {
    for(unsigned i=0;i<13;++i) {
        T t(b);const auto a=t.m.allocate_pages(0x10000,0x10000);CHECK(a);U ptr=0x23020;
        t.m.write(ptr,4,0x18200);t.m.write(ptr+4,4,0);
        Stop want=Stop::model_limit;
        switch(i){
        case 0:ptr=0x100023020ull;want=Stop::memory;break;
        case 1:ptr+=1;want=Stop::memory;break;case 2:ptr=0x23ffc;want=Stop::memory;break;
        case 3:ptr=1;want=Stop::memory;break;case 4:t.m.write(ptr,4,0);break;
        case 5:t.m.write(ptr,4,0x18202);break; case 6:t.m.write(ptr,4,0x23020);break;
        case 7:t.m.write(ptr,4,PrxImports::arena+8);break;
        case 8:t.m.write(ptr,4,a);break;case 9:t.m.write(ptr+4,4,0xabcd);break;
        case 10:ptr=a+65532;want=Stop::memory;break;
        case 11:CHECK(t.m.free_pages(a));ptr=a;want=Stop::memory;break;
        case 12:t.m.write(ptr,4,0x18400);break; // just beyond file-backed executable bytes
        }
        t.ok(1,0x181e8);CHECK(t.call(0,ptr).reason==want);
        CHECK(!t.proc.exitspawn_descriptors()[0] && t.proc.exitspawn_descriptors()[1]==0x181e8);
        CHECK(t.p.gpr[3]==ptr && t.proc.run(t.p,t.m,9).cpu.retired==0);
    }
}
void stores_guest_address_not_native_function_or_copy(const Bytes& b) {
    T h(b);const auto a=h.m.allocate_pages(0x10000,0x10000);CHECK(a);
    h.m.write(a+4,4,0x183fc);h.m.write(a+8,4,0x40000000);h.ok(0,a+4); // 4-aligned, biased TOC
    CHECK(h.proc.exitspawn_descriptors()[0]==a+4);h.m.write(a+4,4,0x18220);
    h.ok(1,a+4);CHECK(h.proc.exitspawn_descriptors()[1]==a+4);
    CHECK(!h.proc.imports().callback_target(0x100018200ull));
    CHECK(h.m.free_pages(a)); // registration does not pin memory or grant it execute permission
    CHECK(h.proc.exitspawn_descriptors()[0]==a+4 && !h.m.data_prefix(a+4,8,false));
}
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in.good());
    const Bytes b{std::istreambuf_iterator<char>(in),{}};
    bounded_first_registration(b);rejects_bad_descriptor_or_target(b);stores_guest_address_not_native_function_or_copy(b);
    std::cout<<"3/3 PRX exitspawn registration unit cases passed\n";
}
