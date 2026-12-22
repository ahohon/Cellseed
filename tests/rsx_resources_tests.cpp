#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <iostream>

using namespace cellseed;
namespace {
std::uint64_t tests=0;
#define CHECK(x) do { ++tests; if(!(x)) {std::cerr<<__FILE__<<':'<<__LINE__<<": " #x "\n";std::abort();} } while(false)
struct Fixture {
    Memory m{4096};
    Ppu p;
    Lv2Process proc;
    explicit Fixture(bool opt=true) {
        m.set_image_writable({{0x100,0x100}});
        m.set_image_readable({{0x100,0x100}});
        m.write(0,4,0x44000002);
        if(opt)CHECK(proc.enable_rsx_resources());
    }
    Lv2Result syscall(std::uint64_t nr) {
        p.pc=0;p.gpr[11]=nr;
        return proc.run(p,m,1);
    }
    void map_args(std::uint64_t out=0x100,std::uint64_t id=8) {
        p.gpr[3]=out;p.gpr[4]=UINT64_MAX;p.gpr[5]=id;
    }
    void alloc_args(std::uint64_t h=0x108,std::uint64_t a=0x110,std::uint64_t n=0x100000) {
        p.gpr[3]=h;p.gpr[4]=a;p.gpr[5]=n;
        p.gpr[6]=8;p.gpr[7]=0x300000;p.gpr[8]=16;p.gpr[9]=8;
    }
    void ok(std::uint64_t nr) { const auto r=syscall(nr); CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1 && p.gpr[3]==0); }
};
void map_device() {
    Fixture f;
    const auto base=Memory::rsx_device_base;
    CHECK(!f.m.covers(base,1));
    f.m.write(0x108,8,0x1234567887654321ull);
    f.map_args(); f.p.gpr[4]=0x108;
    f.ok(675);
    CHECK(f.m.has_rsx_device() && f.m.read(0x100,8)==base);
    CHECK(f.m.read(0x108,8)==0x1234567887654321ull);
    CHECK(f.m.covers(base,Memory::rsx_device_bytes));
    CHECK(!f.m.covers(base-1,2) && !f.m.covers(base+Memory::rsx_device_bytes-1,2));
    CHECK(f.m.data_prefix(base+Memory::rsx_device_bytes-3,8,true)==3);
    std::uint32_t instruction=0;
    CHECK(!f.m.fetch32(base,instruction));
    f.m.write(base,8,0x1020304050607080ull); f.map_args(0x118); f.ok(675);
    CHECK(f.m.read(0x118,8)==base && f.m.read(base,8)==0x1020304050607080ull);
    f.p.gpr[3]=0;f.p.gpr[11]=3;f.p.pc=0;
    CHECK(f.proc.run(f.p,f.m,1).cpu.reason==Stop::guest_exit);
    CHECK(!f.m.has_rsx_device() && !f.m.covers(base,8));
}
void local_memory() {
    Fixture f;
    constexpr auto base=Memory::rsx_local_base;
    constexpr std::uint32_t size=0x200000;
    const auto before=f.m.user_memory_size();
    CHECK(!f.m.covers(base,1));
    f.alloc_args(0x108,0x110,size);f.ok(668);
    const auto handle=f.m.read(0x108,4);
    CHECK(handle && f.m.read(0x110,8)==base);
    CHECK(f.m.rsx_local_size()==size && f.m.user_memory_size().available==before.available);
    CHECK(f.m.read(base,8)==0 && f.m.read(base+size-8,8)==0);
    CHECK(!f.m.covers(base-1,2) && !f.m.covers(base+size-1,2));
    CHECK(f.m.data_prefix(base+size-2,5,false)==2 && f.m.valid_output(base+size-8,8));
    std::uint32_t op=0;
    CHECK(!f.m.fetch32(base,op));
    f.m.write(base+size-8,8,0xabcdef01234567ull);
    CHECK(f.m.copy_from(base,f.m,base+size-8,8));
    CHECK(f.m.read(base,8)==0xabcdef01234567ull);
    f.alloc_args(0x118,0x120,0x100000);
    f.m.write(0x118,4,0x11111111);
    f.m.write(0x120,8,0x2222222233333333ull);
    CHECK(f.syscall(668).cpu.reason==Stop::budget && f.p.gpr[3]==0xffffffff80010004ull);
    CHECK(f.m.read(0x118,4)==0x11111111 && f.m.read(0x120,8)==0x2222222233333333ull);
    CHECK(f.m.read(base,8)==0xabcdef01234567ull);
    f.p.gpr[3]=handle;f.ok(669);CHECK(!f.m.covers(base,1));
    f.alloc_args();f.ok(668);
    CHECK(f.m.read(base,8)==0 && f.m.read(0x108,4)!=handle);
    const auto new_handle=f.m.read(0x108,4);
    CHECK(new_handle);
    f.p.gpr[3]=handle;CHECK(f.syscall(669).cpu.reason==Stop::model_limit);
    CHECK(f.m.covers(base,1)); // terminal stop does not silently destroy allocation
}
void full_size() {
    Fixture f;
    constexpr auto base=Memory::rsx_local_base;
    constexpr auto n=Memory::rsx_local_limit;
    f.alloc_args(0x108,0x110,n);f.ok(668);
    CHECK(f.m.rsx_local_size()==n && f.m.covers(base,n));
    CHECK(!f.m.covers(std::uint64_t{base}+n-1,2));
    CHECK(!f.m.covers(Memory::stack_begin-Memory::stack_guard,1));
    CHECK(f.m.read(base+n-8,8)==0);
    f.m.write(base+n-8,8,0x1234567887654321ull);
    CHECK(f.m.read(base+n-8,8)==0x1234567887654321ull);
    f.p.gpr[3]=f.m.read(0x108,4);f.ok(669);
    CHECK(!f.m.covers(base,1));
}
void rejects() {
    for(const auto nr:{668u,669u,675u}) {
        Fixture f(false);f.map_args();CHECK(f.syscall(nr).cpu.reason==Stop::unhandled_syscall);
        CHECK(!f.m.has_rsx_device() && !f.m.rsx_local_size());
    }
    for(const auto pointer:{0ull,0x101ull,0x1fcull,0x100000100ull}) {
        Fixture f;f.map_args(pointer);
        CHECK(f.syscall(675).cpu.reason==Stop::memory && !f.m.has_rsx_device());
    }
    {
        Fixture f;f.map_args(0x100,7);
        CHECK(f.syscall(675).cpu.reason==Stop::model_limit && !f.m.has_rsx_device());
    }
    for(const auto size:{0ull,0x100001ull,0x10100000ull,0x1000100000ull}) {
        Fixture f;f.alloc_args(0x108,0x110,size);
        CHECK(f.syscall(668).cpu.reason==Stop::model_limit && !f.m.rsx_local_size());
    }
    for(unsigned reg=6;reg<10;reg++) {
        Fixture f;f.alloc_args();f.p.gpr[reg]^=1;
        CHECK(f.syscall(668).cpu.reason==Stop::model_limit && !f.m.rsx_local_size());
    }
    for(const auto h:{0ull,0x109ull,0x110ull,0x114ull,0x200ull}) {
        Fixture f;f.alloc_args(h,0x110);f.m.write(0x110,8,0x1122334455667788ull);
        CHECK(f.syscall(668).cpu.reason==Stop::memory && !f.m.rsx_local_size());
        CHECK(f.m.read(0x110,8)==0x1122334455667788ull);
    }
    {
        Fixture f;f.alloc_args();f.ok(668);
        Ppu alien;alien.gpr[11]=669;alien.gpr[3]=f.m.read(0x108,4);
        CHECK(f.proc.run(alien,f.m,1).cpu.reason==Stop::model_limit && f.m.rsx_local_size());
        f.p.gpr[3]=0;CHECK(f.syscall(3).cpu.reason==Stop::guest_exit);
        CHECK(!f.m.rsx_local_size());
    }
    {
        Fixture f;f.p.gpr[3]=0;CHECK(f.syscall(669).cpu.reason==Stop::model_limit);
    }
    // Still fails explicitly, not a fictional context creation.
    { Fixture f;CHECK(f.syscall(670).cpu.reason==Stop::unhandled_syscall); }
}
}
int main() {
    map_device();local_memory();full_size();rejects();
    std::cout<<"RSX resource checks: "<<tests<<'\n';
}
