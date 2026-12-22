#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>

using namespace cellseed;
using U=std::uint64_t;
using Bytes=std::vector<std::uint8_t>;
#define CHECK(x) do { if(!(x)){std::cerr<<__LINE__<<": " #x "\n";std::abort();} } while(false)

struct Test {
    Memory m{1u<<25}; Lv2Process proc; Ppu p;
    Test(const Bytes& b){CHECK(load_elf(b,m)); CHECK(proc.imports().bind(b,m).empty());}
    Result call(U ctrl,U attr) {
        p.gpr[3]=ctrl;p.gpr[4]=attr;
        p.pc=m.read(m.read(0x23008,4),4);
        return proc.run(p,m,1).cpu;
    }
    Bytes snapshot(U a,unsigned n) {
        Bytes out;for(unsigned i=0;i<n;++i)out.push_back(static_cast<std::uint8_t>(m.read(a+i,1)));return out;
    }
};
constexpr U src=0x23020,dst=0x23040,pattern=0x00ff3979b1719e00ull;
void combinations_preserve_padding_and_record_name(const Bytes& f) {
    Test h(f);
    for(unsigned i=0;i<4;++i) {
        const auto addr=dst+i*24; const auto policy=(i&1u)+1,rec=(i&2u)?0x10u:0x20u;
        h.m.write(src,4,policy);h.m.write(src+4,4,rec);h.m.write(src+8,8,pattern+i);
        h.m.copy(addr,Bytes(24,0xab));
        CHECK(h.call(addr,src).reason==Stop::budget && h.p.gpr[3]==0);
        CHECK(h.m.read(addr,8)==0xffffffff00000000ull && h.m.read(addr+8,4)==(rec|policy));
        CHECK(h.m.read(addr+12,4)==0 && h.m.read(addr+20,4)==0xababababu);
        const auto queues=h.proc.lwmutex_queues();CHECK(queues.size()==i+1);
        CHECK(queues.back().control==addr && queues.back().attribute==(rec|policy));
        CHECK(queues.back().name_be==pattern+i);
        const auto id=queues.back().id;CHECK(id && h.m.read(addr+16,4)==id);
        for(unsigned j=0;j<i;++j)CHECK(queues[j].id!=id);
    }
}
void preflight_rejects_bad_windows(const Bytes& f) {
    for(unsigned i=0;i<12;++i) {
        Test h(f);auto heap=h.m.allocate_pages(0x10000,0x10000);CHECK(heap);
        h.m.copy(dst,Bytes(24,0xbb));h.m.copy(heap+65520,Bytes(16,0xcc));
        U out=dst,attr=0x181a0;
        switch(i) {
        case 0: out=0;break; case 1: out=dst+4;break;
        case 2: out=heap+65520;break; case 3: out=0x18000;break; // RX
        case 4: attr=heap+65524;break; case 5: attr=0;break;
        case 6: out=dst+(U{1}<<32);break; case 7: attr+=(U{1}<<32);break;
        case 8: attr+=1;break;case 9: out=PrxImports::arena;break;
        case 10: out=0x23ff0;break;case 11: CHECK(h.m.free_pages(heap)); out=heap;break;
        }
        CHECK(h.call(out,attr).reason==Stop::memory && h.p.gpr[3]==out);
        CHECK(h.proc.lwmutex_queues().empty() && h.snapshot(dst,24)==Bytes(24,0xbb));
        if(i!=11)CHECK(h.snapshot(heap+65520,16)==Bytes(16,0xcc));
        CHECK(h.proc.run(h.p,h.m,9).cpu.retired==0);
    }
}
void invalid_attributes_and_unsupported_policies(const Bytes& f) {
    for(const auto policy : {0u,1u,2u,3u,4u,5u,0xffffffffu})
        for(const auto rec : {0u,0x10u,0x20u,0x30u}) {
            if ((policy==1||policy==2)&&(rec==0x10||rec==0x20))continue;
            Test h(f);h.m.write(src,4,policy);h.m.write(src+4,4,rec);h.m.copy(dst,Bytes(24,0xdf));
            const auto outcome=h.call(dst,src);
            if((policy==3||policy==4) && (rec==0x10||rec==0x20))CHECK(outcome.reason==Stop::model_limit);
            else {CHECK(outcome.reason==Stop::budget && h.p.gpr[3]==0xffffffff80010002ull);}
            CHECK(h.proc.lwmutex_queues().empty() && h.snapshot(dst,24)==Bytes(24,0xdf));
        }
}
void alias_and_heap(const Bytes& f) {
    Test h(f);auto heap=h.m.allocate_pages(65536,65536);CHECK(heap);
    auto a=heap+65512;h.m.write(a+8,4,2);h.m.write(a+12,4,0x20);h.m.write(a+16,8,pattern);
    CHECK(h.call(a,a+8).reason==Stop::budget && h.p.gpr[3]==0);
    CHECK(h.proc.lwmutex_queues().size()==1 && h.proc.lwmutex_queues()[0].name_be==pattern);
    CHECK(h.m.read(a+8,4)==0x22 && h.m.read(a+20,4)==(pattern&0xffffffffull));
    CHECK(h.m.read(a+16,4)==h.proc.lwmutex_queues()[0].id);
}
void bounded_table_and_overlaps(const Bytes& f) {
    for(const int delta:{-16,-8,0,8,16}) {
        Test h(f);CHECK(h.call(dst,0x181a0).reason==Stop::budget);
        const auto before=h.snapshot(dst-24,72);
        CHECK(h.call(static_cast<U>(static_cast<int>(dst)+delta),0x181a0).reason==Stop::model_limit);
        CHECK(h.proc.lwmutex_queues().size()==1 && h.snapshot(dst-24,72)==before);
    }
    Test h(f);
    for(unsigned i=0;i<Lv2Process::lwmutex_limit;++i)CHECK(h.call(dst+24*i,0x181a0).reason==Stop::budget && h.p.gpr[3]==0);
    auto extra=dst+24*Lv2Process::lwmutex_limit;h.m.copy(extra,Bytes(24,0x33));
    CHECK(h.call(extra,0x181a0).reason==Stop::model_limit);
    CHECK(h.proc.lwmutex_queues().size()==Lv2Process::lwmutex_limit && h.snapshot(extra,24)==Bytes(24,0x33));
}
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in.good());
    const Bytes b{std::istreambuf_iterator<char>(in),{}};
    combinations_preserve_padding_and_record_name(b);preflight_rejects_bad_windows(b);
    invalid_attributes_and_unsupported_policies(b);alias_and_heap(b);bounded_table_and_overlaps(b);
    std::cout<<"5/5 PRX lwmutex creation unit cases passed\n";
}
