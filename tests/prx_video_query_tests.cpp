#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;using U=std::uint64_t;using Bytes=std::vector<std::uint8_t>;
#define CHECK(b) do{if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
struct T{
    Memory m{1u<<25}; Lv2Process proc; Ppu p;
    T(const Bytes& b){CHECK(load_elf(b,m));CHECK(proc.imports().bind(b,m).empty());}
    Result call(unsigned index,U a,U b,U c=0,U d=0) {
        p.pc=m.read(m.read(0x23000+4*index,4),4);p.gpr[3]=a;p.gpr[4]=b;p.gpr[5]=c;p.gpr[6]=d;
        return proc.run(p,m,1).cpu;
    }
};
constexpr U dst=0x23042,illegal=0xffffffff8002b222ull;
void valid_output_layout_and_duplicate(const Bytes& b){
    T t(b);const auto h=t.m.allocate_pages(65536,65536);CHECK(h);
    for(const U addr : {dst,U{h+65532}}){
        struct Mode{std::uint32_t id,w,h;};
        constexpr Mode modes[]={{1,1920,1080},{2,1280,720},{4,720,480},{5,720,576},
                                {10,1600,1080},{11,1440,1080},{12,1280,1080},{13,960,1080}};
        for(const auto [id,width,height] : modes){
            t.m.write(addr-2,2,0xdcdc);t.m.write(addr,4,0xffffffff);
            CHECK(t.call(0,id,addr).reason==Stop::budget && !t.p.gpr[3]);
            CHECK(t.m.read(addr,2)==width && t.m.read(addr+2,2)==height && t.m.read(addr-2,2)==0xdcdc);
            CHECK(!t.proc.gcm_init_probe());
            CHECK(t.call(0,(U{0xdeadcafe}<<32)|id,addr).reason==Stop::budget && !t.p.gpr[3]);
        }
    }
}
void errors_do_not_modify_the_result(const Bytes& b) {
    for(unsigned i=0;i<11;++i){
        T t(b);const auto heap=t.m.allocate_pages(65536,65536);CHECK(heap);
        t.m.write(dst,4,0xface600d);t.m.write(heap+65534,2,0xbaa1);
        U ptr=dst,id=2;Stop want=Stop::memory;
        switch(i){case 0:ptr=0;want=Stop::budget;break;case 1:ptr=dst+1;break;
        case 2:ptr=heap+65534;break;case 3:ptr=0x18000;break;case 4:ptr=PrxImports::arena;break;
        case 5:ptr=dst+(U{1}<<32);break;case 6:ptr=heap;CHECK(t.m.free_pages(heap));break;
        case 7:id=0;want=Stop::budget;break;case 8:id=3;want=Stop::budget;break;
        case 9:id=0x81;want=Stop::model_limit;break;case 10:id=0x100u;want=Stop::model_limit;break;}
        CHECK(t.call(0,id,ptr).reason==want);
        CHECK(t.m.read(dst,4)==0xface600d && !t.proc.gcm_init_probe());
        if(i!=6)CHECK(t.m.read(heap+65534,2)==0xbaa1);
        if(want==Stop::budget)CHECK(t.p.gpr[3]==illegal);else CHECK(t.p.gpr[3]==id);
    }
}
void probe_argument_bits_not_device_state(const Bytes& b){
    T t(b);const auto h=t.m.allocate_pages(1u<<20,1u<<20);CHECK(h);t.m.write(h,4,0xdeadbeef);
    constexpr U out=0x23050;t.m.write(out,4,0x1ab8);
    auto r=t.call(3,out,0x10000,0x100000,h);CHECK(r.reason==Stop::unhandled_import && r.detail==0x15bae46b);
    CHECK(t.proc.gcm_init_probe());const auto& g=*t.proc.gcm_init_probe();
    CHECK(g.output==out && g.command_bytes==0x10000 && g.io_bytes==0x100000 && g.io_address==h && g.window32);
    CHECK(g.output32_writable && g.io_address_1m && g.io_size_1m && g.command_within_io && g.io_readable && g.io_writable);
    CHECK(t.m.read(out,4)==0x1ab8 && t.m.read(h,4)==0xdeadbeef && t.p.gpr[3]==out && t.proc.tty().empty());
    CHECK(t.proc.run(t.p,t.m,500).cpu.retired==0);
}
void bounded_queries_do_not_read_unmapped_memory(const Bytes& b){
    T t(b);auto h=t.m.allocate_pages(1u<<20,1u<<20);CHECK(h);
    auto probe=[&](U out,U cmd,U len,U a){t.p.gpr[3]=out;t.p.gpr[4]=cmd;t.p.gpr[5]=len;t.p.gpr[6]=a;return inspect_gcm_init(t.p,t.m);};
    for(auto g:{probe(0,0,0,0),probe(dst+1,1,1,UINT64_MAX),probe(0x18000,1,UINT64_MAX,h),probe(0x18000,2,2,UINT32_MAX)}){
        CHECK(!g.window32 && !g.io_readable && !g.io_writable && !g.output32_writable);
    }
    const auto rx=probe(0x23050,4,4,0x18000);CHECK(rx.io_readable && !rx.io_writable && !rx.io_address_1m && !rx.io_size_1m);
    const auto end=probe(0x23050,8,4,UINT32_MAX-3);CHECK(end.window32 && !end.command_within_io && !end.io_readable);
    const auto zero=probe(0x23050,0,0,h);CHECK(!zero.io_size_1m && !zero.io_readable && !zero.command_within_io);
    CHECK(t.m.free_pages(h));const auto stale=probe(0x23050,0x10000,1u<<20,h);
    CHECK(stale.io_address_1m && stale.io_size_1m && stale.window32 && !stale.io_readable && !stale.io_writable);
}
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in.good());Bytes b{std::istreambuf_iterator<char>(in),{}};
    valid_output_layout_and_duplicate(b);errors_do_not_modify_the_result(b);probe_argument_bits_not_device_state(b);
    bounded_queries_do_not_read_unmapped_memory(b);std::cout<<"4/4 PRX video and GCM probe unit cases passed\n";
}
