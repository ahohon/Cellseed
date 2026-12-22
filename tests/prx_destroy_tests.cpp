#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
using namespace cellseed;
using U=std::uint64_t;
using Bytes=std::vector<std::uint8_t>;
#define CHECK(b) do{if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
constexpr U obj=0x23040,attr=0x181e0,busy=0xffffffff8001000aull,invalid=0xffffffff80010002ull;
struct F {
    Memory m{1u<<25}; Lv2Process proc; Ppu p;
    F(const Bytes& b){CHECK(load_elf(b,m));CHECK(proc.imports().bind(b,m).empty());}
    Result call(unsigned index,U a,U arg=0,Ppu* other=nullptr) {
        auto& cpu=other?*other:p;cpu.pc=m.read(m.read(0x23000+4*index,4),4);cpu.gpr[3]=a;cpu.gpr[4]=arg;
        return proc.run(cpu,m,1).cpu;
    }
    void ok(unsigned index,U target,U expected=0){CHECK(call(index,target,index==0?attr:0).reason==Stop::budget && p.gpr[3]==expected);}
    Bytes snap(U a,unsigned n=24){Bytes b;for(unsigned i=0;i<n;++i)b.push_back(static_cast<std::uint8_t>(m.read(a+i,1)));return b;}
};
void all_slots_cut_middle_and_recreate(const Bytes& b){
    F f(b);std::set<U> minted;const auto base=f.m.allocate_pages(65536,65536);CHECK(base);
    for(unsigned i=0;i<Lv2Process::lwmutex_limit;++i){
        auto a=base+24*i;f.m.write(a+20,4,0xba110000+i);f.ok(0,a);
        CHECK(minted.insert(f.m.read(a+16,4)).second);
    }
    auto target=base+24*17;const auto left=f.snap(target-24),right=f.snap(target+24);
    for(unsigned n=0;n<200;++n) { // >64 total successful creations without reusing a token
        auto before=f.snap(target);CHECK(f.proc.lwmutex_queues().size()==64);
        f.ok(1,target);CHECK(f.proc.lwmutex_queues().size()==63);
        std::fill_n(before.begin(),3,0xff);before[3]=0xfe;CHECK(f.snap(target)==before);
        f.ok(1,target,invalid);f.ok(2,target,invalid);CHECK(f.snap(target)==before);
        f.ok(0,target);CHECK(minted.insert(f.m.read(target+16,4)).second);
        CHECK(f.snap(target-24)==left && f.snap(target+24)==right);
    }
    for(unsigned i=0;i<Lv2Process::lwmutex_limit;++i)f.ok(1,base+24*i);
    CHECK(f.proc.lwmutex_queues().empty());CHECK(f.m.free_pages(base));
}
void preserves_held_recursive_and_external_storage(const Bytes& b){
    F f(b);f.ok(0,obj);f.ok(2,obj);auto held=f.snap(obj);
    f.ok(1,obj,busy);CHECK(f.snap(obj)==held && f.proc.lwmutex_queues().size()==1);
    f.ok(2,obj);CHECK(f.m.read(obj+12,4)==1);held=f.snap(obj);f.ok(1,obj,busy);CHECK(f.snap(obj)==held);
    f.m.write(obj+12,4,0);f.m.write(obj,4,UINT32_MAX); // released by compatible guest-side code
    auto bytes=f.snap(obj);f.ok(1,obj);CHECK(f.proc.lwmutex_queues().empty());
    f.ok(0,obj);const auto live_id=f.m.read(obj+16,4);f.m.copy(obj,bytes); // stale token, same VA
    const auto exact=f.snap(obj);CHECK(live_id!=f.m.read(obj+16,4));
    CHECK(f.call(1,obj).reason==Stop::model_limit && f.proc.lwmutex_queues()[0].id==live_id);
    CHECK(f.snap(obj)==exact && f.proc.run(f.p,f.m,65536).cpu.retired==0);
}
void rejects_nonlocal_states_and_foreign_control(const Bytes& b){
    for(unsigned i=0;i<11;++i){
        F f(b);f.ok(0,obj);U dest=obj;Ppu worker;
        switch(i){
        case 0:f.m.write(obj,4,99);break;
        case 1:f.m.write(obj+4,4,1);break;
        case 2:f.m.write(obj+8,4,0x21);break;
        case 3:f.m.write(obj+12,4,2);break;
        case 4:f.m.write(obj+16,4,0x9500efef);break;
        case 5:dest+=24;f.m.copy(dest,f.snap(obj));break;
        case 6:f.m.write(obj,4,0xfffffffdu);break;
        case 7:f.m.write(obj,4,0xfffffffeu);break;
        case 8:dest+=24;break; // nothing created at this address
        case 9:f.ok(0,obj+24);f.m.write(obj+16,4,f.m.read(obj+40,4));break;
        case 10:break; // CPU switch
        }
        auto before=f.snap(obj,48);auto count=f.proc.lwmutex_queues().size();auto first=f.proc.lwmutex_queues()[0].id;
        CHECK(f.call(1,dest,0,i==10?&worker:nullptr).reason==Stop::model_limit);
        CHECK(f.snap(obj,48)==before && f.proc.lwmutex_queues().size()==count && f.proc.lwmutex_queues()[0].id==first);
    }
}
void bad_pointers_are_atomic(const Bytes& b){
    for(unsigned i=0;i<8;++i){
        F f(b);f.ok(0,obj);auto heap=f.m.allocate_pages(65536,65536);CHECK(heap);
        f.m.copy(heap+65520,Bytes(16,0x7d));U dest=0;
        switch(i){
        case 0:dest=0;break;case 1:dest=obj+4;break;case 2:dest=obj+(U{1}<<32);break;
        case 3:dest=0x23ff0;break;case 4:dest=0x18000;break;case 5:dest=PrxImports::arena;break;
        case 6:dest=heap+65520;break;case 7:dest=heap;CHECK(f.m.free_pages(heap));break;
        }
        auto before=f.snap(obj);auto id=f.proc.lwmutex_queues()[0].id;
        CHECK(f.call(1,dest).reason==Stop::memory && f.snap(obj)==before && f.p.gpr[3]==dest);
        CHECK(f.proc.lwmutex_queues().size()==1 && f.proc.lwmutex_queues()[0].id==id);
        if(i!=7)CHECK(f.snap(heap+65520,16)==Bytes(16,0x7d));
    }
}
void dead_owner_error_cannot_delete_a_live_queue(const Bytes& b){
    auto unlock=b;unlock[0x1d8]=0x1b;unlock[0x1d9]=0xc2;unlock[0x1da]=0x00;unlock[0x1db]=0xf4;
    F f(unlock);f.ok(0,obj);auto other=obj+24;f.ok(0,other);f.ok(1,other);
    auto live=f.snap(obj);
    f.m.write(other+16,4,f.m.read(obj+16,4)); // intentionally forged ID in dead guest storage
    auto dead=f.snap(other);f.ok(1,other,invalid);f.ok(2,other,0xffffffff80010009ull);
    CHECK(f.snap(obj)==live && f.snap(other)==dead && f.proc.lwmutex_queues().size()==1);
    CHECK(f.proc.lwmutex_queues()[0].control==obj);f.ok(1,obj);
}
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in.good());
    const Bytes b{std::istreambuf_iterator<char>(in),{}};
    all_slots_cut_middle_and_recreate(b);preserves_held_recursive_and_external_storage(b);
    rejects_nonlocal_states_and_foreign_control(b);bad_pointers_are_atomic(b);dead_owner_error_cannot_delete_a_live_queue(b);
    std::cout<<"5/5 PRX local destroy unit cases passed\n";
}
