#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <cstdlib>
using namespace cellseed;
using U=std::uint64_t;
std::uint64_t checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
constexpr ElfOptions options{false,true,false,true,true};
U read(std::span<const std::uint8_t> b,U at,unsigned n){U r=0;for(unsigned i=0;i<n;++i)r=(r<<8)|b[at+i];return r;}
void store(std::vector<std::uint8_t>& b,U at,unsigned n,U v){for(unsigned i=0;i<n;++i)b[at+i]=static_cast<std::uint8_t>(v>>(8*(n-1-i)));}
void rejected(const std::vector<std::uint8_t>& b,ElfOptions opts=options){
    Memory m(1u<<25);m.write(0x10000,4,0xdeadbeef);m.write(0x30000,4,0x12345678);
    const auto e=load_elf(b,m,opts);
    CHECK(!e&&!e.tls&&!e.process_parameters&&m.read(0x10000,4)==0xdeadbeef&&m.read(0x30000,4)==0x12345678&&!m.has_sparse_image()&&!m.data_prefix(0x10000,4,false));
}
void accepted(const std::vector<std::uint8_t>& b,U prio,U stack){
    Memory m(1u<<25);auto e=load_elf(b,m,options);CHECK(e&&e.tls&&e.process_parameters&&m.has_sparse_image());
    const auto& p=*e.process_parameters;
    CHECK(p.version==0x9000&&p.sdk_version==0x00192001&&p.primary_prio==prio&&p.primary_stacksize==stack&&p.malloc_pagesize==0x100000);
    CHECK(!m.map_main_stack(0x20000)&&m.map_main_stack(p.primary_stacksize));
    const auto low=m.main_stack_begin(),top=Memory::stack_end;
    CHECK(top-low==stack&&m.covers(low,stack)&&!m.covers(low-1,2)&&!m.covers(top-1,2));
    CHECK(!m.data_prefix(low-1,8,true)&&m.data_prefix(low,stack+1,true)==stack&&m.data_prefix(top-2,8,false)==2);
    m.write(low,4,0x60000000);std::uint32_t w=123;CHECK(!m.fetch32(low,w)&&w==123&&!m.map_main_stack()&&m.read(low,4)==0x60000000);
    Ppu cpu;cpu.gpr[1]=Memory::initial_sp;const std::array<std::string_view,1> args{"spurs.elf"};
    CHECK(install_entry_arguments(cpu,m,args,{})&&cpu.gpr[3]==1&&m.read(cpu.gpr[1],8)==0);
}
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    const auto phoff=read(b,32,8),phsize=read(b,54,2),phnum=read(b,56,2);U ph=0;
    for(U i=0;i<phnum;++i)if(read(b,phoff+i*phsize,4)==0x60000001){CHECK(!ph);ph=phoff+i*phsize;}
    CHECK(ph&&read(b,ph+32,8)==32&&read(b,ph+40,8)==32);
    const auto off=read(b,ph+8,8),stack=read(b,off+20,4);
    CHECK((stack==0x10000||stack==Memory::stack_bytes)&&read(b,off+16,4)==1001);
    rejected(b,{false,true,false,true});rejected(b,{false,true,true,true});
    for(unsigned i:{0u,1u,2u,3u,5u,6u,7u}){auto x=b;x[off+4*i+3]^=1;rejected(x);}
    for(U v:{3072ull,0xffffffffull,0x80000000ull}){auto x=b;store(x,off+16,4,v);rejected(x);}
    for(unsigned q:{7u,15u,23u,31u,39u,47u,55u}){auto x=b;x[ph+q]^=1;rejected(x);}
    auto x=b;x[ph+23]^=8;x[ph+31]^=8;rejected(x);
    x=b;for(U i=0;i<phnum;++i)if(read(b,phoff+i*phsize,4)==0x60000002)store(x,phoff+i*phsize,4,0x60000001);rejected(x);
    accepted(b,1001,stack);
    for(U v:{0ull,1000ull,3071ull}){x=b;store(x,off+16,4,v);accepted(x,v,stack);}
    x=b;const auto other=stack==0x10000?Memory::stack_bytes:0x10000u;store(x,off+20,4,other);accepted(x,1001,other);
    std::cout<<"Explicit PSL1GHT process32 record checks="<<checks<<"; 21 atomic negative cases, 5 bounded metadata/stack admissions; no scheduling or guest mutation\n";
}
