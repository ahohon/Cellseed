// Explicit 64KiB sink ALU observer with exact per-instruction ADDX witness.
#include "cellseed/spu_elf.hpp"
#include "cellseed/spu_printf_event.hpp"
#include <charconv>
#include <bit>
#include <limits>
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <source_location>
#include <vector>
using namespace cellseed;
int main(int argc,char** argv)try{
    if(argc!=4)throw std::runtime_error("expected alu/fpu, pinned ELF and maximum call count");
    unsigned requested=0;const std::string_view limit=argv[3];
    const auto parsed=std::from_chars(limit.data(),limit.data()+limit.size(),requested);
    if(parsed.ec!=std::errc{}||parsed.ptr!=limit.data()+limit.size()||requested<1||requested>1111)
        throw std::runtime_error("call count outside 1..1111");
    const bool alu=std::string_view(argv[1])=="alu";
    if(!alu)throw std::runtime_error("ALU mode required");
    const unsigned size=alu?122932:30260,entry=alu?0xd0:0xf0,pc=alu?0x16d84:0x41c4,
        prefix=alu?184:275,arg=alu?0x3ccb0:0x3f470;
    auto require=[](bool pass,std::source_location loc=std::source_location::current()){if(!pass)throw std::runtime_error("pinned full-state oracle mismatch at line "+std::to_string(loc.line()));};
    std::ifstream in(argv[2],std::ios::binary|std::ios::ate);
    require(in&&in.tellg()==size);
    std::vector<std::uint8_t> v(size);in.seekg(0);
    require(static_cast<bool>(in.read(reinterpret_cast<char*>(v.data()),size)));
    Spu spu(alu?SpuFesdNanProfile::strict:SpuFesdNanProfile::canonicalize_positive_nan);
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
    SpuPrintfEventHost host(spu,channels,{7,9,1},SpuPrintfSinkProfile::extended_64k);
    require(host.attached()&&host.sink_capacity()==65536);
    spu.pc=entry;
    auto run=channels.run(prefix);
    require(run.reason==Stop::budget&&run.retired==prefix&&spu.pc==pc&&channels.host_peek_outbound()==arg);
    unsigned retired=prefix,completed=0,addx=0;
    std::string_view boundary="call-limit";
    std::uint32_t blocked_opcode=0;
    Spu::Quad blocker_input{},blocker_rhs{},blocker_dest{};
    for(unsigned n=0;n<requested;++n){
        const auto previous=host.output().size();
        const std::vector<std::uint8_t> before_output(host.output().begin(),host.output().end());
        const auto ordinary=channels.host_peek_outbound();
        require(ordinary&&*ordinary<=Spu::local_size-256&&spu.gpr[1][0]==*ordinary+256);
        const auto event_arg=*ordinary;
        auto gpr=spu.gpr;const auto flags=spu.floating_status();
        std::vector<std::uint64_t> memory(Spu::local_size/8);
        for(unsigned k=0;k<memory.size();++k)memory[k]=spu.local.read(k*8u,8);
        auto unchanged=[&](){
            require(spu.gpr==gpr&&spu.floating_status()==flags);
            for(unsigned k=0;k<memory.size();++k)require(spu.local.read(k*8u,8)==memory[k]);
            for(unsigned i=0;i<ram.size();i+=4)require(ram.read(i,4)==0);
            require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault());
        };
        run=channels.run(100);
        require(run.reason==Stop::channel_wait&&run.retired==0&&run.pc==pc&&run.detail==28);
        unchanged();
        const auto capture=host.capture_arguments();
        if(capture!=SpuPrintfEventStatus::captured){
            require(capture==SpuPrintfEventStatus::no_capacity&&channels.host_peek_outbound()==event_arg&&channels.outbound_count()==1&&
                channels.inbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event()&&
                host.output().size()==previous&&std::equal(before_output.begin(),before_output.end(),host.output().begin())&&
                channels.host_class2_mailbox_state()==Class2MailboxState{true,false,false,n});
            unchanged();
            const auto repeated=channels.run(1);
            require(repeated.reason==Stop::channel_wait&&repeated.retired==0&&repeated.pc==pc&&repeated.detail==28);
            require(host.capture_arguments()==SpuPrintfEventStatus::no_capacity&&channels.host_peek_outbound()==event_arg&&channels.outbound_count()==1&&
                channels.inbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event()&&
                host.output().size()==previous&&std::equal(before_output.begin(),before_output.end(),host.output().begin())&&
                channels.host_class2_mailbox_state()==Class2MailboxState{true,false,false,n});
            unchanged();boundary="sink-capacity";break;
        }
        require(host.output().size()==previous&&!host.pending_event()&&channels.inbound_count()==0);
        unchanged();
        run=channels.run(2);
        require(run.reason==Stop::budget&&run.retired==2&&spu.pc==pc+8&&channels.host_peek_interrupt_outbound()==0x01000000);
        if(n==0)require(channels.host_set_class2_mailbox_mask(true));
        unchanged();
        run=channels.run(100);
        require(run.reason==Stop::channel_wait&&!run.retired&&run.pc==pc+8&&run.detail==29);
        unchanged();
        require(host.accept_event()==SpuPrintfEventStatus::accepted&&host.pending_event()==OwnedSpuPrintfEvent{0xFFFFFFFF53505501ULL,7,0x100000000ULL,event_arg,9}&&
            host.output().size()==previous&&channels.inbound_count()==1&&channels.host_class2_mailbox_state()==Class2MailboxState{true,false,false,n+1});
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
        require(host.output().size()>previous);
        const auto delta=host.output().subspan(previous);
        // Every actual test call emits one complete newline-terminated record.
        // Length is computed from its actual output, not expected text.
        require(delta.back()=='\n'&&std::count(delta.begin(),delta.end(),'\n')==1);
        const auto count=static_cast<std::uint32_t>(delta.size());gpr[3]={count,0,0,0};
        require(run.reason==Stop::budget&&run.retired==1&&spu.pc==pc+20&&channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0);
        unchanged();
        require(std::equal(before_output.begin(),before_output.end(),host.output().begin()));
        retired+=5;++completed;
        // Do not service any call beyond the caller's explicit bound.
        if(completed==requested)break;
        // Observe actual ADDX and verify the source/destination snapshot,
        // wordwise modulo arithmetic and every unrelated architectural bit.
        for(unsigned budget=0;;++budget){
            require(budget<100000);
            const auto code=static_cast<std::uint32_t>(spu.local.read(spu.pc,4));
            if((code>>21)!=0x340){
                run=channels.run(1);retired+=static_cast<unsigned>(run.retired);
            }else{
                const auto ra=(code>>7)&127u, rb=(code>>14)&127u, rt=code&127u;
                const auto before_regs=spu.gpr;
                const auto before_flags=spu.floating_status();
                const auto before_pc=spu.pc;
                const auto m=channels.host_class2_mailbox_state();
                std::vector<std::uint64_t> before_memory(Spu::local_size/8);
                for(unsigned pos=0;pos<before_memory.size();++pos)before_memory[pos]=spu.local.read(pos*8u,8);
                auto expected=before_regs;
                bool accept=true;
                for(unsigned lane=0;lane<4;++lane){
                    const auto carry=before_regs[rt][lane];
                    if(carry>1)accept=false;
                    const auto wide=std::uint64_t{before_regs[ra][lane]}+before_regs[rb][lane]+(carry&1u);
                    expected[rt][lane]=static_cast<std::uint32_t>(wide%0x100000000ull);
                }
                run=channels.run(1);retired+=static_cast<unsigned>(run.retired);
                if(accept){
                    require(run.reason==Stop::budget&&run.retired==1&&spu.pc==before_pc+4&&spu.gpr==expected);
                    ++addx;
                }else require(run.reason==Stop::unsupported&&!run.retired&&spu.pc==before_pc&&spu.gpr==before_regs);
                require(spu.floating_status()==before_flags&&channels.host_class2_mailbox_state()==m&&
                    channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event());
                for(unsigned pos=0;pos<before_memory.size();++pos)require(spu.local.read(pos*8u,8)==before_memory[pos]);
                for(unsigned pos=0;pos<ram.size();pos+=4)require(ram.read(pos,4)==0);
                require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault());
            }
            if(run.reason!=Stop::budget)break;
        }
        if(run.reason!=Stop::channel_wait||run.pc!=pc||run.detail!=28){
            require(run.reason==Stop::unsupported||run.reason==Stop::model_limit);
            require(channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event());
            boundary=run.reason==Stop::unsupported?"unsupported-instruction":"model-limit";
            blocked_opcode=run.opcode;
            // The unsupported ADDX is a genuine guest instruction stop, not an
            // event rejection. Retry without repair and require full atomicity.
            blocker_input=spu.gpr[(blocked_opcode>>7)&127];
            blocker_rhs=spu.gpr[(blocked_opcode>>14)&127];
            blocker_dest=spu.gpr[blocked_opcode&127];
            const auto blocked_pc=spu.pc;
            const auto blocked_reason=run.reason;
            const auto m=channels.host_class2_mailbox_state();
            gpr=spu.gpr;const auto blocked_flags=spu.floating_status();
            for(unsigned k=0;k<memory.size();++k)memory[k]=spu.local.read(k*8u,8);
            const auto blocked_output=std::vector<std::uint8_t>(host.output().begin(),host.output().end());
            const auto retry=channels.run(1);
            require(retry.reason==blocked_reason&&retry.opcode==blocked_opcode&&retry.pc==blocked_pc&&!retry.retired&&
                spu.pc==blocked_pc&&spu.gpr==gpr&&spu.floating_status()==blocked_flags);
            for(unsigned k=0;k<memory.size();++k)require(spu.local.read(k*8u,8)==memory[k]);
            for(unsigned i=0;i<ram.size();i+=4)require(ram.read(i,4)==0);
            require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault()&&
                channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&
                channels.host_class2_mailbox_state()==m&&!host.pending_event()&&
                host.output().size()==blocked_output.size()&&std::equal(blocked_output.begin(),blocked_output.end(),host.output().begin()));
            break;
        }
    }
    std::cout<<"completed="<<completed<<" retired="<<retired<<" bytes="<<host.output().size()
             <<" addx="<<addx<<" pc=0x"<<std::hex<<spu.pc<<" boundary="<<boundary<<" blocked_opcode=0x"<<blocked_opcode<<" blocker_input=";
    auto print_quad=[&](const Spu::Quad& value){
        for(unsigned i=0;i<4;++i){if(i)std::cout<<",";std::cout<<std::setw(8)<<std::setfill('0')<<value[i];}
    };
    print_quad(blocker_input);std::cout<<" blocker_rhs=";print_quad(blocker_rhs);
    std::cout<<" blocker_dest=";print_quad(blocker_dest);
    std::cout<<" output_hex=";
    for(auto byte:host.output())std::cout<<std::setw(2)<<std::setfill('0')<<unsigned(byte);
    std::cout<<"\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
