#include "cellseed/spu_printf_event.hpp"
#include <cstdint>
#include <algorithm>
#include <vector>
#include <iostream>
#include <stdexcept>
#include <string>
using namespace cellseed;
using U=std::uint32_t;
using Q=Spu::Quad;
using S=SpuPrintfEventStatus;
#define REQUIRE(e) do{if(!(e)){std::cerr<<"owned printf check failed line "<<__LINE__<<'\n';throw std::runtime_error(#e);}}while(false)
constexpr U rd(unsigned ch,unsigned d){return 0x01a00000u|(ch<<7)|d;}
constexpr U wr(unsigned ch,unsigned d){return 0x21a00000u|(ch<<7)|d;}
constexpr U stqd(unsigned rt,unsigned ra,int offset){return 0x24000000u|((static_cast<U>(offset/16)&0x3ffu)<<14)|(ra<<7)|rt;}
constexpr U ai(unsigned rt,unsigned ra,int immediate){return 0x1c000000u|((static_cast<U>(immediate)&0x3ffu)<<14)|(ra<<7)|rt;}
constexpr unsigned stack=0x1000,base=stack-256,fmt=0x800;
constexpr U dsync_pc=72,status_pc=80,result_pc=88;
struct Fixture {
    Memory ram{64};
    Spu spu;
    MfcChannels channels;
    SpuPrintfEventHost host;
    Fixture(unsigned inbound_capacity=4,OwnedSpuPrintfAttachment attachment={0xabc,0x765,1},
            SpuPrintfSinkProfile sink=SpuPrintfSinkProfile::standard_8k)
        :channels(ram,spu,InboundMailboxProfile{inbound_capacity},OutboundMailboxProfile{1},InterruptMailboxProfile{1}),
         host(spu,channels,attachment,sink) {
        for(unsigned n=0;n<128;++n)spu.gpr[n]={0xdeadbeefu+n,0x76543210u^n,n+2,n*3};
        spu.gpr[7]={0x0f07,0x3f07,0x3f07,0x0f07};
        spu.local.write(0,4,0x77400380u);REQUIRE(spu.step().reason==Stop::running);
        // Original ABI facts, independently encoded owned guest program.
        // Save 16 argument quadwords below stack, publish ordinary pointer,
        // DSYNC, interrupt port, wait status, branch on error, wait printf len.
        for(unsigned i=0;i<16;++i)spu.local.write(4*i,4,stqd(4+i,1,-256+16*static_cast<int>(i)));
        spu.local.write(64,4,ai(2,1,-256));spu.local.write(68,4,wr(28,2));
        spu.local.write(dsync_pc,4,0x00600000u);spu.local.write(76,4,wr(30,3));
        spu.local.write(status_pc,4,rd(29,3));spu.local.write(84,4,0x21000103u);
        spu.local.write(result_pc,4,rd(29,3));spu.local.write(92,4,0x2123u);
        prepare("abc %02d %02d %08x %08x %% %02d\n");
    }
    void prepare(std::string_view text){
        spu.pc=0;
        spu.gpr[1]={stack,0,0,0};spu.gpr[3]={0x01000000u,0,0,0};spu.gpr[4]={fmt,0,0,0};
        spu.gpr[5]={7,0xdead,0,0};spu.gpr[6]={0xfffffffbu,1,2,3};
        spu.gpr[7]={0x1234,0,0,0};spu.gpr[8]={0xffffffffu,0,0,0};spu.gpr[9]={0x80000000u,0,0,0};
        for(unsigned i=0;i<text.size();++i)spu.local.write(fmt+i,1,static_cast<std::uint8_t>(text[i]));
        spu.local.write(fmt+text.size(),1,0);
    }
    void at_capture(){
        const auto r=channels.run(100);
        REQUIRE(r.reason==Stop::channel_wait&&r.retired==18&&r.pc==dsync_pc&&r.detail==28);
    }
    void at_accept(){
        REQUIRE(host.capture_arguments()==S::captured);
        REQUIRE(channels.outbound_count()==0&&channels.inbound_count()==0&&channels.interrupt_outbound_count()==0);
        REQUIRE(!host.pending_event()&&host.output().empty());
        REQUIRE(channels.host_set_class2_mailbox_mask(true));
        const auto r=channels.run(100);
        REQUIRE(r.reason==Stop::channel_wait&&r.retired==2&&r.pc==status_pc&&r.detail==29);
    }
    void at_dispatch(){
        REQUIRE(host.accept_event()==S::accepted);
        REQUIRE(host.pending_event()&&host.output().empty()&&channels.inbound_count()==1);
        const auto r=channels.run(100);
        REQUIRE(r.reason==Stop::channel_wait&&r.retired==2&&r.pc==result_pc&&r.detail==29);
    }
};
std::string_view bytes(const SpuPrintfEventHost& host){
    const auto out=host.output();
    return {reinterpret_cast<const char*>(out.data()),out.size()};
}
struct Snapshot {
    std::array<Q,128> regs;
    Q flags;
    U pc;
    Memory ls,ram;
    std::optional<unsigned> in,out,irq;
    std::optional<U> ordinary,interrupt;
    std::optional<Class2MailboxState> m;
    std::string output;
    unsigned produced,cumulative;
    std::optional<OwnedSpuPrintfEvent> event;
    Snapshot(Fixture& f):regs(f.spu.gpr),flags(f.spu.floating_status()),pc(f.spu.pc),ls(f.spu.local),ram(f.ram),
        in(f.channels.inbound_count()),out(f.channels.outbound_count()),irq(f.channels.interrupt_outbound_count()),
        ordinary(f.channels.host_peek_outbound()),interrupt(f.channels.host_peek_interrupt_outbound()),
        m(f.channels.host_class2_mailbox_state()),output(bytes(f.host)),produced(f.host.produced_bytes()),cumulative(f.host.cumulative_capacity()),event(f.host.pending_event()){}
    void same(Fixture& f){
        REQUIRE(regs==f.spu.gpr&&flags==f.spu.floating_status()&&pc==f.spu.pc&&
                in==f.channels.inbound_count()&&out==f.channels.outbound_count()&&irq==f.channels.interrupt_outbound_count()&&
                ordinary==f.channels.host_peek_outbound()&&interrupt==f.channels.host_peek_interrupt_outbound()&&
                m==f.channels.host_class2_mailbox_state()&&output==bytes(f.host)&&produced==f.host.produced_bytes()&&cumulative==f.host.cumulative_capacity()&&event==f.host.pending_event());
        for(unsigned i=0;i<Spu::local_size;i+=4)REQUIRE(ls.read(i,4)==f.spu.local.read(i,4));
        for(unsigned i=0;i<ram.size();i+=4)REQUIRE(ram.read(i,4)==f.ram.read(i,4));
    }
};
void success_and_phases(){
    Fixture f;REQUIRE(f.host.attached());
    constexpr std::string_view want="abc 07 -5 00001234 ffffffff % -2147483648\n";
    auto before=Snapshot(f);
    REQUIRE(f.host.accept_event()==S::no_event&&f.host.dispatch_event()==S::no_event);
    before.same(f);
    f.at_capture();
    REQUIRE(f.channels.host_peek_outbound()==base&&f.host.output().empty());
    f.at_accept();
    auto early=Snapshot(f);REQUIRE(f.host.dispatch_event()==S::no_event);early.same(f);
    REQUIRE(f.host.accept_event()==S::accepted);
    const OwnedSpuPrintfEvent expected{0xffffffff53505501ull,0xabc,0x100000000ull,base,0x765};
    REQUIRE(f.host.pending_event()==expected&&f.channels.inbound_count()==1&&f.host.output().empty());
    auto accepted=Snapshot(f);
    REQUIRE(f.host.capture_arguments()==S::busy&&f.host.accept_event()==S::busy&&f.host.dispatch_event()==S::wrong_phase);
    accepted.same(f);
    auto r=f.channels.run(100);
    REQUIRE(r.reason==Stop::channel_wait&&r.retired==2&&r.pc==result_pc&&f.spu.gpr[3]==Q{}&&f.channels.inbound_count()==0);
    REQUIRE(f.host.dispatch_event()==S::dispatched&&bytes(f.host)==want&&f.channels.inbound_count()==1&&!f.host.pending_event());
    r=f.channels.run(100);
    REQUIRE(r.reason==Stop::signal&&r.retired==2&&f.spu.gpr[3]==(Q{static_cast<U>(want.size()),0,0,0}));
    // Subsequent independent guest call accumulates actual produced bytes.
    f.prepare("%% %02d\n");f.at_capture();
    REQUIRE(f.host.capture_arguments()==S::captured);
    REQUIRE(f.channels.run(100).reason==Stop::channel_wait);
    REQUIRE(f.host.accept_event()==S::accepted&&bytes(f.host)==want);
    REQUIRE(f.channels.run(100).reason==Stop::channel_wait);
    REQUIRE(f.host.dispatch_event()==S::dispatched);
    REQUIRE(bytes(f.host)==std::string(want)+"% 07\n");
    REQUIRE(f.channels.run(100).reason==Stop::signal&&f.spu.gpr[3]==(Q{5,0,0,0}));
}
void malformed_capture(){
    for(const std::string& text:std::array<std::string,8>{"%n","%s","%02x","%08X","%+d",std::string(16,'x')+"%","x\t","x\x01"}){
        Fixture f;f.prepare(text);f.at_capture();auto before=Snapshot(f);
        REQUIRE(f.host.capture_arguments()==S::unsupported_format);before.same(f);
    }
    // More than the 15 saved argument slots.
    Fixture excess;std::string text;for(unsigned i=0;i<16;++i)text+="%02d";
    excess.prepare(text);excess.at_capture();auto ex=Snapshot(excess);
    REQUIRE(excess.host.capture_arguments()==S::unsupported_format);ex.same(excess);
    for(unsigned mode=0;mode<5;++mode){
        Fixture f;
        if(mode==0)f.spu.gpr[4][0]=Spu::local_size;
        if(mode==1){f.spu.gpr[4][0]=Spu::local_size-1;f.spu.local.write(Spu::local_size-1,1,'X');}
        if(mode==2)f.prepare(std::string(256,'a'));
        if(mode==3)f.spu.gpr[1][0]=stack+1; // unaligned base
        if(mode==4)f.spu.gpr[3][0]=0x02000000u; // wrong port
        f.at_capture();auto before=Snapshot(f);
        REQUIRE(f.host.capture_arguments()==(mode==4?S::bad_port:S::bad_ls_span));before.same(f);
    }
    Fixture small(1);small.at_capture();auto before=Snapshot(small);
    REQUIRE(small.host.capture_arguments()==S::no_capacity);before.same(small);
}
void ownership_and_mutation(){
    {
        Fixture f(4,{0,0x765,1});f.at_capture();auto before=Snapshot(f);
        REQUIRE(!f.host.attached()&&f.host.capture_arguments()==S::bad_attachment);before.same(f);
    }
    {
        Fixture f;Spu another;SpuPrintfEventHost wrong(another,f.channels,{0xabc,0x765,1});
        SpuPrintfEventHost duplicate(f.spu,f.channels,{0xdef,0x999,1});f.at_capture();auto before=Snapshot(f);
        REQUIRE(!wrong.attached()&&!duplicate.attached()&&wrong.capture_arguments()==S::bad_attachment&&duplicate.capture_arguments()==S::bad_attachment);
        before.same(f);
    }
    // Valid first capture, later tampering must not acknowledge malformed
    // interrupt or changed argument/format record.
    for(unsigned mode=0;mode<3;++mode){
        Fixture f;f.at_capture();
        REQUIRE(f.host.capture_arguments()==S::captured);
        if(mode==0)f.spu.gpr[3][0]=0x02000000u;
        if(mode==1)f.spu.local.write(base+16,4,999);
        if(mode==2)f.spu.local.write(fmt,1,'Q');
        REQUIRE(f.channels.host_set_class2_mailbox_mask(true)&&f.channels.run(100).reason==Stop::channel_wait);
        auto before=Snapshot(f);
        REQUIRE(f.host.accept_event()==(mode==0?S::bad_port:S::record_changed));before.same(f);
    }
    {
        Fixture f;f.at_capture();f.at_accept();f.at_dispatch();
        f.spu.local.write(base+16,4,99);auto before=Snapshot(f);
        REQUIRE(f.host.dispatch_event()==S::record_changed);before.same(f);
        REQUIRE(f.channels.inbound_count()==0&&f.host.output().empty());
    }
    // Host mask was never explicitly enabled; no event request accepted.
    {
        Fixture f;f.at_capture();REQUIRE(f.host.capture_arguments()==S::captured);
        REQUIRE(f.channels.run(100).reason==Stop::channel_wait);
        auto before=Snapshot(f);REQUIRE(f.host.accept_event()==S::mailbox_state);before.same(f);
    }
}
void output_capacity(){
    Fixture f;const std::string line(255,'z');
    for(unsigned n=0;n<32;++n){
        f.prepare(line);f.at_capture();REQUIRE(f.host.capture_arguments()==S::captured);
        REQUIRE(f.channels.host_set_class2_mailbox_mask(true)&&f.channels.run(100).reason==Stop::channel_wait);
        REQUIRE(f.host.accept_event()==S::accepted&&f.channels.run(100).reason==Stop::channel_wait);
        REQUIRE(f.host.dispatch_event()==S::dispatched&&f.channels.run(100).reason==Stop::signal);
        REQUIRE(f.spu.gpr[3]==(Q{255,0,0,0}));
    }
    REQUIRE(f.host.output().size()==8160);
    f.prepare(line);f.at_capture();auto before=Snapshot(f);
    REQUIRE(f.host.capture_arguments()==S::no_capacity);before.same(f);
}
void bounded_sink_capacity(SpuPrintfSinkProfile profile,unsigned capacity){
    // Explicit owner can choose the larger finite sink; normal Fixture
    // remains 8192. Two separately owned runs prove refusal just below
    // selected capacity and exact fill plus refusal without changing a pending call.
    auto emit=[](Fixture& f,std::string_view text){
        f.prepare(text);f.at_capture();REQUIRE(f.host.capture_arguments()==S::captured);
        REQUIRE(f.channels.host_set_class2_mailbox_mask(true));
        REQUIRE(f.channels.run(100).reason==Stop::channel_wait);
        REQUIRE(f.host.accept_event()==S::accepted&&f.channels.run(100).reason==Stop::channel_wait);
        REQUIRE(f.host.dispatch_event()==S::dispatched&&f.channels.run(100).reason==Stop::signal);
        REQUIRE(f.spu.gpr[3]==(Q{static_cast<U>(text.size()),0,0,0}));
    };
    const std::string line(255,'z');
    for(bool full:{false,true}){
        Fixture f(4,{0xabc,0x765,1},profile);
        REQUIRE(f.host.sink_capacity()==capacity&&f.host.attached());
        const auto whole=capacity/255u, used=whole*255u, tail=capacity-used;
        for(unsigned n=0;n<whole;++n)emit(f,line);
        REQUIRE(f.host.output().size()==used&&bytes(f.host)==std::string(used,'z'));
        if(full){const std::string last(tail,'x');emit(f,last);REQUIRE(f.host.output().size()==capacity&&bytes(f.host)==std::string(used,'z')+last);}
        f.prepare(std::string(full?1u:tail+1u,'x'));f.at_capture();auto before=Snapshot(f);
        REQUIRE(f.host.capture_arguments()==S::no_capacity);before.same(f);
        REQUIRE(f.channels.run(1).reason==Stop::channel_wait&&f.host.capture_arguments()==S::no_capacity);before.same(f);
    }
    Fixture standard;REQUIRE(standard.host.sink_capacity()==8192);
}
void drainable_sink(SpuPrintfSinkProfile profile,unsigned cap){
    const unsigned near_cap=(cap/255u)*255u,remaining=cap-near_cap;
    REQUIRE(remaining>0);
    using D=SpuPrintfDrainStatus;
    const auto checked_refusal=[](Fixture& f,std::span<std::uint8_t> dest,D status){
        auto before=Snapshot(f);
        const std::vector<std::uint8_t> input(dest.begin(),dest.end());
        const auto r=f.host.drain_committed(dest);
        REQUIRE(r.status==status&&!r.count&&std::equal(input.begin(),input.end(),dest.begin()));
        before.same(f);
    };
    {
        Fixture standard;
        std::array<std::uint8_t,16> dest{};dest.fill(0xcc);
        checked_refusal(standard,dest,D::not_enabled);
        REQUIRE(standard.host.cumulative_capacity()==8192&&standard.host.produced_bytes()==0);
    }
    {
        Fixture f(4,{0xabc,0x765,1},profile);
        std::vector<std::uint8_t> dest(262144,0xcc);
        REQUIRE(f.host.attached()&&f.host.sink_capacity()==262144&&f.host.cumulative_capacity()==cap);
        checked_refusal(f,dest,D::empty);
        SpuPrintfEventHost duplicate(f.spu,f.channels,{0xabc,0x765,1},profile);
        REQUIRE(!duplicate.attached());
        auto prior=Snapshot(f);
        auto r=duplicate.drain_committed(dest);
        REQUIRE(r.status==D::bad_attachment&&!r.count&&std::all_of(dest.begin(),dest.end(),[](auto b){return b==0xcc;}));
        prior.same(f);
        f.at_capture();checked_refusal(f,dest,D::mailbox_state);
        f.at_accept();checked_refusal(f,dest,D::busy);
        REQUIRE(f.host.accept_event()==S::accepted);checked_refusal(f,dest,D::busy);
        REQUIRE(f.channels.run(100).reason==Stop::channel_wait&&f.host.dispatch_event()==S::dispatched);
        checked_refusal(f,dest,D::mailbox_state); // return still queued
        REQUIRE(f.channels.run(100).reason==Stop::signal);
        const auto want=std::string(bytes(f.host));REQUIRE(!want.empty());
        checked_refusal(f,std::span(dest).first(want.size()-1),D::no_capacity);
        auto before=Snapshot(f);r=f.host.drain_committed(dest);
        REQUIRE(r.status==D::drained&&r.count==want.size()&&f.host.output().empty()&&
                f.host.produced_bytes()==want.size()&&f.host.cumulative_capacity()==cap);
        REQUIRE(std::equal(want.begin(),want.end(),dest.begin())&&std::all_of(dest.begin()+static_cast<std::ptrdiff_t>(want.size()),dest.end(),[](auto b){return b==0xcc;}));
        // Only committed local sink changed; adjust expected output for
        // full-state snapshot. Produced cumulative count remains unchanged.
        before.output.clear();before.same(f);
        checked_refusal(f,dest,D::empty);
    }
    for(bool full:{false,true}){
        Fixture f(4,{0xabc,0x765,1},profile);
        std::vector<std::uint8_t> dest(262144,0xcc);
        unsigned consumed=0;
        auto drain=[&](){
            const std::string want(bytes(f.host));
            REQUIRE(!want.empty()&&f.host.produced_bytes()==consumed+want.size());
            auto before=Snapshot(f);
            const auto r=f.host.drain_committed(dest);
            REQUIRE(r.status==D::drained&&r.count==want.size()&&f.host.output().empty()&&
                    std::equal(want.begin(),want.end(),dest.begin()));
            REQUIRE(std::all_of(dest.begin()+r.count,dest.end(),[](auto b){return b==0xcc;}));
            for(unsigned i=0;i<r.count;++i)REQUIRE(dest[i]==(consumed+i<near_cap?'z':'x'));
            consumed+=r.count;before.output.clear();before.same(f);
            std::fill(dest.begin(),dest.end(),0xcc);
        };
        auto emit=[&](std::string_view text){
            f.prepare(text);f.at_capture();REQUIRE(f.host.capture_arguments()==S::captured);
            REQUIRE(f.channels.host_set_class2_mailbox_mask(true));
            REQUIRE(f.channels.run(100).reason==Stop::channel_wait);
            REQUIRE(f.host.accept_event()==S::accepted&&f.channels.run(100).reason==Stop::channel_wait);
            REQUIRE(f.host.dispatch_event()==S::dispatched&&f.channels.run(100).reason==Stop::signal);
            REQUIRE(f.spu.gpr[3]==(Q{static_cast<U>(text.size()),0,0,0}));
            if(f.host.output().size()>=200000)drain();
        };
        const std::string line(255,'z');
        for(unsigned n=0;n<cap/255u;++n)emit(line);
        REQUIRE(f.host.produced_bytes()==near_cap);
        if(full){emit(std::string(remaining,'x'));REQUIRE(f.host.produced_bytes()==cap);}
        if(!f.host.output().empty())drain();
        REQUIRE(consumed==(full?cap:near_cap)&&f.host.output().empty());
        f.prepare(std::string(full?1u:remaining+1u,'x'));f.at_capture();auto before=Snapshot(f);
        REQUIRE(f.host.capture_arguments()==S::no_cumulative_capacity);before.same(f);
        REQUIRE(f.channels.run(1).reason==Stop::channel_wait&&f.host.capture_arguments()==S::no_cumulative_capacity);before.same(f);
        checked_refusal(f,dest,D::mailbox_state);
    }
    // A drainable profile still cannot silently consume output or drain
    // while the next ordinary word is outstanding at DSYNC.
    {
        Fixture f(4,{0xabc,0x765,1},profile);
        const std::string line(255,'q');std::vector<std::uint8_t> dest(262144,0xcc);
        for(unsigned n=0;n<1028;++n){
            f.prepare(line);f.at_capture();REQUIRE(f.host.capture_arguments()==S::captured);
            REQUIRE(f.channels.host_set_class2_mailbox_mask(true)&&f.channels.run(100).reason==Stop::channel_wait);
            REQUIRE(f.host.accept_event()==S::accepted&&f.channels.run(100).reason==Stop::channel_wait);
            REQUIRE(f.host.dispatch_event()==S::dispatched&&f.channels.run(100).reason==Stop::signal);
        }
        REQUIRE(f.host.output().size()==262140&&f.host.produced_bytes()==262140);
        f.prepare("xxxxx");f.at_capture();auto before=Snapshot(f);
        REQUIRE(f.host.capture_arguments()==S::no_capacity);before.same(f);
        checked_refusal(f,dest,D::mailbox_state);
    }
    Memory flat(64), identical=flat;
    REQUIRE(flat.flat_bytes_equal(identical));identical.write(63,1,1);
    REQUIRE(!flat.flat_bytes_equal(identical));
}
void bare_decimal_077(){
    const auto signed_text=[](U x){return std::to_string(x>=0x80000000u?static_cast<std::int64_t>(x)-4294967296ll:static_cast<std::int64_t>(x));};
    auto emit=[](Fixture& f,std::string_view text,std::string_view want){
        const auto prior=std::string(bytes(f.host));
        f.prepare(text);f.at_capture();REQUIRE(f.host.capture_arguments()==S::captured);
        REQUIRE(f.channels.host_set_class2_mailbox_mask(true));
        REQUIRE(f.channels.run(100).reason==Stop::channel_wait);
        REQUIRE(f.host.accept_event()==S::accepted&&bytes(f.host)==prior);
        REQUIRE(f.channels.run(100).reason==Stop::channel_wait);
        REQUIRE(f.host.dispatch_event()==S::dispatched&&bytes(f.host)==prior+std::string(want));
        REQUIRE(f.channels.run(100).reason==Stop::signal&&f.spu.gpr[3]==(Q{static_cast<U>(want.size()),0,0,0}));
    };
    Fixture f(4,{0xabc,0x765,1},SpuPrintfSinkProfile::extended_64k);
    // Each call consumes all fifteen independent guest slots, uses the
    // actual event protocol and returns the exact produced byte count.
    std::string format;for(unsigned slot=0;slot<15;++slot)format+=(slot?" %d":"%d");format+='\n';
    constexpr U edge[]={0,1,7,9,10,99,100,999,1000,0x7fffffffu,0x80000000u,0x80000001u,0xffffffffu,0xfffffffeu,0xfffffff6u};
    U rng=0x77de5678u;
    for(unsigned n=0;n<128;++n){
        const auto prior=std::string(bytes(f.host));std::string want;
        f.prepare(format);
        for(unsigned slot=0;slot<15;++slot){
            rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;
            const U raw=n==0?edge[slot]:rng;
            f.spu.gpr[5+slot]={raw,~raw,raw^0xdeadbeefu,raw+7};
            if(slot)want+=' ';
            want+=signed_text(raw);
        }
        want+='\n';f.at_capture();REQUIRE(f.host.capture_arguments()==S::captured);
        REQUIRE(f.channels.host_set_class2_mailbox_mask(true)&&f.channels.run(100).reason==Stop::channel_wait);
        REQUIRE(f.host.accept_event()==S::accepted&&bytes(f.host)==prior&&f.channels.run(100).reason==Stop::channel_wait);
        REQUIRE(f.host.dispatch_event()==S::dispatched&&bytes(f.host)==prior+want&&f.channels.run(100).reason==Stop::signal);
        REQUIRE(f.spu.gpr[3]==(Q{static_cast<U>(want.size()),0,0,0}));
    }
    emit(f,"%d %02d %08x %d %% %d\n","7 -5 00001234 -1 % -2147483648\n");
    // One-byte miss and exact fill exercise signed minimum length at cap.
    for(bool full:{false,true}){
        Fixture cap;const std::string block(255,'z');
        for(unsigned j=0;j<32;++j)emit(cap,block,block);
        const std::string tail(full?21u:22u,'x');emit(cap,tail,tail);
        constexpr std::string_view min_text="-2147483648";
        cap.prepare("%d");cap.spu.gpr[5][0]=0x80000000u;cap.at_capture();
        if(full){
            REQUIRE(cap.host.capture_arguments()==S::captured&&cap.channels.host_set_class2_mailbox_mask(true));
            REQUIRE(cap.channels.run(100).reason==Stop::channel_wait&&cap.host.accept_event()==S::accepted);
            REQUIRE(cap.channels.run(100).reason==Stop::channel_wait&&cap.host.dispatch_event()==S::dispatched);
            REQUIRE(cap.channels.run(100).reason==Stop::signal&&cap.spu.gpr[3][0]==min_text.size());
            REQUIRE(cap.host.output().size()==8192&&bytes(cap.host).ends_with(min_text));
            cap.prepare("%d");cap.at_capture();
        }
        auto before=Snapshot(cap);REQUIRE(cap.host.capture_arguments()==S::no_capacity);before.same(cap);
        REQUIRE(cap.channels.run(1).reason==Stop::channel_wait&&cap.host.capture_arguments()==S::no_capacity);before.same(cap);
    }
    for(const std::string& bad:std::array<std::string,9>{"%d%n","%d%s","%+d","% d","%1d","%ld","%d%","%i",std::string(format)+"%d"}){
        Fixture bad_fixture;bad_fixture.prepare(bad);bad_fixture.at_capture();auto before=Snapshot(bad_fixture);
        REQUIRE(bad_fixture.host.capture_arguments()==S::unsupported_format);before.same(bad_fixture);
    }
    Fixture unowned(4,{0,0x765,1});unowned.prepare("%d");unowned.at_capture();auto before=Snapshot(unowned);
    REQUIRE(unowned.host.capture_arguments()==S::bad_attachment);before.same(unowned);
    Fixture mutated;mutated.prepare("%d");mutated.at_capture();mutated.at_accept();mutated.at_dispatch();
    mutated.spu.local.write(base+16,4,0xffffffffu);auto changed=Snapshot(mutated);
    REQUIRE(mutated.host.dispatch_event()==S::record_changed);changed.same(mutated);
}
int main(int argc,char** argv)try{
    if(argc==2&&std::string_view(argv[1])=="--bare-decimal-077"){
        bare_decimal_077();
        std::cout<<"SPU bare decimal: 1920 signed int32 slots, exact mixed conversions and actual return counts, atomic capacity/format/ownership/record refusals\n";return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--extended-sink"){
        bounded_sink_capacity(SpuPrintfSinkProfile::extended_64k,65536);
        std::cout<<"SPU owned extended sink: exact 65536/65536 bytes, atomic refusals before/at cap, default8192 unchanged\n";
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--large-sink"){
        bounded_sink_capacity(SpuPrintfSinkProfile::extended_256k,262144);
        std::cout<<"SPU owned large sink: exact 262144/262144 bytes, atomic refusals before/at cap, default8192 and medium65536 unchanged\n";
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--drainable-sink"){
        drainable_sink(SpuPrintfSinkProfile::drainable_256k_1m,1048576);
        std::cout<<"SPU owned drain: exact 1048576/1048576 cumulative, full/settled/ownership controls, atomic span/capacity refusals, default caps unchanged\n";
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--drainable-sink-2m"){
        drainable_sink(SpuPrintfSinkProfile::drainable_256k_2m,2097152);
        std::cout<<"SPU owned drain: exact 2097152/2097152 cumulative, fixed 262144 sink, full/settled/ownership controls, atomic span/capacity refusals\n";
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--drainable-sink-4m"){
        drainable_sink(SpuPrintfSinkProfile::drainable_256k_4m,4194304);
        std::cout<<"SPU owned drain: exact 4194304/4194304 cumulative, fixed 262144 sink, full/settled/ownership controls, atomic span/capacity refusals\n";
        return 0;
    }
    REQUIRE(argc==1);
    success_and_phases();malformed_capture();ownership_and_mutation();output_capacity();
    std::cout<<"SPU owned printf event: 4/4 lifecycle groups, exact 2-stage host event/response, bounded integer formatting, atomic malformed/unowned/capacity refusals\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
