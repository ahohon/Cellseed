#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <iostream>

using namespace cellseed;
namespace {
std::uint64_t tests=0;
#define CHECK(x) do { ++tests; if(!(x)) {std::cerr<<__FILE__<<':'<<__LINE__<<": " #x "\n";std::abort();} } while(false)
constexpr std::uint64_t sc=0x44000002;
constexpr std::uint64_t ctrl=Memory::rsx_context_base;
constexpr std::uint32_t page=0x100000;
struct Fixture {
    Memory m{4096};Ppu p;Lv2Process proc;
    std::uint64_t id=0;
    explicit Fixture(bool opt=true) {
        m.set_image_writable({{0x100,0x300}});m.set_image_readable({{0x100,0x300}});
        m.write(0,4,sc);
        CHECK(opt?proc.enable_rsx_mapped_fifo():proc.enable_rsx_idle_context());
        p.gpr[3]=0x100;p.gpr[4]=0x108;p.gpr[5]=page;p.gpr[6]=8;
        p.gpr[7]=0x300000;p.gpr[8]=16;p.gpr[9]=8;ok(668);
        p.gpr[3]=0x110;p.gpr[4]=0x118;p.gpr[5]=0x120;p.gpr[6]=0x128;
        p.gpr[7]=m.read(0x100,4);p.gpr[8]=0x200;ok(670);
        id=m.read(0x110,4);
    }
    Lv2Result syscall(std::uint64_t n) {
        p.pc=0;p.gpr[11]=n;return proc.run(p,m,1);
    }
    void ok(std::uint64_t n,std::uint64_t rc=0) {
        const auto r=syscall(n);CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1 && p.gpr[3]==rc);
    }
    std::uint64_t alloc(std::uint64_t size=page,std::uint64_t flags=0x400) {
        p.gpr[3]=size;p.gpr[4]=flags;p.gpr[5]=0x130;ok(348);return m.read(0x130,4);
    }
    void args(std::uint64_t io,std::uint64_t ea,std::uint64_t size=page,std::uint64_t flags=0) {
        p.gpr[3]=id;p.gpr[4]=io;p.gpr[5]=ea;p.gpr[6]=size;p.gpr[7]=flags;
    }
    void map(std::uint64_t io,std::uint64_t ea,std::uint64_t size=page){args(io,ea,size);ok(672);}
    void unmap(std::uint64_t io,std::uint64_t size=page){p.gpr[3]=id;p.gpr[4]=io;p.gpr[5]=size;ok(673);}
    void reset(std::uint64_t offset) {
        p.gpr[3]=id;p.gpr[4]=1;p.gpr[5]=offset;p.gpr[6]=offset;p.gpr[7]=0;p.gpr[8]=0;ok(674);
    }
    Lv2Result store(std::uint64_t offset,std::uint32_t value) {
        p.pc=4;p.gpr[3]=value;p.gpr[4]=ctrl+offset;
        m.write(4,4,0x90640000); // stw r3,0(r4)
        m.write(8,4,0x38a00009); // li r5,9 must not run after failed store
        return proc.run(p,m,1);
    }
};
void map_lifetimes(){
    Fixture f;
    const auto a=f.alloc(2*page),b=f.alloc();
    f.map(0,a,2*page);f.map(0,a,2*page); // identical is idempotent
    f.map(0xff00000,b);
    CHECK(f.m.rsx_io_pins_allocation(a) && f.m.rsx_io_pins_allocation(b));
    CHECK(!f.m.free_pages(a) && !f.m.free_pages(b));
    f.m.write(a+page-4,4,0x12345678);f.m.write(a+page,4,0xabcdef00);
    CHECK(f.m.read_rsx_io_word(page-4)==0x12345678u);
    CHECK(f.m.read_rsx_io_word(page)==0xabcdef00u);
    f.m.write(b+page-4,4,0x11223344);
    CHECK(f.m.read_rsx_io_word(0xffffffc)==0x11223344u);
    CHECK(!f.m.read_rsx_io_word(0x10000000) && !f.m.read_rsx_io_word(1));
    f.unmap(page);CHECK(!f.m.read_rsx_io_word(page) && f.m.rsx_io_pins_allocation(a));
    f.unmap(page); // unmapped hole is legal, no extra resources affected
    CHECK(f.m.read_rsx_io_word(page-4)==0x12345678u);
    f.unmap(0);CHECK(!f.m.rsx_io_pins_allocation(a) && f.m.free_pages(a));
    f.p.gpr[3]=f.id;f.ok(671); // releases remaining IO mappings and pins
    CHECK(!f.m.rsx_io_pins_allocation(b) && f.m.free_pages(b));
    CHECK(!f.m.read_rsx_io_word(0xffffffc));
}
void cross_page_fifo(){
    Fixture f;
    const auto a=f.alloc(),b=f.alloc();
    // Two consecutive IO pages map to reversed effective pages.
    f.map(0x600000,b);f.map(0x700000,a);
    f.reset(0x6ffffc);
    f.m.write(b+page-4,4,0x00040050);f.m.write(a,4,0xaabbccdd);
    CHECK(f.m.read(ctrl+0x44,4)==0x6ffffc && f.m.read(ctrl+0x48,4)==0);
    CHECK(f.store(0x40,0x700004).cpu.reason==Stop::budget);
    CHECK(f.m.read(ctrl+0x44,4)==0x700004 && f.m.read(ctrl+0x48,4)==0xaabbccdd);
    // Producer mutations are not snapshotted. REF remains unchanged until PUT.
    f.m.write(a+4,4,0);f.m.write(a+8,4,0x00040050);f.m.write(a+12,4,0x12345678);
    CHECK(f.m.read(ctrl+0x48,4)==0xaabbccdd);
    CHECK(f.store(0x40,0x700010).cpu.reason==Stop::budget);
    CHECK(f.m.read(ctrl+0x44,4)==0x700010 && f.m.read(ctrl+0x48,4)==0x12345678);
    const auto& s=f.proc.rsx_fifo_stats();
    CHECK(s.maps==2 && s.resets==1 && s.publishes==2 && s.nops==1 && s.set_refs==2);
    f.reset(0x600000);CHECK(f.m.read(ctrl+0x48,4)==0x12345678); // reset preserves REF
    f.unmap(0x600000,2*page);
    f.p.gpr[3]=a;f.ok(349);f.p.gpr[3]=b;f.ok(349);
    f.p.gpr[3]=f.id;f.ok(671);
    CHECK(s.unmaps==1);
}
void boundary_and_rebind(){
    Fixture f;
    const auto a=f.alloc(),b=f.alloc();
    f.map(0xff00000,a);
    f.reset(0xffffffc);
    f.m.write(a+page-4,4,0); // last word in the entire IO address space
    CHECK(f.store(0x40,Memory::rsx_io_limit).cpu.reason==Stop::budget);
    CHECK(f.m.read(ctrl+0x44,4)==Memory::rsx_io_limit);
    f.unmap(0xff00000);CHECK(!f.m.rsx_io_pins_allocation(a));
    f.map(0xff00000,b);f.reset(0xfffffe8);
    f.m.write(b+page-24,4,0x00040050);f.m.write(b+page-20,4,0xfeedface);
    CHECK(f.store(0x40,0xffffff0).cpu.reason==Stop::budget);
    CHECK(f.m.read(ctrl+0x48,4)==0xfeedface);
    CHECK(f.m.read(a+page-24,4)==0); // different guest backing used after rebind
    f.p.gpr[3]=0;CHECK(f.syscall(3).cpu.reason==Stop::guest_exit);
    CHECK(!f.m.rsx_io_pins_allocation(b) && !f.m.read_rsx_io_word(0xffffff0));
}
void rejects(){
    constexpr std::uint64_t err=0xffffffff80010002ull;
    {Fixture f(false);const auto a=f.alloc();f.args(0,a);CHECK(f.syscall(672).cpu.reason==Stop::unhandled_syscall);}
    {Fixture f;const auto a=f.alloc();
     for(const auto io:{1ull,0x10000000ull,0x100000000ull,0xffffffffffffffffull}){
        f.args(io,a);f.ok(672,err);CHECK(!f.m.read_rsx_io_word(0));
     }
     for(const auto ea:{0ull,0x30000001ull,0x40000000ull,0x60000000ull,0xc0000000ull,0xffffffffffffffffull}){
        f.args(0,ea);f.ok(672,err);CHECK(!f.m.read_rsx_io_word(0));
     }
     for(const auto size:{0ull,4ull,0x200000ull,0x10100000ull,0xffffffffffffffffull}){
        f.args(0,a,size);f.ok(672,err);CHECK(!f.m.read_rsx_io_word(0));
     }
     f.args(0,a);f.p.gpr[3]++;f.ok(672,err);
     CHECK(!f.m.rsx_io_pins_allocation(a));
     f.p.gpr[3]=f.id;f.p.gpr[4]=1;f.p.gpr[5]=page;f.ok(673,err);
    }
    {
        Fixture f;const auto a=f.alloc(page,0x200); // aligned EA alone does not turn 64KiB pages into 1MiB pages
        f.args(0,a);f.ok(672,err);CHECK(!f.m.rsx_io_pins_allocation(a));
        CHECK(f.m.free_pages(a));const auto b=f.alloc();CHECK(b==a);
        f.map(0,b);CHECK(f.m.rsx_io_pins_allocation(b));
    }
    {
        Fixture f;const auto a=f.alloc();f.args(0,a,page,1ull<<60);
        CHECK(f.syscall(672).cpu.reason==Stop::model_limit && !f.m.rsx_io_pins_allocation(a));
    }
    {
        Fixture f;const auto a=f.alloc(3*page);f.map(page,a+2*page);
        f.args(0,a,2*page); // first page free, second conflicts: no partial map
        CHECK(f.syscall(672).cpu.reason==Stop::model_limit);
        CHECK(!f.m.read_rsx_io_word(0) && f.m.read_rsx_io_word(page)==0u);
    }
    {
        Fixture f;const auto a=f.alloc();f.map(0,a);
        f.args(page,a);CHECK(f.syscall(672).cpu.reason==Stop::model_limit);
        CHECK(!f.m.read_rsx_io_word(page) && f.m.read_rsx_io_word(0)==0u);
    }
    {
        Fixture f;const auto a=f.alloc();f.map(0,a);f.p.gpr[3]=a;
        CHECK(f.syscall(349).cpu.reason==Stop::model_limit && f.m.rsx_io_pins_allocation(a));
    }
    {
        Fixture f;const auto a=f.alloc();f.map(0,a);f.reset(0);
        f.m.write(a,4,0x00040050);f.m.write(a+4,4,0x4455);f.m.write(a+8,4,0x00041d94);
        CHECK(f.store(0x40,12).cpu.reason==Stop::model_limit);
        CHECK(f.m.read(ctrl+0x44,4)==0 && f.m.read(ctrl+0x48,4)==0 &&
              f.proc.rsx_fifo_stats().publishes==0); // entire bad batch rejected
    }
    {
        Fixture f;const auto a=f.alloc();f.map(0,a);f.reset(page-4);
        f.m.write(a+page-4,4,0x00040050); // parameter lies in an unmapped IO page
        CHECK(f.store(0x40,page+4).cpu.reason==Stop::model_limit);
        CHECK(f.m.read(ctrl+0x44,4)==page-4 && f.m.read(ctrl+0x48,4)==0);
    }
    {
        Fixture f;const auto a=f.alloc();f.map(0,a);f.reset(0);f.unmap(0);
        CHECK(f.store(0x40,4).cpu.reason==Stop::model_limit);
    }
    for(const auto put:{1u,0x10004u,0x10000004u}){
        Fixture f;const auto a=f.alloc();f.map(0,a);f.reset(0);
        CHECK(f.store(0x40,put).cpu.reason==Stop::model_limit);
        CHECK(f.m.read(ctrl+0x44,4)==0);
    }
    {
        Fixture f;const auto a=f.alloc();f.map(0,a);f.reset(4);
        CHECK(f.store(0x40,0).cpu.reason==Stop::model_limit);
    }
    {
        Fixture f;const auto a=f.alloc();f.map(0,a);f.reset(0);
        f.m.write(a,4,0x00040050);
        CHECK(f.store(0x40,4).cpu.reason==Stop::model_limit);
    }
    {
        Fixture f;const auto a=f.alloc();f.map(0,a);
        CHECK(f.store(0x40,4).cpu.reason==Stop::model_limit); // before reset
    }
    {
        Fixture f;const auto a=f.alloc();f.map(0,a);f.reset(0);
        CHECK(f.store(0x44,4).cpu.reason==Stop::model_limit); // forged GET
    }
    {
        Fixture f;const auto a=f.alloc();f.map(0,a);f.reset(0);
        CHECK(f.store(0x48,4).cpu.reason==Stop::model_limit); // forged REF
    }
    {
        Fixture f;const auto a=f.alloc();f.map(0,a);
        f.p.gpr[3]=f.id;f.p.gpr[4]=1;f.p.gpr[5]=f.p.gpr[6]=page;f.p.gpr[7]=f.p.gpr[8]=0;
        CHECK(f.syscall(674).cpu.reason==Stop::model_limit); // reset offset unmapped
    }
    {
        Fixture f;const auto a=f.alloc();f.map(0,a);
        f.p.gpr[3]=f.id;f.p.gpr[4]=0x102;f.p.gpr[5]=f.p.gpr[6]=f.p.gpr[7]=f.p.gpr[8]=0;
        CHECK(f.syscall(674).cpu.reason==Stop::model_limit); // no fake flip
    }
}
}
int main(){map_lifetimes();cross_page_fifo();boundary_and_rebind();rejects();std::cout<<"RSX mapped FIFO checks: "<<tests<<'\n';}
