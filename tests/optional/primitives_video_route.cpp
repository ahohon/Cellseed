#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;using U=std::uint64_t;
#define CHECK(b) do{if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
int main(int argc,char** argv){
    CHECK(argc==3);std::string mode=argv[2];CHECK(mode=="--isolated-resolution" || mode=="--natural");
    std::ifstream in(argv[1],std::ios::binary|std::ios::ate);CHECK(in && in.tellg()==196632);in.seekg(0);
    std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e && e.tls);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[7]=CellTls::thread;
    p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;
    Lv2Process proc(e.tls);CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());
    p.gpr[1]=Memory::initial_sp;p.gpr[12]=0x100000;std::array<std::string_view,1> args{"primitives.ppu.elf"};
    CHECK(install_entry_arguments(p,m,args,{}));U total=0;Lv2Result r{};
    if(mode=="--isolated-resolution"){
        while(total<10000 && p.pc!=0x1285c){r=proc.run(p,m,1);CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1);++total;}
        CHECK(p.pc==0x1285c && proc.tty().empty() && !proc.gcm_init_probe());
        // Provenance is deliberately explicit: this is an isolated guest lookup
        // inside the original opcode stream, not successful natural device setup.
        const U out=p.gpr[1]-62,toc=p.gpr[2],sp=p.gpr[1],calls=proc.import_calls(),before=m.read(out-2,2),after=m.read(out+4,2);
        p.pc=0x11648;p.gpr[3]=2;p.gpr[4]=out;unsigned isolated=0;
        while(p.pc!=0x11650 && isolated<32){r=proc.run(p,m,1);CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1);++isolated;}
        CHECK(p.pc==0x11650 && !p.gpr[3] && proc.import_calls()==calls+1 && p.gpr[1]==sp && p.gpr[2]==toc);
        CHECK(m.read(out,2)==1280 && m.read(out+2,2)==720 && m.read(out-2,2)==before && m.read(out+4,2)==after);
        std::cout<<"after "<<total<<" natural guest instructions to main, ISOLATED original bl 0x11648 -> FStub 0x1fd60 -> guest 0x11650; retired="
                 <<isolated<<" out=0x"<<std::hex<<out<<" BE="<<m.read(out,4)<<std::dec<<" 1280x720 canaries=ok no_render=1\n";return 0;
    }
    const U watch[]={0x1285c,0x12890,0x128e4,0x13d64,0x1fb20,0x11594,0x11648};
    std::array<bool,7> seen{};
    while(total<100000){
        for(unsigned j=0;j<seen.size();++j)if(!seen[j] && p.pc==watch[j]){
            std::cout<<"NATURAL pc=0x"<<std::hex<<p.pc<<" r3=0x"<<p.gpr[3]<<" r4=0x"<<p.gpr[4]
                <<" r5=0x"<<p.gpr[5]<<" r6=0x"<<p.gpr[6]<<std::dec<<" after="<<total<<"\n";seen[j]=true;}
        r=proc.run(p,m,1);total+=r.cpu.retired;if(r.cpu.reason!=Stop::budget)break;CHECK(r.cpu.retired==1);
    }
    std::cout<<"NATURAL stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<r.cpu.opcode<<std::dec
        <<" retired="<<total<<" imports="<<proc.import_calls()<<" gcm_probe="<<bool(proc.gcm_init_probe())<<" tty_bytes="<<proc.tty().size()<<"\n";
    if(const auto& v=proc.gcm_init_probe();v){
        CHECK(r.cpu.reason==Stop::unhandled_import && r.cpu.detail==0x15bae46b);
        std::cout<<"NATURAL GCM init not performed: out=0x"<<std::hex<<v->output<<" cmd=0x"<<v->command_bytes
                 <<" size=0x"<<v->io_bytes<<" io=0x"<<v->io_address<<std::dec<<" io_readable="<<v->io_readable
                 <<" io_writable="<<v->io_writable<<" out_writable="<<v->output32_writable<<"\n";
    }
}
