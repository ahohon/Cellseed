/* SPDX-License-Identifier: MIT
  Owned explicit-tick decrementer reference, not physical PS3 timing. */
#include "cellseed/mfc.hpp"
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;using U=std::uint64_t;using W=std::uint32_t;
U checks=0,steps=0,ticks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<__LINE__<<": " #x "\n";std::abort();}}while(false)
constexpr W tm=0x20;
struct Harness {
    Memory ram{64};Spu spu;MfcChannels ch;
    DecrementerReferenceState expect;
    Harness(U now=0,W value=0,bool running=false):ch(ram,spu,DecrementerReferenceProfile{now,value,running}),expect{now,value,running}{for(unsigned j=0;j<64;++j)ram.write(j,1,(j*17+2)&255u);state();}
    void state(){CHECK(ch.decrementer_state()==expect);CHECK(!ch.signal_count(0)&&!ch.inbound_capacity()&&!ch.outbound_capacity()&&!ch.host_class2_mailbox_state()&&!ch.counters().gets&&!ch.counters().puts);for(unsigned i=0;i<64;++i)CHECK(ram.read(i,1)==((i*17+2)&255u));}
    void event(){expect.pending=true;if(expect.mask)expect.event_count=true;}
    void advance(U n){CHECK(n<=UINT64_MAX-expect.tick);const auto next=expect.tick+n;for(U i=0;i<n;++i){if(expect.running){const auto before=expect.value;--expect.value;if(!(before&0x80000000u)&&(expect.value&0x80000000u))event();}++ticks;}expect.tick=next;CHECK(ch.host_advance_decrementer_timebase(next));state();}
    void large(U n,W expected,bool event_occurs){CHECK(n<=UINT64_MAX-expect.tick);expect.tick+=n;expect.value=expected;if(event_occurs)event();CHECK(ch.host_advance_decrementer_timebase(expect.tick));state();}
    void retired_op(W op,unsigned chan,W input,Stop why,W output=0,bool read=false){
        constexpr unsigned rt=5;const auto pc=spu.pc;const auto w=(op<<21)|(chan<<7)|rt;spu.local.write(pc,4,w);spu.gpr[rt]={input,0x11223344,0x55667788,0x99aabbcc};auto regs=spu.gpr;const auto fps=spu.floating_status();auto r=ch.run(1);++steps;
        CHECK(r.reason==why&&r.retired==(why==Stop::budget?1u:0u));CHECK(spu.pc==(why==Stop::budget?pc+4:pc)&&spu.floating_status()==fps);if(why==Stop::budget&&read)regs[rt]={output,0,0,0};CHECK(spu.gpr==regs);
        if(why==Stop::channel_fault)CHECK(ch.fault()&&ch.fault()->kind==MfcFault::wrong_channel&&ch.fault()->channel==chan);else CHECK(!ch.fault());state();
    }
    void write(unsigned chan,W val){
        if(chan==7){if(!(expect.value&0x80000000u)&&(val&0x80000000u))event();expect.value=val;expect.running=true;}
        else if(chan==1){expect.mask=bool(val&tm);if(expect.pending&&expect.mask)expect.event_count=true;}
        else if(chan==2){if(val&tm){expect.pending=false;if(!expect.mask)expect.running=false;}if(expect.pending&&expect.mask)expect.event_count=true;}
        else CHECK(false);
        retired_op(0x10d,chan,val,Stop::budget);
    }
    void read(unsigned chan){W val=0;if(chan==8)val=expect.value;else if(chan==11)val=expect.mask?tm:0;else if(chan==0){if(!expect.event_count){retired_op(0x00d,chan,0x55,Stop::channel_wait);return;}expect.event_count=false;val=expect.pending&&expect.mask?tm:0;}else CHECK(false);retired_op(0x00d,chan,0x55,Stop::budget,val,true);}
    void count(unsigned chan){retired_op(0x00f,chan,0x55,Stop::budget,chan==0?unsigned(expect.event_count):1u,true);}
};
int main(int argc,char** argv){CHECK(argc==2);unsigned cases=0;
    {Harness h(99);for(auto c:{0u,1u,2u,7u,8u,11u})h.count(c);h.read(0);h.read(8);h.advance(100);h.read(8);h.write(7,2);h.read(8);h.read(8);h.advance(2);h.read(8);h.count(0);h.advance(1);h.count(0);h.read(0);h.write(1,tm);h.count(0);h.read(0);h.count(0);h.read(0);h.write(2,0);h.read(0);h.write(2,tm);h.advance(4);h.read(8);h.read(0);h.write(1,0);h.write(2,tm);h.advance(19);h.read(8);h.write(1,tm);h.advance(20);h.read(8);h.write(7,0);h.advance(1);h.read(0);++cases;}
    {Harness h(0,0x7fffffffu,true);h.write(1,tm);h.write(7,0x80000000u);h.count(0);h.read(0);h.write(2,tm);h.write(7,0xffffffffu);h.count(0);h.large(0xffffffffull,0,false);h.read(8);h.advance(1);h.read(0);h.write(2,tm);h.large(0x100000000ull,0xffffffffu,true);h.read(0);h.write(2,tm);h.large(0x200000003ull,0xfffffffcu,true);h.read(8);h.read(0);++cases;}
    {Harness h(0,0,true);h.write(1,tm);h.advance(1);h.count(0);h.write(1,0);h.count(0);h.read(0);h.read(0);h.write(1,tm);h.read(0);h.write(1,0);h.write(2,tm);h.advance(1);h.read(8);h.count(0);++cases;}
    {Harness h(0,0,true);h.write(1,tm);h.advance(1);h.read(0);h.count(0);h.large(0x100000000ull,0xffffffffu,true);h.count(0);h.read(0);h.write(7,7);h.write(1,0);h.write(2,tm);h.count(0);h.read(0);h.advance(10);h.read(8);++cases;}
    {Harness h(0,0,true);h.write(1,tm);h.advance(1);h.write(1,0);h.write(2,tm);h.count(0);h.read(0);h.read(0);h.write(1,tm);h.count(0);++cases;}
    {Harness h(0,123,true);h.write(2,tm);h.advance(1000);h.read(8);CHECK(!h.expect.running);h.write(1,tm);h.advance(100);h.read(8);h.write(7,9);h.advance(8);h.read(8);++cases;}
    {Harness h(0,3,true);h.write(1,tm);h.large(UINT64_MAX,4,true);h.read(8);h.read(0);auto s=h.ch.decrementer_state();CHECK(!h.ch.host_advance_decrementer_timebase(UINT64_MAX-1)&&h.ch.decrementer_state()==s&&h.ch.host_advance_decrementer_timebase(UINT64_MAX)&&h.ch.decrementer_state()==s);++cases;}
    {Harness h(8,3,true);for(unsigned c:{1u,2u})for(W val:{1u,0x40u,0x21u,UINT32_MAX})h.retired_op(0x10d,c,val,Stop::channel_fault);for(unsigned c:{0u,3u,4u,8u,11u,16u,28u,30u})h.retired_op(0x10d,c,0,Stop::channel_fault);for(unsigned c:{1u,2u,3u,4u,7u,24u,29u})h.retired_op(0x00d,c,0,Stop::channel_fault);for(unsigned c:{3u,4u,16u,28u,29u,30u})h.retired_op(0x00f,c,0,Stop::unsupported);CHECK(!h.ch.host_write_signal(0,77)&&h.ch.host_write_inbound(88)==InboundWriteStatus::disabled);h.state();++cases;}
    {Memory m(64);Spu p;MfcChannels def(m,p);CHECK(!def.decrementer_state()&&!def.host_advance_decrementer_timebase(7));p.local.write(0,4,(0x10du<<21)|(7u<<7)|5u);auto r=def.run(1);CHECK(r.reason==Stop::channel_fault&&!r.retired&&!p.pc);MfcChannels signal(m,p,SignalNotificationProfile{0});CHECK(!signal.decrementer_state()&&!signal.host_advance_decrementer_timebase(8));r=signal.run(1);CHECK(r.reason==Stop::channel_fault&&!r.retired&&!p.pc);++cases;}
    // Independent per-tick oracle. Randomized mixed reads, writes, masks,
    // event acknowledgments and time jumps; no host or instruction timing.
    U seed=0x9e3779b97f4a7c15ull;auto rng=[&](){seed^=seed<<13;seed^=seed>>7;seed^=seed<<17;return seed;};
    for(unsigned t=0;t<512;++t){Harness h(t,std::uint32_t(rng()),bool(rng()&1));for(unsigned i=0;i<256;++i){auto n=rng();switch(n%10){case 0:h.write(7,std::uint32_t(rng()));break;case 1:h.write(7,W(rng()%8));break;case 2:h.write(1,n&16?tm:0u);break;case 3:h.write(2,n&32?tm:0u);break;case 4:h.read(0);break;case 5:h.read(8);break;case 6:h.read(11);break;case 7:h.count(0);break;case 8:h.advance(n%129);break;case 9:h.advance(0);break;}}++cases;}
    {Memory m(64);Spu p;MfcChannels c(m,p,DecrementerReferenceProfile{100,0,false});std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};CHECK(b.size()==68);for(unsigned i=0;i<Spu::local_size;++i)p.local.write(i,1,(17*i+37)&255u);for(unsigned i=0;i<b.size();++i)p.local.write(i,1,b[i]);auto before=p.local;auto r=c.run(100);CHECK(r.reason==Stop::channel_wait&&r.retired==5&&p.pc==0x14&&p.gpr[4]==(Spu::Quad{2,0,0,0}));CHECK(c.host_advance_decrementer_timebase(102));auto old=p.gpr;r=c.run(100);CHECK(r.reason==Stop::channel_wait&&!r.retired&&p.pc==0x14&&p.gpr==old);CHECK(c.host_advance_decrementer_timebase(103));r=c.run(100);CHECK(r.reason==Stop::signal&&r.detail==0x123&&r.retired==12&&p.pc==0x44&&c.decrementer_state()->value==0xffffffffu&&!c.decrementer_state()->running);CHECK(c.host_advance_decrementer_timebase(1000)&&c.decrementer_state()->value==0xffffffffu);for(unsigned i=0;i<Spu::local_size;++i){W want=static_cast<W>(before.read(i,1));if(i>=0x100&&i<0x140){constexpr std::array<W,4> answers{2,tm,0xffffffffu,0xffffffffu};unsigned n=(i-0x100)/16,pos=(i-0x100)%16;want=pos<4?(answers[n]>>(24-8*pos))&255u:0u;}CHECK(p.local.read(i,1)==want);}std::cout<<"Owned actual assembled DEC guest: blocked RDCH0 at PC14 on ticks100/102; tick103 real underflow, consumes 0x20, masked ACK freezes 0xffffffff, four LS quad stores and explicit STOP123; 262144 whole-LS bytes exact (not exit)\n";++cases;}
    std::cout<<"Standalone injected-timebase DEC reference cases="<<cases<<" actual channel instructions="<<steps<<" independent tick steps="<<ticks<<" checks="<<checks<<" PASS; no IRQ, no host time, no LV2 option2\n";
}
