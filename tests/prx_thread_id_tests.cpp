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
    Result call(Ppu& cpu,U out) {cpu.pc=m.read(m.read(0x23008,4),4);cpu.gpr[3]=out;return proc.run(cpu,m,1).cpu;}
};
void stable_big_endian_and_permissions(const Bytes& b){
    T t(b);const auto a=t.m.allocate_pages(65536,65536);CHECK(a);U addr=0x23020;
    for(unsigned i=0;i<8;++i){
        t.m.write(addr-1,1,0x84);t.m.write(addr,8,UINT64_MAX);t.m.write(addr+8,1,0x97);
        t.p.gpr[13]=0xbadc0deull+i;CHECK(t.call(t.p,addr).reason==Stop::budget && t.p.gpr[3]==0);
        for(unsigned j=0;j<7;++j)CHECK(t.m.read(addr+j,1)==0);
        CHECK(t.m.read(addr+7,1)==1 && t.m.read(addr-1,1)==0x84 && t.m.read(addr+8,1)==0x97);
        CHECK(t.p.gpr[13]==0xbadc0deull+i);addr=(i%2)?0x23020:a+65520;
    }
}
void bad_windows_never_write(const Bytes& b){
    for(unsigned i=0;i<9;++i){
        T t(b);const auto a=t.m.allocate_pages(65536,65536);CHECK(a);
        t.m.write(0x23020,8,0xfab12345aabbcc00ull);t.m.write(a+65528,8,0xaabbccddee011234ull);
        U ptr=0;switch(i){
        case 0:ptr=0;break;case 1:ptr=0x23024;break;case 2:ptr=0x23020+(U{1}<<32);break;
        case 3:ptr=0x18000;break;case 4:ptr=PrxImports::arena;break;case 5:ptr=a+65532;break;
        case 6:ptr=0x23020;t.m.set_image_writable({{ptr,4}});break;
        case 7:ptr=a;CHECK(t.m.free_pages(a));break;
        case 8:ptr=0xfffffffffffffff8ull;break;}
        auto r=t.call(t.p,ptr);CHECK(r.reason==Stop::memory && r.retired==1 && t.p.gpr[3]==ptr);
        CHECK(t.m.read(0x23020,8)==0xfab12345aabbcc00ull);
        if(i!=7)CHECK(t.m.read(a+65528,8)==0xaabbccddee011234ull);
        CHECK(t.proc.run(t.p,t.m,3).cpu.retired==0);
    }
}
void cannot_switch_cpu_to_manufacture_a_thread(const Bytes& b) {
    T t(b);t.p.pc=0x18000;CHECK(t.proc.run(t.p,t.m,1).cpu.reason==Stop::budget);
    t.m.write(0x23020,8,UINT64_MAX);Ppu other;
    CHECK(t.call(other,0x23020).reason==Stop::model_limit && other.gpr[3]==0x23020);
    CHECK(t.m.read(0x23020,8)==UINT64_MAX);
    T fresh(b);Ppu poll;CHECK(fresh.proc.run(poll,fresh.m,0).cpu.retired==0);
    CHECK(fresh.call(fresh.p,0x23020).reason==Stop::budget && fresh.p.gpr[3]==0);
    CHECK(fresh.m.read(0x23020,8)==Lv2Process::main_thread_id);
}
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in.good());
    const Bytes b{std::istreambuf_iterator<char>(in),{}};
    stable_big_endian_and_permissions(b);bad_windows_never_write(b);cannot_switch_cpu_to_manufacture_a_thread(b);
    std::cout<<"3/3 PPU thread ID unit cases passed\n";
}
