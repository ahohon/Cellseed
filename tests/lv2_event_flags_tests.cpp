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
void state_lifecycle(){
    F f;U id=f.created();CHECK(id!=0 && f.mem.read(F::out,8)==((id<<32)|0xcafebabeull));
    auto flags=f.proc.event_flags();CHECK(flags.size()==1 && flags[0].id==id && flags[0].protocol==2 && flags[0].type==0x20000 && flags[0].name_be==F::name && flags[0].pattern==F::initial);
    f.expect(139,id,F::pattern_out);CHECK(f.mem.read(F::pattern_out,8)==F::initial);
    f.expect(87,id,0x1234);f.expect(118,id,0x800000000000003full);f.expect(139,id,F::pattern_out);
    CHECK(f.mem.read(F::pattern_out,8)==((F::initial|0x1234ull)&0x800000000000003full));
    auto prior=f.proc.event_flags()[0].pattern;
    f.expect(139,id,0,fault);f.expect(139,id,F::pattern_out+1,fault);CHECK(f.proc.event_flags()[0].pattern==prior);
    f.expect(83,id,0);CHECK(f.proc.event_flags().empty());f.mem.write(F::pattern_out,8,F::sentinel);
    f.expect(139,id,F::pattern_out,esrch);CHECK(f.mem.read(F::pattern_out,8)==0);f.expect(139,id,0,esrch);
    f.expect(83,id,0,esrch);f.expect(87,id,1,esrch);f.expect(118,id,0,esrch);
    f.attr(1,0x200,0,0,0x10000);auto second=f.created();CHECK(second!=id && f.proc.event_flags()[0].type==0x10000 && f.proc.event_flags()[0].protocol==1);
    f.expect(139,second,F::pattern_out);CHECK(f.mem.read(F::pattern_out,8)==F::initial);
    auto stats=f.proc.event_flag_stats();CHECK(stats.creates==2 && stats.destroys==1 && stats.gets==3 && stats.sets==1 && stats.clears==1 && stats.reaped==0);
    auto exit=f.call(3,0);CHECK(exit.cpu.reason==Stop::guest_exit && f.proc.event_flags().empty() && f.proc.event_flag_stats().reaped==1);
}
void alias_and_faults(){
    {F f;CHECK(f.create(F::attrs+24).cpu.reason==Stop::budget && f.cpu.gpr[3]==0);CHECK(f.proc.event_flags().size()==1 && f.proc.event_flags()[0].name_be==F::name && f.mem.read(F::attrs+24,4)==f.proc.event_flags()[0].id);}
    {F f;auto expect_fail=[&](U out,U attr,U rc){auto r=f.create(out,attr);CHECK(r.cpu.reason==Stop::budget && f.cpu.gpr[3]==rc && f.mem.read(F::out,8)==F::sentinel && f.proc.event_flags().empty() && !f.proc.event_flag_stats().creates);};
        expect_fail(0,F::attrs,fault);expect_fail(F::out,0,fault);expect_fail(F::out+1,F::attrs,fault);expect_fail(F::out,F::attrs+1,fault);expect_fail(F::out,0x11f0,fault);expect_fail(0x1200,F::attrs,fault);expect_fail(F::out,0x100001000ull,fault);
        f.attr(0,0,0,0,0);expect_fail(F::out,F::attrs,inval);f.attr(3);expect_fail(F::out,F::attrs,inval);f.attr(2,0x200,0,0,0x30000);expect_fail(F::out,F::attrs,inval);f.attr(2,0);expect_fail(F::out,F::attrs,inval);
        f.attr();U id=f.created();CHECK((id&0xffffff)==1);}
    for(int variant=0;variant<3;++variant){F f;if(variant==0)f.attr(2,0x100,1,1);if(variant==1)f.attr(2,0x200,1);if(variant==2)f.attr(2,0x200,0,1);auto r=f.create();CHECK(r.cpu.reason==Stop::model_limit && r.syscall==82 && f.cpu.gpr[3]==F::out && f.mem.read(F::out,8)==F::sentinel && f.proc.event_flags().empty() && !f.proc.event_flag_stats().creates);}
}
void bounded_ids(){
    F f;std::array<U,Lv2Process::event_flag_limit> ids{};for(auto& x:ids)x=f.created();for(std::size_t i=0;i<ids.size();++i)for(std::size_t j=0;j<i;++j)CHECK(ids[i]!=ids[j]);
    f.expect(83,ids[0],0);auto newer=f.created();for(auto old:ids)CHECK(newer!=old);
    f.mem.write(F::out,8,F::sentinel);auto r=f.create();CHECK(r.cpu.reason==Stop::model_limit && r.syscall==82 && f.cpu.gpr[3]==F::out && f.mem.read(F::out,8)==F::sentinel && f.proc.event_flags().size()==ids.size());
    CHECK(f.proc.event_flag_stats().creates==ids.size()+1 && f.proc.event_flag_stats().destroys==1);
}
void conservative_unhandled(){
    F old(false);auto r=old.create();CHECK(r.cpu.reason==Stop::unhandled_syscall && r.syscall==82 && old.mem.read(F::out,8)==F::sentinel && old.proc.event_flags().empty() && !old.proc.enable_event_flags());
    for(U n:{85u,86u,132u}){F f;auto id=f.created();auto stop=f.call(n,id,1,1);CHECK(stop.cpu.reason==Stop::unhandled_syscall && stop.syscall==n && f.proc.event_flags().size()==1 && f.proc.event_flags()[0].pattern==F::initial);}
}
void process_isolation(){
    F f;CHECK(!f.proc.enable_event_flags());auto id=f.created();Ppu other;other.pc=4;other.gpr[11]=83;other.gpr[3]=id;
    Memory different(0x3000);different.write(4,4,0x44000002);
    CHECK(f.proc.run(other,f.mem,1).cpu.reason==Stop::model_limit && other.pc==4 && f.proc.event_flags().size()==1);
    f.cpu.pc=4;f.cpu.gpr[11]=83;f.cpu.gpr[3]=id;CHECK(f.proc.run(f.cpu,different,1).cpu.reason==Stop::model_limit && f.cpu.pc==4 && f.proc.event_flags().size()==1);
    F other_process;other_process.expect(139,id,F::pattern_out,esrch);CHECK(other_process.mem.read(F::pattern_out,8)==0 && other_process.proc.event_flags().empty());
    f.expect(139,id,F::pattern_out);CHECK(f.mem.read(F::pattern_out,8)==F::initial);
}
int main(){state_lifecycle();alias_and_faults();bounded_ids();conservative_unhandled();process_isolation();std::cout<<"5/5 private event flag state cases passed (create/destroy/get/set/clear, no waits)\n";}
