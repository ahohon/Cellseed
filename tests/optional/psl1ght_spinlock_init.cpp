#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;
using U=std::uint64_t;
std::uint64_t checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
constexpr U ro=0x10000000,rw=0x10010000,actual_lock=0x100512a8;
constexpr std::uint32_t initialize_nid=0x8c2bb498;
constexpr ElfOptions options{false,true,false,true};
U read(std::span<const std::uint8_t> b,U at,unsigned n){
    U r=0;for(unsigned i=0;i<n;++i)r=(r<<8)|b[at+i];return r;
}
std::vector<std::uint8_t> file(const char* path){
    std::ifstream in(path,std::ios::binary);CHECK(in);return {std::istreambuf_iterator<char>(in),{}};
}
U find_trap(Lv2Process& p,std::uint32_t nid){
    for(std::size_t i=0;i<p.imports().count();++i){
        auto pc=PrxImports::arena+i*PrxImports::stride+8;
        const auto* imp=p.imports().at_trap(pc);
        if(imp && imp->library=="sysPrxForUser" && imp->nid==nid)return pc;
    }
    std::abort();
}
struct Harness {
    Memory m{1u<<25};
    ElfResult e;
    Lv2Process proc;
    Ppu p;
    U trap;
    explicit Harness(std::span<const std::uint8_t> b,bool enable=true)
        :e(load_elf(b,m,options)),proc(e.tls){
        CHECK(e && e.tls);
        CHECK(proc.imports().bind(b,m,true).empty());
        if(enable)CHECK(proc.enable_sparse_spinlock_initialize());
        trap=find_trap(proc,initialize_nid);
        p.pc=trap; p.gpr[3]=actual_lock;
    }
};
void direct(const std::vector<std::uint8_t>& b){
    {Harness h(b);CHECK(!h.proc.enable_sparse_spinlock_initialize() && !h.proc.enable_thread_pair());
     h.m.write(actual_lock-4,4,0xdeadbeef);h.m.write(actual_lock,4,0xaabbccddu);h.m.write(actual_lock+4,4,0xcafefeedu);
     const auto regs=h.p.gpr;auto r=h.proc.run(h.p,h.m,1);
     CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1 && h.p.pc==h.trap+4);
     CHECK(h.p.gpr==regs && h.proc.sparse_spinlock_initializations()==1);
     CHECK(h.m.read(actual_lock,4)==0 && h.m.read(actual_lock-4,4)==0xdeadbeefu && h.m.read(actual_lock+4,4)==0xcafefeedu);
     CHECK(!h.proc.enable_sparse_spinlock_initialize());
     for(unsigned i=1;i<64;++i){
        h.p.pc=h.trap;h.m.write(actual_lock,4,i);
        r=h.proc.run(h.p,h.m,1);
        CHECK(r.cpu.reason==Stop::budget && h.p.gpr==regs && h.m.read(actual_lock,4)==0 && h.proc.sparse_spinlock_initializations()==i+1);
     }
     h.p.pc=h.trap;h.m.write(actual_lock,4,0x13572468);
     r=h.proc.run(h.p,h.m,1);
     CHECK(r.cpu.reason==Stop::model_limit && r.cpu.detail==initialize_nid && h.p.gpr==regs &&
          h.proc.sparse_spinlock_initializations()==64 && h.m.read(actual_lock,4)==0x13572468);}
    {Harness h(b,false);h.m.write(actual_lock,4,0xfeedface);auto r=h.proc.run(h.p,h.m,1);
     CHECK(r.cpu.reason==Stop::unhandled_import && r.cpu.detail==initialize_nid && h.m.read(actual_lock,4)==0xfeedface &&
        !h.proc.sparse_spinlock_initializations());}
    // Bounded profile must refuse invalid/foreign/low/RO/unaligned/overflow addresses atomically.
    for(const U bad:std::array<U,10>{0,ro,ro+0x2000,actual_lock+1,rw+0x415f0,0x10000ull,0x30000000ull,0xd0100fd0ull,0x1000512a8ull,~U{0}}){
        Harness h(b); h.p.gpr[3]=bad; h.m.write(actual_lock,4,0x11223344);
        const auto before=h.m.read(ro,4);const auto regs=h.p.gpr;const auto r=h.proc.run(h.p,h.m,1);
        CHECK(r.cpu.reason==Stop::model_limit && r.cpu.detail==initialize_nid && h.proc.sparse_spinlock_initializations()==0 &&
              h.p.gpr==regs && h.m.read(actual_lock,4)==0x11223344 && h.m.read(ro,4)==before);
    }
    {Harness h(b);h.p.pc=0x1000;h.m.write(h.p.pc,4,0x60000000);CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget);
     Ppu foreign;foreign.pc=h.trap;foreign.gpr[3]=actual_lock;h.m.write(actual_lock,4,0xabcd1234);
     CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit && h.m.read(actual_lock,4)==0xabcd1234);
     Memory another(1u<<25);h.p.pc=h.trap;
     CHECK(h.proc.run(h.p,another,1).cpu.reason==Stop::model_limit && !h.proc.sparse_spinlock_initializations());
    }
    for(const auto nid:{0xa285139du,0x5267cb35u,0x722a0254u}){
     Harness h(b); // TryLock may not be linked by this ELF, but all predicates must remain false.
     PrxImport imp{"sysPrxForUser",nid,0};CHECK(!imp.sparse_spinlock_initialize() && imp.kind()==PrxKind::unsupported);
    }
    PrxImport foreign{"cellGcmSys",initialize_nid,0};CHECK(!foreign.sparse_spinlock_initialize());
    std::cout<<"bounded high spinlock direct checks="<<checks<<"\n";
}
void actual(const std::vector<std::uint8_t>& b){
    Memory m(1u<<25);auto e=load_elf(b,m,options);CHECK(e && e.tls);
    CHECK(m.enable_large_user_arena());Lv2Process proc(e.tls);
    CHECK(proc.enable_rsx_clear_state());CHECK(proc.enable_sparse_spinlock_initialize());
    CHECK(proc.imports().bind(b,m,true).empty());
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=read(b,24,8);
    p.gpr[7]=CellTls::thread;p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;p.gpr[12]=0x100000;
    CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    const std::array<std::string_view,1> args{"rsxtimestamp.elf"};CHECK(install_entry_arguments(p,m,args,{}));
    U retired=0;Lv2Result r{};
    while(retired<100000){
        const auto* imp=proc.imports().at_trap(p.pc);std::uint32_t w=0;
        const bool syscall=!imp&&m.fetch32(p.pc,w)&&w==0x44000002;
        if(imp||syscall){
            std::cout<<"NATURAL "<<(imp?"import ":"syscall ");
            if(imp)std::cout<<imp->library<<":0x"<<std::hex<<imp->nid;else std::cout<<std::hex<<p.gpr[11];
            std::cout<<" pc=0x"<<p.pc<<" r3=0x"<<p.gpr[3]<<" r4=0x"<<p.gpr[4]<<" r5=0x"<<p.gpr[5]<<" r6=0x"<<p.gpr[6]<<std::dec<<" after="<<retired<<"\n";
        }
        const auto count=proc.sparse_spinlock_initializations();
        const auto arg=p.gpr[3];
        r=proc.run(p,m,1);retired+=r.cpu.retired;
        if(proc.sparse_spinlock_initializations()!=count){
            CHECK(imp && imp->sparse_spinlock_initialize() && p.gpr[3]==arg && m.read(arg,4)==0 &&
                 proc.sparse_spinlock_initializations()==count+1);
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(proc.sparse_spinlock_initializations()==1 && !proc.gcm_first_segment() && !proc.rsx_fifo_stats().publishes);
    CHECK(retired==87 && proc.import_calls()==1 && r.cpu.reason==Stop::unhandled_syscall &&
        r.cpu.pc==0x20be4 && r.cpu.opcode==0x44000002 && r.syscall==0x14a);
    CHECK(p.gpr[3]==0x10000000 && p.gpr[4]==0x40f && p.gpr[5]==0 && p.gpr[6]==0x10051248 &&
          m.valid_output(p.gpr[6],4) && m.read(actual_lock,4)==0);
    std::cout<<"NATURAL stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<r.cpu.opcode<<" detail=0x"<<r.cpu.detail<<std::dec
        <<" retired="<<retired<<" imports="<<proc.import_calls()<<" initialized="<<proc.sparse_spinlock_initializations()
        <<" GCMcontext="<<bool(proc.gcm_first_segment())<<" accepted_publications="<<proc.rsx_fifo_stats().publishes<<"\n";
    std::cout<<"public sparse spinlock init checks="<<checks<<" no game or physical render claim\n";
}
int main(int argc,char** argv){
    CHECK(argc==2);auto b=file(argv[1]);direct(b);actual(b);
}
