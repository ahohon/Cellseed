// Explicit ALU observer with exact SFX witness. Default binary remains 1MiB.
// The separate 069 diagnostic includes this implementation with a fixed 2MiB profile.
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
namespace {
#if defined(CELLSEED_SPU_OBSERVER_073_4M)
constexpr auto sink_profile=SpuPrintfSinkProfile::drainable_256k_4m;
constexpr unsigned cumulative_cap=4194304,call_cap=72000;
#elif defined(CELLSEED_SPU_OBSERVER_069_2M)
constexpr auto sink_profile=SpuPrintfSinkProfile::drainable_256k_2m;
constexpr unsigned cumulative_cap=2097152,call_cap=36000;
#else
constexpr auto sink_profile=SpuPrintfSinkProfile::drainable_256k_1m;
constexpr unsigned cumulative_cap=1048576,call_cap=18000;
#endif
}
int main(int argc,char** argv)try{
    if(argc!=4)throw std::runtime_error("expected alu/fpu, pinned ELF and maximum call count");
    unsigned requested=0;const std::string_view limit=argv[3];
    const auto parsed=std::from_chars(limit.data(),limit.data()+limit.size(),requested);
    if(parsed.ec!=std::errc{}||parsed.ptr!=limit.data()+limit.size()||requested<1||requested>call_cap)
        throw std::runtime_error("call count outside 1.."+std::to_string(call_cap));
    const bool alu=std::string_view(argv[1])=="alu";
    if(!alu)throw std::runtime_error("ALU mode required");
    const unsigned size=alu?122932:30260,entry=alu?0xd0:0xf0,pc=alu?0x16d84:0x41c4,
        prefix=alu?184:275,arg=alu?0x3ccb0:0x3f470;
    auto require=[](bool pass,std::source_location loc=std::source_location::current()){if(!pass)throw std::runtime_error("pinned full-state oracle mismatch at line "+std::to_string(loc.line()));};
    std::ifstream in(argv[2],std::ios::binary|std::ios::ate);
    require(in&&in.tellg()==size);
    std::vector<std::uint8_t> v(size);in.seekg(0);
    require(static_cast<bool>(in.read(reinterpret_cast<char*>(v.data()),size)));
    Spu spu=alu?Spu(SpuAddxCarryProfile::low_bit_only_experimental,SpuSfxCarryProfile::low_bit_only_experimental):Spu(SpuFesdNanProfile::canonicalize_all_nan);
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
    SpuPrintfEventHost host(spu,channels,{7,9,1},sink_profile);
    require(host.attached()&&host.sink_capacity()==262144&&host.cumulative_capacity()==cumulative_cap);
    spu.pc=entry;
    auto run=channels.run(prefix);
    require(run.reason==Stop::budget&&run.retired==prefix&&spu.pc==pc&&channels.host_peek_outbound()==arg);
    const auto ls_word=[&](unsigned pos){
        std::uint32_t value=0;require(spu.local.fetch32(pos,value));return value;
    };
    unsigned retired=prefix,completed=0,special=0,signaling=0,negative_quiet=0,negative_canonical=0,negative_signaling=0,addx=0,reserved_addx=0,sfh=0,sfx=0,reserved_sfx=0,drained=0,chunk_count=0;
#if defined(CELLSEED_SPU_OBSERVER_070_MPYS)
    unsigned mpys=0;
#endif
#if defined(CELLSEED_SPU_OBSERVER_071_MPYHH)
    unsigned mpyhh=0;
#endif
#if defined(CELLSEED_SPU_OBSERVER_072_MPYHHA)
    unsigned mpyhha=0;
#endif
#if defined(CELLSEED_SPU_OBSERVER_074_MPYHHU)
    unsigned mpyhhu=0;
#endif
#if defined(CELLSEED_SPU_OBSERVER_075_MPYHHAU)
    unsigned mpyhhau=0;
#endif
#if defined(CELLSEED_SPU_OBSERVER_076_AHI)
    unsigned ahi=0;
    std::string refused_format_hex;
#endif
#if defined(CELLSEED_SPU_OBSERVER_078_SFHI)
    unsigned sfhi=0;
#endif
#if defined(CELLSEED_SPU_OBSERVER_079_ORX)
    unsigned orx=0;
#endif
#if defined(CELLSEED_SPU_OBSERVER_080_NAND)
    unsigned nand=0;
#endif
#if defined(CELLSEED_SPU_OBSERVER_081_EQV)
    unsigned eqv=0;
#endif
#if defined(CELLSEED_SPU_OBSERVER_082_ANDHI)
    unsigned andhi=0;
#endif
#if defined(CELLSEED_SPU_OBSERVER_083_ORHI)
    unsigned orhi=0;
#endif
#if defined(CELLSEED_SPU_OBSERVER_084_XORHI)
    unsigned xorhi=0;
#endif
#if defined(CELLSEED_SPU_OBSERVER_085_CGX)
    unsigned cgx=0;
#endif
#if defined(CELLSEED_SPU_OBSERVER_077_BARE_DECIMAL)
    unsigned bare_decimal=0,bare_negative=0,bare_positive=0,bare_zero=0;
#endif
    std::vector<std::uint8_t> chunk(262144,0xcc);
    std::string_view boundary="call-limit";
    std::uint32_t blocked_opcode=0;
    Spu::Quad blocker_input{},blocker_rhs{},blocker_dest{};
    for(unsigned n=0;n<requested;++n){
        const auto previous=host.output().size();
        const auto previous_produced=host.produced_bytes();
        require(previous_produced==drained+previous);
        const std::vector<std::uint8_t> before_output(host.output().begin(),host.output().end());
        const auto ordinary=channels.host_peek_outbound();
        require(ordinary&&*ordinary<=Spu::local_size-256&&spu.gpr[1][0]==*ordinary+256);
        const auto event_arg=*ordinary;
        auto gpr=spu.gpr;const auto flags=spu.floating_status();
        Memory memory=spu.local;
        auto unchanged=[&](){
            require(spu.gpr==gpr&&spu.floating_status()==flags);
            require(spu.local.flat_bytes_equal(memory));
            for(unsigned i=0;i<ram.size();i+=4)require(ram.read(i,4)==0);
            require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault());
        };
        run=channels.run(100);
        require(run.reason==Stop::channel_wait&&run.retired==0&&run.pc==pc&&run.detail==28);
        unchanged();
#if defined(CELLSEED_SPU_OBSERVER_076_HISTORICAL_FORMAT)
        // Explicit historical observer boundary before asking the upgraded
        // host formatter to capture the first previously refused AHI record.
        if(completed==50715&&ahi==1){
            constexpr std::string_view expected="ahi     ([%02d],%d) -> %08x %08x %08x %08x\n";
            const auto fmt=ls_word(event_arg);require(fmt<=Spu::local_size-256);
            constexpr std::string_view digits="0123456789abcdef";
            for(unsigned j=0;j<=expected.size();++j){
                const auto ch=spu.local.read(fmt+j,1);
                require(ch==(j<expected.size()?static_cast<unsigned char>(expected[j]):0u));
                if(ch){refused_format_hex+=digits[ch/16];refused_format_hex+=digits[ch%16];}
            }
            const auto repeated=channels.run(1);
            require(repeated.reason==Stop::channel_wait&&!repeated.retired&&repeated.pc==pc&&repeated.detail==28);
            unchanged();require(host.produced_bytes()==previous_produced&&host.output().size()==previous&&
                std::equal(before_output.begin(),before_output.end(),host.output().begin())&&channels.host_peek_outbound()==event_arg&&
                channels.outbound_count()==1&&channels.inbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event()&&
                channels.host_class2_mailbox_state()==Class2MailboxState{true,false,false,n});
            boundary="historical-format-bound";break;
        }
#endif
#if defined(CELLSEED_SPU_OBSERVER_077_BARE_DECIMAL)
        const auto fmt=ls_word(event_arg);
        std::string guest_format;
        if(fmt<=Spu::local_size-256){
            for(unsigned j=0;j<256;++j){const auto ch=spu.local.read(fmt+j,1);if(!ch)break;guest_format+=static_cast<char>(ch);}
        }
        const bool bare_ahi_ai=guest_format=="ahi     ([%02d],%d) -> %08x %08x %08x %08x\n"||guest_format=="ai      ([%02d],%d) -> %08x %08x %08x %08x\n"
#if defined(CELLSEED_SPU_OBSERVER_078_SFHI)
            ||guest_format=="sfhi    ([%02d],%d) -> %08x %08x %08x %08x\n"||guest_format=="sfi     ([%02d],%d) -> %08x %08x %08x %08x\n"
#endif
        ;
        const auto raw_bare=bare_ahi_ai?ls_word(event_arg+32):0u;
#endif
        const auto capture=host.capture_arguments();
        if(capture!=SpuPrintfEventStatus::captured){
            bool expected_refusal=capture==SpuPrintfEventStatus::no_capacity||capture==SpuPrintfEventStatus::no_cumulative_capacity;
#if defined(CELLSEED_SPU_OBSERVER_076_AHI) && !defined(CELLSEED_SPU_OBSERVER_077_BARE_DECIMAL)
            if(capture==SpuPrintfEventStatus::unsupported_format){
                // Bound read of the actual refused format; do not call host formatter or repair guest state.
                constexpr std::string_view expected="ahi     ([%02d],%d) -> %08x %08x %08x %08x\n";
                const auto fmt=ls_word(event_arg);
                require(fmt<=Spu::local_size-256);
                constexpr std::string_view digits="0123456789abcdef";
                for(unsigned j=0;j<=expected.size();++j){
                    const auto ch=spu.local.read(fmt+j,1);
                    require(ch==(j<expected.size()?static_cast<unsigned char>(expected[j]):0u));
                    if(ch){refused_format_hex+=digits[ch/16];refused_format_hex+=digits[ch%16];}
                }
                expected_refusal=true;
            }
#endif
            require(expected_refusal&&channels.host_peek_outbound()==event_arg&&channels.outbound_count()==1&&
                channels.inbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event()&&
                host.output().size()==previous&&std::equal(before_output.begin(),before_output.end(),host.output().begin())&&
                channels.host_class2_mailbox_state()==Class2MailboxState{true,false,false,n});
            unchanged();
            const auto repeated=channels.run(1);
            require(repeated.reason==Stop::channel_wait&&repeated.retired==0&&repeated.pc==pc&&repeated.detail==28);
            require(host.capture_arguments()==capture&&channels.host_peek_outbound()==event_arg&&channels.outbound_count()==1&&
                channels.inbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event()&&
                host.output().size()==previous&&std::equal(before_output.begin(),before_output.end(),host.output().begin())&&
                channels.host_class2_mailbox_state()==Class2MailboxState{true,false,false,n});
            unchanged();require(host.produced_bytes()==previous_produced);boundary=capture==SpuPrintfEventStatus::no_cumulative_capacity?"cumulative-capacity":capture==SpuPrintfEventStatus::unsupported_format?"unsupported-format":"sink-capacity";break;
        }
        require(host.output().size()==previous&&host.produced_bytes()==previous_produced&&!host.pending_event()&&channels.inbound_count()==0);
        unchanged();
        run=channels.run(2);
        require(run.reason==Stop::budget&&run.retired==2&&spu.pc==pc+8&&channels.host_peek_interrupt_outbound()==0x01000000);
        if(n==0)require(channels.host_set_class2_mailbox_mask(true));
        unchanged();
        run=channels.run(100);
        require(run.reason==Stop::channel_wait&&!run.retired&&run.pc==pc+8&&run.detail==29);
        unchanged();
        require(host.accept_event()==SpuPrintfEventStatus::accepted&&host.pending_event()==OwnedSpuPrintfEvent{0xFFFFFFFF53505501ULL,7,0x100000000ULL,event_arg,9}&&
            host.output().size()==previous&&host.produced_bytes()==previous_produced&&channels.inbound_count()==1&&channels.host_class2_mailbox_state()==Class2MailboxState{true,false,false,n+1});
        unchanged();
        run=channels.run(2);
        gpr[3]={0,0,0,0};
        require(run.reason==Stop::budget&&run.retired==2&&spu.pc==pc+16&&channels.inbound_count()==0);
        unchanged();
        run=channels.run(100);
        require(run.reason==Stop::channel_wait&&!run.retired&&run.pc==pc+16&&run.detail==29&&host.produced_bytes()==previous_produced);
        require(host.dispatch_event()==SpuPrintfEventStatus::dispatched&&!host.pending_event()&&channels.inbound_count()==1);
        unchanged();
        run=channels.run(1);
        require(host.output().size()>previous);
        const auto delta=host.output().subspan(previous);
        // Every actual test call emits one complete newline-terminated record.
        // Length is computed from its actual output, not expected text.
        require(delta.back()=='\n'&&std::count(delta.begin(),delta.end(),'\n')==1);
#if defined(CELLSEED_SPU_OBSERVER_077_BARE_DECIMAL)
        if(bare_ahi_ai){
            const auto signed_value=raw_bare>=0x80000000u?static_cast<std::int64_t>(raw_bare)-4294967296ll:static_cast<std::int64_t>(raw_bare);
            const auto decimal=std::to_string(signed_value);
            const std::string_view row(reinterpret_cast<const char*>(delta.data()),delta.size());
            const auto start=row.find("],"),end=row.find(") -> ");
            require(start!=std::string_view::npos&&end!=std::string_view::npos&&end>=start+2&&row.substr(start+2,end-start-2)==decimal);
            ++bare_decimal;if(signed_value<0)++bare_negative;else if(signed_value>0)++bare_positive;else ++bare_zero;
        }
#endif
        const auto count=static_cast<std::uint32_t>(delta.size());gpr[3]={count,0,0,0};
        require(run.reason==Stop::budget&&run.retired==1&&spu.pc==pc+20&&channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0);
        unchanged();
        require(std::equal(before_output.begin(),before_output.end(),host.output().begin()));
        require(host.produced_bytes()==previous_produced+count);
        retired+=5;++completed;
        // Trusted observer explicitly consumes committed output only after
        // actual second RDCH. No runtime auto-drain and no expected data.
        if(host.output().size()>=131072){
            const auto committed=std::vector<std::uint8_t>(host.output().begin(),host.output().end());
            const auto m=channels.host_class2_mailbox_state();
            const auto result=host.drain_committed(chunk);
            require(result.status==SpuPrintfDrainStatus::drained&&result.count==committed.size()&&
                host.output().empty()&&host.produced_bytes()==previous_produced+count&&
                std::equal(committed.begin(),committed.end(),chunk.begin())&&
                channels.host_class2_mailbox_state()==m&&channels.inbound_count()==0&&
                channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event());
            require(std::all_of(chunk.begin()+result.count,chunk.end(),[](auto b){return b==0xcc;}));
            unchanged();
            drained+=result.count;
            ++chunk_count;
            std::cout<<std::dec<<"chunk="<<chunk_count<<" bytes="<<result.count<<" output_hex="<<std::hex;
            for(unsigned i=0;i<result.count;++i)std::cout<<std::setw(2)<<std::setfill('0')<<unsigned(chunk[i]);
            std::cout<<"\n";
            std::fill(chunk.begin(),chunk.end(),0xcc);
        }
        // Do not service any call beyond the caller's explicit bound.
        if(completed==requested)break;
        // Observe actual positive-payload FESD instructions under the
        // selected policy, checking precise architectural state delta
        // against the pre-instruction input. All other execution remains
        // the normal interpreter path and stops naturally.
        for(unsigned budget=0;;++budget){
            require(budget<100000);
            const auto code=ls_word(spu.pc);
            const auto ra=(code>>7)&127u,rt=code&127u;
            const auto input=spu.gpr[ra];
            bool special_case=(code>>21)==0x3b8&&((code>>14)&127u)==0;
            const auto noncanonical=[](std::uint32_t raw){return (raw>0x7f800000u&&raw<=0x7fffffffu&&raw!=0x7fc00000u)||raw>0xff800000u;};
            special_case=!alu&&special_case&&(noncanonical(input[0])||noncanonical(input[2]));
            if(alu&&(code>>21)==0x340){
                const auto rb=(code>>14)&127u;
                const auto before_regs=spu.gpr;
                const auto before_flags=spu.floating_status();
                const auto before_pc=spu.pc;
                const auto m=channels.host_class2_mailbox_state();
                Memory before_memory=spu.local;
                auto expected=before_regs;
                bool has_reserved=false;
                for(unsigned lane=0;lane<4;++lane){
                    const auto carry=before_regs[rt][lane];
                    if(carry>1)has_reserved=true;
                    const auto wide=std::uint64_t{before_regs[ra][lane]}+before_regs[rb][lane]+(carry&1u);
                    expected[rt][lane]=static_cast<std::uint32_t>(wide%0x100000000ull);
                }
                run=channels.run(1);retired+=static_cast<unsigned>(run.retired);
                require(run.reason==Stop::budget&&run.retired==1&&spu.pc==before_pc+4&&spu.gpr==expected);
                ++addx;if(has_reserved)++reserved_addx;
                require(spu.floating_status()==before_flags&&channels.host_class2_mailbox_state()==m&&
                    channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event());
                require(spu.local.flat_bytes_equal(before_memory));
                for(unsigned pos=0;pos<ram.size();pos+=4)require(ram.read(pos,4)==0);
                require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault());
            }else if(alu&&(code>>21)==0x048){
                const auto rb=(code>>14)&127u;
                const auto before_regs=spu.gpr;
                const auto before_flags=spu.floating_status();
                const auto before_pc=spu.pc;
                const auto m=channels.host_class2_mailbox_state();
                Memory before_memory=spu.local;
                auto expected=before_regs;
                for(unsigned lane=0;lane<4;++lane){
                    std::uint32_t word=0;
                    for(unsigned half=0;half<2;++half){
                        const auto a=(before_regs[ra][lane]>>(half*16))&0xffffu;
                        const auto b=(before_regs[rb][lane]>>(half*16))&0xffffu;
                        const auto diff=(std::int64_t{b}-std::int64_t{a}+65536)%65536;
                        word|=static_cast<std::uint32_t>(diff)<<(half*16);
                    }
                    expected[rt][lane]=word;
                }
                run=channels.run(1);retired+=static_cast<unsigned>(run.retired);
                require(run.reason==Stop::budget&&run.retired==1&&spu.pc==before_pc+4&&spu.gpr==expected);
                ++sfh;
                require(spu.floating_status()==before_flags&&channels.host_class2_mailbox_state()==m&&
                    channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event());
                require(spu.local.flat_bytes_equal(before_memory));
                for(unsigned pos=0;pos<ram.size();pos+=4)require(ram.read(pos,4)==0);
                require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault());
            }else if(alu&&(code>>21)==0x341){
                const auto rb=(code>>14)&127u;
                const auto before_regs=spu.gpr;
                const auto before_flags=spu.floating_status();
                const auto before_pc=spu.pc;
                const auto m=channels.host_class2_mailbox_state();
                Memory before_memory=spu.local;
                auto expected=before_regs;
                bool reserved=false;
                for(unsigned lane=0;lane<4;++lane){
                    const auto carry=before_regs[rt][lane];
                    if(carry>1)reserved=true;
                    const auto wide=std::int64_t{before_regs[rb][lane]}-std::int64_t{before_regs[ra][lane]}-1+std::int64_t{carry&1u};
                    const auto normalized=(wide+0x100000000ll)%0x100000000ll;
                    expected[rt][lane]=static_cast<std::uint32_t>(normalized);
                }
                run=channels.run(1);retired+=static_cast<unsigned>(run.retired);
                require(run.reason==Stop::budget&&run.retired==1&&spu.pc==before_pc+4&&spu.gpr==expected);
                ++sfx;if(reserved)++reserved_sfx;
                require(spu.floating_status()==before_flags&&channels.host_class2_mailbox_state()==m&&
                    channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event());
                require(spu.local.flat_bytes_equal(before_memory));
                for(unsigned pos=0;pos<ram.size();pos+=4)require(ram.read(pos,4)==0);
                require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault());
#if defined(CELLSEED_SPU_OBSERVER_070_MPYS)
            }else if(alu&&(code>>21)==0x3c7){
                const auto rb=(code>>14)&127u;
                const auto before_regs=spu.gpr;
                const auto before_flags=spu.floating_status();
                const auto before_pc=spu.pc;
                const auto m=channels.host_class2_mailbox_state();
                Memory before_memory=spu.local;
                auto expected=before_regs;
                // Independent signed 64-bit multiplication and mathematical
                // floor division; production uses unsigned product bits.
                const auto as_signed=[](std::uint32_t raw){
                    const auto low=static_cast<std::int64_t>(raw%65536u);
                    return low>=32768?low-65536:low;
                };
                for(unsigned lane=0;lane<4;++lane){
                    const auto product=as_signed(before_regs[ra][lane])*as_signed(before_regs[rb][lane]);
                    const auto high=product/65536-(product%65536<0?1:0);
                    expected[rt][lane]=static_cast<std::uint32_t>(high);
                }
                run=channels.run(1);retired+=static_cast<unsigned>(run.retired);
                require(run.reason==Stop::budget&&run.retired==1&&spu.pc==before_pc+4&&spu.gpr==expected);
                ++mpys;
                require(spu.floating_status()==before_flags&&channels.host_class2_mailbox_state()==m&&
                    channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event());
                require(spu.local.flat_bytes_equal(before_memory));
                for(unsigned pos=0;pos<ram.size();pos+=4)require(ram.read(pos,4)==0);
                require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault());
#endif
#if defined(CELLSEED_SPU_OBSERVER_071_MPYHH)
            }else if(alu&&(code>>21)==0x3c6){
                const auto rb=(code>>14)&127u;
                const auto before_regs=spu.gpr;
                const auto before_flags=spu.floating_status();
                const auto before_pc=spu.pc;
                const auto m=channels.host_class2_mailbox_state();
                Memory before_memory=spu.local;
                auto expected=before_regs;
                // Independent signed 64-bit multiplication after selecting
                // high halfwords via division; not production bit shifts.
                const auto as_high=[](std::uint32_t raw){
                    const auto high=static_cast<std::int64_t>(raw/65536u);
                    return high>=32768?high-65536:high;
                };
                for(unsigned lane=0;lane<4;++lane)
                    expected[rt][lane]=static_cast<std::uint32_t>(
                        as_high(before_regs[ra][lane])*as_high(before_regs[rb][lane]));
                run=channels.run(1);retired+=static_cast<unsigned>(run.retired);
                require(run.reason==Stop::budget&&run.retired==1&&spu.pc==before_pc+4&&spu.gpr==expected);
                ++mpyhh;
                require(spu.floating_status()==before_flags&&channels.host_class2_mailbox_state()==m&&
                    channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event());
                require(spu.local.flat_bytes_equal(before_memory));
                for(unsigned pos=0;pos<ram.size();pos+=4)require(ram.read(pos,4)==0);
                require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault());
#endif
#if defined(CELLSEED_SPU_OBSERVER_072_MPYHHA)
            }else if(alu&&(code>>21)==0x346){
                const auto rb=(code>>14)&127u;
                const auto before_regs=spu.gpr;
                const auto before_flags=spu.floating_status();
                const auto before_pc=spu.pc;
                const auto m=channels.host_class2_mailbox_state();
                Memory before_memory=spu.local;
                auto expected=before_regs;
                // Independent signed 64-bit multiplication and full
                // original destination addition with explicit wrap.
                const auto as_high=[](std::uint32_t raw){
                    const auto high=static_cast<std::int64_t>(raw/65536u);
                    return high>=32768?high-65536:high;
                };
                for(unsigned lane=0;lane<4;++lane){
                    const auto sum=as_high(before_regs[ra][lane])*as_high(before_regs[rb][lane])+
                        std::int64_t{before_regs[rt][lane]};
                    constexpr std::int64_t mod=0x100000000ll;
                    expected[rt][lane]=static_cast<std::uint32_t>((sum%mod+mod)%mod);
                }
                run=channels.run(1);retired+=static_cast<unsigned>(run.retired);
                require(run.reason==Stop::budget&&run.retired==1&&spu.pc==before_pc+4&&spu.gpr==expected);
                ++mpyhha;
                require(spu.floating_status()==before_flags&&channels.host_class2_mailbox_state()==m&&
                    channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event());
                require(spu.local.flat_bytes_equal(before_memory));
                for(unsigned pos=0;pos<ram.size();pos+=4)require(ram.read(pos,4)==0);
                require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault());
#endif
#if defined(CELLSEED_SPU_OBSERVER_074_MPYHHU)
            }else if(alu&&(code>>21)==0x3ce){
                const auto rb=(code>>14)&127u;
                const auto before_regs=spu.gpr;
                const auto before_flags=spu.floating_status();
                const auto before_pc=spu.pc;
                const auto m=channels.host_class2_mailbox_state();
                Memory before_memory=spu.local;
                auto expected=before_regs;
                // Independent unsigned 64-bit multiplication after selecting
                // high halfwords via division; not production bit shifts.
                for(unsigned lane=0;lane<4;++lane)
                    expected[rt][lane]=static_cast<std::uint32_t>(
                        std::uint64_t{before_regs[ra][lane]/65536u}*std::uint64_t{before_regs[rb][lane]/65536u});
                run=channels.run(1);retired+=static_cast<unsigned>(run.retired);
                require(run.reason==Stop::budget&&run.retired==1&&spu.pc==before_pc+4&&spu.gpr==expected);
                ++mpyhhu;
                require(spu.floating_status()==before_flags&&channels.host_class2_mailbox_state()==m&&
                    channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event());
                require(spu.local.flat_bytes_equal(before_memory));
                for(unsigned pos=0;pos<ram.size();pos+=4)require(ram.read(pos,4)==0);
                require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault());
#endif
#if defined(CELLSEED_SPU_OBSERVER_075_MPYHHAU)
            }else if(alu&&(code>>21)==0x34e){
                const auto rb=(code>>14)&127u;
                const auto before_regs=spu.gpr;
                const auto before_flags=spu.floating_status();
                const auto before_pc=spu.pc;
                const auto m=channels.host_class2_mailbox_state();
                Memory before_memory=spu.local;
                auto expected=before_regs;
                // Independent unsigned 64-bit multiplication after selecting
                // high halfwords via division and adding original full RT.
                for(unsigned lane=0;lane<4;++lane)
                    expected[rt][lane]=static_cast<std::uint32_t>(
                        std::uint64_t{before_regs[ra][lane]/65536u}*std::uint64_t{before_regs[rb][lane]/65536u}+before_regs[rt][lane]);
                run=channels.run(1);retired+=static_cast<unsigned>(run.retired);
                require(run.reason==Stop::budget&&run.retired==1&&spu.pc==before_pc+4&&spu.gpr==expected);
                ++mpyhhau;
                require(spu.floating_status()==before_flags&&channels.host_class2_mailbox_state()==m&&
                    channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event());
                require(spu.local.flat_bytes_equal(before_memory));
                for(unsigned pos=0;pos<ram.size();pos+=4)require(ram.read(pos,4)==0);
                require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault());
#endif
#if defined(CELLSEED_SPU_OBSERVER_076_AHI)
            }else if(alu&&(code>>24)==0x1d){
                const auto before_regs=spu.gpr;
                const auto before_flags=spu.floating_status();
                const auto before_pc=spu.pc;
                const auto m=channels.host_class2_mailbox_state();
                Memory before_memory=spu.local;
                auto expected=before_regs;
                // Independent signed, widened modular arithmetic in each halfword.
                const auto raw=static_cast<int>((code/16384u)%1024u);
                const auto imm=raw>=512?raw-1024:raw;
                const auto half=[imm](std::uint32_t x){return static_cast<std::uint32_t>((static_cast<int>(x)+imm+65536)%65536);};
                for(unsigned lane=0;lane<4;++lane){
                    const auto a=before_regs[ra][lane];
                    expected[rt][lane]=half(a/65536u)*65536u+half(a%65536u);
                }
                run=channels.run(1);retired+=static_cast<unsigned>(run.retired);
                require(run.reason==Stop::budget&&run.retired==1&&spu.pc==before_pc+4&&spu.gpr==expected);
                ++ahi;
                require(spu.floating_status()==before_flags&&channels.host_class2_mailbox_state()==m&&
                    channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event());
                require(spu.local.flat_bytes_equal(before_memory));
                for(unsigned pos=0;pos<ram.size();pos+=4)require(ram.read(pos,4)==0);
                require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault());
#endif
#if defined(CELLSEED_SPU_OBSERVER_078_SFHI)
            }else if(alu&&(code>>24)==0x0d){
                const auto before_regs=spu.gpr;
                const auto before_flags=spu.floating_status();
                const auto before_pc=spu.pc;
                const auto m=channels.host_class2_mailbox_state();
                Memory before_memory=spu.local;
                auto expected=before_regs;
                // Independent signed, widened modular immediate-minus-source arithmetic in each halfword.
                const auto raw=static_cast<int>((code/16384u)%1024u);
                const auto imm=raw>=512?raw-1024:raw;
                const auto half=[imm](std::uint32_t x){return static_cast<std::uint32_t>((imm-static_cast<int>(x)+131072)%65536);};
                for(unsigned lane=0;lane<4;++lane){
                    const auto a=before_regs[ra][lane];
                    expected[rt][lane]=half(a/65536u)*65536u+half(a%65536u);
                }
                run=channels.run(1);retired+=static_cast<unsigned>(run.retired);
                require(run.reason==Stop::budget&&run.retired==1&&spu.pc==before_pc+4&&spu.gpr==expected);
                ++sfhi;
                require(spu.floating_status()==before_flags&&channels.host_class2_mailbox_state()==m&&
                    channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event());
                require(spu.local.flat_bytes_equal(before_memory));
                for(unsigned pos=0;pos<ram.size();pos+=4)require(ram.read(pos,4)==0);
                require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault());
#endif
#if defined(CELLSEED_SPU_OBSERVER_079_ORX)
            }else if(alu&&(code>>21)==0x1f0){
                const auto before_regs=spu.gpr;
                const auto before_flags=spu.floating_status();
                const auto before_pc=spu.pc;
                const auto m=channels.host_class2_mailbox_state();
                Memory before_memory=spu.local;
                auto expected=before_regs;
                // Model presence of each bit by arithmetic, independent of production reduction.
                std::uint32_t word=0;
                for(unsigned bit=0;bit<32;++bit){
                    const auto power=std::uint64_t{1}<<bit;
                    bool present=false;
                    for(auto lane:before_regs[ra])if((lane/power)%2!=0)present=true;
                    if(present)word+=static_cast<std::uint32_t>(power);
                }
                expected[rt]={word,0,0,0};
                require(((code>>14)&127u)==0);
                run=channels.run(1);retired+=static_cast<unsigned>(run.retired);
                require(run.reason==Stop::budget&&run.retired==1&&spu.pc==before_pc+4&&spu.gpr==expected);
                ++orx;
                require(spu.floating_status()==before_flags&&channels.host_class2_mailbox_state()==m&&
                    channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event());
                require(spu.local.flat_bytes_equal(before_memory));
                for(unsigned pos=0;pos<ram.size();pos+=4)require(ram.read(pos,4)==0);
                require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault());
#endif
#if defined(CELLSEED_SPU_OBSERVER_080_NAND)
            }else if(alu&&(code>>21)==0x0c9){
                const auto rb=(code>>14)&127u;
                const auto before_regs=spu.gpr;
                const auto before_flags=spu.floating_status();
                const auto before_pc=spu.pc;
                const auto m=channels.host_class2_mailbox_state();
                Memory before_memory=spu.local;
                auto expected=before_regs;
                // Independent arithmetic truth-table oracle, all 128 bits.
                for(unsigned lane=0;lane<4;++lane){
                    std::uint32_t word=0;
                    for(unsigned bit=0;bit<32;++bit){
                        const auto power=std::uint64_t{1}<<bit;
                        const auto a=(before_regs[ra][lane]/power)%2;
                        const auto b=(before_regs[rb][lane]/power)%2;
                        if(a+b!=2)word+=static_cast<std::uint32_t>(power);
                    }
                    expected[rt][lane]=word;
                }
                run=channels.run(1);retired+=static_cast<unsigned>(run.retired);
                require(run.reason==Stop::budget&&run.retired==1&&spu.pc==before_pc+4&&spu.gpr==expected);
                ++nand;
                require(spu.floating_status()==before_flags&&channels.host_class2_mailbox_state()==m&&
                    channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event());
                require(spu.local.flat_bytes_equal(before_memory));
                for(unsigned pos=0;pos<ram.size();pos+=4)require(ram.read(pos,4)==0);
                require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault());
#endif
#if defined(CELLSEED_SPU_OBSERVER_081_EQV)
            }else if(alu&&(code>>21)==0x249){
                const auto rb=(code>>14)&127u;
                const auto before_regs=spu.gpr;
                const auto before_flags=spu.floating_status();
                const auto before_pc=spu.pc;
                const auto m=channels.host_class2_mailbox_state();
                Memory before_memory=spu.local;
                auto expected=before_regs;
                // Independent arithmetic truth-table oracle, all 128 bits.
                for(unsigned lane=0;lane<4;++lane){
                    std::uint32_t word=0;
                    for(unsigned bit=0;bit<32;++bit){
                        const auto power=std::uint64_t{1}<<bit;
                        const auto a=(before_regs[ra][lane]/power)%2;
                        const auto b=(before_regs[rb][lane]/power)%2;
                        if(a==b)word+=static_cast<std::uint32_t>(power);
                    }
                    expected[rt][lane]=word;
                }
                run=channels.run(1);retired+=static_cast<unsigned>(run.retired);
                require(run.reason==Stop::budget&&run.retired==1&&spu.pc==before_pc+4&&spu.gpr==expected);
                ++eqv;
                require(spu.floating_status()==before_flags&&channels.host_class2_mailbox_state()==m&&
                    channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event());
                require(spu.local.flat_bytes_equal(before_memory));
                for(unsigned pos=0;pos<ram.size();pos+=4)require(ram.read(pos,4)==0);
                require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault());
#endif
#if defined(CELLSEED_SPU_OBSERVER_082_ANDHI)
            }else if(alu&&(code>>24)==0x15){
                const auto before_regs=spu.gpr;
                const auto before_flags=spu.floating_status();
                const auto before_pc=spu.pc;
                const auto m=channels.host_class2_mailbox_state();
                Memory before_memory=spu.local;
                auto expected=before_regs;
                // Independently enumerate each matching source/immediate bit, including repeated sign bits.
                const auto raw=(code/16384u)%1024u;
                const auto half=[raw](std::uint32_t x){
                    std::uint32_t out=0;
                    for(unsigned bit=0;bit<16;++bit){
                        const auto imm_bit=(raw/(1u<<std::min(bit,9u)))%2;
                        const auto source_bit=(x/(1u<<bit))%2;
                        if(imm_bit==1&&source_bit==1)out+=1u<<bit;
                    }
                    return out;
                };
                for(unsigned lane=0;lane<4;++lane){
                    const auto a=before_regs[ra][lane];
                    expected[rt][lane]=half(a/65536u)*65536u+half(a%65536u);
                }
                run=channels.run(1);retired+=static_cast<unsigned>(run.retired);
                require(run.reason==Stop::budget&&run.retired==1&&spu.pc==before_pc+4&&spu.gpr==expected);
                ++andhi;
                require(spu.floating_status()==before_flags&&channels.host_class2_mailbox_state()==m&&
                    channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event());
                require(spu.local.flat_bytes_equal(before_memory));
                for(unsigned pos=0;pos<ram.size();pos+=4)require(ram.read(pos,4)==0);
                require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault());
#endif
#if defined(CELLSEED_SPU_OBSERVER_083_ORHI)
            }else if(alu&&(code>>24)==0x05){
                const auto before_regs=spu.gpr;
                const auto before_flags=spu.floating_status();
                const auto before_pc=spu.pc;
                const auto m=channels.host_class2_mailbox_state();
                Memory before_memory=spu.local;
                auto expected=before_regs;
                // Independently enumerate each set source/immediate bit, including repeated sign bits.
                const auto raw=(code/16384u)%1024u;
                const auto half=[raw](std::uint32_t x){
                    std::uint32_t out=0;
                    for(unsigned bit=0;bit<16;++bit){
                        const auto imm_bit=(raw/(1u<<std::min(bit,9u)))%2;
                        const auto source_bit=(x/(1u<<bit))%2;
                        if(imm_bit+source_bit!=0)out+=1u<<bit;
                    }
                    return out;
                };
                for(unsigned lane=0;lane<4;++lane){
                    const auto a=before_regs[ra][lane];
                    expected[rt][lane]=half(a/65536u)*65536u+half(a%65536u);
                }
                run=channels.run(1);retired+=static_cast<unsigned>(run.retired);
                require(run.reason==Stop::budget&&run.retired==1&&spu.pc==before_pc+4&&spu.gpr==expected);
                ++orhi;
                require(spu.floating_status()==before_flags&&channels.host_class2_mailbox_state()==m&&
                    channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event());
                require(spu.local.flat_bytes_equal(before_memory));
                for(unsigned pos=0;pos<ram.size();pos+=4)require(ram.read(pos,4)==0);
                require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault());
#endif
#if defined(CELLSEED_SPU_OBSERVER_084_XORHI)
            }else if(alu&&(code>>24)==0x45){
                const auto before_regs=spu.gpr;
                const auto before_flags=spu.floating_status();
                const auto before_pc=spu.pc;
                const auto m=channels.host_class2_mailbox_state();
                Memory before_memory=spu.local;
                auto expected=before_regs;
                // Independently enumerate each differing source/immediate bit, including repeated sign bits.
                const auto raw=(code/16384u)%1024u;
                const auto half=[raw](std::uint32_t x){
                    std::uint32_t out=0;
                    for(unsigned bit=0;bit<16;++bit){
                        const auto imm_bit=(raw/(1u<<std::min(bit,9u)))%2;
                        const auto source_bit=(x/(1u<<bit))%2;
                        if(imm_bit!=source_bit)out+=1u<<bit;
                    }
                    return out;
                };
                for(unsigned lane=0;lane<4;++lane){
                    const auto a=before_regs[ra][lane];
                    expected[rt][lane]=half(a/65536u)*65536u+half(a%65536u);
                }
                run=channels.run(1);retired+=static_cast<unsigned>(run.retired);
                require(run.reason==Stop::budget&&run.retired==1&&spu.pc==before_pc+4&&spu.gpr==expected);
                ++xorhi;
                require(spu.floating_status()==before_flags&&channels.host_class2_mailbox_state()==m&&
                    channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event());
                require(spu.local.flat_bytes_equal(before_memory));
                for(unsigned pos=0;pos<ram.size();pos+=4)require(ram.read(pos,4)==0);
                require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault());
#endif
#if defined(CELLSEED_SPU_OBSERVER_085_CGX)
            }else if(alu&&(code>>21)==0x342){
                const auto rb=(code>>14)&127u;
                const auto before_regs=spu.gpr;
                const auto before_flags=spu.floating_status();
                const auto before_pc=spu.pc;
                const auto m=channels.host_class2_mailbox_state();
                Memory before_memory=spu.local;
                const auto old_rt=before_regs[rt];
                auto expected=before_regs;
                bool valid=true;
                for(unsigned lane=0;lane<4;++lane){
                    if(old_rt[lane]>1u){valid=false;break;}
                    // Ripple each bit independently rather than evaluating
                    // the wide sum used by production.
                    auto carry=old_rt[lane];
                    for(unsigned bit=0;bit<32;++bit){
                        const auto a=(before_regs[ra][lane]/(1u<<bit))%2u;
                        const auto b=(before_regs[rb][lane]/(1u<<bit))%2u;
                        carry=(a+b+carry)/2u;
                    }
                    expected[rt][lane]=carry;
                }
                if(!valid)expected=before_regs;
                run=channels.run(1);retired+=static_cast<unsigned>(run.retired);
                require(run.reason==(valid?Stop::budget:Stop::unsupported)&&run.retired==unsigned(valid)&&
                    spu.pc==before_pc+(valid?4u:0u)&&spu.gpr==expected);
                if(valid)++cgx;
                require(spu.floating_status()==before_flags&&channels.host_class2_mailbox_state()==m&&
                    channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event());
                require(spu.local.flat_bytes_equal(before_memory));
                for(unsigned pos=0;pos<ram.size();pos+=4)require(ram.read(pos,4)==0);
                require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault());
#endif
            }else if(!special_case){
                run=channels.run(1);retired+=static_cast<unsigned>(run.retired);
            }else{
                auto expect_regs=spu.gpr;
                auto expect_flags=spu.floating_status();
                const auto before_pc=spu.pc;
                Memory before_memory=spu.local;
                // Independent host IEEE finite conversion (all normal
                // values are exactly representable in binary64), with
                // explicit special encoding rather than host NaN behavior.
                static_assert(std::numeric_limits<float>::is_iec559&&std::numeric_limits<double>::is_iec559);
                bool accept=true,has_signaling=false,has_negative_quiet=false,has_negative_canonical=false,has_negative_signaling=false;
                auto expected_lane=[&](unsigned i){
                    const auto bits=input[i*2],mag=bits&0x7fffffffu;
                    std::uint64_t value=0;
                    if((bits>0x7fc00000u&&bits<=0x7fffffffu)||bits>0xffc00000u){
                        value=0x7ff8000000000000ull;expect_flags[i+1]|=0x200u;
                        if(bits>0xffc00000u)has_negative_quiet=true;
                    }else if((bits>0x7f800000u&&bits<0x7fc00000u)||(bits>0xff800000u&&bits<0xffc00000u)){
                        value=0x7ff8000000000000ull;expect_flags[i+1]|=0x600u;has_signaling=true;
                        if(bits>0xff800000u)has_negative_signaling=true;
                    }else if(bits==0xffc00000u){
                        value=0x7ff8000000000000ull;has_negative_canonical=true;
                    }else if(bits==0x7fc00000u)value=0x7ff8000000000000ull;
                    else if(mag==0||mag==0x7f800000u)value=(std::uint64_t{bits&0x80000000u}<<32)|
                        (mag?0x7ff0000000000000ull:0);
                    else if(mag>0x007fffffu&&mag<0x7f800000u)value=std::bit_cast<std::uint64_t>(static_cast<double>(std::bit_cast<float>(bits)));
                    else{accept=false;return;}
                    expect_regs[rt][i*2]=static_cast<std::uint32_t>(value>>32);
                    expect_regs[rt][i*2+1]=static_cast<std::uint32_t>(value);
                };
                expected_lane(0);expected_lane(1);
                const auto m=channels.host_class2_mailbox_state();
                const auto before_regs=spu.gpr;
                const auto before_flags=spu.floating_status();
                run=channels.run(1);retired+=static_cast<unsigned>(run.retired);
                if(accept)require(run.reason==Stop::budget&&run.retired==1&&spu.pc==before_pc+4&&spu.gpr==expect_regs&&spu.floating_status()==expect_flags);
                else require(run.reason==Stop::unsupported&&!run.retired&&spu.pc==before_pc&&spu.gpr==before_regs&&spu.floating_status()==before_flags);
                require(spu.local.flat_bytes_equal(before_memory));
                for(unsigned pos=0;pos<ram.size();pos+=4)require(ram.read(pos,4)==0);
                require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault()&&
                    channels.host_class2_mailbox_state()==m&&channels.inbound_count()==0&&
                    channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event());
                if(accept){++special;if(has_signaling)++signaling;if(has_negative_quiet)++negative_quiet;if(has_negative_canonical)++negative_canonical;if(has_negative_signaling)++negative_signaling;}

            }
            if(run.reason!=Stop::budget)break;
        }
        if(run.reason!=Stop::channel_wait||run.pc!=pc||run.detail!=28){
            require(run.reason==Stop::unsupported||run.reason==Stop::model_limit);
            require(channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&!host.pending_event());
            boundary=run.reason==Stop::unsupported?"unsupported-instruction":"model-limit";
            blocked_opcode=run.opcode;
            // The FESD refusal is a genuine guest instruction stop, not an
            // event rejection. Retry without repair and require full atomicity.
            blocker_input=spu.gpr[(blocked_opcode>>7)&127];
            blocker_rhs=spu.gpr[(blocked_opcode>>14)&127];
            blocker_dest=spu.gpr[blocked_opcode&127];
            const auto blocked_pc=spu.pc;
            const auto blocked_reason=run.reason;
            const auto m=channels.host_class2_mailbox_state();
            gpr=spu.gpr;const auto blocked_flags=spu.floating_status();
            memory=spu.local;
            const auto blocked_output=std::vector<std::uint8_t>(host.output().begin(),host.output().end());
            const auto retry=channels.run(1);
            require(retry.reason==blocked_reason&&retry.opcode==blocked_opcode&&retry.pc==blocked_pc&&!retry.retired&&
                spu.pc==blocked_pc&&spu.gpr==gpr&&spu.floating_status()==blocked_flags);
            require(spu.local.flat_bytes_equal(memory));
            for(unsigned i=0;i<ram.size();i+=4)require(ram.read(i,4)==0);
            require(!channels.counters().gets&&!channels.counters().puts&&!channels.fault()&&
                channels.inbound_count()==0&&channels.outbound_count()==0&&channels.interrupt_outbound_count()==0&&
                channels.host_class2_mailbox_state()==m&&!host.pending_event()&&
                host.output().size()==blocked_output.size()&&std::equal(blocked_output.begin(),blocked_output.end(),host.output().begin()));
            break;
        }
    }
    require(host.produced_bytes()==drained+host.output().size()&&host.produced_bytes()<=host.cumulative_capacity());
    std::cout<<std::dec<<"completed="<<completed<<" retired="<<retired<<" bytes="<<host.produced_bytes()
             <<" drained="<<drained<<" chunks="<<chunk_count<<" tail_bytes="<<host.output().size()
             <<" special="<<special<<" signaling="<<signaling<<" negative_quiet="<<negative_quiet<<" negative_canonical="<<negative_canonical<<" negative_signaling="<<negative_signaling<<" addx="<<addx<<" reserved_addx="<<reserved_addx<<" sfh="<<sfh<<" sfx="<<sfx<<" reserved_sfx="<<reserved_sfx;
#if defined(CELLSEED_SPU_OBSERVER_070_MPYS)
    std::cout<<" mpys="<<mpys;
#endif
#if defined(CELLSEED_SPU_OBSERVER_071_MPYHH)
    std::cout<<" mpyhh="<<mpyhh;
#endif
#if defined(CELLSEED_SPU_OBSERVER_072_MPYHHA)
    std::cout<<" mpyhha="<<mpyhha;
#endif
#if defined(CELLSEED_SPU_OBSERVER_074_MPYHHU)
    std::cout<<" mpyhhu="<<mpyhhu;
#endif
#if defined(CELLSEED_SPU_OBSERVER_075_MPYHHAU)
    std::cout<<" mpyhhau="<<mpyhhau;
#endif
#if defined(CELLSEED_SPU_OBSERVER_076_AHI)
    std::cout<<" ahi="<<ahi;
#endif
#if defined(CELLSEED_SPU_OBSERVER_078_SFHI)
    std::cout<<" sfhi="<<sfhi;
#endif
#if defined(CELLSEED_SPU_OBSERVER_079_ORX)
    std::cout<<" orx="<<orx;
#endif
#if defined(CELLSEED_SPU_OBSERVER_080_NAND)
    std::cout<<" nand="<<nand;
#endif
#if defined(CELLSEED_SPU_OBSERVER_081_EQV)
    std::cout<<" eqv="<<eqv;
#endif
#if defined(CELLSEED_SPU_OBSERVER_082_ANDHI)
    std::cout<<" andhi="<<andhi;
#endif
#if defined(CELLSEED_SPU_OBSERVER_083_ORHI)
    std::cout<<" orhi="<<orhi;
#endif
#if defined(CELLSEED_SPU_OBSERVER_084_XORHI)
    std::cout<<" xorhi="<<xorhi;
#endif
#if defined(CELLSEED_SPU_OBSERVER_085_CGX)
    std::cout<<" cgx="<<cgx;
#endif
#if defined(CELLSEED_SPU_OBSERVER_077_BARE_DECIMAL)
    std::cout<<" bare_decimal="<<bare_decimal<<" bare_negative="<<bare_negative<<" bare_positive="<<bare_positive<<" bare_zero="<<bare_zero;
#endif
    std::cout<<" pc=0x"<<std::hex<<spu.pc<<" boundary="<<boundary<<" blocked_opcode=0x"<<blocked_opcode<<" blocker_input=";
    auto print_quad=[&](const Spu::Quad& value){
        for(unsigned i=0;i<4;++i){if(i)std::cout<<",";std::cout<<std::setw(8)<<std::setfill('0')<<value[i];}
    };
    print_quad(blocker_input);std::cout<<" blocker_rhs=";print_quad(blocker_rhs);
    std::cout<<" blocker_dest=";print_quad(blocker_dest);
#if defined(CELLSEED_SPU_OBSERVER_076_AHI)
    if(!refused_format_hex.empty())std::cout<<" refused_format_hex="<<refused_format_hex;
#endif
    std::cout<<" output_hex=";
    for(auto byte:host.output())std::cout<<std::setw(2)<<std::setfill('0')<<unsigned(byte);
    std::cout<<"\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
