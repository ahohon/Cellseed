// Explicit single-call observer, never an automatic guest service.
#include "cellseed/spu_elf.hpp"
#include "cellseed/spu_printf_event.hpp"
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <source_location>
#include <vector>
using namespace cellseed;
int main(int argc,char** argv)try{
    if(argc!=3)throw std::runtime_error("expected alu/fpu and pinned ELF");
    const bool alu=std::string_view(argv[1])=="alu";
    if(!alu&&std::string_view(argv[1])!="fpu")throw std::runtime_error("bad mode");
    const unsigned size=alu?122932:30260,entry=alu?0xd0:0xf0,pc=alu?0x16d84:0x41c4,
        prefix=alu?184:275,arg=alu?0x3ccb0:0x3f470;
    auto require=[](bool pass,std::source_location loc=std::source_location::current()){if(!pass)throw std::runtime_error("pinned full-state oracle mismatch at line "+std::to_string(loc.line()));};
    std::ifstream in(argv[2],std::ios::binary|std::ios::ate);
    require(in&&in.tellg()==size);
    std::vector<std::uint8_t> v(size);in.seekg(0);
    require(static_cast<bool>(in.read(reinterpret_cast<char*>(v.data()),size)));
    Spu spu;
    const auto elf=load_spu_elf(v,spu.local,SpuElfNoteProfile::legacy_fixed32);
    require(elf&&elf.entry==entry);
    const unsigned text_end=alu?0x184e0:0x48b0,data_start=alu?0x18500:0x4900,data_end=alu?0x18580:0x4aa0;
    for(unsigned i=0;i<Spu::local_size;++i){
        std::uint8_t expect=0;
        if(i>=0x80&&i<text_end)expect=v[0x100+i-0x80];
        if(i>=data_start&&i<data_end)expect=v[data_start+0x80+i-data_start];
        require(spu.local.read(i,1)==expect);
    }
    Memory ram(64);
    MfcChannels channels(ram,spu,InboundMailboxProfile{4},OutboundMailboxProfile{1},InterruptMailboxProfile{1});
    SpuPrintfEventHost host(spu,channels,{7,9,1});
    require(host.attached());
    spu.pc=entry;
    auto run=channels.run(prefix);
    require(run.reason==Stop::budget&&run.retired==prefix&&spu.pc==pc&&channels.host_peek_outbound()==arg);
    auto gpr=spu.gpr;const auto flags=spu.floating_status();
    std::vector<std::uint8_t> memory(Spu::local_size);
    for(unsigned k=0;k<memory.size();++k)memory[k]=static_cast<std::uint8_t>(spu.local.read(k,1));
    auto unchanged=[&](){
        require(spu.gpr==gpr&&spu.floating_status()==flags);
        for(unsigned k=0;k<memory.size();++k)require(spu.local.read(k,1)==memory[k]);
        for(unsigned i=0;i<ram.size();i+=4)require(ram.read(i,4)==0);
        require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault());
    };
    run=channels.run(100);
    require(run.reason==Stop::channel_wait&&run.retired==0&&run.pc==pc&&run.detail==28);
    unchanged();
    require(host.capture_arguments()==SpuPrintfEventStatus::captured&&host.output().empty()&&!host.pending_event()&&channels.inbound_count()==0);
    unchanged();
    run=channels.run(2);
    require(run.reason==Stop::budget&&run.retired==2&&spu.pc==pc+8&&channels.host_peek_interrupt_outbound()==0x01000000);
    require(channels.host_set_class2_mailbox_mask(true));
    unchanged();
    run=channels.run(100);
    require(run.reason==Stop::channel_wait&&!run.retired&&run.pc==pc+8&&run.detail==29);
    unchanged();
    require(host.accept_event()==SpuPrintfEventStatus::accepted&&host.pending_event()==OwnedSpuPrintfEvent{0xFFFFFFFF53505501ULL,7,0x100000000ULL,arg,9}&&
        host.output().empty()&&channels.inbound_count()==1&&channels.host_class2_mailbox_state()==Class2MailboxState{true,false,false,1});
    unchanged();
    run=channels.run(2);
    gpr[3]={0,0,0,0};
    require(run.reason==Stop::budget&&run.retired==2&&spu.pc==pc+16&&channels.inbound_count()==0);
    unchanged();
    run=channels.run(100);
    require(run.reason==Stop::channel_wait&&!run.retired&&run.pc==pc+16&&run.detail==29);
    require(host.dispatch_event()==SpuPrintfEventStatus::dispatched&&!host.pending_event()&&channels.inbound_count()==1);
    unchanged();
    run=channels.run(1);
    const auto count=static_cast<std::uint32_t>(host.output().size());gpr[3]={count,0,0,0};
    require(run.reason==Stop::budget&&run.retired==1&&spu.pc==pc+20&&channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0);
    unchanged();
    std::cout<<"retired="<<prefix+5<<" return="<<count<<" pc=0x"<<std::hex<<spu.pc<<" output_hex=";
    for(auto byte:host.output())std::cout<<std::setw(2)<<std::setfill('0')<<unsigned(byte);
    std::cout<<"\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
