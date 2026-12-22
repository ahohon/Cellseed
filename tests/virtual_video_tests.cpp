#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;using U=std::uint64_t;using Bytes=std::vector<std::uint8_t>;
unsigned checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
struct T{
    Memory m{1u<<25}; Lv2Process proc; Ppu p;
    T(const Bytes& b){auto e=load_elf(b,m,{false,true});CHECK(e);CHECK(proc.enable_virtual_video());CHECK(proc.imports().bind(b,m,true).empty());}
    Result call(unsigned index,U a,U b,U c=0,U d=0) {
        p.pc=m.read(m.read(0x23000+4*index,4),4);p.gpr[3]=a;p.gpr[4]=b;p.gpr[5]=c;p.gpr[6]=d;
        return proc.run(p,m,1).cpu;
    }
};
constexpr U dst=0x23040,illegal=0xffffffff8002b222ull,device=0xffffffff8002b224ull,
    range=0xffffffff8002b223ull,mode=0xffffffff8002b226ull,config=0xffffffff8002b221ull;
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);Bytes b{std::istreambuf_iterator<char>(in),{}};
    for(unsigned i=0;i<20;++i){
        T t(b);t.m.write(dst,8,0x02000000abcdef01ull);t.m.write(dst+8,8,0xabcdef0000001400ull);
        t.m.write(dst+16,8,0xbeefdeadbeefdeadull);
        const auto h=t.m.allocate_pages(65536,65536);CHECK(h);
        t.m.write(h+65528,8,0xdeadbeefdeadbeefull);
        unsigned id=0;U a=0,c=dst,d=0,e=0;Stop want=Stop::memory;U rc=0;
        switch(i){
            case 0:c=0;want=Stop::budget;rc=illegal;break;
            case 1:a=1;want=Stop::budget;rc=device;break;
            case 2:d=1;want=Stop::budget;rc=device;break;
            case 3:c=dst+1;break;
            case 4:c=h+65528;break;
            case 5:c=0x18000;break;
            case 6:c=dst+(U{1}<<32);break;
            case 7:id=2;c=0;want=Stop::budget;rc=illegal;break;
            case 8:id=2;d=dst+16;want=Stop::model_limit;break;
            case 9:id=2;e=1;want=Stop::model_limit;break;
            case 10:id=2;t.m.write(dst+12,4,0);want=Stop::budget;rc=range;break;
            case 11:id=2;t.m.write(dst,1,0x92);want=Stop::budget;rc=config;break;
            case 12:id=2;t.m.write(dst,1,5);want=Stop::budget;rc=mode;break;
            case 13:id=2;t.m.write(dst+1,1,2);want=Stop::model_limit;break;
            case 14:id=2;t.m.write(dst+2,1,3);want=Stop::model_limit;break;
            case 15:id=2;t.m.write(dst+12,4,5116);want=Stop::model_limit;break;
            case 16:id=3;d=dst+12;break;
            case 17:id=3;d=0x18000;break;
            case 18:id=3;c=h+65528;break;
            case 19:id=2;c=h+65528;break;
        }
        const auto before=t.m.read(dst,8),tail=t.m.read(dst+8,8);
        const auto r=id==0?t.call(id,a,d,c,e):t.call(id,a,c,d,e);
        CHECK(r.reason==want);
        if(want==Stop::budget)CHECK(t.p.gpr[3]==rc);
        CHECK(t.m.read(dst,8)==before && t.m.read(dst+8,8)==tail && t.m.read(dst+16,8)==0xbeefdeadbeefdeadull);
        CHECK(t.m.read(h+65528,8)==0xdeadbeefdeadbeefull);
        const auto& v=*t.proc.virtual_video();CHECK(v.resolution==2 && v.pitch==5120 && v.aspect==2 && !v.state_queries && !v.configurations && !v.config_queries);
        CHECK(!t.proc.gcm_first_segment() && !t.proc.rsx_fifo_stats().publishes);
    }
    std::cout<<"20 virtual video negative cases, "<<checks<<" assertions passed\n";
}
