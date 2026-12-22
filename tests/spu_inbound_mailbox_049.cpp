#include "cellseed/mfc.hpp"
#include <cstdint>
#include <deque>
#include <iostream>
#include <random>
#include <stdexcept>
using namespace cellseed;
using U=std::uint32_t;
using Q=Spu::Quad;
#define REQUIRE(e) do{if(!(e)){std::cerr<<"inbound mailbox check failed line "<<__LINE__<<'\n';throw std::runtime_error(#e);}}while(false)
constexpr U rd(unsigned ch,unsigned d){return 0x01a00000u|(ch<<7)|d;}
constexpr U count(unsigned ch,unsigned d){return 0x01e00000u|(ch<<7)|d;}
constexpr U wr(unsigned ch,unsigned d){return 0x21a00000u|(ch<<7)|d;}
void code(Spu& s,std::initializer_list<U> words){
    unsigned pc=0;for(auto w:words){s.local.write(pc,4,w);pc+=4;}
}
void fill(Spu& s){
    for(unsigned n=0;n<128;++n)s.gpr[n]={0xdeadbeefu+n,0x76543210u^n,n+2,n*3};
    s.gpr[7]={0x0f07,0x3f07,0x3f07,0x0f07};
    s.pc=0;s.local.write(0,4,0x77400380u); // FSCRWR
    REQUIRE(s.step().reason==Stop::running&&s.floating_status()==s.gpr[7]);
    s.pc=0;
}
void same_memory(Memory& a,Memory& b){
    REQUIRE(a.size()==b.size());for(unsigned i=0;i<a.size();i+=4)REQUIRE(a.read(i,4)==b.read(i,4));
}
void strict_default(){
    Memory ram(64);Spu spu;fill(spu);
    code(spu,{count(29,3),rd(29,3)});
    MfcChannels channels(ram,spu);
    const auto old=spu.gpr;const auto flags=spu.floating_status();auto mem=spu.local;
    REQUIRE(!channels.inbound_count()&&!channels.inbound_capacity());
    REQUIRE(channels.host_write_inbound(123)==InboundWriteStatus::disabled);
    auto r=spu.run(1);REQUIRE(r.reason==Stop::unsupported&&r.retired==0&&spu.pc==0);
    r=channels.run(1);REQUIRE(r.reason==Stop::unsupported&&r.retired==0&&spu.pc==0);
    spu.pc=4;r=spu.run(1);REQUIRE(r.reason==Stop::channel_fault&&r.retired==0&&spu.pc==4&&r.detail==29);
    r=channels.run(1);REQUIRE(r.reason==Stop::channel_fault&&r.retired==0&&spu.pc==4&&channels.fault());
    REQUIRE(channels.fault()->kind==MfcFault::wrong_channel);
    REQUIRE(spu.gpr==old&&spu.floating_status()==flags);same_memory(spu.local,mem);
    for(unsigned bad:{0u,5u,0xffffffffu}){
        bool rejected=false;try{MfcChannels invalid(ram,spu,InboundMailboxProfile{bad});}
        catch(const std::invalid_argument&){rejected=true;} REQUIRE(rejected);
    }
    REQUIRE(spu.gpr==old&&spu.floating_status()==flags);same_memory(spu.local,mem);
}
void owned_guest_lifecycle(){
    Memory ram(64);Spu spu;fill(spu);
    code(spu,{count(29,3),rd(29,4),count(29,5),rd(29,6),count(29,8),0x2123u});
    MfcChannels channels(ram,spu,InboundMailboxProfile{2});
    const auto flags=spu.floating_status();auto mem=spu.local;auto old=spu.gpr;
    REQUIRE(channels.inbound_capacity()==2&&channels.inbound_count()==0);
    auto r=channels.run(100);
    old[3]={};REQUIRE(r.reason==Stop::channel_wait&&r.retired==1&&r.pc==4&&r.opcode==rd(29,4)&&r.detail==29);
    REQUIRE(spu.pc==4&&spu.gpr==old&&spu.floating_status()==flags&&!channels.fault());
    r=channels.run(0);REQUIRE(r.reason==Stop::budget&&r.retired==0&&spu.pc==4);
    for(unsigned i=0;i<5;++i){
        r=channels.run(7);
        REQUIRE(r.reason==Stop::channel_wait&&r.retired==0&&r.pc==4&&spu.pc==4&&spu.gpr==old);
        REQUIRE(channels.inbound_count()==0&&!channels.fault());
    }
    // Zero is a genuine message when explicitly enqueued, not a fake empty read.
    REQUIRE(channels.host_write_inbound(0)==InboundWriteStatus::accepted);
    REQUIRE(channels.host_write_inbound(0x89abcdefu)==InboundWriteStatus::accepted);
    REQUIRE(channels.host_write_inbound(0x12345678u)==InboundWriteStatus::full);
    REQUIRE(channels.inbound_count()==2&&spu.gpr==old&&spu.pc==4);
    r=channels.run(2);old[4]={};old[5]={1,0,0,0};
    REQUIRE(r.reason==Stop::budget&&r.retired==2&&spu.pc==12&&spu.gpr==old);
    REQUIRE(channels.inbound_count()==1);
    r=channels.run(10);old[6]={0x89abcdefu,0,0,0};old[8]={};
    REQUIRE(r.reason==Stop::signal&&r.retired==3&&r.pc==20&&r.detail==0x2123&&spu.pc==24);
    REQUIRE(channels.inbound_count()==0&&spu.gpr==old&&spu.floating_status()==flags&&!channels.fault());
    same_memory(spu.local,mem);
}
unsigned queue_oracle(){
    std::mt19937 rng(490013);unsigned checks=0;
    for(unsigned capacity=1;capacity<=4;++capacity){
        Memory ram(64);Spu spu;spu.local=Memory(64);fill(spu);
        ram.write(0,4,0xbadf00du);auto ram_before=ram;
        MfcChannels channels(ram,spu,InboundMailboxProfile{capacity});
        std::deque<U> expected;const auto flags=spu.floating_status();
        for(unsigned n=0;n<4096;++n){
            const auto operation=rng()%3;const unsigned d=n%128;
            const auto old=spu.gpr;
            if(operation==0){
                const U data=n%23==0?0:static_cast<U>(rng());
                const auto status=channels.host_write_inbound(data);
                if(expected.size()==capacity)REQUIRE(status==InboundWriteStatus::full);
                else {REQUIRE(status==InboundWriteStatus::accepted);expected.push_back(data);}
                REQUIRE(spu.gpr==old);
            }else{
                spu.pc=0;const U word=operation==1?count(29,d):rd(29,d);
                spu.local.write(0,4,word);auto ls=spu.local;
                auto want=old;
                const auto r=channels.run(1);
                const bool blocked=operation==2&&expected.empty();
                if(blocked){
                    REQUIRE(r.reason==Stop::channel_wait&&r.retired==0&&r.pc==0&&r.opcode==word&&r.detail==29&&spu.pc==0);
                }else{
                    const U value=operation==1?static_cast<U>(expected.size()):expected.front();
                    if(operation==2)expected.pop_front();
                    want[d]={value,0,0,0};
                    REQUIRE(r.reason==Stop::budget&&r.retired==1&&r.pc==4&&r.opcode==0&&spu.pc==4);
                }
                REQUIRE(spu.gpr==want&&!channels.fault());same_memory(spu.local,ls);
            }
            REQUIRE(channels.inbound_count()==expected.size()&&channels.inbound_capacity()==capacity);
            REQUIRE(spu.floating_status()==flags);same_memory(ram,ram_before);
            ++checks;
        }
    }
    return checks;
}
void refused_directions_and_isolation(){
    Memory ram(64),other_ram(64);Spu spu,other;fill(spu);fill(other);
    MfcChannels ch(ram,spu,InboundMailboxProfile{4}),other_ch(other_ram,other,InboundMailboxProfile{1});
    REQUIRE(ch.host_write_inbound(0xaabbccddu)==InboundWriteStatus::accepted);
    REQUIRE(other_ch.host_write_inbound(0x1234u)==InboundWriteStatus::accepted);
    code(spu,{count(28,3),count(29,3)|(1u<<14),rd(29,3)|(1u<<20),wr(29,3),rd(28,3),rd(29,3)});
    code(other,{rd(29,3)});
    auto old=spu.gpr;const auto flags=spu.floating_status();auto mem=spu.local;
    for(unsigned n=0;n<5;++n){
        spu.pc=4*n;const auto r=ch.run(1);
        REQUIRE(r.reason==(n<3?Stop::unsupported:Stop::channel_fault)&&r.retired==0&&spu.pc==4*n);
        REQUIRE(spu.gpr==old&&spu.floating_status()==flags&&ch.inbound_count()==1);
    }
    same_memory(spu.local,mem);
    REQUIRE(other_ch.run(1).reason==Stop::budget&&other.gpr[3]==(Q{0x1234u,0,0,0}));
    REQUIRE(other_ch.inbound_count()==0&&ch.inbound_count()==1);
    spu.pc=20;REQUIRE(ch.run(1).reason==Stop::budget&&spu.gpr[3]==(Q{0xaabbccddu,0,0,0}));
    REQUIRE(ch.inbound_count()==0&&!ch.fault());
}
int main()try{
    strict_default();owned_guest_lifecycle();const auto n=queue_oracle();refused_directions_and_isolation();
    std::cout<<"SPU inbound mailbox: 4/4 lifecycle groups, "<<n<<" FIFO oracle operations, explicit host write/wait/resume, strict default unchanged\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
