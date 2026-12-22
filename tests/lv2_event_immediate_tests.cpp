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
    W():F(false){CHECK(proc.enable_event_flags(true));}
    Lv2Result wait(U number,U id,U mask,U mode,U result=pattern_out,U timeout=0){
        cpu.gpr[6]=result;cpu.gpr[7]=timeout;return call(number,id,mask,mode);
    }
};
int main(){
    unsigned count=0;
    for(U number:{85u,86u})for(U clear:{0u,16u,32u})for(U condition:{1u,2u})for(U mask:{0ull,1ull,3ull,0x8000000000000001ull,0xffffffffffffffffull})for(U timeout:{0u,1u})for(bool nullable:{false,true}){
        W w;const auto id=w.created(),out=nullable?0:W::pattern_out,mode=condition|clear;
        const auto prev=W::initial;const bool ok=condition==1?(prev&mask)==mask:(prev&mask)!=0;
        auto r=w.wait(number,id,mask,mode,out,timeout);
        const auto after=!ok?prev:clear==16?prev&~mask:clear==32?0:prev;
        CHECK(w.proc.event_flags()[0].pattern==after);
        CHECK(w.mem.read(W::pattern_out,8)==(nullable||(!ok&&number==85)?W::sentinel:ok?prev:0));
        auto st=w.proc.event_flag_stats();CHECK(st.waits==(ok&&number==85) && st.trywaits==(ok&&number==86) && st.trywait_busy==(!ok&&number==86));
        if(!ok&&number==85){CHECK(r.cpu.reason==Stop::model_limit && r.syscall==85 && w.cpu.gpr[3]==id && w.cpu.gpr[4]==mask && w.cpu.gpr[5]==mode && w.cpu.gpr[6]==out && w.cpu.gpr[7]==timeout);}
        else CHECK(r.cpu.reason==Stop::budget && w.cpu.gpr[3]==(ok?0:0xffffffff8001000aull));
        ++count;
    }
    for(U number:{85u,86u})for(U mode:{0u,3u,0x31u,0x41u,0xffffffffu}){
        W w;auto id=w.created();auto r=w.wait(number,id,1,mode);CHECK(r.cpu.reason==Stop::budget && w.cpu.gpr[3]==inval && w.mem.read(W::pattern_out,8)==0 && w.proc.event_flags()[0].pattern==W::initial);++count;
    }
    for(U number:{85u,86u})for(U out:{0x1109ull,0x1200ull,0x100001100ull}){
        W w;auto id=w.created();auto r=w.wait(number,id,1,0x21,out);CHECK(r.cpu.reason==Stop::budget && w.cpu.gpr[3]==fault && w.mem.read(W::pattern_out,8)==W::sentinel && w.proc.event_flags()[0].pattern==W::initial);++count;
    }
    for(U number:{85u,86u}){
        W w;auto id=w.created();w.expect(83,id,0);auto r=w.wait(number,id,1,1);CHECK(r.cpu.reason==Stop::budget && w.cpu.gpr[3]==esrch && w.mem.read(W::pattern_out,8)==0 && w.proc.event_flags().empty());++count;
    }
    std::cout<<count<<" immediate private event flag cases passed (AND/OR, clear, trywait, rollback)\n";
}
