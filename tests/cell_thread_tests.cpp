#include "cellseed/lv2.hpp"
#include <array>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace {
using namespace cellseed;
void check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
using Bytes=std::vector<std::uint8_t>;
void run(const Bytes& data) {
    Memory mem(32u<<20);
    // Bad compact entry fails late in header validation, before any image commit.
    auto bad=data; bad.at(0x310)=0xff;
    mem.write(0x18000,4,0xdeadcafe); mem.set_image_writable({{0x800,16}});
    check(!load_elf(bad,mem,{.cell_thread=true}) && mem.read(0x18000,4)==0xdeadcafe && mem.valid_output(0x800,4),
          "partial loader update");
    const auto elf=load_elf(data,mem,{.cell_thread=true});
    check(elf && elf.entry==0x18000 && elf.toc==0x1354 && !elf.environment && elf.tls &&
          elf.tls->va==0x23020 && elf.tls->filesz==4 && elf.tls->memsz==12,"bad compact entry/TLS");
    // Integration: this fixture has only the profile-gated TLS initializer.
    { Lv2Process proc(elf.tls); check(proc.imports().bind(data,mem).empty(),"bind-profile");
      check(proc.imports().known_count(false)==0 && proc.imports().known_count(true)==1,"profile-specific binding count"); }
    // In each case use a fresh process (a failure is terminal) and re-load the
    // original fixture because bind() writes guest function descriptors.
    for (unsigned field=0;field<6;++field) {
        check(static_cast<bool>(load_elf(data,mem,{.cell_thread=true})),"reload");
        Lv2Process proc(elf.tls);check(proc.imports().bind(data,mem).empty(),"bind");
        Ppu p;p.pc=mem.read(mem.read(0x23008,4),4); p.gpr[3]=1;p.gpr[4]=0x23020;p.gpr[5]=4;p.gpr[6]=12;
        mem.write(CellTls::data-1,1,0x55); mem.write(CellTls::data+12,1,0xaa);
        mem.write(CellTls::data,8,UINT64_MAX); mem.write(CellTls::data+8,4,0xffffffffu);
        if(field<4) ++p.gpr[3+field]; else if(field==4) p.gpr[13]=99;
        const auto before=p;
        const auto r=proc.run(p,mem,1);check(r.cpu.retired==1 && proc.import_calls()==1,"trap did not retire once");
        if(field<5) {
            check(r.cpu.reason==Stop::model_limit && p.gpr==before.gpr && !proc.tls_ready() &&
                  mem.read(CellTls::data,8)==UINT64_MAX && mem.read(CellTls::data+8,4)==0xffffffffu,"failure mutated TLS");
            check(proc.run(p,mem,5).cpu.retired==0,"failure not sticky");
        } else {
            check(r.cpu.reason==Stop::budget && proc.tls_ready() && p.gpr[13]==CellTls::tp && p.gpr[3]==1,"init result");
            check(mem.read(CellTls::data,4)==0x1357 && mem.read(CellTls::data+4,8)==0,"bad TLS copy");
        }
        check(mem.read(CellTls::data-1,1)==0x55 && mem.read(CellTls::data+12,1)==0xaa,"TLS boundary modified");
    }
}
}
void v4_rejects_atomically(Bytes b) {
    // All params and the first two slots are valid; only the last stub points into BSS.
    b.at(0x308)=0; b.at(0x309)=2; b.at(0x30a)=0x3f; b.at(0x30b)=0;
    Memory m(32u<<20);check(static_cast<bool>(load_elf(b,m,{.cell_thread=true})),"v4 load");
    m.write(PrxImports::arena,8,UINT64_MAX);
    const auto first=m.read(0x23000,8),last=m.read(0x23008,4);
    PrxImports pi;
    check(!pi.bind(b,m,true).empty() && !pi.count() && !pi.at_trap(PrxImports::arena+8),"v4 partial bind");
    check(m.read(PrxImports::arena,8)==UINT64_MAX && first==m.read(0x23000,8) && last==m.read(0x23008,4),
          "v4 partial guest memory mutation");
}
int main(int argc,char** argv){
    try {check(argc==3,"two fixtures required");std::ifstream f(argv[1],std::ios::binary);check(f.good(),"open");
         run(Bytes{std::istreambuf_iterator<char>(f),{}});std::ifstream g(argv[2],std::ios::binary);check(g.good(),"v4 open");
         v4_rejects_atomically(Bytes{std::istreambuf_iterator<char>(g),{}});std::cout<<"compact entry, transactional TLS failure and instance boundaries passed\n";}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
