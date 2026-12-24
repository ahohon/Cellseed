#include "cellseed/cpu.hpp"
#include <iostream>
#include <stdexcept>
using namespace cellseed;
using U=std::uint32_t;
std::uint64_t cases=0,checks=0;
#define C(e) do{++checks;if(!(e))throw std::runtime_error(#e);}while(false)
int main()try{
 Spu seed;seed.local=Memory(128);
 for(unsigned i=0;i<128;i+=4)seed.local.write(i,4,0xdeadbeefu+i);
 for(unsigned r=0;r<128;++r)seed.gpr[r]={r,~r,0x12345678+r,r*7};
 seed.gpr[17]={0x0f07,0x3f07,0x2d05,0x603};
 seed.local.write(0,4,(0x3bau<<21)|(17<<7)|9);
 C(seed.step().reason==Stop::running&&seed.floating_status()==seed.gpr[17]);
 auto check=[&](const Spu& source,unsigned rt,U word,unsigned imm,U pc){
    auto before=source;before.gpr[rt]={word,0xffffffff,0xfffffffe,0xfffffffd};before.pc=pc;
    const U opcode=(0x046u<<23)|(imm<<7)|rt;before.local.write(pc,4,opcode);
    int delta=imm<32768?int(imm)*4:(int(imm)-65536)*4;
    std::int64_t target=std::int64_t(pc)+((word%65536)!=0?delta:4);
    target=(target%262144+262144)%262144;
    for(bool single:{false,true}){
      auto s=before;auto z=s.run(0);C(z.reason==Stop::budget&&!z.retired&&s.pc==before.pc&&s.gpr==before.gpr&&s.floating_status()==before.floating_status()&&s.local.flat_bytes_equal(before.local));
      auto r=single?s.step():s.run(1);C(r.reason==(single?Stop::running:Stop::budget)&&r.retired==1&&s.pc==target&&r.pc==(single?pc:U(target))&&s.gpr==before.gpr&&s.floating_status()==before.floating_status()&&s.local.flat_bytes_equal(before.local));
    }
    ++cases;
 };
 for(unsigned imm=0;imm<65536;++imm){check(seed,imm%128,0xffff0000u,imm,4);check(seed,imm%128,0x00008000u,imm,124);}
 for(unsigned rt=0;rt<128;++rt)for(unsigned imm:{0u,1u,32767u,32768u,65535u})for(U x:{0u,1u,0x10000u,0x80000000u,0xffffu,0x80000001u})check(seed,rt,x,imm,4);
 for(unsigned val=0;val<65536;++val)check(seed,val%128,0xface0000u|val,32768u,4);
 auto wide=seed;wide.local=Memory(Spu::local_size);
 for(unsigned imm:{0u,1u,2u,32767u,32768u,65535u})for(U x:{0u,0x10000u,1u})check(wide,127,x,imm,Spu::local_size-4);
 std::cout<<"BRHNZ "<<cases<<" independent vectors "<<checks<<" full-state checks PASS\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
