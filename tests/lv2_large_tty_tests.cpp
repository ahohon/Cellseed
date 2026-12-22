#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <iostream>
using namespace cellseed;
using U=std::uint64_t;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": " #x "\n";std::abort();}}while(false)
struct Fixture {
    Memory mem{0x10000};Ppu cpu;Lv2Process proc;
    static constexpr unsigned source=0x200,chunk=0x8000,count=0x110;
    Fixture(){mem.write(0,4,0x44000002);mem.set_image_readable({{0,16},{0x100,0x20},{source,chunk}});mem.set_image_writable({{0x100,0x20},{source,chunk}});
        mem.write(source,4,0x41001bff);mem.write(source+chunk-1,1,0x95);}
    Lv2Result write(U channel,U src,U n,U out=count){cpu.pc=0;cpu.gpr[11]=403;cpu.gpr[3]=channel;cpu.gpr[4]=src;cpu.gpr[5]=n;cpu.gpr[6]=out;return proc.run(cpu,mem,1);}
};
void bounded_large_capture(){
    Fixture t;constexpr auto cap=Lv2Process::tty_large_capture_limit;static_assert(cap==16*1024*1024);static_assert(sizeof(TtyByte)==2);
    CHECK(t.proc.tty_capacity()==16384 && t.proc.tty().empty());
    CHECK(t.proc.run(t.cpu,t.mem,0).cpu.retired==0 && t.proc.enable_large_tty());
    CHECK(t.proc.tty_capacity()==cap && t.proc.tty().empty() && !t.proc.enable_large_tty());
    for(std::size_t k=0;k<cap/Fixture::chunk;++k){auto r=t.write(k%16,Fixture::source,Fixture::chunk);CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1 && t.cpu.gpr[3]==0 && t.mem.read(Fixture::count,4)==Fixture::chunk);}
    auto bytes=t.proc.tty();CHECK(bytes.size()==cap);
    auto verify=[&]{for(std::size_t i=0;i<bytes.size();++i){const auto j=i%Fixture::chunk;const unsigned v=j==0?0x41:j==2?0x1b:j==3?0xff:j==Fixture::chunk-1?0x95:0;
        CHECK(bytes[i].channel==(i/Fixture::chunk)%16 && bytes[i].value==v);}};
    verify();CHECK(t.write(5,0,0).cpu.reason==Stop::budget && !t.cpu.gpr[3] && !t.mem.read(Fixture::count,4));
    t.mem.write(Fixture::count,4,0xdeadbeef);auto stop=t.write(7,Fixture::source,1);
    CHECK(stop.cpu.reason==Stop::model_limit && stop.syscall==403 && stop.cpu.retired==1);
    CHECK(t.proc.tty().size()==cap && t.proc.tty().data()==bytes.data() && t.mem.read(Fixture::count,4)==0xdeadbeef && t.cpu.gpr[3]==7);
    verify();CHECK(t.proc.run(t.cpu,t.mem,9).cpu.retired==0 && !t.proc.enable_large_tty());
}
void opt_in_is_process_local(){
    Fixture t;CHECK(t.proc.enable_large_tty());
    // Aliased count preserves source bytes before count write, and invalid
    // requests do not cause any partial append even in the larger mode.
    t.mem.write(Fixture::count,4,0x0102ff04);
    CHECK(t.write(15,Fixture::count,4,Fixture::count).cpu.reason==Stop::budget && !t.cpu.gpr[3]);
    auto captured=t.proc.tty();CHECK(captured.size()==4 && captured[0].value==1 && captured[2].value==255 && captured[3].value==4 && captured[0].channel==15);
    CHECK(t.write(1,Fixture::source+Fixture::chunk-1,2).cpu.reason==Stop::budget && t.cpu.gpr[3]==0xffffffff8001000dull && t.proc.tty().size()==4);
    CHECK(t.write(16,Fixture::source,1).cpu.reason==Stop::budget && t.cpu.gpr[3]==0xffffffff80010002ull && t.proc.tty().size()==4);
    // Other CPU/memory may not append, end or change this opted-in process.
    Ppu other;other.pc=0;other.gpr[11]=3;other.gpr[3]=0;
    Memory other_mem(0x10000);other_mem.write(0,4,0x44000002);
    CHECK(t.proc.run(other,t.mem,1).cpu.reason==Stop::model_limit && other.pc==0);
    CHECK(t.proc.run(t.cpu,other_mem,1).cpu.reason==Stop::model_limit && t.proc.tty().size()==4);
    // A separate ordinary process still has the old quota and cannot upgrade late.
    Fixture old;CHECK(old.proc.tty_capacity()==16384 && old.proc.tty().empty());
    CHECK(old.write(0,Fixture::source,1).cpu.reason==Stop::budget && !old.proc.enable_large_tty());
    CHECK(old.proc.tty_capacity()==16384 && old.proc.tty().size()==1 && t.proc.tty().size()==4);
}
int main(){bounded_large_capture();opt_in_is_process_local();std::cout<<"2/2 LV2 large TTY cases passed; quota=16777216, legacy=16384\n";}
