#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include "cellseed/rsx_points_cpu.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <cstdlib>
using namespace cellseed;
unsigned checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
void run(const char* path,bool expected,bool profile,const char* image=nullptr) {
    std::ifstream in(path,std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);
    CHECK(profile?proc.enable_owned_triangle_bridge(render_rsx_owned_triangle_list):proc.enable_rsx_point_bridge(render_rsx_points));
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    Lv2Result r{};
    std::uint64_t retired=0;
    for(unsigned i=0;i<10000;++i){
        r=proc.run(p,m,1);retired+=r.cpu.retired;
        if(r.cpu.reason!=Stop::budget || proc.rsx_fifo_stats().publishes==1)break;
    }
    std::cerr<<path<<" reason="<<int(r.cpu.reason)<<" retired="<<retired<<" pc="<<std::hex<<p.pc<<std::dec<<"\n";
    if(proc.rsx_state_reject()){auto q=*proc.rsx_state_reject();std::cerr<<"reject io="<<std::hex<<q.io<<" method="<<q.method<<" value="<<q.value<<std::dec<<"\n";}
    if(expected){
        CHECK(r.cpu.reason==Stop::budget);
        CHECK(m.read(p.pc-4,4)==0x92560000u); // actual guest STW to PUT
        CHECK(m.read(0x60100040,4)==0x1240u);
        CHECK(proc.rsx_fifo_stats().publishes==1 && proc.rsx_point_bridge()->committed_draws==2 && proc.rsx_point_bridge()->renderer_calls==2);
        CHECK(m.read(0x60100040,4)==m.read(0x60100044,4) && m.read(0x60100048,4)==0x11223344);
    }else{
        if(r.cpu.reason!=Stop::model_limit)std::cerr<<"unexpected "<<int(r.cpu.reason)<<" pc "<<std::hex<<p.pc<<"\n";
        CHECK(r.cpu.reason==Stop::model_limit);
        CHECK(proc.rsx_state_reject() && proc.rsx_fifo_stats().publishes==0 && proc.rsx_point_bridge()->committed_draws==0);
        CHECK(m.read(0x60100044,4)==0x1000 && m.read(0x60100048,4)==UINT32_MAX && m.read(0x60100040,4)>0x1000);
    }
    std::ofstream out,raw,zraw,fifo;
    const auto emit_be=[](std::ostream& dst,std::uint32_t word){
        for(unsigned shift:{24u,16u,8u,0u})dst.put(static_cast<char>(word>>shift));
    };
    if(image){
        const std::string base(image);
        out.open(image,std::ios::binary);CHECK(out);
        raw.open(base+".argb-be",std::ios::binary);CHECK(raw);
        zraw.open(base+".zs-be",std::ios::binary);CHECK(zraw);
        fifo.open(base+".fifo-be",std::ios::binary);CHECK(fifo);
        out<<"P6\n64 64\n255\n";
        for(std::uint32_t at=0x1000;at<0x1240;at+=4){auto word=m.read_rsx_io_word(at);CHECK(word);emit_be(fifo,*word);}
    }
    unsigned orange=0,blue=0,clear=0,overlap=0;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){
        // Independent right-triangle half-plane oracle derived directly
        // from the supplied axis-aligned vertex coordinates.
        int X=int(2*x+1),Y=int(2*y+1);
        bool a=X>8&&Y>10&&39*(X-8)+50*(Y-10)<3900;
        bool b2=X<98&&Y<84&&29*(98-X)+44*(84-Y)<2552;
        if(a&&b2)++overlap;
        auto expected_color=expected?(a?0xffff8844u:b2?0xff33bbffu:0x40404040u):0u;
        auto expected_depth=expected?(a||b2?0u:0xffffff00u):0u;
        auto word=m.read(0xc0000000+320*y+4*x,4);
        CHECK(word==expected_color);
        const auto depth_word=m.read(0xc0006000+320*y+4*x,4);CHECK(depth_word==expected_depth);
        if(image){emit_be(raw,static_cast<std::uint32_t>(word));emit_be(zraw,static_cast<std::uint32_t>(depth_word));}
        if(image){char rgb[3]={char(word>>16),char(word>>8),char(word)};out.write(rgb,3);}
        if(a)++orange;else if(b2)++blue;else ++clear;
    }
    for(unsigned y=0;y<63;++y)for(unsigned x=256;x<320;++x)
        CHECK(m.read(0xc0000000+320*y+x,1)==0 && m.read(0xc0006000+320*y+x,1)==0);
    if(expected){
      auto final=proc.run(p,m,10000);CHECK(final.cpu.reason==Stop::guest_exit && !final.exit_status);retired+=final.cpu.retired;
      std::cout<<"owned guest retired="<<retired<<" imports="<<proc.import_calls()<<" draws=2 orange="<<orange<<" blue="<<blue<<" clear="<<clear<<" overlap="<<overlap<<" guest_exit=0\n";}
}
int main(int argc,char**argv){
    CHECK(argc==8);
    run(argv[1],true,true,argv[7]);
    run(argv[1],false,false);
    for(int i=2;i<=6;++i)run(argv[i],false,true);
    std::cout<<"owned triangle bridge checks="<<checks<<"\n";
}
