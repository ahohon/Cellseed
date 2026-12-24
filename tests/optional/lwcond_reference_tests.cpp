#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;
using U=std::uint64_t;
using Bytes=std::vector<std::uint8_t>;
std::size_t checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<__LINE__<<": " #x "\n";std::abort();}}while(false)
constexpr U mutex=0x23040,cond=0x23060,mat=0x181e0,cat=0x181f0;
constexpr U free_owner=UINT32_MAX,dead=0xfffffffe,perm=0xffffffff80010009ull,timedout=0xffffffff8001000bull;
struct Harness {
    Memory mem{32u<<20};Lv2Process proc;Ppu p;ElfResult elf;
    explicit Harness(const Bytes& b,bool enabled=true){
        elf=load_elf(b,mem);CHECK(elf);const auto error=proc.imports().bind(b,mem);if(!error.empty())std::cerr<<error<<'\n';CHECK(error.empty());
        if(enabled){CHECK(proc.enable_lwcond_reference());CHECK(!proc.enable_lwcond_reference());}
        p.pc=elf.entry;
    }
    Result call(unsigned index,U a,U b=0,U c=0){
        p.pc=mem.read(mem.read(0x23000+4u*index,4),4);p.gpr[3]=a;p.gpr[4]=b;p.gpr[5]=c;
        return proc.run(p,mem,1).cpu;
    }
    void ok(unsigned index,U a,U b=0,U c=0,U rc=0){CHECK(call(index,a,b,c).reason==Stop::budget && p.gpr[3]==rc);}
    void setup(){ok(0,mutex,mat);ok(4,cond,mutex,cat);}
    Bytes snapshot(U a,unsigned n){Bytes b;for(unsigned i=0;i<n;++i)b.push_back(static_cast<std::uint8_t>(mem.read(a+i,1)));return b;}
};
void guest(const Bytes& b){
    Harness h(b);auto first=h.proc.run(h.p,h.mem,10000);
    if(first.cpu.reason!=Stop::timer_wait)std::cerr<<"first stop="<<static_cast<int>(first.cpu.reason)<<" pc="<<std::hex<<first.cpu.pc<<" detail="<<first.cpu.detail<<" r3="<<h.p.gpr[3]<<std::dec<<'\n';
    CHECK(first.cpu.reason==Stop::timer_wait);CHECK(h.proc.wake_us()==50 && h.proc.clock_us()==0);
    CHECK(h.mem.read(mutex,4)==free_owner && h.mem.read(mutex+12,4)==0);
    CHECK(h.proc.lwcond_queues().size()==1 && h.proc.lwmutex_queues().size()==1);
    const auto pending=h.snapshot(mutex,40);
    CHECK(h.proc.advance_to(49));CHECK(h.proc.run(h.p,h.mem,1000).cpu.reason==Stop::timer_wait && h.snapshot(mutex,40)==pending);
    CHECK(h.proc.advance_to(50));CHECK(h.proc.run(h.p,h.mem,0).cpu.reason==Stop::budget);
    CHECK(h.p.gpr[3]==timedout && h.mem.read(mutex,4)==1 && h.mem.read(mutex+12,4)==1 && !h.proc.wake_us());
    const auto end=h.proc.run(h.p,h.mem,10000);CHECK(end.cpu.reason==Stop::guest_exit && end.exit_status==0);
    CHECK(h.proc.lwcond_queues().empty() && h.proc.lwmutex_queues().empty());
    CHECK(h.mem.read(cond,4)==mutex && h.mem.read(cond+4,4)==dead && h.mem.read(mutex,4)==dead);
    std::cout<<"authored guest exit0, original retired prefix="<<first.cpu.retired<<" tail="<<end.cpu.retired<<" imports="<<h.proc.import_calls()<<"; wait release and recursion-1 reacquisition at explicit clock50\n";
}
void lifecycle(const Bytes& b){
    Harness h(b);h.mem.write(cond-4,4,0xaabbccddu);h.mem.write(cond+8,4,0xdeadbeefu);h.setup();
    const auto first=h.proc.lwcond_queues().front();CHECK(first.control==cond && first.mutex_control==mutex && first.mutex_id==h.proc.lwmutex_queues()[0].id && first.name_be==0x434f4e4452454621ull);
    CHECK(h.mem.read(cond,4)==mutex && h.mem.read(cond+4,4)==first.id);
    CHECK(h.mem.read(cond-4,4)==0xaabbccddu && h.mem.read(cond+8,4)==0xdeadbeefu);
    h.ok(4,cond+16,mutex,cat);CHECK(h.proc.lwcond_queues().size()==2);
    for(auto held:{false,true}){
        if(held)h.ok(2,mutex);
        const auto initial=h.snapshot(mutex,56);
        for(unsigned i:{6u,7u}){h.ok(i,cond);h.ok(i,cond+16);CHECK(h.snapshot(mutex,56)==initial && h.proc.clock_us()==0 && !h.proc.wake_us());}
        if(held)h.ok(3,mutex);
    }
    h.ok(5,cond);CHECK(h.mem.read(cond,4)==mutex && h.mem.read(cond+4,4)==dead);
    h.ok(4,cond,mutex,cat);CHECK(h.proc.lwcond_queues().back().id!=first.id);
    h.ok(5,cond);h.ok(5,cond+16);h.ok(1,mutex);CHECK(h.proc.lwcond_queues().empty()&&h.proc.lwmutex_queues().empty());
}
void create_failures(const Bytes& b){
    for(unsigned mode=0;mode<10;++mode){
        Harness h(b);h.setup();U a=cond+16,m=mutex,attr=cat;auto expected=Stop::model_limit;
        switch(mode){
        case 0:a=cond;break;case 1:a=cond+4;break;case 2:a=mutex+8;break;
        case 3:m=mutex+8;break;case 4:m=mutex+(U{1}<<32);expected=Stop::memory;break;
        case 5:a=0x18000;expected=Stop::memory;break;case 6:a=cond+2;expected=Stop::memory;break;
        case 7:attr=UINT64_MAX;expected=Stop::memory;break;case 8:h.mem.write(mutex+16,4,0x95001234);break;
        case 9:a=h.mem.allocate_pages(0x10000,0x10000);CHECK(a);expected=Stop::memory;break;
        }
        const auto before=h.snapshot(mutex,64);CHECK(h.call(4,a,m,attr).reason==expected);CHECK(h.p.gpr[3]==a && h.snapshot(mutex,64)==before && h.proc.lwcond_queues().size()==1);
    }
    Harness h(b);h.ok(0,mutex,mat);for(unsigned i=0;i<64;++i)h.ok(4,cond+8u*i,mutex,cat);
    CHECK(h.proc.lwcond_queues().size()==64);const auto a=cond+8u*64;const auto initial=h.snapshot(a,8);
    CHECK(h.call(4,a,mutex,cat).reason==Stop::model_limit && h.snapshot(a,8)==initial);
}
void operations_fail(const Bytes& b){
    for(unsigned mode=0;mode<12;++mode){
        Harness h(b);h.setup();unsigned op=6;U a=cond,arg=0;
        switch(mode){
        case 0:h.mem.write(cond+4,4,0x97001234);break;
        case 1:h.mem.write(cond,4,mutex+8);break;
        case 2:a=cond+16;h.mem.copy(a,h.snapshot(cond,8));break;
        case 3:h.mem.write(mutex+4,4,1);break;
        case 4:h.mem.write(mutex+12,4,1);break;
        case 5:op=1;a=mutex;break;
        case 6:op=0;a=cond;arg=mat;break;
        case 7:h.ok(2,mutex);op=8;arg=0;break;
        case 8:h.ok(2,mutex);op=8;arg=Lv2Process::event_timeout_limit_us+1;break;
        case 9:h.ok(5,cond);op=5;break;
        case 10:h.ok(5,cond);h.ok(4,cond,mutex,cat);h.mem.write(cond+4,4,0x97000001);break;
        case 11:h.mem.write(mutex,4,2);break;
        }
        const auto before=h.snapshot(mutex,64);const auto count=h.proc.lwcond_queues().size();
        CHECK(h.call(op,a,arg).reason==Stop::model_limit && h.p.gpr[3]==a && h.snapshot(mutex,64)==before && h.proc.lwcond_queues().size()==count && !h.proc.wake_us());
    }
    Harness h(b);h.setup();const auto initial=h.snapshot(mutex,40);h.ok(8,cond,50,0,perm);CHECK(h.snapshot(mutex,40)==initial && !h.proc.wake_us());
}
void pending_controls(const Bytes& b){
    for(unsigned mode=0;mode<7;++mode){
        Harness h(b);h.setup();h.ok(2,mutex);h.ok(2,mutex);
        CHECK(h.call(8,cond,123).reason==Stop::timer_wait && h.proc.wake_us()==123 && h.mem.read(mutex,4)==free_owner);
        CHECK(h.proc.advance_to(122));auto state=h.snapshot(mutex,40);Ppu foreign;const auto bad=h.proc.run(foreign,h.mem,0);CHECK(bad.cpu.reason==Stop::model_limit && h.snapshot(mutex,40)==state && h.proc.wake_us()==123);
        CHECK(h.proc.run(h.p,h.mem,0).cpu.reason==Stop::timer_wait && h.snapshot(mutex,40)==state);
        CHECK(h.proc.advance_to(123));
        switch(mode){case 0:break;case 1:h.mem.write(cond+4,4,0x97007777);break;case 2:h.mem.write(mutex,4,1);break;case 3:h.mem.write(mutex+12,4,1);break;case 4:h.p.pc+=4;break;case 5:h.p.gpr[4]=999;break;case 6:h.mem.write(mutex+16,4,0x95009999);break;}
        state=h.snapshot(mutex,40);const auto r=h.proc.run(h.p,h.mem,0);CHECK(!h.proc.wake_us());
        if(mode)CHECK(r.cpu.reason==Stop::model_limit && h.snapshot(mutex,40)==state);
        else CHECK(r.cpu.reason==Stop::budget && h.p.gpr[3]==timedout && h.mem.read(mutex,4)==1 && h.mem.read(mutex+12,4)==1);
    }
}
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in.good());const Bytes b{std::istreambuf_iterator<char>(in),{}};
    {Harness h(b,false);h.ok(0,mutex,mat);const auto state=h.snapshot(mutex,40);CHECK(h.call(4,cond,mutex,cat).reason==Stop::unhandled_import && h.snapshot(mutex,40)==state && h.proc.lwcond_queues().empty());}
    guest(b);lifecycle(b);create_failures(b);operations_fail(b);pending_controls(b);std::cout<<"Owned single-main lightweight condition lifecycle and explicit finite timeout CHECKS="<<checks<<" PASS; no multi-PPU wake or SPURS instance\n";
}
