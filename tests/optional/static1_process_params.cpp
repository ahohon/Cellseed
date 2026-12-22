#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace cellseed;
namespace {
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
std::vector<std::uint8_t> read(const char* path){
    std::ifstream in(path,std::ios::binary|std::ios::ate);require(bool(in)&&in.tellg()==234344,"external ELF size");
    std::vector<std::uint8_t> b(234344);in.seekg(0);
    require(bool(in.read(reinterpret_cast<char*>(b.data()),static_cast<std::streamsize>(b.size()))),"short ELF");
    require(in.peek()==std::char_traits<char>::eof(),"ELF changed while reading");
    return b;
}
void rejected(const std::vector<std::uint8_t>& b,bool explicit_profile){
    Memory m(1u<<25);m.write(0x10000,4,0xdeadbeef);m.write(0x30000,4,0x12345678);
    const auto e=load_elf(b,m,{false,true,explicit_profile});
    require(!e&&!e.tls&&!e.process_parameters && m.read(0x10000,4)==0xdeadbeef &&
            m.read(0x30000,4)==0x12345678&&!m.data_prefix(0x10000,4,false),
            "loader failure changed guest state");
}
}
int main(int argc,char** argv){
    try{
        require(argc==2,"usage: static1_process_params PINNED-ELF");
        const auto b=read(argv[1]);
        rejected(b,false);
        // Every word of the exact explicit record including padding,
        // and each independent relevant PHDR field. No mutated ELF runs.
        unsigned invalid=0;
        for(unsigned i=0;i<10;++i){
            auto bad=b;bad[0x12c58+4*i+3]^=1;rejected(bad,true);++invalid;
        }
        constexpr unsigned ph=64+6*56;
        for(unsigned off:{7u,15u,23u,31u,39u,47u,55u}){
            auto bad=b;bad[ph+off]^=1;rejected(bad,true);++invalid;
        }
        // Both valid-looking VA/PA shifted together, still pointing to the
        // old raw offset: matching file-backed mapping must be rejected.
        auto bad=b;bad[ph+23]^=8;bad[ph+31]^=8;rejected(bad,true);++invalid;
        // Duplicate process parameter PHDR via replacing the PRX-param type.
        bad=b;bad[64+7*56+3]=1;rejected(bad,true);++invalid;
        require(invalid==19,"negative test count");
        Memory m(1u<<25);auto e=load_elf(b,m,{false,true,true});
        require(bool(e)&&e.tls&&e.process_parameters,"explicit record load");
        const auto& p=*e.process_parameters;
        require(p.primary_stacksize==0x10000&&p.malloc_pagesize==0x100000&&p.primary_prio==1001,"explicit parameters");
        require(!m.map_main_stack(0x20000)&&m.map_main_stack(p.primary_stacksize),"exact stack map size");
        const auto low=m.main_stack_begin(),top=Memory::stack_end;
        require(top-low==0x10000u && m.covers(low,0x10000) && !m.covers(low-1,1) && !m.covers(top,1) &&
                !m.covers(Memory::stack_begin,1) && !m.covers(low-1,2) && !m.covers(top-1,2),"stack guards");
        require(!m.data_prefix(low-1,8,true)&&m.data_prefix(low,0x10001,true)==0x10000&&
                m.data_prefix(top-2,8,false)==2,"stack HLE bounds");
        m.write(low,4,0x60000000);std::uint32_t instruction=123;
        require(!m.fetch32(low,instruction)&&instruction==123,"NX stack");
        require(!m.map_main_stack() && m.read(low,4)==0x60000000,"repeat map atomic");
        Ppu cpu;cpu.gpr[1]=Memory::initial_sp;
        const std::array<std::string_view,1> args{"rsx_fp_static_test1.ppu.elf"};
        require(install_entry_arguments(cpu,m,args,{}) && cpu.gpr[3]==1 && m.read(cpu.gpr[1],8)==0,"entry arguments");
        cpu.pc=0x10000;cpu.gpr[1]=low;m.write(cpu.pc,4,0xf821ff91);const auto r=cpu.run(m,1);
        require(r.reason==Stop::memory&&r.retired==0&&cpu.gpr[1]==low&&m.read(low,4)==0x60000000,"stack access fault atomic");
        std::cout<<"Explicit primary parameters: default +19 invalid record/header/mapping rejections; exact 64KiB stack guards/NX/argv/stdu atomic PASS\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
