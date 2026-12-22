#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>

using namespace cellseed;
using U=std::uint64_t;
using Bytes=std::vector<std::uint8_t>;
#define CHECK(b) do{if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
struct T {
    Memory m{1u<<25}; Lv2Process proc; Ppu p;
    T(const Bytes& b){CHECK(load_elf(b,m));CHECK(proc.imports().bind(b,m).empty());}
    Result call(Ppu& cpu,unsigned i,U a,U arg=0) {
        cpu.pc=m.read(m.read(0x23000+4*i,4),4);cpu.gpr[3]=a;cpu.gpr[4]=arg;
        return proc.run(cpu,m,1).cpu;
    }
    void ok(unsigned i,U a,U arg=0,U rc=0){CHECK(call(p,i,a,arg).reason==Stop::budget && p.gpr[3]==rc);}
    void create(U a,bool recursive=true) {
        m.write(0x23020,4,1);m.write(0x23024,4,recursive?0x10:0x20);
        m.write(a+20,4,0xdecade10);ok(0,a,0x23020);
    }
    Bytes snapshot(U a){Bytes b;for(unsigned i=0;i<24;++i)b.push_back(static_cast<std::uint8_t>(m.read(a+i,1)));return b;}
};
constexpr U obj=0x23040,free_owner=UINT32_MAX,tid=Lv2Process::main_thread_id;
constexpr U perm=0xffffffff80010009ull,deadlock=0xffffffff80010008ull,overflow=0xffffffff80010011ull;
void recursive_and_independent(const Bytes& b) {
    T t(b);const auto a=t.m.allocate_pages(65536,65536);CHECK(a);t.create(a);t.create(obj,false);
    const auto init=t.snapshot(a);t.ok(1,a,UINT64_MAX);t.ok(1,obj,0);CHECK(t.m.read(a,4)==tid && t.m.read(obj,4)==tid);
    for(unsigned i=1;i<=200;++i){t.ok(1,a,65536);CHECK(t.m.read(a+12,4)==i);}
    const auto before=t.snapshot(obj);t.ok(1,obj,1,deadlock);CHECK(t.snapshot(obj)==before);
    for(unsigned i=200;i!=0;--i){t.ok(2,a);CHECK(t.m.read(a+12,4)==i-1 && t.m.read(a,4)==tid);}
    t.ok(2,a);CHECK(t.snapshot(a)==init);t.ok(2,a,0,perm);CHECK(t.snapshot(a)==init);
    CHECK(t.m.read(obj,4)==tid && t.proc.clock_us()==0);t.ok(2,obj);CHECK(t.m.read(obj,4)==free_owner);
}
void implicit_guest_owner_overflow(const Bytes& b) {
    T t(b);t.create(obj);t.ok(1,obj);
    t.m.write(obj+12,4,UINT32_MAX);auto state=t.snapshot(obj);
    t.ok(1,obj,0,overflow);CHECK(t.snapshot(obj)==state);
    t.ok(2,obj);CHECK(t.m.read(obj,4)==tid && t.m.read(obj+12,4)==UINT32_MAX-1);
}
void rejects_nonlocal_states_and_foreign_control(const Bytes& b) {
    for(unsigned i=0;i<10;++i) {
        T t(b);t.create(obj,i!=7);U dest=obj;unsigned kind=1;
        switch(i){
        case 0:t.m.write(obj,4,3);break; case 1:t.m.write(obj+4,4,2);break;
        case 2:t.m.write(obj+12,4,1);break; case 3:t.m.write(obj+16,4,0x950000ef);break;
        case 4:t.m.write(obj+8,4,0x22);break;
        case 5:dest+=24;t.m.copy(dest,t.snapshot(obj));break;
        case 6:t.m.write(obj,4,0xfffffffdu);kind=2;break;
        case 7:t.m.write(obj,4,tid);t.m.write(obj+12,4,9);break;
        case 8:t.m.write(obj,4,0xfffffffeu);break;case 9:dest=obj+8;break;
        }
        auto before=t.snapshot(obj),sample=t.snapshot(dest);
        CHECK(t.call(t.p,kind,dest,2500).reason==Stop::model_limit);
        CHECK(t.snapshot(obj)==before && t.snapshot(dest)==sample && t.proc.clock_us()==0);
        CHECK(t.proc.run(t.p,t.m,16).cpu.retired==0);
    }
}
void bad_pointers_and_separate_cpu(const Bytes& b) {
    for(unsigned i=0;i<7;++i) {
        T t(b);auto heap=t.m.allocate_pages(65536,65536);CHECK(heap);t.create(obj);
        auto unchanged=t.snapshot(obj);U dest=0;
        switch(i){
        case 0:dest=0;break;case 1:dest=obj+1;break;case 2:dest=obj+(U{1}<<32);break;
        case 3:dest=heap+65520;break;case 4:dest=0x18000;break;case 5:dest=PrxImports::arena;break;
        case 6:dest=heap;CHECK(t.m.free_pages(heap));break;
        }
        CHECK(t.call(t.p,1,dest).reason==Stop::memory && t.snapshot(obj)==unchanged);
    }
    for(unsigned i=0;i<3;++i) {
        T t(b);t.create(obj);auto unchanged=t.snapshot(obj);Ppu other;
        CHECK(t.call(other,i,obj,0x23020).reason==Stop::model_limit && t.snapshot(obj)==unchanged);
    }
}
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in.good());
    const Bytes b{std::istreambuf_iterator<char>(in),{}};
    recursive_and_independent(b);implicit_guest_owner_overflow(b);
    rejects_nonlocal_states_and_foreign_control(b);bad_pointers_and_separate_cpu(b);
    std::cout<<"4/4 PRX local locking unit cases passed\n";
}
