// Pinned original ALU diagnostic, with an explicit caller-owned empty
// inbound queue. Never provide a made-up host word or emulate outbound
// mailboxes. Normal standalone CLI remains unchanged.
#include "cellseed/spu_elf.hpp"
#include "cellseed/mfc.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
#include <string_view>
using namespace cellseed;
int main(int argc,char** argv)try{
    if(argc!=2&&argc!=3)throw std::runtime_error("expected pinned ELF path, optional negative control");
    const bool negative=argc==3;
    if(negative&&std::string_view(argv[2])!="--bad-oracle")throw std::runtime_error("invalid argument");
    std::ifstream in(argv[1],std::ios::binary|std::ios::ate);
    if(!in||in.tellg()!=122932)throw std::runtime_error("wrong pinned size");
    std::vector<std::uint8_t> v(122932);in.seekg(0);
    if(!in.read(reinterpret_cast<char*>(v.data()),static_cast<std::streamsize>(v.size())))throw std::runtime_error("read failed");
    Spu spu;
    const auto elf=load_spu_elf(v,spu.local,SpuElfNoteProfile::legacy_fixed32);
    if(!elf||elf.entry!=0xd0)throw std::runtime_error("pinned entry/load changed");
    for(unsigned i=0;i<Spu::local_size;++i){
        std::uint8_t expect=0;
        if(i>=0x80&&i<0x184e0)expect=v[0x100+i-0x80];
        if(i>=0x18500&&i<0x18580)expect=v[0x18580+i-0x18500];
        if(spu.local.read(i,1)!=expect)throw std::runtime_error("loader exact-LS mismatch");
    }
    Memory ram(64); // no host MMIO, producer or external memory mapping
    MfcChannels channels(ram,spu,InboundMailboxProfile{4});
    if(channels.inbound_count()!=0||channels.inbound_capacity()!=4)
        throw std::runtime_error("inbound queue initialization changed");
    spu.pc=elf.entry;
    const auto first=channels.run(163);
    if(first.reason!=Stop::budget||first.retired!=163||spu.pc!=0x16d30||spu.local.read(spu.pc,4)!=0x01e00e82)
        throw std::runtime_error("pinned natural prefix changed");
    auto oracle=spu.gpr;const auto flags=spu.floating_status();
    // Independently known queue contains no writes. RCHCNT returns zero
    // preferred word, other words zero, without consuming queue state.
    oracle[2]={negative?1u:0u,0,0,0};
    std::vector<std::uint8_t> memory(Spu::local_size);
    for(unsigned k=0;k<memory.size();++k)memory[k]=static_cast<std::uint8_t>(spu.local.read(k,1));
    const auto r=channels.run(1);
    if(r.reason!=Stop::budget||r.retired!=1||r.pc!=0x16d34||spu.pc!=0x16d34||
       spu.gpr!=oracle||spu.floating_status()!=flags||channels.inbound_count()!=0||channels.fault())
        throw std::runtime_error("RCHCNT real-state oracle mismatch");
    for(unsigned k=0;k<memory.size();++k)if(spu.local.read(k,1)!=memory[k])
        throw std::runtime_error("RCHCNT changed memory");
    std::cout<<"entry=0xd0 prefix=163 load=exact explicit-inbound-capacity=4 host-writes=0 RCHCNT=0 state=exact local_store=unchanged\n";
    const auto follow=channels.run(100000);
    if(follow.reason!=Stop::channel_fault||follow.retired!=19||follow.pc!=0x16d80||
       follow.opcode!=0x21a00e02||follow.detail!=28||channels.inbound_count()!=0||!channels.fault()||
       channels.fault()->kind!=MfcFault::wrong_channel||channels.fault()->channel!=28||
       channels.counters().gets||channels.counters().puts)
        throw std::runtime_error("next natural stop changed");
    for(unsigned i=0;i<ram.size();i+=4)if(ram.read(i,4))throw std::runtime_error("unexpected host RAM mutation");
    std::cout<<"stop=channel-fault pc=0x16d80 opcode=0x21a00e02 retired=183 channel=28\n";
    std::cout<<"inbound-count=0 outbound-not-modeled no host response, no DMA, no output, no exit\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
