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
void actual(const std::vector<std::uint8_t>& b){
    Memory m(1u<<25);auto e=load_elf(b,m,options);CHECK(e && e.tls);
    CHECK(m.enable_large_user_arena());Lv2Process proc(e.tls);
    CHECK(proc.enable_rsx_clear_state());CHECK(proc.enable_sparse_spinlock_initialize());
    CHECK(proc.enable_mmapper_address_reservation());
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
        const bool reserved=bool(proc.mmapper_address_reservation());
        const auto out=p.gpr[6];
        const auto arg=p.gpr[3];
        r=proc.run(p,m,1);retired+=r.cpu.retired;
        if(proc.sparse_spinlock_initializations()!=count){
            CHECK(imp && imp->sparse_spinlock_initialize() && p.gpr[3]==arg && m.read(arg,4)==0 &&
                 proc.sparse_spinlock_initializations()==count+1);
        }
        if(!reserved && proc.mmapper_address_reservation()){
            const auto& res=*proc.mmapper_address_reservation();
            CHECK(syscall && res.base==0x20000000 && res.size==0x10000000 && res.flags==0x40f && p.gpr[3]==0
                  && out==0x10051248 && m.read(out,4)==res.base && !m.covers(res.base,1) && !m.covers(res.base+res.size-1,1));
            CHECK(m.user_memory_size().total==32u*1024*1024 && m.user_memory_size().available==32u*1024*1024);
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(proc.sparse_spinlock_initializations()==2 && !proc.gcm_first_segment() && !proc.rsx_fifo_stats().publishes);
    CHECK(proc.mmapper_address_reservation() && m.read(0x10051248,4)==0x20000000);
    CHECK(retired==282 && proc.import_calls()==3 && r.cpu.reason==Stop::unhandled_import &&
        r.cpu.pc==0x1ff11b8 && r.cpu.opcode==0x44000002 && r.cpu.detail==0xa285139d);
    CHECK(p.gpr[3]==0x10051250 && p.gpr[4]==0x20 && p.gpr[5]==0 && p.gpr[6]==0x100512a0 &&
          m.read(0x100512a8,4)==0 && m.read(0x10051250,4)==0);
    std::cout<<"NATURAL stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<r.cpu.opcode<<" detail=0x"<<r.cpu.detail<<std::dec
        <<" syscall="<<r.syscall<<" retired="<<retired<<" imports="<<proc.import_calls()<<" initialized="<<proc.sparse_spinlock_initializations()
        <<" GCMcontext="<<bool(proc.gcm_first_segment())<<" accepted_publications="<<proc.rsx_fifo_stats().publishes<<"\n";
    std::cout<<"public sparse mmapper reservation checks="<<checks<<" no game or physical render claim\n";
}
int main(int argc,char** argv){
    CHECK(argc==2);auto b=file(argv[1]);actual(b);
}
