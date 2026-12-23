#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
using namespace cellseed;
using U=std::uint64_t;
std::uint64_t checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
constexpr U ro=0x10000000,rw=0x10010000;
constexpr ElfOptions options{false,true,false,true};
U read(std::span<const std::uint8_t> b,U at,unsigned n){
    U r=0;for(unsigned i=0;i<n;++i)r=(r<<8)|b[at+i];return r;
}
void put(std::vector<std::uint8_t>& b,U at,unsigned n,U value){
    for(unsigned i=0;i<n;++i)b[at+i]=static_cast<std::uint8_t>(value>>(8*(n-1-i)));
}
std::vector<std::uint8_t> file(const char* path){
    std::ifstream in(path,std::ios::binary);CHECK(in);return {std::istreambuf_iterator<char>(in),{}};
}
void refuse(const std::vector<std::uint8_t>& b,const char* name,ElfOptions opts=options){
    Memory m(1u<<25);m.write(0x10000,4,0xaabbccddu);
    const auto e=load_elf(b,m,opts);
    CHECK(!e && !m.has_sparse_image() && !m.covers(ro,1) && !m.covers(rw,1) &&
        m.read(0x10000,4)==0xaabbccddu && m.size()==(1u<<25));
    std::cout<<"REFUSED "<<name<<": "<<e.error<<"\n";
}
void negatives(const std::vector<std::uint8_t>& original){
    constexpr ElfOptions old{false,true,false,false};
    refuse(original,"default compact profile",old);
    auto mutate=[&](const char* name,auto operation){auto b=original;operation(b);refuse(b,name);};
    constexpr U high_ro=64+2*56,high_rw=64+3*56,tls=64+5*56,param=64+6*56;
    mutate("sparse executable flag",[&](auto& b){put(b,high_ro+4,4,0x00400005);});
    mutate("sparse wrong memory attributes",[&](auto& b){put(b,high_rw+4,4,6);});
    mutate("sparse out-of-range / heap collision",[&](auto& b){put(b,high_ro+16,8,0x30000000);put(b,high_ro+24,8,0x30000000);});
    mutate("sparse overlapping high ranges",[&](auto& b){put(b,high_rw+16,8,ro);put(b,high_rw+24,8,ro);});
    mutate("sparse allocation exceeds cap",[&](auto& b){put(b,high_rw+40,8,0x1000001);});
    mutate("sparse inconsistent physical address",[&](auto& b){put(b,high_ro+24,8,rw);});
    mutate("sparse unsupported alignment",[&](auto& b){put(b,high_ro+48,8,0x1000);});
    mutate("zero-file TLS not at mapped segment end",[&](auto& b){put(b,tls+16,8,0x565b8);});
    mutate("TLS fake file byte beyond mapped file extent",[&](auto& b){put(b,tls+32,8,1);});
    mutate("empty process invalid alignment",[&](auto& b){put(b,param+48,8,0x10);});
    mutate("entry cross-region descriptor",[&](auto& b){put(b,24,8,ro+0x6dc);});
}
void inspect_actual(const std::vector<std::uint8_t>& b){
    Memory m(1u<<25);auto e=load_elf(b,m,options);
    if(!e){std::cerr<<e.error<<"\n";std::abort();}
    CHECK(e.entry==0x103f4 && e.toc==0x103f4 && e.environment==0 && e.tls &&
        e.tls->va==0x565b0 && e.tls->filesz==0 && e.tls->memsz==0x780 && !e.process_parameters);
    CHECK(m.size()==(1u<<25) && m.matches_sparse_image(ro,0x6e0,false) &&
        m.matches_sparse_image(rw,0x415f0,true));
    for(U i=0;i<0x6e0;++i)CHECK(m.read(ro+i,1)==b[0x50000+i]);
    for(U i=0;i<0x415f0;++i)CHECK(m.read(rw+i,1)==(i<0x10a0u?b[0x60000+i]:0));
    CHECK(!m.covers(ro+0x6e0,1) && !m.covers(ro+0x8000,1) && !m.covers(rw+0x415f0,1));
    CHECK(m.data_prefix(ro,0x10000,false)==0x6e0 && m.data_prefix(ro,0x6e0,true)==0 &&
        m.data_prefix(rw,0x100000,true)==0x415f0 && !m.valid_output(ro,4) && m.valid_output(rw,4));
    std::uint32_t opcode=0;CHECK(!m.fetch32(ro,opcode) && !m.fetch32(rw,opcode));
    CHECK(m.read(ro,4)==e.entry && m.read(ro+4,4)==e.toc);
    CHECK(m.user_memory_size().total==4u*1024*1024);
    // Verify sparse-range PRX validation never accepts a different forged
    // high-range claim even if it is inside a mapped allocation.
    {auto bad=b;put(bad,64+2*56+40,8,0x6df);PrxImports imports;
        CHECK(!imports.bind(bad,m,true).empty() && imports.count()==0);}
    // The sample requests a real 32 MiB command/data IO allocation. This
    // is the existing opt-in large user arena, not an invented allocation
    // result. A new unsupported allocation remains a genuine stop.
    CHECK(m.enable_large_user_arena());CHECK(m.user_memory_size().total==32u*1024*1024);
    Lv2Process proc(e.tls);CHECK(proc.enable_rsx_clear_state());
    const auto error=proc.imports().bind(b,m,true);
    if(!error.empty()){std::cerr<<"actual PRX bind blocker: "<<error<<"\n";std::abort();}
    std::cout<<"ACTUAL sparse load entry=0x"<<std::hex<<e.entry<<" toc=0x"<<e.toc
        <<" TLSva=0x"<<e.tls->va<<" TLSfile=0x"<<e.tls->filesz<<" TLSmem=0x"<<e.tls->memsz<<std::dec
        <<" flat RAM="<<m.size()<<" imports_bound="<<proc.imports().count()<<"\n";
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=read(b,24,8);
    p.gpr[7]=CellTls::thread;p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;p.gpr[12]=0x100000;
    CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    const std::array<std::string_view,1> args{"rsxtimestamp.elf"};CHECK(install_entry_arguments(p,m,args,{}));
    U retired=0;Lv2Result r{};
    while(retired<100000){
        const auto* imp=proc.imports().at_trap(p.pc);
        std::uint32_t w=0;const bool syscall=!imp&&m.fetch32(p.pc,w)&&w==0x44000002;
        if(imp||syscall){
            std::cout<<"NATURAL "<<(imp?"import ":"syscall ");
            if(imp)std::cout<<imp->library<<":0x"<<std::hex<<imp->nid;else std::cout<<std::hex<<p.gpr[11];
            std::cout<<" pc=0x"<<p.pc<<" r3=0x"<<p.gpr[3]<<" r4=0x"<<p.gpr[4]<<" r5=0x"<<p.gpr[5]<<" r6=0x"<<p.gpr[6]<<std::dec<<" after="<<retired<<"\n";
        }
        r=proc.run(p,m,1);retired+=r.cpu.retired;
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(r.cpu.reason==Stop::unhandled_import && r.cpu.pc==0x1ff11a8 && r.cpu.opcode==0x44000002 &&
        r.cpu.detail==0x8c2bb498 && retired==74 && proc.import_calls()==1 && r.syscall==0);
    CHECK(!proc.gcm_first_segment() && proc.rsx_fifo_stats().publishes==0);
    CHECK(p.gpr[3]==0x100512a8 && p.gpr[4]==0 && p.gpr[5]==0xd0100fd0 && p.gpr[6]==0);
    CHECK(m.valid_output(0x100512a8,4) && m.read(0x100512a8,4)==0);
    std::cout<<"NATURAL stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<r.cpu.opcode<<" detail=0x"<<r.cpu.detail<<std::dec
        <<" retired="<<retired<<" imports="<<proc.import_calls()<<" syscall="<<r.syscall
        <<" GCMcontext="<<bool(proc.gcm_first_segment())<<" accepted_publications="<<proc.rsx_fifo_stats().publishes<<"\n";
    std::cout<<"actual public sparse ELF checks="<<checks<<" no game or physical render claim\n";
}
int main(int argc,char** argv){
    CHECK(argc==2);auto b=file(argv[1]);
    CHECK(read(b,0,8)==0x7f454c4602020166ull && read(b,24,8)==ro && read(b,54,2)==56 && read(b,56,2)==8);
    negatives(b);inspect_actual(b);
}
