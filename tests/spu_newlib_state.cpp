#include "cellseed/spu_elf.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

// Host-side oracle for the original caller and independently built unmodified
// Newlib SPU setjmp. This binary is optional, not part of the emulator CLI.
using namespace cellseed;
int main(int argc,char** argv){
    if(argc!=2)return 2;
    std::ifstream in(argv[1],std::ios::binary|std::ios::ate);
    const auto size=in.tellg();
    if(!in || size<52 || size>1024*1024)return 2;
    in.seekg(0);
    std::vector<std::uint8_t> data(static_cast<std::size_t>(size));
    if(!in.read(reinterpret_cast<char*>(data.data()),size))return 2;
    Spu s;auto image=load_spu_elf(data,s.local);
    if(!image||image.entry!=0x100)return 1;
    auto val=[](unsigned r,unsigned lane){return 0x60000000u+(r<<8)+lane;};
    for(unsigned r=0;r<128;++r)for(unsigned j=0;j<4;++j)s.gpr[r][j]=val(r,j);
    for(auto base:{0x2000u,0x2400u})for(unsigned off=0;off<808;off+=4)
        s.local.write(base-4+off,4,0xc0ffee12);
    s.pc=image.entry;
    auto result=s.run(512);
    if(result.reason!=Stop::signal || result.pc!=0x12c || result.retired!=120 || result.detail!=0x2123 ||
       s.gpr[3]!=Spu::Quad{0x120,0,0,0})return 1;
    for(auto base:{0x2000u,0x2400u}){
        if(s.local.read(base-4,4)!=0xc0ffee12 || s.local.read(base+800,4)!=0xc0ffee12)return 1;
        for(unsigned slot=0;slot<50;++slot)for(unsigned j=0;j<4;++j) {
            unsigned wanted;
            if(slot==0)wanted=base==0x2000?0x114u:(j==0?0x120u:0u);
            else if(slot==1)wanted=0x3f000;
            else if(slot==2)wanted=0x1abcd;
            else wanted=val(slot+78,j);
            if(s.local.read(base+16*slot+4*j,4)!=wanted){
                std::cerr<<"context mismatch: slot="<<slot<<", lane="<<j<<"\n";return 1;
            }
        }
    }
    std::cout<<"two calls: 100 saved quads / 400 words + four guards verified\n";
}
