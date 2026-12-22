// Optional observer for the integrated CELL_LV2 v4/TLS/args/page profile.
// Verify SHA256 against docs/RAM-OUTPUT.md before invoking; no guest patching.
#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;
#define CHECK(b) do{if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary|std::ios::ate);CHECK(in && in.tellg()==98652);in.seekg(0);
    std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};Memory m(1u<<25);
    auto e=load_elf(b,m,{false,true});CHECK(e && e.tls);Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;
    p.gpr[7]=CellTls::thread;p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;
    Lv2Process proc(e.tls);CHECK(proc.enable_ram_output() && proc.imports().bind(b,m,true).empty() && m.map_main_stack());
    const std::array<std::string_view,1> args{"ppu_integer_shift.ppu.elf"};
    p.gpr[1]=Memory::initial_sp;p.gpr[12]=0x100000;CHECK(install_entry_arguments(p,m,args,{}));
    auto r=proc.run(p,m,3629);CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==3629);
    const auto dst=p.gpr[5];CHECK(p.pc==0x147b8 && p.gpr[11]==801 && p.gpr[3]==0x1e3f8 && p.gpr[4]==0x241);
    CHECK(dst==0xd0100920 && p.gpr[6]==0666 && p.gpr[7]==0 && p.gpr[8]==0 && m.valid_output(dst,4));
    constexpr char path[]="/app_home/output.txt";for(unsigned i=0;i<sizeof path;++i)CHECK(m.read(p.gpr[3]+i,1)==static_cast<unsigned char>(path[i]));
    CHECK(!m.read(dst,4) && !proc.ram_output()->exists() && proc.import_calls()==18);
    r=proc.run(p,m,1);CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1 && p.pc==0x147bc);
    CHECK(!p.gpr[3] && m.read(dst,4)==3 && proc.ram_output()->live() && proc.ram_output()->opens()==1);
    std::cout<<"after=3630 raw_syscall=801 guest_rc=0 output=0x"<<std::hex<<dst<<" fd_be_u32="<<m.read(dst,4)
        <<" next_pc=0x"<<p.pc<<std::dec<<" captured_bytes="<<proc.ram_output()->bytes().size()<<"\n";
    r=proc.run(p,m,100000-3630);
    std::cout<<"natural_stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<r.cpu.opcode<<std::dec
        <<" retired="<<3630+r.cpu.retired<<" imports="<<proc.import_calls()<<" tty_bytes="<<proc.tty().size()<<"\n";
    proc.ram_output()->print_capture(std::cout);
}
