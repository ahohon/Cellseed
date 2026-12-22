// Pinned original FPU (combined FESD + mailbox profiles) diagnostic. Explicit host-owned ordinary and
// privileged interrupt mailbox queues, bounded Class-2 M request state.
// No external IRQ delivery, host response or completed guest protocol.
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
    if(!in||in.tellg()!=30260)throw std::runtime_error("wrong pinned size");
    std::vector<std::uint8_t> v(30260);in.seekg(0);
    if(!in.read(reinterpret_cast<char*>(v.data()),static_cast<std::streamsize>(v.size())))throw std::runtime_error("read failed");
    Spu spu;
    const auto elf=load_spu_elf(v,spu.local,SpuElfNoteProfile::legacy_fixed32);
    if(!elf||elf.entry!=0xf0)throw std::runtime_error("pinned entry/load changed");
    for(unsigned i=0;i<Spu::local_size;++i){
        std::uint8_t expect=0;
        if(i>=0x80&&i<0x48b0)expect=v[0x100+i-0x80];
        if(i>=0x4900&&i<0x4aa0)expect=v[0x4980+i-0x4900];
        if(spu.local.read(i,1)!=expect)throw std::runtime_error("loader exact-LS mismatch");
    }
    Memory ram(64);
    MfcChannels channels(ram,spu,InboundMailboxProfile{4},OutboundMailboxProfile{1},InterruptMailboxProfile{1});
    if(channels.inbound_count()!=0||channels.outbound_count()!=0||channels.interrupt_outbound_count()!=0||
       channels.host_class2_mailbox_state()!=Class2MailboxState{})
        throw std::runtime_error("mailbox queue initialization changed");
    spu.pc=elf.entry;
    const auto first=channels.run(275);
    constexpr Spu::Quad input{0x0003f470u,0x0003a860u,0x0003f470u,0x0003f470u};
    if(first.reason!=Stop::budget||first.retired!=275||spu.pc!=0x41c4||spu.local.read(spu.pc,4)!=0x00600000||
       spu.gpr[2]!=input||channels.inbound_count()!=0||channels.outbound_count()!=1||channels.interrupt_outbound_count()!=0||
       channels.counters().gets||channels.counters().puts)
        throw std::runtime_error("pinned natural prefix changed");
    const auto oracle=spu.gpr;const auto flags=spu.floating_status();
    std::vector<std::uint8_t> memory(Spu::local_size);
    for(unsigned k=0;k<memory.size();++k)memory[k]=static_cast<std::uint8_t>(spu.local.read(k,1));
    auto unchanged=[&](){
        if(spu.gpr!=oracle||spu.floating_status()!=flags)
            throw std::runtime_error("interrupt mailbox changed registers");
        for(unsigned k=0;k<memory.size();++k)if(spu.local.read(k,1)!=memory[k])
            throw std::runtime_error("interrupt mailbox changed memory");
        for(unsigned i=0;i<ram.size();i+=4)if(ram.read(i,4))throw std::runtime_error("unexpected host RAM mutation");
    };
    const auto waiting=channels.run(100);
    if(waiting.reason!=Stop::channel_wait||waiting.retired||waiting.pc!=0x41c4||waiting.detail!=28)
        throw std::runtime_error("DSYNC precondition changed");
    unchanged();
    if(channels.host_read_outbound()!=input[0]||channels.outbound_count()!=0||channels.inbound_count()!=0)
        throw std::runtime_error("ordinary host drain changed");
    const auto resumed=channels.run(1);
    if(resumed.reason!=Stop::budget||resumed.retired!=1||spu.pc!=0x41c8||
       spu.local.read(spu.pc,4)!=0x21a00f03)
        throw std::runtime_error("DSYNC resume changed");
    unchanged();
    constexpr Spu::Quad request{0x01000000u,0x01000000u,0x01000000u,0x01000000u};
    if(spu.gpr[3]!=request||channels.host_class2_mailbox_state()!=Class2MailboxState{})
        throw std::runtime_error("pinned natural WRCH30 input changed");
    const auto wr=channels.run(1);
    if(wr.reason!=Stop::budget||wr.retired!=1||wr.pc!=0x41cc||spu.pc!=0x41cc||
       channels.interrupt_outbound_count()!=1||channels.host_class2_mailbox_state()!=(Class2MailboxState{false,true,false,0}))
        throw std::runtime_error("WRCH30 masked M-state oracle mismatch");
    unchanged();
    std::cout<<"entry=0xf0 prefix=276 load=exact WRCH30_pending=1 M_status=1 M_mask=0 request_epochs=0 state=exact local_store=unchanged\n";
    // Explicit privileged host enables mask, raising one bounded eligible
    // request epoch but no simulated packet routing or PPE delivery.
    if(!channels.host_set_class2_mailbox_mask(true)||
       channels.host_class2_mailbox_state()!=(Class2MailboxState{true,true,true,1}))
        throw std::runtime_error("WRCH30 mask/request oracle mismatch");
    unchanged();
    auto wait=channels.run(100);
    if(wait.reason!=Stop::channel_wait||wait.retired||wait.pc!=0x41cc||wait.opcode!=0x01a00e83||
       wait.detail!=29||channels.inbound_count()!=0||channels.interrupt_outbound_count()!=1||
       channels.fault())
        throw std::runtime_error("next natural RDCH wait changed");
    unchanged();
    const auto word=channels.host_read_interrupt_outbound();
    const auto expected=request[0]^(negative?1u:0u);
    if(word!=expected||channels.interrupt_outbound_count()!=0||channels.host_read_interrupt_outbound()||
       channels.host_class2_mailbox_state()!=(Class2MailboxState{true,true,true,1}))
        throw std::runtime_error("WRCH30 privileged drain oracle mismatch");
    unchanged();
    if(!channels.host_write_class2_mailbox_status(true)||
       channels.host_class2_mailbox_state()!=(Class2MailboxState{true,false,false,1}))
        throw std::runtime_error("WRCH30 W1C oracle mismatch");
    unchanged();
    // Source acknowledged and queue drained, but there is no real PPE
    // response. The original guest is still legitimately blocked.
    wait=channels.run(100);
    if(wait.reason!=Stop::channel_wait||wait.retired||wait.pc!=0x41cc||wait.opcode!=0x01a00e83||
       wait.detail!=29||channels.inbound_count()!=0||channels.interrupt_outbound_count()!=0||
       channels.outbound_count()!=0||channels.counters().gets||channels.counters().puts||channels.fault())
        throw std::runtime_error("post-ack RDCH wait changed");
    unchanged();
    std::cout<<"ordinary-drain=0x0003f470 DSYNC retired=1 privileged-drain=0x"<<std::hex<<std::setw(8)<<std::setfill('0')<<*word<<std::dec
             <<" M_mask=1 M_status_after_W1C=0 request_epochs=1 no delivered IRQ\n";
    std::cout<<"stop=channel-wait pc=0x41cc opcode=0x01a00e83 retired=277 channel=29\n";
    std::cout<<"host-writes=0 inbound-count=0 outbound-count=0 interrupt-count=0 no host response, DMA, output, exit\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
