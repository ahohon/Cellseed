#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <iostream>

using namespace cellseed;
using U=std::uint64_t;
#define CHECK(b) do{if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
struct T {
    Memory m{0x10000}; Lv2Process proc; Ppu p;
    T() {
        m.write(0,4,0x44000002);
        m.set_image_readable({{0,16},{0x100,0x20},{0x200,0x8000}});
        m.set_image_writable({{0x100,0x20},{0x200,0x8000}});
    }
    Lv2Result call(U ch,U src,U n,U out){
        p.pc=0;p.gpr[11]=403;p.gpr[3]=ch;p.gpr[4]=src;p.gpr[5]=n;p.gpr[6]=out;
        return proc.run(p,m,1);
    }
};
constexpr auto efault=0xffffffff8001000dull, einval=0xffffffff80010002ull;
void signed_abi_and_capture_order(){
    T t;t.m.write(0x100,4,0x41001bff);t.m.write(0x110,8,UINT64_MAX);
    for(auto ch:{0u,2u,15u,1u}){
        auto r=t.call(ch,0x100,4,0x110);
        CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1 && t.p.gpr[3]==0);
        CHECK(t.m.read(0x110,8)==0x00000004ffffffffull);
    }
    auto bytes=t.proc.tty();CHECK(bytes.size()==16);
    for(unsigned i=0;i<16;++i){
        constexpr std::array<unsigned,4> channels{0,2,15,1};
        CHECK(bytes[i].channel==channels[i/4]);
        constexpr std::array<unsigned,4> values{65,0,27,255};
        CHECK(bytes[i].value==values[i%4]);
    }
}
void bad_arguments_never_touch_guest_or_capture(){
    T t;t.m.write(0x110,8,0xdeadcafeeeedbeefull);
    auto errors=[&](U ch,U src,U n,U out,U want){
        auto r=t.call(ch,src,n,out);CHECK(r.cpu.reason==Stop::budget && t.p.gpr[3]==want);
        CHECK(t.proc.tty().empty() && t.m.read(0x110,8)==0xdeadcafeeeedbeefull);
    };
    for(U ch:{16ull,0xffffffffull,0xffffffffffffffffull,0x100000001ull})
        errors(ch,0x100,4,0x110,einval);
    errors(1,0x100,1ull<<32,0x110,einval);
    for(U src:{0ull,0x11full,0x120ull,0x100000100ull}) errors(1,src,2,0x110,efault);
    for(U out:{0ull,4ull,0x111ull,0x120ull,0x100000110ull}) errors(1,0x100,4,out,efault);
    CHECK(t.call(1,0,0,0x110).cpu.reason==Stop::budget && t.p.gpr[3]==0);
    CHECK(t.m.read(0x110,8)==0x00000000eeedbeefull && t.proc.tty().empty());
}
void alias_and_heap_boundaries(){
    T t;auto a=t.m.allocate_pages(65536,65536),b=t.m.allocate_pages(65536,65536);CHECK(a && b==a+65536);
    t.m.write(b-4,8,0x3132333435363738ull);
    CHECK(t.call(2,b-4,8,b).cpu.reason==Stop::budget && t.p.gpr[3]==0 && t.m.read(b,4)==8);
    auto captured=t.proc.tty();for(unsigned i=0;i<8;++i)CHECK(captured[i].value==49+i);
    CHECK(t.m.free_pages(b));t.m.write(0x110,4,0xdedede);
    CHECK(t.call(2,b-2,8,0x110).cpu.reason==Stop::budget && t.p.gpr[3]==efault);
    CHECK(t.m.read(0x110,4)==0xdedede && t.proc.tty().size()==8);
}
void cap_stops_without_partial_commit(){
    T t;constexpr auto cap=Lv2Process::tty_capture_limit;
    CHECK(t.call(1,0x200,cap-1,0x110).cpu.reason==Stop::budget && t.p.gpr[3]==0);
    CHECK(t.call(3,0x200,1,0x110).cpu.reason==Stop::budget && t.p.gpr[3]==0);
    CHECK(t.proc.tty().size()==cap && t.proc.tty().back().channel==3);
    auto ok=t.call(2,0,0,0x110);CHECK(ok.cpu.reason==Stop::budget && t.p.gpr[3]==0);
    t.m.write(0x110,4,0x12345678);
    auto fail=t.call(2,0x200,2,0x110);
    CHECK(fail.cpu.reason==Stop::model_limit && fail.syscall==403 && fail.cpu.retired==1);
    CHECK(t.proc.tty().size()==cap && t.m.read(0x110,4)==0x12345678);
    CHECK(t.proc.run(t.p,t.m,9).cpu.retired==0);
}
int main(){
    signed_abi_and_capture_order();bad_arguments_never_touch_guest_or_capture();
    alias_and_heap_boundaries();cap_stops_without_partial_commit();
    std::cout<<"4/4 LV2 TTY cases passed\n";
}
