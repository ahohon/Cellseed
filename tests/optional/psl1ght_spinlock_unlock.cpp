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
constexpr std::uint32_t lock_nid=0xa285139d,unlock_nid=0x5267cb35;
struct Harness {
    Memory m{1u<<25};
    ElfResult e;
    Lv2Process proc;
    Ppu p;
    U init_trap,lock_trap,unlock_trap;
    explicit Harness(std::span<const std::uint8_t> b,bool enable=true)
        :e(load_elf(b,m,options)),proc(e.tls){
        CHECK(e && e.tls && proc.imports().bind(b,m,true).empty());
        CHECK(proc.enable_sparse_spinlock_initialize() && proc.enable_mmapper_address_reservation());
        CHECK(proc.enable_sparse_spinlock_lock());
        if(enable)CHECK(proc.enable_sparse_spinlock_unlock());
        init_trap=find_trap(proc,initialize_nid);
        lock_trap=find_trap(proc,lock_nid);
        unlock_trap=find_trap(proc,unlock_nid);
    }
    Lv2Result call(U trap,U addr){p.pc=trap;p.gpr[3]=addr;return proc.run(p,m,1);}
    void init(U a){CHECK(call(init_trap,a).cpu.reason==Stop::budget && m.read(a,4)==0);}
};
void direct(const std::vector<std::uint8_t>& b){
    {Harness h(b);CHECK(!h.proc.enable_sparse_spinlock_unlock() && !h.proc.enable_thread_pair());
     h.m.write(actual_lock-4,4,0xdeadbeef);h.m.write(actual_lock,4,0xaabbccddu);h.m.write(actual_lock+4,4,0xcafefeedu);
     h.init(actual_lock);auto regs=h.p.gpr;
     CHECK(h.call(h.lock_trap,actual_lock).cpu.reason==Stop::budget && h.proc.sparse_spinlock_owned(actual_lock) &&
           h.m.read(actual_lock,4)==0xabadcafe);
     auto r=h.call(h.unlock_trap,actual_lock);
     CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1 && h.p.pc==h.unlock_trap+4);
     CHECK(h.p.gpr==regs && h.proc.sparse_spinlock_locks()==1 && h.proc.sparse_spinlock_unlocks()==1 &&
           !h.proc.sparse_spinlock_owned(actual_lock));
     CHECK(h.m.read(actual_lock,4)==0 && h.m.read(actual_lock-4,4)==0xdeadbeefu && h.m.read(actual_lock+4,4)==0xcafefeedu);
     CHECK(!h.proc.enable_sparse_spinlock_unlock());
     CHECK(h.call(h.lock_trap,actual_lock).cpu.reason==Stop::budget && h.call(h.unlock_trap,actual_lock).cpu.reason==Stop::budget &&
           h.proc.sparse_spinlock_locks()==2 && h.proc.sparse_spinlock_unlocks()==2 && h.m.read(actual_lock,4)==0);
     r=h.call(h.unlock_trap,actual_lock);
     CHECK(r.cpu.reason==Stop::model_limit && r.cpu.detail==unlock_nid && h.p.gpr==regs &&
          h.proc.sparse_spinlock_unlocks()==2 && !h.proc.sparse_spinlock_owned(actual_lock) && h.m.read(actual_lock,4)==0);}
    // Guest writes cannot establish ownership, even if they match the opaque marker.
    for(const bool initialized:{false,true}){
        Harness h(b);if(initialized)h.init(actual_lock);h.m.write(actual_lock,4,0xabadcafe);
        auto r=h.call(h.unlock_trap,actual_lock);
        CHECK(r.cpu.reason==Stop::model_limit && !h.proc.sparse_spinlock_unlocks() &&
            !h.proc.sparse_spinlock_owned(actual_lock) && h.m.read(actual_lock,4)==0xabadcafe);
    }
    for(const U bad_word:{0ull,0x12345678ull,0xffffffffull}){
        Harness h(b);h.init(actual_lock);CHECK(h.call(h.lock_trap,actual_lock).cpu.reason==Stop::budget);
        h.m.write(actual_lock,4,bad_word);auto r=h.call(h.unlock_trap,actual_lock);
        CHECK(r.cpu.reason==Stop::model_limit && !h.proc.sparse_spinlock_unlocks() &&
              h.proc.sparse_spinlock_owned(actual_lock) && h.m.read(actual_lock,4)==bad_word);
    }
    {Harness h(b,false);h.init(actual_lock);CHECK(h.call(h.lock_trap,actual_lock).cpu.reason==Stop::budget);
     auto r=h.call(h.unlock_trap,actual_lock);CHECK(r.cpu.reason==Stop::unhandled_import && r.cpu.detail==unlock_nid &&
        h.proc.sparse_spinlock_owned(actual_lock) && h.m.read(actual_lock,4)==0xabadcafe && !h.proc.sparse_spinlock_unlocks());}
    for(const U bad:std::array<U,10>{0,ro,ro+0x2000,actual_lock+1,rw+0x415f0,0x10000ull,0x30000000ull,0xd0100fd0ull,0x1000512a8ull,~U{0}}){
        Harness h(b);h.init(actual_lock);CHECK(h.call(h.lock_trap,actual_lock).cpu.reason==Stop::budget);
        auto r=h.call(h.unlock_trap,bad);
        CHECK(r.cpu.reason==Stop::model_limit && r.cpu.detail==unlock_nid && !h.proc.sparse_spinlock_unlocks() &&
              h.p.gpr[3]==bad && h.m.read(actual_lock,4)==0xabadcafe && h.proc.sparse_spinlock_owned(actual_lock));
    }
    {Harness h(b);h.init(actual_lock);CHECK(h.call(h.lock_trap,actual_lock).cpu.reason==Stop::budget);
     Ppu foreign;foreign.pc=h.unlock_trap;foreign.gpr[3]=actual_lock;
     CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit && h.m.read(actual_lock,4)==0xabadcafe);
     Memory another(1u<<25);h.p.pc=h.unlock_trap;
     CHECK(h.proc.run(h.p,another,1).cpu.reason==Stop::model_limit && !h.proc.sparse_spinlock_unlocks() &&
        h.proc.sparse_spinlock_owned(actual_lock));}
    {Harness h(b);h.init(actual_lock);
     for(U i=0;i<64;++i){
        CHECK(h.call(h.lock_trap,actual_lock).cpu.reason==Stop::budget && h.m.read(actual_lock,4)==0xabadcafe &&
           h.proc.sparse_spinlock_owned(actual_lock));
        CHECK(h.call(h.unlock_trap,actual_lock).cpu.reason==Stop::budget && h.m.read(actual_lock,4)==0 &&
           !h.proc.sparse_spinlock_owned(actual_lock) && h.p.gpr[3]==actual_lock);}
     CHECK(h.proc.sparse_spinlock_locks()==64 && h.proc.sparse_spinlock_unlocks()==64);
     auto r=h.call(h.unlock_trap,actual_lock);CHECK(r.cpu.reason==Stop::model_limit && h.proc.sparse_spinlock_unlocks()==64 && h.m.read(actual_lock,4)==0);}
    {Harness h(b);h.init(actual_lock);h.init(actual_lock+4);CHECK(h.call(h.lock_trap,actual_lock).cpu.reason==Stop::budget &&
     h.call(h.lock_trap,actual_lock+4).cpu.reason==Stop::budget);
     CHECK(h.call(h.unlock_trap,actual_lock).cpu.reason==Stop::budget && !h.proc.sparse_spinlock_owned(actual_lock) &&
         h.proc.sparse_spinlock_owned(actual_lock+4) && h.m.read(actual_lock+4,4)==0xabadcafe);}
    PrxImport wrong{"cellGcmSys",unlock_nid,0},trylock{"sysPrxForUser",0x722a0254u,0};
    CHECK(!wrong.sparse_spinlock_unlock() && !trylock.sparse_spinlock_unlock() && trylock.kind()==PrxKind::unsupported);
    std::cout<<"bounded high spinlock unlock direct checks="<<checks<<"\n";
}
void actual(const std::vector<std::uint8_t>& b){
    Memory m(1u<<25);auto e=load_elf(b,m,options);CHECK(e && e.tls);
    CHECK(m.enable_large_user_arena());Lv2Process proc(e.tls);
    CHECK(proc.enable_rsx_clear_state());CHECK(proc.enable_sparse_spinlock_initialize());
    CHECK(proc.enable_mmapper_address_reservation());CHECK(proc.enable_sparse_spinlock_lock());
    CHECK(proc.enable_sparse_spinlock_unlock());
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
        const auto lock_count=proc.sparse_spinlock_locks();
        const auto unlock_count=proc.sparse_spinlock_unlocks();
        const auto arg=p.gpr[3];
        r=proc.run(p,m,1);retired+=r.cpu.retired;
        if(proc.sparse_spinlock_initializations()!=count){
            CHECK(imp && imp->sparse_spinlock_initialize() && p.gpr[3]==arg && m.read(arg,4)==0 &&
                 proc.sparse_spinlock_initializations()==count+1);
        }
        if(proc.sparse_spinlock_locks()!=lock_count){
            CHECK(imp && imp->sparse_spinlock_lock() && p.gpr[3]==arg && m.read(arg,4)==0xabadcafe &&
                proc.sparse_spinlock_owned(arg) && proc.sparse_spinlock_locks()==lock_count+1);
        }
        if(proc.sparse_spinlock_unlocks()!=unlock_count){
            CHECK(imp && imp->sparse_spinlock_unlock() && p.gpr[3]==arg && m.read(arg,4)==0 &&
                !proc.sparse_spinlock_owned(arg) && proc.sparse_spinlock_unlocks()==unlock_count+1);
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(proc.sparse_spinlock_initializations()==2 && proc.sparse_spinlock_locks()==1 &&
        proc.sparse_spinlock_unlocks()==1 && !proc.gcm_first_segment() && !proc.rsx_fifo_stats().publishes);
    CHECK(retired==538 && proc.import_calls()==4 && r.cpu.reason==Stop::memory &&
        r.cpu.pc==0x25bc8 && r.cpu.opcode==0xebe90000);
    CHECK(p.gpr[13]==0 && p.gpr[9]==0xffffffffffff9000ull && !m.covers(p.gpr[9],8) && !proc.tls_ready());
    CHECK(m.read(0x10051250,4)==0 && !proc.sparse_spinlock_owned(0x10051250) &&
          proc.mmapper_address_reservation() && m.read(0x10051248,4)==0x20000000 &&
          !m.covers(0x20000000,1) && m.user_memory_size().available==32u*1024*1024);
    std::cout<<"NATURAL TLS fault r13=0x"<<std::hex<<p.gpr[13]<<" ld address r9=0x"<<p.gpr[9]<<std::dec
        <<" tls_ready="<<proc.tls_ready()<<"\n";
    std::cout<<"NATURAL stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<r.cpu.opcode<<" detail=0x"<<r.cpu.detail<<std::dec
        <<" retired="<<retired<<" imports="<<proc.import_calls()<<" initialized="<<proc.sparse_spinlock_initializations()
        <<" acquired="<<proc.sparse_spinlock_locks()<<" released="<<proc.sparse_spinlock_unlocks()<<" GCMcontext="<<bool(proc.gcm_first_segment())<<" accepted_publications="<<proc.rsx_fifo_stats().publishes<<"\n";
    std::cout<<"public sparse spinlock unlock checks="<<checks<<" no game or physical render claim\n";
}
int main(int argc,char** argv){
    CHECK(argc==2);auto b=file(argv[1]);direct(b);actual(b);
}
