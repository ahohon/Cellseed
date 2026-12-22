// Pinned original ALU diagnostic with explicit caller-owned empty
// inbound/outbound FIFOs. Host drains exactly the real emitted word;
// no response, no pointer interpretation or fake completed protocol.
#include "cellseed/spu_elf.hpp"
#include "cellseed/mfc.hpp"
#include <fstream>
#include <iomanip>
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
    Memory ram(64);
    MfcChannels channels(ram,spu,InboundMailboxProfile{4},OutboundMailboxProfile{1});
    if(channels.inbound_count()!=0||channels.inbound_capacity()!=4||
       channels.outbound_count()!=0||channels.outbound_capacity()!=1)
        throw std::runtime_error("mailbox queue initialization changed");
    spu.pc=elf.entry;
    const auto first=channels.run(183);
    if(first.reason!=Stop::budget||first.retired!=183||spu.pc!=0x16d80||spu.local.read(spu.pc,4)!=0x21a00e02)
        throw std::runtime_error("pinned natural prefix changed");
    const auto oracle=spu.gpr;const auto flags=spu.floating_status();
    constexpr Spu::Quad input{0x0003ccb0u,0x000245c0u,0x0003ccb0u,0x0003ccb0u};
    if(oracle[2]!=input||channels.inbound_count()!=0||channels.outbound_count()!=0)
        throw std::runtime_error("pinned natural WRCH input/queue changed");
    std::vector<std::uint8_t> memory(Spu::local_size);
    for(unsigned k=0;k<memory.size();++k)memory[k]=static_cast<std::uint8_t>(spu.local.read(k,1));
    const auto r=channels.run(1);
    if(r.reason!=Stop::budget||r.retired!=1||r.pc!=0x16d84||spu.pc!=0x16d84||
       spu.gpr!=oracle||spu.floating_status()!=flags||channels.inbound_count()!=0||
       channels.outbound_count()!=1||channels.fault())
        throw std::runtime_error("WRCH real-state oracle mismatch");
    for(unsigned k=0;k<memory.size();++k)if(spu.local.read(k,1)!=memory[k])
        throw std::runtime_error("WRCH changed memory");
    std::cout<<"entry=0xd0 prefix=183 load=exact explicit-inbound-capacity=4 outbound-capacity=1 host-writes=0 WRCH28_pending=1 state=exact local_store=unchanged\n";
    const auto follow=channels.run(100000);
    if(follow.reason!=Stop::unsupported||follow.retired||follow.pc!=0x16d84||
       follow.opcode!=0x00600000||channels.inbound_count()!=0||channels.outbound_count()!=1||
       spu.gpr!=oracle||spu.floating_status()!=flags||channels.fault()||
       channels.counters().gets||channels.counters().puts)
        throw std::runtime_error("next natural stop changed");
    for(unsigned k=0;k<memory.size();++k)if(spu.local.read(k,1)!=memory[k])
        throw std::runtime_error("DSYNC rejection changed memory");
    // Actual host read/ack. Treat returned word as opaque guest mailbox
    // data; do not infer pointers, process a request or write a response.
    const auto word=channels.host_read_outbound();
    const auto expected=input[0]^(negative?1u:0u);
    if(word!=expected||channels.outbound_count()!=0||channels.inbound_count()!=0||
       channels.host_read_outbound()||spu.gpr!=oracle||spu.pc!=0x16d84||
       spu.floating_status()!=flags)
        throw std::runtime_error("WRCH real-state oracle mismatch");
    for(unsigned k=0;k<memory.size();++k)if(spu.local.read(k,1)!=memory[k])
        throw std::runtime_error("host drain changed memory");
    for(unsigned i=0;i<ram.size();i+=4)if(ram.read(i,4))throw std::runtime_error("unexpected host RAM mutation");
    std::cout<<"stop=unsupported-instruction pc=0x16d84 opcode=0x00600000 retired=184\n";
    std::cout<<"host-drain=0x"<<std::hex<<std::setw(8)<<std::setfill('0')<<*word<<std::dec
             <<" outbound-count=0 inbound-count=0 no host response, no DMA, no output, no exit\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
