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
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);
    std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};CHECK(b.size()==196632);
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e && e.tls);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[7]=CellTls::thread;
    p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;
    Lv2Process proc(e.tls);CHECK(proc.enable_flip_append());
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());
    p.gpr[1]=Memory::initial_sp;p.gpr[12]=0x100000;
    const std::array<std::string_view,1> args{"primitives.ppu.elf"};
    CHECK(install_entry_arguments(p,m,args,{}));
    U total=0;Lv2Result r{};
    while(total<100000){
        const auto* imp=proc.imports().at_trap(p.pc);
        if(imp)std::cout<<"NATURAL before "<<imp->library<<":0x"<<std::hex<<imp->nid<<" pc=0x"<<p.pc
                         <<" r3=0x"<<p.gpr[3]<<" r4=0x"<<p.gpr[4]<<" r5=0x"<<p.gpr[5]
                         <<" r6=0x"<<p.gpr[6]<<std::dec<<" after="<<total<<'\n';
        r=proc.run(p,m,1);total+=r.cpu.retired;
        if(r.cpu.reason!=Stop::budget)break;
        CHECK(r.cpu.retired==1);
    }
    const auto* stop=proc.imports().at_trap(r.cpu.pc);
    CHECK(!stop && r.cpu.reason==Stop::model_limit && r.cpu.pc==0x13dc0 && r.cpu.opcode==0x901c0000 && total==18574 && proc.import_calls()==43 &&
          proc.sysutil_pending()->queued().empty() && proc.sysutil_pending()->empty_polls==1);
    CHECK(proc.gcm_first_segment() && proc.rsx_fifo_stats().publishes==0);
    std::cout<<"NATURAL stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<std::dec
        <<" retired="<<total<<" imports="<<proc.import_calls()<<" accepted_publications=0\n";
    const auto& g=*proc.gcm_first_segment();
    const auto begin=m.read(g.context,4),cur=m.read(g.context+8,4);
    CHECK(begin==0x30101000 && cur==0x30101554 && m.read(0x60100040,4)==0x1554 && m.read(0x60100044,4)==0x1000);
    CHECK(proc.flip_waiting()->status_known && proc.flip_append()->commands==1 && proc.flip_append()->last_ea==0x3010154c);
    std::cout<<"GUEST PUBLISHED FIFO span begin=0x"<<std::hex<<begin<<" current=0x"<<cur
             <<" PUT=0x"<<m.read(0x60100040,4)<<" GET=0x"<<m.read(0x60100044,4)<<std::dec
             <<" bytes="<<cur-begin<<"\n";
    CHECK(begin<=cur && cur<=m.read(g.context+4,4) && (cur-begin)%4==0);
    CHECK(m.read(begin,4)==0x00040324 && m.read(begin+4,4)==0x01010101);
    CHECK(m.read(0x30101094,4)==0x00500b80 && m.read(0x301010f8,4)==0x00441efc &&
          m.read(0x301010fc,4)==0x100);
    // Inspect only the published bytes already written by the original guest.
    // Includes the legacy flip pseudo method; no execution is performed.
    unsigned packets=0;
    for(auto at=begin;at<cur;) {
        const auto word=m.read(at,4);const auto count=(word>>18)&0x7ff;
        CHECK(count<=(cur-at-4)/4);
        std::cout<<"PACKET "<<packets<<" EA=0x"<<std::hex<<at<<" hdr=0x"<<word
                 <<" method=0x"<<(word&0xffff)<<std::dec<<" count="<<count<<" data";
        for(unsigned j=0;j<count;++j)std::cout<<" 0x"<<std::hex<<m.read(at+4+4*j,4)<<std::dec;
        std::cout<<'\n';at+=4+4*count;++packets;
        CHECK(packets<8192);
    }
    CHECK(packets==110);
    CHECK(m.read(0x3010154c,4)==0x4feac && m.read(0x30101550,4)==0);

    std::cout<<"GUEST FIFO packets="<<packets<<" checks="<<checks<<"\n";
}
