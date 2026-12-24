#include "cellseed/elf.hpp"
#include "cellseed/prx_import.hpp"
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

using namespace cellseed;
using U=std::uint64_t;
using Bytes=std::vector<std::uint8_t>;
U checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
constexpr U param=0x200, start=0x10000, text_size=0x240, data_va=0x20000, prx_ph=64+2*56;
void be(Bytes& b,U at,U value,unsigned width=4){
    for(unsigned i=0;i<width;++i)b.at(static_cast<std::size_t>(at+i))=static_cast<std::uint8_t>(value>>(8*(width-1-i)));
}
Bytes read_file(const char* file){std::ifstream in(file,std::ios::binary);CHECK(in);return {std::istreambuf_iterator<char>(in),{}};}
void point(Bytes& b,U value,unsigned at=24){be(b,param+at,value);be(b,param+at+4,value);}
struct Guard {
    Memory m{1u<<25};
    const ElfResult e;
    PrxImports imports;
    Bytes text,data,arena;
    explicit Guard(const Bytes& b,bool compact):e(load_elf(b,m,{false,compact})){
        CHECK(e);
        constexpr U cap=U{PrxImports::capacity}*PrxImports::stride;
        for(U i=0;i<cap;++i)m.write(PrxImports::arena+i,1,((i*37)^0x5a)&255);
        for(U i=0;i<text_size;++i)text.push_back(static_cast<std::uint8_t>(m.read(start+i,1)));
        for(U i=0;i<0x1000;++i)data.push_back(static_cast<std::uint8_t>(m.read(data_va+i,1)));
        for(U i=0;i<cap;++i)arena.push_back(static_cast<std::uint8_t>(m.read(PrxImports::arena+i,1)));
    }
    void verify(){
        for(U i=0;i<text.size();++i)CHECK(m.read(start+i,1)==text[i]);
        for(U i=0;i<data.size();++i)CHECK(m.read(data_va+i,1)==data[i]);
        for(U i=0;i<arena.size();++i)CHECK(m.read(PrxImports::arena+i,1)==arena[i]);
    }
};
void valid(const Bytes& b,bool compact,U sdk){
    Guard h(b,compact);
    CHECK(h.imports.enable_module_opd_validation());
    CHECK(h.imports.bind(b,h.m,compact).empty());
    CHECK(h.imports.count()==0&&h.imports.known_count()==0&&h.imports.thread_pair_known_count()==0&&h.imports.producer_sdk()==sdk);
    CHECK(h.imports.spare_slot()==PrxImports::arena);
    CHECK(h.imports.at_trap(PrxImports::arena+8)==nullptr&&h.imports.at_trap(PrxImports::arena+24)==nullptr);
    CHECK(h.imports.callback_target(h.e.entry)&&!h.imports.callback_target(h.e.entry+2)&&!h.imports.callback_target(data_va));
    CHECK(!h.imports.callback_module_descriptor(data_va,h.e.entry,h.e.toc));
    CHECK(h.imports.bind(b,h.m,compact)=="imports already bound");
    h.verify();
}
void invalid(const Bytes& b,bool compact,std::string_view expected,bool force_v2=false){
    Guard h(b,compact);
    const auto err=h.imports.bind(b,h.m,compact&&!force_v2);
    if(err.find(expected)==std::string::npos)std::cerr<<"expected "<<expected<<", got "<<err<<"\n";
    CHECK(!err.empty()&&err.find(expected)!=std::string::npos);
    CHECK(h.imports.count()==0&&h.imports.known_count()==0&&h.imports.producer_sdk()==0&&!h.imports.spare_slot());
    CHECK(!h.imports.callback_target(h.e.entry)&&!h.imports.at_trap(PrxImports::arena+8));
    h.verify();
}
int main(int argc,char** argv){
    CHECK(argc==4);
    const auto direct=read_file(argv[1]),compact2=read_file(argv[2]),compact4=read_file(argv[3]);
    unsigned positive=0,negative=0;
    const auto test=[&](const Bytes& original,bool compact,bool v4){
        for(U p:{start+param,start+text_size,start+0x1f0,start+param+(v4?64u:40u)}){
            auto b=original;point(b,p);point(b,p,16);valid(b,compact,v4?0x00400001:0);++positive;
        }
        for(U p:{U{0},start+param+4,U{0x11000},data_va,data_va+0x100,U{0xffffffff-3}}){
            auto b=original;point(b,p);invalid(b,compact,"empty import boundary");++negative;
        }
        {auto b=original;point(b,start+0x1f1);invalid(b,compact,"invalid import-record span");++negative;}
        {auto b=original;be(b,param+24,start+0x1f4);be(b,param+28,start+0x1f0);invalid(b,compact,"invalid import-record span");++negative;}
        {auto b=original;be(b,param+24,start+0x1f0);be(b,param+28,start+0x1f4);invalid(b,compact,"invalid import-record span");++negative;}
        {auto b=original;be(b,param+24,start+0x1f0);be(b,param+28,start+0x21c);invalid(b,compact,"unsupported import-record variant");++negative;}
        {auto b=original;be(b,param+20,start+param+4);invalid(b,compact,v4?"unsupported PRX v4 nonempty":"empty-import export boundary");++negative;}
        {auto b=original;point(b,start+param+4,16);invalid(b,compact,"empty-import export boundary");++negative;}
        {auto b=original;point(b,0,16);invalid(b,compact,v4?"invalid PRX v4 empty export boundary":"empty-import export boundary");++negative;}
        {auto b=original;be(b,param+32,0x01000000);invalid(b,compact,v4?"unsupported PRX v4 ABI revision":"empty-import PRX v2 baseline");++negative;}
        {auto b=original;be(b,param+36,1);invalid(b,compact,v4?"unsupported PRX v4 GUID":"empty-import PRX v2 baseline");++negative;}
        {auto b=original;be(b,prx_ph+4,4);invalid(b,compact,v4?"unsupported PRX v4 segment":"empty-import PRX v2 baseline");++negative;}
        {auto b=original;be(b,prx_ph+48,8,8);invalid(b,compact,v4?"unsupported PRX v4 segment":"empty-import PRX v2 baseline");++negative;}
        if(v4){invalid(original,compact,"unsupported PRX parameter segment",true);++negative;}
        {Guard h(original,compact);h.m.write(start+param+12,1,0x99);h.text[param+12]=0x99;
            CHECK(h.imports.bind(original,h.m,compact)=="empty-import parameters do not match loaded image");
            CHECK(!h.imports.spare_slot()&&!h.imports.callback_target(h.e.entry));h.verify();++negative;}
        {Memory blank(1u<<25);PrxImports imports;CHECK(imports.bind(original,blank,compact)=="empty-import parameters do not match loaded image");
            CHECK(!imports.spare_slot());++negative;}
    };
    test(direct,false,false);test(compact2,true,false);test(compact4,true,true);
    std::cout<<"Empty PRX import bind cases: "<<positive<<" accepted / "<<negative<<" atomic refused, checks="<<checks<<" PASS\n";
}
