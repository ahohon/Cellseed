// Pinned original ALU diagnostic. Explicit host-owned mailboxes; DSYNC
// conservative wait until admitted outbound word has been drained.
// No simulated interrupt, host response, pointer interpretation, protocol.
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
    if(channels.inbound_count()!=0||channels.outbound_count()!=0)
        throw std::runtime_error("mailbox queue initialization changed");
    spu.pc=elf.entry;
    const auto first=channels.run(184);
    constexpr Spu::Quad input{0x0003ccb0u,0x000245c0u,0x0003ccb0u,0x0003ccb0u};
    if(first.reason!=Stop::budget||first.retired!=184||spu.pc!=0x16d84||spu.local.read(spu.pc,4)!=0x00600000||
       spu.gpr[2]!=input||channels.inbound_count()!=0||channels.outbound_count()!=1||
       channels.counters().gets||channels.counters().puts)
        throw std::runtime_error("pinned natural prefix changed");
    const auto oracle=spu.gpr;const auto flags=spu.floating_status();
    std::vector<std::uint8_t> memory(Spu::local_size);
    for(unsigned k=0;k<memory.size();++k)memory[k]=static_cast<std::uint8_t>(spu.local.read(k,1));
    auto unchanged=[&](){
        if(spu.gpr!=oracle||spu.floating_status()!=flags)
            throw std::runtime_error("DSYNC changed registers");
        for(unsigned k=0;k<memory.size();++k)if(spu.local.read(k,1)!=memory[k])
            throw std::runtime_error("DSYNC changed memory");
        for(unsigned i=0;i<ram.size();i+=4)if(ram.read(i,4))throw std::runtime_error("unexpected host RAM mutation");
    };
    for(unsigned n=0;n<3;++n){
        const auto wait=channels.run(100);
        if(wait.reason!=Stop::channel_wait||wait.retired||wait.pc!=0x16d84||wait.opcode!=0x00600000||
           wait.detail!=28||spu.pc!=0x16d84||channels.outbound_count()!=1||
           channels.inbound_count()!=0||channels.fault())
            throw std::runtime_error("DSYNC wait oracle mismatch");
        unchanged();
    }
    std::cout<<"entry=0xd0 prefix=184 load=exact DSYNC waited=3 times retired=0 outbound-pending=1 state=exact local_store=unchanged\n";
    // Read/ack only, opaque mailbox data, no response.
    const auto word=channels.host_read_outbound();
    const auto expected=input[0]^(negative?1u:0u);
    if(word!=expected||channels.outbound_count()!=0||channels.inbound_count()!=0||
       channels.host_read_outbound()||spu.pc!=0x16d84)
        throw std::runtime_error("DSYNC host-ack oracle mismatch");
    unchanged();
    const auto r=channels.run(1);
    if(r.reason!=Stop::budget||r.retired!=1||r.pc!=0x16d88||spu.pc!=0x16d88||
       channels.outbound_count()!=0||channels.inbound_count()!=0||channels.fault())
        throw std::runtime_error("DSYNC resume oracle mismatch");
    unchanged();
    std::cout<<"host-drain=0x"<<std::hex<<std::setw(8)<<std::setfill('0')<<*word<<std::dec
             <<" DSYNC retired=1 outbound-count=0 inbound-count=0 state=exact local_store=unchanged\n";
    const auto follow=channels.run(100000);
    if(follow.reason!=Stop::channel_fault||follow.retired||follow.pc!=0x16d88||
       follow.opcode!=0x21a00f03||follow.detail!=30||channels.inbound_count()!=0||
       channels.outbound_count()!=0||!channels.fault()||channels.fault()->kind!=MfcFault::wrong_channel||
       channels.fault()->channel!=30||channels.counters().gets||channels.counters().puts)
        throw std::runtime_error("next natural stop changed");
    unchanged();
    std::cout<<"stop=channel-fault pc=0x16d88 opcode=0x21a00f03 retired=185 channel=30\n";
    std::cout<<"interrupt mailbox explicitly unsupported; no host response, DMA, output, exit\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
