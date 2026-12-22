#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <bit>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;using U=std::uint64_t;using Bytes=std::vector<std::uint8_t>;
#define CHECK(b) do{if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
struct T {
    Memory m{1u<<25}; Lv2Process proc; Ppu p;
    T(const Bytes& b){auto e=load_elf(b,m);CHECK(e && proc.imports().bind(b,m).empty());p.pc=e.entry;}
    Lv2Result call(unsigned i,U a,U arg=0) {
        p.pc=m.read(m.read(0x23000+4*i,4),4);p.gpr[3]=a;p.gpr[4]=arg;return proc.run(p,m,1);
    }
};
void true_noreturn_cleanup_sticky(const Bytes& b){
    T t(b);t.m.write(0x23020,4,0xc0ffee);
    const auto full=t.m.user_memory_size().total;
    auto r=t.proc.run(t.p,t.m,1000);CHECK(r.cpu.reason==Stop::guest_exit && r.exit_status==0 && r.cpu.retired>5);
    CHECK(!r.syscall && r.cpu.detail==0xe6f2c1e7 && t.proc.import_calls()==2);
    CHECK(t.m.read(0x23020,4)==0xc0ffee);auto addr=t.m.read(0x23010,4);
    CHECK(addr==0x30000000 && !t.m.covers(addr,1) && t.m.user_memory_size().available==full);
    CHECK(t.proc.lwmutex_queues().empty() && t.proc.tty().size()==4 && t.proc.tty()[0].channel==0);
    const auto new_page=t.m.allocate_pages(65536,65536);CHECK(new_page==addr);t.m.write(new_page,4,0xdeadbeef);
    for(U budget:{U{0},U{1},UINT64_MAX}){
        auto again=t.proc.run(t.p,t.m,budget);CHECK(again.cpu.reason==Stop::guest_exit && again.cpu.retired==0);
        CHECK(again.exit_status==0 && again.cpu.detail==r.cpu.detail && again.cpu.pc==r.cpu.pc);
    }
    CHECK(t.proc.import_calls()==2 && t.m.read(new_page,4)==0xdeadbeef && t.m.read(0x23020,4)==0xc0ffee);
}
void step_budget_and_full_signed_abi(const Bytes& b){
    for(auto raw:{U{0},U{55},U{0x80000000},U{0x7fffffff},U{0xfeedbeefffffffff},UINT64_MAX}){
        T t(b);CHECK(t.proc.run(t.p,t.m,0).cpu.reason==Stop::budget && !t.proc.import_calls());
        auto r=t.call(0,raw);CHECK(r.cpu.reason==Stop::guest_exit && r.cpu.retired==1 && t.proc.import_calls()==1);
        CHECK(r.exit_status==std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(raw)));
        CHECK(t.p.gpr[3]==raw); // no invented return value or truncation in the suspended register file
    }
    T t(b);auto first=t.proc.run(t.p,t.m,1);CHECK(first.cpu.reason==Stop::budget);
    U total=1;for(unsigned i=0;i<200;++i){auto r=t.proc.run(t.p,t.m,1);total+=r.cpu.retired;
        if(r.cpu.reason==Stop::guest_exit){CHECK(r.exit_status==0 && total>20);return;}CHECK(r.cpu.reason==Stop::budget);}
    CHECK(false);
}
void pending_slots_preserve_all_resources(const Bytes& b){
    for(unsigned n=0;n<2;++n){
        auto fixture=b;if(n){fixture[0x1d4]=0x96;fixture[0x1d5]=0x32;fixture[0x1d6]=0x87;fixture[0x1d7]=0x41;}
        T t(fixture);const auto a=t.m.allocate_pages(131072,65536);CHECK(a);t.m.write(a,4,0xf00d);
        CHECK(t.call(2,0x23040,0x181e0).cpu.reason==Stop::budget);
        CHECK(t.call(1,0x18200).cpu.reason==Stop::budget && t.proc.exitspawn_descriptors()[n]==0x18200);
        const auto queue=t.proc.lwmutex_queues()[0];
        const auto available=t.m.user_memory_size().available;
        auto r=t.call(0,51);CHECK(r.cpu.reason==Stop::model_limit && r.cpu.detail==0xe6f2c1e7 && t.p.gpr[3]==51);
        CHECK(t.proc.exitspawn_descriptors()[n]==0x18200 && t.proc.lwmutex_queues().size()==1);
        CHECK(t.proc.lwmutex_queues()[0].id==queue.id && t.m.read(0x23050,4)==queue.id);
        CHECK(t.m.read(a,4)==0xf00d && t.m.user_memory_size().available==available);
        CHECK(t.proc.run(t.p,t.m,100).cpu.retired==0);
    }
}
void foreign_process_or_cpu_cannot_close_allocations(const Bytes& b){
    for(unsigned n=0;n<2;++n){
        T t(b);CHECK(t.proc.run(t.p,t.m,1).cpu.reason==Stop::budget);
        Memory other(1u<<25);PrxImports bindings;CHECK(load_elf(b,other));CHECK(bindings.bind(b,other).empty());
        auto a=t.m.allocate_pages(65536,65536),c=other.allocate_pages(65536,65536);CHECK(a && c);
        t.m.write(a,4,99);other.write(c,4,13);Ppu second;auto& processor=n?t.p:second;auto& target=n?other:t.m;
        processor.pc=target.read(target.read(0x23000,4),4);processor.gpr[3]=7;
        auto r=t.proc.run(processor,target,1);CHECK(r.cpu.reason==Stop::model_limit && r.cpu.detail==0xe6f2c1e7);
        CHECK(t.m.read(a,4)==99 && other.read(c,4)==13);
    }
}
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in.good());Bytes b{std::istreambuf_iterator<char>(in),{}};
    true_noreturn_cleanup_sticky(b);step_budget_and_full_signed_abi(b);pending_slots_preserve_all_resources(b);
    foreign_process_or_cpu_cannot_close_allocations(b);std::cout<<"4/4 PRX process exit unit cases passed\n";
}
