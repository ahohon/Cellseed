#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <iostream>
#include <stdexcept>
using namespace cellseed;
using U=std::uint64_t;
std::uint64_t checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
constexpr U ro=0x10000000,rw=0x10010000,output=rw+8,base=0x20000000,size=0x10000000;
struct Harness {
    Memory m{1u<<25};
    Ppu p;
    Lv2Process proc{CellTls{0x10000,0,16}};
    explicit Harness(bool enabled=true,bool sparse=true){
        if(sparse)CHECK(m.install_sparse_image({{static_cast<std::uint32_t>(ro),false,std::vector<std::uint8_t>(32,0x5a)},
            {static_cast<std::uint32_t>(rw),true,std::vector<std::uint8_t>(32,0x6b)}}));
        CHECK(proc.enable_sparse_spinlock_initialize());
        if(enabled)CHECK(proc.enable_mmapper_address_reservation());
        m.write(0x10000,4,0x44000002);p.pc=0x10000;p.gpr[11]=330;
        p.gpr[3]=size;p.gpr[4]=0x40f;p.gpr[5]=0;p.gpr[6]=output;
    }
    void reset(){p.pc=0x10000;p.gpr[11]=330;p.gpr[3]=size;p.gpr[4]=0x40f;p.gpr[5]=0;p.gpr[6]=output;}
    Lv2Result run(){return proc.run(p,m,1);}
};
void exact(){
    Harness h;
    CHECK(!h.proc.enable_mmapper_address_reservation() && !h.proc.enable_thread_pair());
    const auto heap=h.m.allocate_pages(0x100000,0x100000);
    CHECK(heap==0x30000000u && h.m.user_memory_size().available==3*1024*1024);
    h.m.write(heap,4,0x99aabbccu);
    CHECK(h.m.allocate_rsx_local(0x100000) && h.m.map_rsx_context());
    CHECK(h.m.map_rsx_io(0,heap,0x100000)==RsxIoResult::ready && h.m.read_rsx_io_word(0).value()==0x99aabbccu);
    const auto regs=h.p.gpr;auto r=h.run(); const auto& res=h.proc.mmapper_address_reservation();
    CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1 && res && res->base==base && res->size==size && res->flags==0x40f);
    CHECK(h.m.read(output,4)==base && h.m.read(output-4,4)==0x6b6b6b6bu && h.m.read(output+4,4)==0x6b6b6b6bu);
    auto want=regs;want[3]=0;CHECK(h.p.gpr==want);
    CHECK(h.m.size()==1u<<25 && h.m.user_memory_size().total==4*1024*1024 && h.m.user_memory_size().available==3*1024*1024);
    CHECK(h.m.read(heap,4)==0x99aabbccu && h.m.read_rsx_io_word(0).value()==0x99aabbccu);
    CHECK(h.m.map_rsx_io(0x100000,base,0x100000)==RsxIoResult::invalid &&
        !h.m.read_rsx_io_word(0x100000) && !h.m.rsx_io_offset(base));
    // Check both endpoints of every 64 KiB page independently. Reservation
    // is never a mapped page and never an input/output, DMA or fetch range.
    for(U a=base;a<base+size;a+=0x10000){
        for(const U edge:{a,a+0xffff}){
            std::uint32_t op=0;CHECK(!h.m.covers(edge,1) && !h.m.data_prefix(edge,1,false) &&
              !h.m.data_prefix(edge,1,true) && !h.m.fetch32(edge,op));
        }
    }
    unsigned denied=0;try{(void)h.m.read(base,4);}catch(const std::out_of_range&){++denied;}
    try{h.m.write(base,4,0);}catch(const std::out_of_range&){++denied;}CHECK(denied==2);
    Memory dma(256*1024);CHECK(!dma.copy_from(0,h.m,base,4) && !h.m.copy_from(base,dma,0,4));
    // Existing user allocation remains separate at the exact end of VA.
    const auto next=h.m.allocate_pages(0x100000,0x100000);CHECK(next==0x30100000u);
    h.reset();h.p.gpr[6]=output+4;const auto before=h.p.gpr;r=h.run();
    CHECK(r.cpu.reason==Stop::model_limit && r.syscall==330 && h.p.gpr==before &&
        h.m.read(output+4,4)==0x6b6b6b6bu && h.proc.mmapper_address_reservation()->base==base);
}
void negatives(){
    {Harness h(false);auto r=h.run();CHECK(r.cpu.reason==Stop::unhandled_syscall && r.syscall==330 &&
        !h.proc.mmapper_address_reservation() && h.m.read(output,4)==0x6b6b6b6bu);}
    {Harness h(true,false);auto r=h.run();CHECK(r.cpu.reason==Stop::model_limit && !h.proc.mmapper_address_reservation());}
    {Lv2Process p;CHECK(!p.enable_mmapper_address_reservation());}
    for(const auto& [reg,value]:std::array<std::pair<unsigned,U>,18>{
      {{3,0},{3,0x100000},{3,size-1},{3,size*2},{3,0x100000000ull},
       {4,0x400},{4,0x20f},{4,0x140f},{4,0x10000040full},
       {5,0x1000},{5,0x10000000},{6,0},{6,output+1},{6,ro},
       {6,rw+32},{6,0x10000},{6,base},{6,0x100010008ull}}}){
        Harness h;h.p.gpr[reg]=value;auto before=h.p.gpr;auto r=h.run();
        CHECK(r.cpu.reason==Stop::model_limit && r.syscall==330 && h.p.gpr==before &&
            !h.proc.mmapper_address_reservation() && h.m.read(output,4)==0x6b6b6b6bu);
    }
    {Harness h;h.m.write(0x10004,4,0x60000000);h.p.pc=0x10004;
     CHECK(h.run().cpu.reason==Stop::budget);Ppu other=h.p;other.pc=0x10000;
     CHECK(h.proc.run(other,h.m,1).cpu.reason==Stop::model_limit && !h.proc.mmapper_address_reservation());
     Memory other_memory(1u<<25);h.reset();CHECK(h.proc.run(h.p,other_memory,1).cpu.reason==Stop::model_limit);}
    for(const U n:{331ull,332ull,334ull,337ull}){
        Harness h;h.p.gpr[11]=n;auto r=h.run();CHECK(r.cpu.reason==Stop::unhandled_syscall && r.syscall==n &&
            !h.proc.mmapper_address_reservation());
    }
    // Real synthetic guest process-exit transition releases the metadata,
    // without enabling any unsupported exit syscall.
    {Harness h;CHECK(h.run().cpu.reason==Stop::budget && h.proc.mmapper_address_reservation());
     h.p.pc=0x10000;h.p.gpr[11]=3;h.p.gpr[3]=0;
     CHECK(h.run().cpu.reason==Stop::guest_exit && !h.proc.mmapper_address_reservation());}
}
int main(){exact();negatives();std::cout<<"bounded mmapper reservation checks="<<checks<<" metadata only, all 8192 page-edge probes inaccessible\n";}
