#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <iostream>
using namespace cellseed;using U=std::uint64_t;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": " #x "\n";std::abort();}}while(false)
constexpr U inval=0xffffffff80010002ull,esrch=0xffffffff80010005ull,fault=0xffffffff8001000dull;
struct F{
    Memory mem{0x3000};Ppu cpu;Lv2Process proc;
    static constexpr U attrs=0x1000,out=0x1100,pattern_out=0x1108;
    static constexpr U name=0x00617363696900ffull,initial=0x8000000000000005ull,sentinel=0xdeadbeefcafebabeull;
    explicit F(bool enabled=true){mem.write(4,4,0x44000002);mem.set_image_readable({{4,4},{0x1000,0x200}});mem.set_image_writable({{0x1000,0x200}});attr();mem.write(out,8,sentinel);mem.write(pattern_out,8,sentinel);if(enabled)CHECK(proc.enable_event_flags());}
    void attr(U protocol=2,U share=0x200,U key=0,U flags=0,U type=0x20000){mem.write(attrs,4,protocol);mem.write(attrs+4,4,share);mem.write(attrs+8,8,key);mem.write(attrs+16,4,flags);mem.write(attrs+20,4,type);mem.write(attrs+24,8,name);}
    Lv2Result call(U n,U a=0,U b=0,U c=0){cpu.pc=4;cpu.gpr[11]=n;cpu.gpr[3]=a;cpu.gpr[4]=b;cpu.gpr[5]=c;return proc.run(cpu,mem,1);}
    Lv2Result create(U target=out,U at=attrs,U value=initial){return call(82,target,at,value);}
    U created(){auto r=create();CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1 && cpu.gpr[3]==0);return mem.read(out,4);}
    void expect(U n,U a,U b,U code=0){auto r=call(n,a,b);CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1 && cpu.gpr[3]==code);}
};
struct W:F{
    W():F(false){CHECK(proc.enable_event_flags(true,true));}
    Lv2Result wait(U id,U mask,U mode,U result,U timeout){
        cpu.gpr[6]=result;cpu.gpr[7]=timeout;return call(85,id,mask,mode);
    }
};
int main(){
    unsigned count=0;
    for(U timeout:std::array<U,3>{1,23,Lv2Process::event_timeout_limit_us})for(U clear:{0u,16u,32u})for(bool nullable:{false,true}){
        W w;const auto id=w.created(),out=nullable?0:W::pattern_out;
        w.mem.write(W::pattern_out+8,8,0x123456789abcdef0ull);
        CHECK(w.proc.advance_to(100));
        const auto r=w.wait(id,2,1|clear,out,timeout);
        CHECK(r.cpu.reason==Stop::timer_wait && r.syscall==85 && r.cpu.retired==1 && w.cpu.pc==8 && w.proc.wake_us()==100+timeout);
        const auto regs=w.cpu.gpr;
        CHECK(w.mem.read(W::pattern_out,8)==W::sentinel && w.proc.event_flags()[0].pattern==W::initial && w.proc.event_flag_stats().timed_waits==1 && !w.proc.event_flag_stats().timeouts);
        CHECK(w.proc.advance_to(99+timeout) && !w.proc.advance_to(98+timeout));
        for(U budget:{0u,1u,100u}){const auto poll=w.proc.run(w.cpu,w.mem,budget);CHECK(poll.cpu.reason==Stop::timer_wait && poll.cpu.retired==0 && w.cpu.pc==8 && w.cpu.gpr==regs && w.mem.read(W::pattern_out,8)==W::sentinel);}
        CHECK(w.proc.advance_to(100+timeout));
        Ppu other;Memory other_mem(0x3000);
        CHECK(w.proc.run(other,w.mem,0).cpu.reason==Stop::model_limit && w.proc.run(w.cpu,other_mem,0).cpu.reason==Stop::model_limit && w.proc.wake_us()==100+timeout && w.cpu.gpr==regs);
        const auto done=w.proc.run(w.cpu,w.mem,0);
        CHECK(done.cpu.reason==Stop::budget && done.cpu.retired==0 && !w.proc.wake_us() && w.cpu.gpr[3]==0xffffffff8001000bull);
        auto expected=regs;expected[3]=0xffffffff8001000bull;CHECK(w.cpu.gpr==expected && w.mem.read(W::pattern_out+8,8)==0x123456789abcdef0ull);
        CHECK(w.mem.read(W::pattern_out,8)==(nullable?W::sentinel:W::initial) && w.proc.event_flags()[0].pattern==W::initial && w.proc.event_flag_stats().timeouts==1 && !w.proc.event_flag_stats().waits);
        CHECK(w.proc.run(w.cpu,w.mem,0).cpu.reason==Stop::budget && w.proc.event_flag_stats().timeouts==1);
        ++count;
    }
    for(U timeout:std::array<U,3>{0,Lv2Process::event_timeout_limit_us+1,UINT64_MAX}){
        W w;auto id=w.created();auto r=w.wait(id,2,0x21,W::pattern_out,timeout);
        CHECK(r.cpu.reason==Stop::model_limit && r.syscall==85 && !w.proc.wake_us() && w.cpu.gpr[3]==id && w.mem.read(W::pattern_out,8)==W::sentinel && !w.proc.event_flag_stats().timed_waits);++count;
    }
    {W w;auto id=w.created();CHECK(w.proc.advance_to(UINT64_MAX-1));auto r=w.wait(id,2,1,W::pattern_out,2);CHECK(r.cpu.reason==Stop::model_limit && !w.proc.wake_us() && w.mem.read(W::pattern_out,8)==W::sentinel);++count;}
    {W w;auto id=w.created();auto r=w.wait(id,1,0x11,W::pattern_out,1);CHECK(r.cpu.reason==Stop::budget && !w.proc.wake_us() && w.proc.event_flag_stats().waits==1 && w.mem.read(W::pattern_out,8)==W::initial && w.proc.event_flags()[0].pattern==(W::initial&~1ull));++count;}
    for(bool wrong_pc:{false,true}){
        W w;auto id=w.created();auto r=w.wait(id,2,1,W::pattern_out,1);CHECK(r.cpu.reason==Stop::timer_wait);
        if(wrong_pc)w.cpu.pc=12;else w.mem.set_image_writable({{W::attrs,32}});
        CHECK(w.proc.advance_to(1));const auto regs=w.cpu.gpr;auto done=w.proc.run(w.cpu,w.mem,0);
        CHECK(done.cpu.reason==Stop::model_limit && done.cpu.retired==0 && w.cpu.gpr==regs && w.mem.read(W::pattern_out,8)==W::sentinel && w.proc.event_flags()[0].pattern==W::initial && !w.proc.event_flag_stats().timeouts && !w.proc.wake_us());++count;
    }
    std::cout<<count<<" isolated event flag timed wait cases passed (deadline, no early wake, rollback)\n";
}
