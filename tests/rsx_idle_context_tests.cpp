#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <iostream>

using namespace cellseed;
namespace {
std::uint64_t tests=0;
#define CHECK(x) do { ++tests; if(!(x)) {std::cerr<<__FILE__<<':'<<__LINE__<<": " #x "\n";std::abort();} } while(false)
constexpr std::uint64_t sc=0x44000002;
constexpr std::uint64_t ctrl=Memory::rsx_context_base,driver=ctrl+0x100000,reports=ctrl+0x200000;
struct Fixture {
    Memory m{4096};
    Ppu p;
    Lv2Process proc;
    explicit Fixture(bool opt=true) {
        m.set_image_writable({{0x100,0x300}});m.set_image_readable({{0x100,0x300}});
        m.write(0,4,sc);
        CHECK(opt?proc.enable_rsx_idle_context():proc.enable_rsx_resources());
    }
    Lv2Result syscall(std::uint64_t n) {
        p.pc=0;p.gpr[11]=n;return proc.run(p,m,1);
    }
    void check_return(std::uint64_t n,std::uint64_t rc=0) {
        const auto r=syscall(n);CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1 && p.gpr[3]==rc);
    }
    void local() {
        p.gpr[3]=0x100;p.gpr[4]=0x108;p.gpr[5]=0x100000;p.gpr[6]=8;
        p.gpr[7]=0x300000;p.gpr[8]=16;p.gpr[9]=8;
        check_return(668);
    }
    void args(std::uint64_t mode=0x200) {
        p.gpr[3]=0x110;p.gpr[4]=0x118;p.gpr[5]=0x120;p.gpr[6]=0x128;
        p.gpr[7]=m.read(0x100,4);p.gpr[8]=mode;
    }
    void create(std::uint64_t mode=0x200) {args(mode);check_return(670);}
    void queue(std::uint64_t id,std::uint64_t out=0x300,std::uint64_t size=2,std::uint64_t count=0x140) {
        p.gpr[3]=id;p.gpr[4]=out;p.gpr[5]=size;p.gpr[6]=count;
    }
};
void complete_lifecycle() {
    Fixture f;
    f.local();CHECK(!f.m.has_rsx_context() && !f.m.covers(ctrl,1));
    const auto user=f.m.user_memory_size();
    f.create();
    const auto context=f.m.read(0x110,4), queue=f.m.read(driver+0x12d0,4);
    CHECK(context==0x55555555 && queue==0x8d000001);
    CHECK(f.m.read(0x118,8)==ctrl && f.m.read(0x120,8)==driver && f.m.read(0x128,8)==reports);
    CHECK(f.m.user_memory_size().total==user.total && f.m.user_memory_size().available==user.available);
    CHECK(f.m.has_rsx_context() && f.m.covers(ctrl,0x300000));
    std::uint32_t instruction=0;
    CHECK(!f.m.fetch32(ctrl,instruction) && !f.m.fetch32(reports,instruction));
    CHECK(!f.m.covers(ctrl-1,2) && !f.m.covers(reports+0xfffff,2));
    CHECK(f.m.data_prefix(reports+0xfffff,2,false)==1);
    CHECK(f.m.read(ctrl+0x40,4)==0 && f.m.read(ctrl+0x44,4)==0 && f.m.read(ctrl+0x48,4)==0);
    CHECK(f.m.read(driver+0x0,4)==0x211 && f.m.read(driver+0x4,4)==0x5c);
    CHECK(f.m.read(driver+0x8,4)==0x100000 && f.m.read(driver+0xc,4)==1);
    CHECK(f.m.read(driver+0x10,4)==500000000 && f.m.read(driver+0x14,4)==650000000);
    CHECK(f.m.read(driver+0x2c,4)==0x1000 && f.m.read(driver+0x30,4)==0 && f.m.read(driver+0x34,4)==0x1400);
    CHECK(f.m.read(driver+0x50,4)==0x200 && f.m.read(driver+0x54,4)==0);
    CHECK(f.m.read(driver+0x12c0,4)==0);
    constexpr std::array<std::uint32_t,4> pattern{0x1337c0d3,0x1337babe,0x1337beef,0x1337f001};
    for(unsigned i=0;i<1024;++i)CHECK(f.m.read(reports+4*i,4)==pattern[i%4]);
    for(unsigned i=0;i<64;++i){
        CHECK(f.m.read(reports+0x1000+16*i,8)==UINT64_MAX);
        CHECK(f.m.read(reports+0x1000+16*i+8,8)==0);
    }
    for(unsigned i=0;i<2048;++i){
        CHECK(f.m.read(reports+0x1400+16*i,8)==UINT64_MAX);
        CHECK(f.m.read(reports+0x1400+16*i+8,4)==0);
        CHECK(f.m.read(reports+0x1400+16*i+12,4)==UINT32_MAX);
    }
    CHECK(f.m.read(reports+0x9400,8)==0);
    // Inspect an actual empty context queue. Neither event nor adjacent
    // output bytes change; zero is written only to count.
    f.m.write(0x300,8,0x1234567887654321ull);f.m.write(0x140,8,0xabcdef1234567890ull);
    f.queue(queue);f.check_return(131);
    CHECK(f.m.read(0x140,8)==0x0000000034567890ull);
    CHECK(f.m.read(0x300,8)==0x1234567887654321ull);
    f.queue(queue,0,0);f.check_return(131);
    CHECK(!f.proc.advance_to(5));
    // Wrong context id gives verified CELL_EINVAL; live resources survive.
    f.p.gpr[3]=context+123;f.check_return(671,0xffffffff80010002ull);
    CHECK(f.m.has_rsx_context() && f.m.rsx_local_size());
    f.p.gpr[3]=context;f.check_return(671);
    CHECK(!f.m.has_rsx_context() && !f.m.covers(ctrl,1) && f.m.rsx_local_size());
    f.queue(queue);f.check_return(131,0xffffffff80010005ull);
    f.create(0);
    CHECK(f.m.read(driver+0x50,4)==0 && f.m.read(0x110,4)!=context && f.m.read(driver+0x12d0,4)!=queue);
    f.p.gpr[3]=context;f.check_return(671,0xffffffff80010002ull);
    CHECK(f.m.has_rsx_context());
    f.p.gpr[3]=f.m.read(0x110,4);f.check_return(671);
    f.p.gpr[3]=f.m.read(0x100,4);f.check_return(669);
    CHECK(!f.m.has_rsx_context() && !f.m.rsx_local_size());
}
void failures() {
    // Older resource profile has not silently gained a context.
    {Fixture f(false);f.local();f.args();CHECK(f.syscall(670).cpu.reason==Stop::unhandled_syscall);}
    {Fixture f;f.args();f.check_return(670,0xffffffff80010002ull);CHECK(!f.m.has_rsx_context());}
    for(const auto mode:{0x10ull,0x800ull,0x210ull,0x100000200ull}) {
        Fixture f;f.local();f.args(mode);CHECK(f.syscall(670).cpu.reason==Stop::model_limit);CHECK(!f.m.has_rsx_context());
    }
    {
        Fixture f;f.local();f.args();f.p.gpr[7]++;
        CHECK(f.syscall(670).cpu.reason==Stop::model_limit && !f.m.has_rsx_context());
    }
    // Range, alignment, aliasing and RX are all rejected before any output.
    for(const auto ptr:{0ull,0x111ull,0x118ull,0x11cull,0x400ull,0x100000110ull}) {
        Fixture f;f.local();f.args();f.p.gpr[3]=ptr;
        f.m.write(0x118,8,0x12345678);
        CHECK(f.syscall(670).cpu.reason==Stop::memory && !f.m.has_rsx_context());
        CHECK(f.m.read(0x118,8)==0x12345678);
    }
    for(unsigned reg=4;reg<=6;reg++) {
        Fixture f;f.local();f.args();f.p.gpr[reg]=0x3fc;
        f.m.write(0x110,4,0xaabbccdd);
        CHECK(f.syscall(670).cpu.reason==Stop::memory && !f.m.has_rsx_context());
        CHECK(f.m.read(0x110,4)==0xaabbccdd);
    }
    {
        Fixture f;f.local();f.create();f.args();
        CHECK(f.syscall(670).cpu.reason==Stop::model_limit && f.m.has_rsx_context());
    }
    {
        Fixture f;f.local();f.create();f.p.gpr[3]=f.m.read(0x100,4);
        CHECK(f.syscall(669).cpu.reason==Stop::model_limit && f.m.rsx_local_size() && f.m.has_rsx_context());
        CHECK(!f.m.free_rsx_local()); // even direct Memory release cannot invalidate the context
    }
    {
        Fixture f;f.local();f.create();
        f.queue(f.m.read(driver+0x12d0,4),0x310,33);
        CHECK(f.syscall(131).cpu.reason==Stop::model_limit && f.m.has_rsx_context());
    }
    {
        Fixture f;f.local();f.create();f.queue(f.m.read(driver+0x12d0,4),0x318,2,0x330);
        CHECK(f.syscall(131).cpu.reason==Stop::memory && f.m.has_rsx_context());
    }
    {
        Fixture f;f.local();f.create();f.p.gpr[3]=1;
        CHECK(f.syscall(141).cpu.reason==Stop::model_limit && !f.proc.wake_us());
    }
    // Actual PPU instruction writes PUT; model stops before following instruction,
    // even if the call budget is only 1. No fabricated GET/REF update.
    for(const auto offset:{0x40ull,0x44ull,0x48ull,0x100000ull+0x12c0,0x100000ull+0x12d0}) {
        Fixture f;f.local();f.create();
        f.p.pc=4;f.p.gpr[3]=1;f.p.gpr[4]=ctrl+offset;
        f.m.write(4,4,0x90640000); // stw r3,0(r4)
        f.m.write(8,4,0x38a00009); // li r5,9 (not reached)
        const auto r=f.proc.run(f.p,f.m,1);
        CHECK(r.cpu.reason==Stop::model_limit && r.cpu.retired==1 && r.cpu.pc==4 && f.p.pc==8);
        CHECK(f.p.gpr[5]!=9 && f.m.read(ctrl+offset,4)==1);
    }
    // Raw 675 in a live context can point to the control area. The post-syscall
    // guard also catches state changes at an exact budget boundary.
    {
        Fixture f;f.local();f.create();
        f.p.gpr[3]=ctrl+0x40;f.p.gpr[4]=0;f.p.gpr[5]=8;
        CHECK(f.syscall(675).cpu.reason==Stop::model_limit);
    }
    {
        Fixture f;f.local();f.create();f.p.gpr[11]=3;f.p.gpr[3]=0;f.p.pc=0;
        CHECK(f.proc.run(f.p,f.m,1).cpu.reason==Stop::guest_exit);
        CHECK(!f.m.has_rsx_context() && !f.m.rsx_local_size());
    }
}
}
int main() { complete_lifecycle();failures();std::cout<<"RSX idle context checks: "<<tests<<'\n'; }
