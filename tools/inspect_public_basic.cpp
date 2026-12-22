// Optional one-instruction-at-a-time observer. Invoked only by the SHA-gated Python driver.
// No guest routines are replaced. Link against the same source revision as the real CLI.
#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <stdexcept>
using namespace cellseed;
namespace {
std::string bytes(const Memory& m,std::uint64_t va,std::uint64_t n) {
    constexpr char h[]="0123456789abcdef";std::string s;
    for(std::uint64_t i=0;i<n;++i){auto b=m.read(va+i,1);s+=h[b>>4];s+=h[b&15];}return s;
}
}
int main(int argc,char** argv) try {
    if(argc!=3)throw std::runtime_error("expected SHA-gated ELF and budget");
    const auto budget=std::stoull(argv[2]);
    if(!budget || budget>1000000)throw std::runtime_error("unsupported trace budget");
    std::ifstream in(argv[1],std::ios::binary|std::ios::ate);
    if(!in || in.tellg()!=89100)throw std::runtime_error("wrong input size");
    std::vector<std::uint8_t> data(89100);in.seekg(0);
    if(!in.read(reinterpret_cast<char*>(data.data()),89100))throw std::runtime_error("short input");
    Memory m(32u*1024u*1024u);Ppu c;auto e=load_elf(data,m,{.cell_thread=true});
    if(!e || !e.tls)throw std::runtime_error("compact startup requires a valid TLS ELF");
    Lv2Process proc(e.tls);c.pc=e.entry;c.gpr[2]=e.toc;c.gpr[11]=e.environment;
    c.gpr[7]=CellTls::thread;c.gpr[8]=e.tls->va;c.gpr[9]=e.tls->filesz;c.gpr[10]=e.tls->memsz;
    auto err=proc.imports().bind(data,m,true);if(!err.empty())throw std::runtime_error(err);
    if(!m.map_main_stack())throw std::runtime_error("map stack");
    c.gpr[1]=Memory::initial_sp;
    const std::array<std::string_view,1> args{"basic.ppu.elf"};
    if(!install_entry_arguments(c,m,args,{}))throw std::runtime_error("install guest argv");
    std::uint64_t total=0;Lv2Result r{};
    while(total<budget) {
        const auto pc=c.pc,a=c.gpr[3];const auto* imp=proc.imports().at_trap(pc);
        const auto calls=proc.import_calls();const auto hooks=proc.exitspawn_descriptors();
        // Inspect only the bounded string supplied by the program to the public symbol .puts.
        std::string hex;bool terminated=false;
        if(pc==0x10ef8) {
            const auto n=m.data_prefix(a,256,false);const auto end=m.nul_within(a,n);
            terminated=end.has_value();hex=bytes(m,a,end.value_or(n));
        }
        bool at_hook[2]={};
        for(unsigned i=0;i<2;++i)if(hooks[i] && m.data_prefix(hooks[i],4,false)>=4)
            at_hook[i]=(m.read(hooks[i],4)==pc);
        r=proc.run(c,m,1);total+=r.cpu.retired;
        if(r.cpu.retired) {
            if(pc==0x10630)std::cout<<"main "<<total<<" "<<pc<<"\n";
            if(pc==0x10ef8)std::cout<<"puts "<<total<<" "<<pc<<" "<<a<<" "<<terminated<<" "<<(hex.empty()?"-":hex)<<"\n";
            for(unsigned i=0;i<2;++i)if(at_hook[i])std::cout<<"callback "<<total<<" "<<i<<" "<<pc<<"\n";
        }
        if(proc.import_calls()!=calls){
            if(!imp || proc.import_calls()!=calls+1)throw std::runtime_error("unattributed guest import");
            std::cout<<"import "<<total<<" "<<pc<<" "<<imp->library<<" "<<imp->nid<<" "<<a<<" "<<c.gpr[3]
                     <<" "<<name(r.cpu.reason);
            if(imp->nid==0x350d454e && !c.gpr[3] && m.valid_output(a,8))
                std::cout<<" "<<m.read(a,8); // actual BE u64 written to guest memory
            std::cout<<"\n";
        }
        if(r.cpu.reason==Stop::timer_wait && total<budget) {
            auto wake=proc.wake_us();if(!wake || !proc.advance_to(*wake))throw std::runtime_error("clock");continue;
        }
        if(r.cpu.reason!=Stop::budget)break;
        if(!r.cpu.retired)throw std::runtime_error("budget made no progress");
    }
    const auto hs=proc.exitspawn_descriptors();
    std::cout<<"terminal "<<total<<" "<<name(r.cpu.reason)<<" "<<r.cpu.pc<<" "<<r.cpu.opcode<<" "
             <<proc.import_calls()<<" "<<proc.tls_ready()<<" "<<hs[0]<<" "<<hs[1]<<" ";
    if(r.cpu.reason==Stop::guest_exit)std::cout<<r.exit_status;else std::cout<<"none";
    std::cout<<"\n";
    for(auto byte:proc.tty())std::cout<<"tty "<<unsigned(byte.channel)<<" "<<unsigned(byte.value)<<"\n";
    return 0;
} catch(const std::exception& e){std::cerr<<"observer: "<<e.what()<<"\n";return 2;}
