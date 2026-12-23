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
constexpr U data=CellTls::data,sys_begin=data-Memory::initial_tls_system;
void put(std::vector<std::uint8_t>& b,U at,unsigned n,U value){
    for(unsigned i=0;i<n;++i)b[at+i]=static_cast<std::uint8_t>(value>>(8*(n-1-i)));
}
struct Harness {
    Memory m{1u<<25};
    ElfResult e;
    Lv2Process proc;
    Ppu p;
    explicit Harness(std::span<const std::uint8_t> b,bool enable=true,bool stack=true)
        :e(load_elf(b,m,options)),proc(e.tls){
        CHECK(e && e.tls && proc.imports().bind(b,m,true).empty());
        if(enable)CHECK(proc.enable_sparse_spinlock_initialize() && proc.enable_mmapper_address_reservation() &&
            proc.enable_sparse_spinlock_lock() && proc.enable_sparse_spinlock_unlock());
        p.pc=e.entry;p.gpr[2]=e.toc;
        if(stack){CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;}
    }
    void poison(){
        m.write(sys_begin-1,1,0x33);m.write(data+e.tls->memsz,1,0x44);
        for(U a=sys_begin;a<data+e.tls->memsz;++a)m.write(a,1,0xa5);
    }
    void untouched(){CHECK(!m.sparse_initial_tls_active() && !proc.tls_ready() && m.read(sys_begin,1)==0xa5 &&
        m.read(data,8)==0xa5a5a5a5a5a5a5a5ull && m.read(data+e.tls->memsz-1,1)==0xa5);}
};
void direct(const std::vector<std::uint8_t>& b){
    {Harness h(b);h.poison();auto regs=h.p.gpr;std::uint32_t opcode=0;
     CHECK(h.m.fetch32(CellTls::region,opcode)); // default previous flat model preserved
     CHECK(h.proc.prepare_sparse_main_tls(h.p,h.m,h.e));
     regs[13]=CellTls::tp;CHECK(h.p.gpr==regs && h.proc.tls_ready() && h.m.sparse_initial_tls_active());
     CHECK(h.e.tls->filesz==0 && h.e.tls->memsz==0x780 && h.e.tls->va==0x565b0);
     for(U a=sys_begin;a<data+h.e.tls->memsz;++a)CHECK(h.m.read(a,1)==0);
     CHECK(h.m.read(sys_begin-1,1)==0x33 && h.m.read(data+h.e.tls->memsz,1)==0x44);
     CHECK(!h.m.fetch32(CellTls::region,opcode) && !h.m.fetch32(CellTls::region-2,opcode) &&
           !h.m.fetch32(CellTls::end-2,opcode) && h.m.fetch32(CellTls::end,opcode));
     Memory dma(256*1024);CHECK(!dma.copy_from(0,h.m,data,4) && !h.m.copy_from(data,dma,0,4) &&
         !dma.copy_from(0,h.m,CellTls::region-2,4) && !h.m.copy_from(CellTls::end-2,dma,0,4));
     CHECK(h.m.data_prefix(data,4,true)==0 && !h.m.valid_output(data,4)); // no HLE permission expansion
     h.m.write(data,4,0x12345678);
     CHECK(!h.proc.prepare_sparse_main_tls(h.p,h.m,h.e) && h.m.read(data,4)==0x12345678);}
    // Separate owned diagnostic copy of the input only, not the actual
    // execution image. A nonzero validated file template tests exact copy.
    {auto fixture=b;const U tls=64+5*56;put(fixture,tls+8,8,0x40000);
     put(fixture,tls+16,8,0x50000);put(fixture,tls+24,8,0x50000);
     put(fixture,tls+32,8,16);put(fixture,tls+40,8,32);
     Harness h(fixture);h.poison();CHECK(h.proc.prepare_sparse_main_tls(h.p,h.m,h.e));
     for(U i=0;i<16;++i)CHECK(h.m.read(data+i,1)==fixture[0x40000+i] && h.m.read(0x50000+i,1)==fixture[0x40000+i]);
     for(U i=16;i<32;++i)CHECK(h.m.read(data+i,1)==0);
     for(U a=sys_begin;a<data;++a)CHECK(h.m.read(a,1)==0);
     CHECK(h.m.read(sys_begin-1,1)==0x33 && h.m.read(data+32,1)==0x44);
     CHECK(h.p.gpr[13]==CellTls::tp);}
    {Harness h(b,false);h.poison();CHECK(!h.proc.prepare_sparse_main_tls(h.p,h.m,h.e));h.untouched();}
    {Harness h(b,true,false);h.poison();CHECK(!h.proc.prepare_sparse_main_tls(h.p,h.m,h.e));h.untouched();}
    for(unsigned mode=0;mode<9;++mode){
        Harness h(b);h.poison();auto image=h.e;
        switch(mode){
        case 0:h.p.gpr[13]=1;break;
        case 1:h.p.pc+=4;break;
        case 2:h.p.gpr[2]+=4;break;
        case 3:h.p.gpr[1]=0;break;
        case 4:image.tls->memsz++;break;
        case 5:image.tls->va+=8;break;
        case 6:image.tls->filesz++;break;
        case 7:image.tls.reset();break;
        case 8:h.m.set_image_writable({{sys_begin,1}});break;
        }
        const auto regs=h.p.gpr;
        CHECK(!h.proc.prepare_sparse_main_tls(h.p,h.m,image) && h.p.gpr==regs);h.untouched();
    }
    {Harness h(b);h.poison();h.m.write(0x1000,4,0x60000000);h.p.pc=0x1000;
     CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget);
     h.p.pc=h.e.entry;CHECK(!h.proc.prepare_sparse_main_tls(h.p,h.m,h.e));h.untouched();}
    {Memory m(1u<<25);CHECK(m.install_sparse_image({{0x10000000,false,std::vector<std::uint8_t>(16,0)}}) &&
        m.map_main_stack()); // no validated ELF TLS metadata
     m.write(data,4,0xabcdef01u);CHECK(!m.prepare_sparse_initial_tls(0x50000,0,16) &&
        m.read(data,4)==0xabcdef01u && !m.sparse_initial_tls_active());}
    {auto fixture=b;const U tls=64+5*56;put(fixture,tls+48,8,0);
     Harness h(fixture);h.poison();CHECK(!h.proc.prepare_sparse_main_tls(h.p,h.m,h.e));h.untouched();}
    std::cout<<"bounded initial TLS direct checks="<<checks<<"\n";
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
    CHECK(proc.prepare_sparse_main_tls(p,m,e) && proc.tls_ready() && m.sparse_initial_tls_active() && p.gpr[13]==CellTls::tp);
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
    CHECK(proc.sparse_spinlock_initializations()==2 && proc.sparse_spinlock_locks()==2 &&
        proc.sparse_spinlock_unlocks()==1 && proc.tls_ready() && m.sparse_initial_tls_active() &&
        !proc.gcm_first_segment() && !proc.rsx_fifo_stats().publishes);
    CHECK(retired==1519 && proc.import_calls()==11 && r.cpu.reason==Stop::unhandled_import &&
        r.cpu.pc==0x1ff0ed8 && r.cpu.opcode==0x44000002 && r.cpu.detail==0xb257540bu);
    CHECK(p.gpr[3]==0x100000 && p.gpr[4]==0x400 && p.gpr[5]==0xd0100a44 && p.gpr[6]==0x40 &&
          m.valid_output(p.gpr[5],4) && p.gpr[13]==CellTls::tp);
    CHECK(m.read(data,8)==data+8); // actual guest lazy newlib reent initialization
    CHECK(proc.sparse_spinlock_owned(actual_lock) && m.read(actual_lock,4)==0xabadcafe &&
          !proc.sparse_spinlock_owned(0x10051250) && m.read(0x10051250,4)==0);
    CHECK(proc.mmapper_address_reservation() && m.read(0x10051248,4)==0x20000000 &&
          !m.covers(0x20000000,1) && m.user_memory_size().available==32u*1024*1024);
    std::cout<<"NATURAL tls r13=0x"<<std::hex<<p.gpr[13]<<" r9=0x"<<p.gpr[9]<<std::dec
        <<" tls_ready="<<proc.tls_ready()<<" syscall="<<r.syscall<<"\n";
    std::cout<<"NATURAL stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<r.cpu.opcode<<" detail=0x"<<r.cpu.detail<<std::dec
        <<" retired="<<retired<<" imports="<<proc.import_calls()<<" initialized="<<proc.sparse_spinlock_initializations()
        <<" acquired="<<proc.sparse_spinlock_locks()<<" released="<<proc.sparse_spinlock_unlocks()<<" GCMcontext="<<bool(proc.gcm_first_segment())<<" accepted_publications="<<proc.rsx_fifo_stats().publishes<<"\n";
    std::cout<<"public sparse initial TLS checks="<<checks<<" no game or physical render claim\n";
}
int main(int argc,char** argv){
    CHECK(argc==2);auto b=file(argv[1]);direct(b);actual(b);
}
