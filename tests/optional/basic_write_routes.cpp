#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string_view>
using namespace cellseed;
using U=std::uint64_t;
using Bytes=std::vector<std::uint8_t>;
#define CHECK(b) do{if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
int main(int argc,char** argv){
    CHECK(argc==3); const std::string_view mode=argv[2];CHECK(mode=="--natural" || mode=="--isolated");
    std::ifstream in(argv[1],std::ios::binary|std::ios::ate);CHECK(in && in.tellg()==89100);in.seekg(0);
    Bytes b{std::istreambuf_iterator<char>(in),{}};
    Memory mem(1u<<25);auto elf=load_elf(b,mem,{false,true});CHECK(elf && elf.tls);
    Ppu p;p.pc=elf.entry;p.gpr[2]=elf.toc;p.gpr[11]=elf.environment;
    p.gpr[7]=CellTls::thread;p.gpr[8]=elf.tls->va;p.gpr[9]=elf.tls->filesz;p.gpr[10]=elf.tls->memsz;
    Lv2Process proc(elf.tls);CHECK(proc.imports().bind(b,mem,true).empty());CHECK(mem.map_main_stack());
    p.gpr[1]=Memory::initial_sp;std::array<std::string_view,1> args{"basic.ppu.elf"};
    CHECK(install_entry_arguments(p,mem,args,{}));
    if(mode=="--natural"){
        // Observe the original machine one instruction at a time; no guest
        // register edits, callbacks, output substitution or input fixtures.
        struct Point{U pc;const char* label;bool seen;};
        Point points[]={{0x10630,"main",false},{0x10ef8,"puts",false},{0x1782c,"fputs",false},{0x17738,"fputc",false},
                        {0x10cd4,"fflush",false},{0x124c8,"write",false},{0x10ad0,"exit",false},{0x10af0,"exit_sc988",false},
                        {0x10318,"_exit",false},{0x10334,"_exit_before_process_exit",false}};
        U total=0;Lv2Result r{};
        for(;total<100000;){
            for(auto& q:points)if(!q.seen && p.pc==q.pc){std::cout<<"NATURAL "<<q.label<<" pc=0x"<<std::hex<<p.pc<<std::dec<<" after="<<total<<"\n";q.seen=true;}
            const bool wr=p.pc==0x1255c;const auto ch=p.gpr[3],src=p.gpr[4],n=p.gpr[5],out=p.gpr[6],old=proc.tty().size();
            Bytes pre;if(wr && (ch==0 || ch==1) && n<=Lv2Process::tty_capture_limit && mem.data_prefix(src,n,false)==n)
                for(U k=0;k<n;++k)pre.push_back(static_cast<std::uint8_t>(mem.read(src+k,1)));
            r=proc.run(p,mem,1);total+=r.cpu.retired;
            if(wr && r.cpu.reason==Stop::budget && p.gpr[3]==0){
                CHECK(pre.size()==n && proc.tty().size()==old+n && mem.valid_output(out,4) && mem.read(out,4)==n);
                for(unsigned j=0;j<pre.size();++j){const auto v=proc.tty()[old+j];CHECK(v.channel==ch && v.value==pre[j]);}
                std::cout<<"NATURAL verified_sc403 channel="<<ch<<" guest_bytes="<<n<<" after="<<total<<"\n";
            }
            if(r.cpu.reason!=Stop::budget)break;
            CHECK(r.cpu.retired==1);
        }
        std::cout<<"NATURAL stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<r.cpu.opcode<<std::dec
                 <<" retired="<<total<<" imports="<<proc.import_calls()<<" captured="<<proc.tty().size()<<"\n";
        return 0; // diagnostic succeeded, not a certificate of guest completion
    }
    auto r=proc.run(p,mem,2659);
    CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==2659 && p.pc==0x10648 && proc.tty().empty());
    const auto ret=p.pc,sp=p.gpr[1],toc=p.gpr[2],msg=p.gpr[3];CHECK(mem.data_prefix(msg,12,false)==12);
    auto call=[&](unsigned fd,U ptr,unsigned len,bool valid){
        // Isolated and explicitly labeled. Guest payload is already loaded from
        // the pinned ELF; never inject any text or compare-expected into guest RAM.
        const auto old=proc.tty().size();Bytes ref;
        if(valid)for(unsigned j=0;j<len;++j)ref.push_back(static_cast<std::uint8_t>(mem.read(ptr+j,1)));
        p.pc=0x124c8;p.lr=ret;p.gpr[3]=fd;p.gpr[4]=ptr;p.gpr[5]=len;unsigned seen=0,i=0;
        for(;i<180 && p.pc!=ret;++i) {
            if(p.pc==0x1255c){
                CHECK(!seen++ && p.gpr[11]==403 && p.gpr[3]==fd-1 && p.gpr[4]==ptr && p.gpr[5]==len);
                U out=p.gpr[6];CHECK(out==p.gpr[1]+112 && mem.valid_output(out,4));const auto before=mem.read(out,4);
                r=proc.run(p,mem,1);CHECK(r.cpu.reason==Stop::budget && p.pc==0x12560);
                CHECK(p.gpr[3]==(valid?0u:0xffffffff8001000dull));
                CHECK(mem.read(out,4)==(valid?len:before));
                continue;
            }
            r=proc.run(p,mem,1);CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1);
        }
        CHECK(i<180 && p.pc==ret && p.gpr[1]==sp && p.gpr[2]==toc && seen==1);
        CHECK(p.gpr[3]==(valid?len:UINT64_MAX));CHECK(proc.tty().size()==old+ref.size());
        for(unsigned j=0;j<ref.size();++j){const auto v=proc.tty()[old+j];CHECK(v.channel==fd-1 && v.value==ref[j]);}
        std::cout<<"ISOLATED original .write fd="<<fd<<" channel="<<(fd-1)<<" requested="<<len
                 <<" captured="<<ref.size()<<" guest_rc="<<(valid?static_cast<long>(len):-1L)
                 <<" restored_sp_toc=1 steps="<<i<<"\n";
    };
    call(1,msg+1,4,true);call(2,msg+2,3,true);call(1,msg+3,0,true);call(2,0xde000000,4,false);
}
