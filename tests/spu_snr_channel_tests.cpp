#include "cellseed/mfc.hpp"
#include <array>
#include <iostream>
#include <stdexcept>
using namespace cellseed;
using U=std::uint32_t;
std::uint64_t checks=0;
#define CHECK(e) do{++checks;if(!(e)){std::cerr<<"SNR mismatch line "<<__LINE__<<'\n';throw std::runtime_error(#e);}}while(false)
constexpr U ins(unsigned op,unsigned rt,unsigned ch){return op<<21|ch<<7|rt;}
int main()try{
    std::uint64_t cases=0;
    for(unsigned config=0;config<4;++config)for(unsigned index=0;index<2;++index)for(U a:{0u,1u,0x80000000u,0xffff0000u,0xffffffffu,0x12345678u})for(U b:{0u,2u,0x40000000u,0x0000ffffu,0xffffffffu,0x87654321u}){
        Spu s;s.local=Memory(128);Memory ram(128);MfcChannels channels(ram,s,SignalNotificationProfile{config});
        for(unsigned i=0;i<128;++i)s.gpr[i]={0x7124d340u^i,i*0x103fu,~i,i+999u};
        unsigned rt=(a^b)%128u,ch=3+index;
        s.local.write(0,4,ins(0x00d,rt,ch));s.local.write(4,4,ins(0x00f,rt,ch));
        const auto initial=s;const auto initial_ram=ram;
        CHECK(channels.signal_count(0)==0u&&channels.signal_count(1)==0u&&!channels.host_peek_signal(index));
        auto r=channels.run(1);CHECK(r.reason==Stop::channel_wait&&!r.retired&&r.pc==0&&r.detail==ch&&s.pc==0&&s.gpr==initial.gpr&&s.floating_status()==initial.floating_status()&&s.local.flat_bytes_equal(initial.local)&&!channels.fault());
        CHECK(channels.host_write_signal(1-index,0x123u));CHECK(channels.signal_count(1-index)==1u);
        r=channels.run(1);CHECK(r.reason==Stop::channel_wait&&!r.retired&&s.gpr==initial.gpr&&s.pc==0);
        CHECK(channels.host_write_signal(index,a)&&channels.signal_count(index)==1u&&channels.host_peek_signal(index)==a);
        CHECK(channels.host_write_signal(index,b));const U wanted=(config&(1u<<index))?(a|b):b;
        CHECK(channels.host_peek_signal(index)==wanted&&channels.signal_count(index)==1u);
        s.pc=4;r=channels.run(1);CHECK(r.reason==Stop::budget&&r.retired==1&&s.gpr[rt]==(Spu::Quad{1,0,0,0})&&channels.signal_count(index)==1u&&channels.host_peek_signal(index)==wanted);
        s.pc=0;r=channels.run(1);CHECK(r.reason==Stop::budget&&r.retired==1&&s.pc==4&&s.gpr[rt]==(Spu::Quad{wanted,0,0,0})&&channels.signal_count(index)==0u&&!channels.host_peek_signal(index)&&channels.signal_count(1-index)==1u);
        for(unsigned i=0;i<128;++i)if(i!=rt)CHECK(s.gpr[i]==initial.gpr[i]);
        CHECK(s.floating_status()==initial.floating_status()&&s.local.flat_bytes_equal(initial.local)&&ram.flat_bytes_equal(initial_ram)&&channels.counters().gets==0&&channels.counters().puts==0);
        r=channels.run(1);CHECK(r.reason==Stop::budget&&r.retired==1&&s.gpr[rt]==(Spu::Quad{0,0,0,0})&&channels.signal_count(index)==0u);
        s.pc=0;const auto prior=s;r=channels.run(1);CHECK(r.reason==Stop::channel_wait&&!r.retired&&s.pc==prior.pc&&s.gpr==prior.gpr&&channels.signal_count(index)==0u);
        CHECK(channels.host_write_signal(index,0)&&channels.signal_count(index)==1u&&channels.host_peek_signal(index)==0u);r=channels.run(1);CHECK(r.reason==Stop::budget&&r.retired==1&&s.gpr[rt]==(Spu::Quad{0,0,0,0})&&channels.signal_count(index)==0u);
        CHECK(!channels.host_write_signal(2,123)&&!channels.signal_count(2)&&!channels.host_peek_signal(2));++cases;
    }
    {Spu s;Memory ram(128);try{MfcChannels bad(ram,s,SignalNotificationProfile{4});CHECK(false);}catch(const std::invalid_argument&){}MfcChannels baseline(ram,s);CHECK(!baseline.host_write_signal(0,1)&&!baseline.signal_count(0));++cases;}
    for(auto opcode:{ins(0x10d,3,16),ins(0x00d,3,29),ins(0x10d,3,28),ins(0x10d,3,3)}){Spu s;s.local=Memory(128);Memory ram(128);MfcChannels channels(ram,s,SignalNotificationProfile{0});s.local.write(0,4,opcode);CHECK(channels.host_write_signal(0,0x1234));const auto before=s;const auto r=channels.run(1);CHECK(r.reason==Stop::channel_fault&&!r.retired&&s.pc==0&&s.gpr==before.gpr&&s.local.flat_bytes_equal(before.local)&&channels.host_peek_signal(0)==0x1234u&&channels.counters().gets==0&&channels.counters().puts==0);++cases;}
    std::cout<<"Signal-only SPU RDCH/RCHCNT modes: "<<cases<<" cases / "<<checks<<" checks (overwrite/OR, independent pending bit, zero value, blocking no retirement, unrelated channels disabled) PASS\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
