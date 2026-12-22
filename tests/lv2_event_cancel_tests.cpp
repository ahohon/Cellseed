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
    W():F(false){CHECK(proc.enable_event_flags(true,true,true));}
    Lv2Result wait(U id,U mask,U mode,U result,U timeout){
        cpu.gpr[6]=result;cpu.gpr[7]=timeout;return call(85,id,mask,mode);
    }
};
int main(){
    unsigned count=0;
    for(U protocol:{1u,2u})for(U type:{0x10000u,0x20000u})for(bool nullable:{false,true}){
        W w;w.attr(protocol,0x200,0,0,type);auto id=w.created();
        const auto out=nullable?0:W::pattern_out;
        w.expect(132,id,out);CHECK(w.proc.event_flag_stats().cancels==1 && w.proc.event_flags()[0].pattern==W::initial);
        CHECK(w.mem.read(W::pattern_out,8)==(nullable?W::sentinel:0xcafebabeull));
        w.expect(83,id,0);w.mem.write(W::pattern_out,8,W::sentinel);
        w.expect(132,id,out,esrch);CHECK(w.proc.event_flag_stats().cancels==1 && w.proc.event_flags().empty());
        CHECK(w.mem.read(W::pattern_out,8)==(nullable?W::sentinel:0xcafebabeull));
        ++count;
    }
    for(U bad:{1ull,0x1109ull,0x1200ull,0x100001100ull}){
        W w;auto id=w.created();w.expect(132,id,bad,fault);CHECK(w.proc.event_flags()[0].pattern==W::initial && w.mem.read(W::pattern_out,8)==W::sentinel && !w.proc.event_flag_stats().cancels);++count;
    }
    {W w;auto id=w.created();w.expect(132,id,W::out);CHECK(w.mem.read(W::out,8)==0xcafebabeull && w.proc.event_flags()[0].id==id && w.proc.event_flags()[0].pattern==W::initial);++count;}
    {W w;auto id=w.created();auto r=w.wait(id,2,1,W::pattern_out,1);CHECK(r.cpu.reason==Stop::timer_wait);
        Ppu other;other.pc=4;other.gpr[11]=132;other.gpr[3]=id;other.gpr[4]=W::pattern_out;
        CHECK(w.proc.run(other,w.mem,1).cpu.reason==Stop::model_limit && other.pc==4 && w.mem.read(W::pattern_out,8)==W::sentinel && !w.proc.event_flag_stats().cancels && w.proc.wake_us()==1);
        CHECK(w.proc.advance_to(1));CHECK(w.proc.run(w.cpu,w.mem,0).cpu.reason==Stop::budget && w.cpu.gpr[3]==0xffffffff8001000bull);
        w.mem.write(W::pattern_out,8,W::sentinel);w.expect(132,id,W::pattern_out);CHECK(w.proc.event_flag_stats().cancels==1 && w.proc.event_flags()[0].pattern==W::initial && w.mem.read(W::pattern_out,8)==0xcafebabeull);++count;}
    {F old(false);CHECK(old.proc.enable_event_flags(true,true));auto id=old.created();auto r=old.call(132,id,F::pattern_out);CHECK(r.cpu.reason==Stop::unhandled_syscall && r.syscall==132 && old.mem.read(F::pattern_out,8)==F::sentinel && !old.proc.event_flag_stats().cancels);++count;}
    std::cout<<count<<" isolated event flag cancel cases passed (zero waiters, stale ID, rollback)\n";
}
