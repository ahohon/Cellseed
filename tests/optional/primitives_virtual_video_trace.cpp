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
int main(int argc,char** argv){
    CHECK(argc==3);
    const std::string mode=argv[2];
    CHECK(mode=="--first-segment" || mode=="--virtual-video" || mode=="--virtual-video-merged");
    std::ifstream in(argv[1],std::ios::binary);CHECK(in);
    std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};CHECK(b.size()==196632);
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e && e.tls);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[7]=CellTls::thread;
    p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;
    Lv2Process proc(e.tls);
    CHECK(mode!="--first-segment"?proc.enable_virtual_video():proc.enable_gcm_first_segment());
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());
    p.gpr[1]=Memory::initial_sp;p.gpr[12]=0x100000;
    const std::array<std::string_view,1> args{"primitives.ppu.elf"};
    CHECK(install_entry_arguments(p,m,args,{}));
    U total=0;Lv2Result r{};
    unsigned state_calls=0,resolution_calls=0,configure_calls=0;
    while(total<100000){
        const auto* imp=proc.imports().at_trap(p.pc);
        const bool video=imp && imp->library=="cellSysutil";
        const bool state=video && imp->nid==0x887572d5,resolution=video && imp->nid==0xe558748d;
        std::array<std::uint8_t,16> before{};
        const bool configure=video && imp->nid==0x0bae8772;
        const auto out=p.gpr[state?5:4];
        if(video) {
            std::cout<<"NATURAL before "<<imp->library<<":0x"<<std::hex<<imp->nid<<" pc=0x"<<p.pc
                     <<" r3=0x"<<p.gpr[3]<<" r4=0x"<<p.gpr[4]<<" r5=0x"<<p.gpr[5]<<" r6=0x"<<p.gpr[6]<<std::dec<<" after="<<total<<'\n';
            if(state){
                CHECK(m.data_prefix(out,16,true)==16);
                for(unsigned i=0;i<16;++i)before[i]=static_cast<std::uint8_t>(m.read(out+i,1));
            }else if(imp->nid==0x0bae8772 && m.data_prefix(out,16,false)==16){
                std::cout<<"NATURAL configure input="<<std::hex<<m.read(out,8)<<","<<m.read(out+8,8)<<std::dec<<'\n';
            }
        }
        r=proc.run(p,m,1);total+=r.cpu.retired;
        if(state && r.cpu.reason==Stop::budget) {
            ++state_calls;CHECK(p.gpr[3]==0);
            CHECK(m.read(out,1)==0 && m.read(out+1,1)==1);
            CHECK(m.read(out+8,1)==2 && m.read(out+9,1)==1 && m.read(out+10,1)==0 &&
                  m.read(out+11,1)==2 && m.read(out+14,2)==1);
            for(unsigned i:{2u,3u,4u,5u,6u,7u,12u,13u})CHECK(m.read(out+i,1)==before[i]);
            std::cout<<"NATURAL state after out=0x"<<std::hex<<out<<" resolution="<<m.read(out+8,1)
                     <<" refresh_mask="<<m.read(out+14,2)<<std::dec<<" returned=0 reserved-preserved=1 after="<<total<<'\n';
        }
        if(resolution && r.cpu.reason==Stop::budget){
            ++resolution_calls;CHECK(p.gpr[3]==0 && m.read(out,2)==1280 && m.read(out+2,2)==720);
            std::cout<<"NATURAL resolution 1280x720 after="<<total<<'\n';
        }
        if(configure && r.cpu.reason==Stop::budget){
            ++configure_calls;CHECK(p.gpr[3]==0 && proc.virtual_video()->pitch==5120);
            CHECK(m.read(out,8)==0x0200000000000000ull && m.read(out+8,8)==0x1400);
        }
        if(r.cpu.reason!=Stop::budget)break;
        CHECK(r.cpu.retired==1);
    }
    const auto* stop=proc.imports().at_trap(r.cpu.pc);
    std::cout<<"NATURAL stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<r.cpu.opcode<<std::dec
        <<" retired="<<total<<" imports="<<proc.import_calls()<<" publications="<<proc.rsx_fifo_stats().publishes;
    if(stop)std::cout<<" import="<<stop->library<<":0x"<<std::hex<<stop->nid<<std::dec;
    std::cout<<" state_queries="<<state_calls<<" resolution_queries="<<resolution_calls<<" checks="<<checks<<'\n';
    CHECK(proc.gcm_first_segment());
    CHECK(proc.rsx_fifo_stats().publishes==0 && proc.tty().empty());
    if(mode=="--first-segment")CHECK(!state_calls && !resolution_calls && stop && stop->nid==0x887572d5);
    else { CHECK(state_calls==2 && resolution_calls==1 && configure_calls==1);
        CHECK(proc.virtual_video()->state_queries==state_calls && proc.virtual_video()->configurations==configure_calls);
        if(mode=="--virtual-video-merged") CHECK(stop && stop->nid==0x4ae8d215 && total==4103);
        else CHECK(!stop && r.cpu.opcode==0xc00280ec && total==4090); }
}
