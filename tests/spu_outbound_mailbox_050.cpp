#include "cellseed/mfc.hpp"
#include <cstdint>
#include <deque>
#include <iostream>
#include <random>
#include <stdexcept>
using namespace cellseed;
using U=std::uint32_t;
using Q=Spu::Quad;
#define REQUIRE(e) do{if(!(e)){std::cerr<<"outbound mailbox check failed line "<<__LINE__<<'\n';throw std::runtime_error(#e);}}while(false)
constexpr U rd(unsigned ch,unsigned d){return 0x01a00000u|(ch<<7)|d;}
constexpr U count(unsigned ch,unsigned d){return 0x01e00000u|(ch<<7)|d;}
constexpr U wr(unsigned ch,unsigned d){return 0x21a00000u|(ch<<7)|d;}
void code(Spu& s,std::initializer_list<U> words){
    unsigned pc=0;for(auto w:words){s.local.write(pc,4,w);pc+=4;}
}
void fill(Spu& s){
    for(unsigned n=0;n<128;++n)s.gpr[n]={0xdeadbeefu+n,0x76543210u^n,n+2,n*3};
    s.gpr[7]={0x0f07,0x3f07,0x3f07,0x0f07};
    s.pc=0;s.local.write(0,4,0x77400380u);
    REQUIRE(s.step().reason==Stop::running&&s.floating_status()==s.gpr[7]);
    s.pc=0;
}
void same_memory(Memory& a,Memory& b){
    REQUIRE(a.size()==b.size());for(unsigned i=0;i<a.size();i+=4)REQUIRE(a.read(i,4)==b.read(i,4));
}
void strict_default(){
    Memory ram(64);Spu spu;fill(spu);
    code(spu,{count(28,3),wr(28,3)});
    MfcChannels channels(ram,spu),in_only(ram,spu,InboundMailboxProfile{4});
    const auto old=spu.gpr;const auto flags=spu.floating_status();auto mem=spu.local;
    REQUIRE(!channels.outbound_count()&&!channels.outbound_capacity()&&!channels.host_read_outbound());
    REQUIRE(!in_only.outbound_count()&&!in_only.outbound_capacity()&&!in_only.host_read_outbound());
    auto r=spu.run(1);REQUIRE(r.reason==Stop::unsupported&&r.retired==0&&spu.pc==0);
    r=channels.run(1);REQUIRE(r.reason==Stop::unsupported&&r.retired==0&&spu.pc==0);
    r=in_only.run(1);REQUIRE(r.reason==Stop::unsupported&&r.retired==0&&spu.pc==0);
    spu.pc=4;r=spu.run(1);REQUIRE(r.reason==Stop::channel_fault&&r.retired==0&&spu.pc==4&&r.detail==28);
    r=channels.run(1);REQUIRE(r.reason==Stop::channel_fault&&r.retired==0&&spu.pc==4&&channels.fault());
    REQUIRE(channels.fault()->kind==MfcFault::wrong_channel);
    r=in_only.run(1);REQUIRE(r.reason==Stop::channel_fault&&r.retired==0&&spu.pc==4&&in_only.fault());
    REQUIRE(in_only.fault()->kind==MfcFault::wrong_channel);
    REQUIRE(spu.gpr==old&&spu.floating_status()==flags);same_memory(spu.local,mem);
    for(unsigned bad:{0u,5u,0xffffffffu}){
        bool rejected=false;try{MfcChannels invalid(ram,spu,OutboundMailboxProfile{bad});}
        catch(const std::invalid_argument&){rejected=true;} REQUIRE(rejected);
        rejected=false;try{MfcChannels invalid(ram,spu,InboundMailboxProfile{4},OutboundMailboxProfile{bad});}
        catch(const std::invalid_argument&){rejected=true;} REQUIRE(rejected);
    }
    REQUIRE(spu.gpr==old&&spu.floating_status()==flags);same_memory(spu.local,mem);
}
void owned_guest_lifecycle(){
    Memory ram(64);Spu spu;fill(spu);
    spu.gpr[1]={0,1,2,3};spu.gpr[2]={0x89abcdefu,4,5,6};
    code(spu,{count(28,3),wr(28,1),count(28,4),wr(28,2),count(28,5),0x2123u});
    MfcChannels channels(ram,spu,OutboundMailboxProfile{1});
    const auto flags=spu.floating_status();auto mem=spu.local;auto old=spu.gpr;
    REQUIRE(channels.outbound_capacity()==1&&channels.outbound_count()==0&&!channels.inbound_capacity());
    REQUIRE(channels.host_write_inbound(123)==InboundWriteStatus::disabled);
    auto r=channels.run(100);
    old[3]={1,0,0,0};old[4]={};
    REQUIRE(r.reason==Stop::channel_wait&&r.retired==3&&r.pc==12&&r.opcode==wr(28,2)&&r.detail==28);
    REQUIRE(spu.pc==12&&spu.gpr==old&&spu.floating_status()==flags&&!channels.fault()&&channels.outbound_count()==1);
    r=channels.run(0);REQUIRE(r.reason==Stop::budget&&r.retired==0&&spu.pc==12);
    for(unsigned i=0;i<5;++i){
        r=channels.run(7);
        REQUIRE(r.reason==Stop::channel_wait&&r.retired==0&&r.pc==12&&spu.pc==12&&spu.gpr==old);
        REQUIRE(channels.outbound_count()==1&&!channels.fault());
    }
    // Real host read/ack: zero is present data, not empty.
    REQUIRE(channels.host_read_outbound()==0&&channels.outbound_count()==0);
    REQUIRE(!channels.host_read_outbound()&&spu.gpr==old&&spu.pc==12);
    r=channels.run(10);old[5]={};
    REQUIRE(r.reason==Stop::signal&&r.retired==3&&r.pc==20&&r.detail==0x2123&&spu.pc==24);
    REQUIRE(channels.outbound_count()==1&&spu.gpr==old&&spu.floating_status()==flags&&!channels.fault());
    REQUIRE(channels.host_read_outbound()==0x89abcdefu&&channels.outbound_count()==0);
    REQUIRE(!channels.host_read_outbound());same_memory(spu.local,mem);
}
unsigned queue_oracle(){
    std::mt19937 rng(500028);unsigned checks=0;
    for(unsigned capacity=1;capacity<=4;++capacity){
        Memory ram(64);Spu spu;spu.local=Memory(64);fill(spu);
        ram.write(0,4,0xbadf00du);auto ram_before=ram;
        MfcChannels channels(ram,spu,OutboundMailboxProfile{capacity});
        std::deque<U> expected;const auto flags=spu.floating_status();
        for(unsigned n=0;n<4096;++n){
            const auto operation=rng()%3;const unsigned d=n%128;
            if(operation==0){
                const auto old=spu.gpr;const auto value=channels.host_read_outbound();
                if(expected.empty())REQUIRE(!value);
                else {REQUIRE(value==expected.front());expected.pop_front();}
                REQUIRE(spu.gpr==old);
            }else{
                spu.pc=0;const U word=operation==1?count(28,d):wr(28,d);
                if(operation==2){
                    const U datum=n%17==0?0:static_cast<U>(rng());
                    spu.gpr[d]={datum,~datum,datum+1,datum-1};
                }
                const auto old=spu.gpr;
                spu.local.write(0,4,word);auto ls=spu.local;
                auto want=old;
                const auto r=channels.run(1);
                const bool blocked=operation==2&&expected.size()==capacity;
                if(blocked){
                    REQUIRE(r.reason==Stop::channel_wait&&r.retired==0&&r.pc==0&&r.opcode==word&&r.detail==28&&spu.pc==0);
                }else{
                    if(operation==1)want[d]={capacity-static_cast<U>(expected.size()),0,0,0};
                    else expected.push_back(old[d][0]);
                    REQUIRE(r.reason==Stop::budget&&r.retired==1&&r.pc==4&&r.opcode==0&&spu.pc==4);
                }
                REQUIRE(spu.gpr==want&&!channels.fault());same_memory(spu.local,ls);
            }
            REQUIRE(channels.outbound_count()==expected.size()&&channels.outbound_capacity()==capacity);
            REQUIRE(spu.floating_status()==flags);same_memory(ram,ram_before);
            ++checks;
        }
    }
    return checks;
}
void bidirectional_host_lifecycle(){
    Memory ram(64);Spu spu;fill(spu);spu.gpr[1]={0xabcdef01u,0x2222u,0,0};
    code(spu,{wr(28,1),rd(29,3),count(28,4),count(29,5),0x2123u});
    MfcChannels ch(ram,spu,InboundMailboxProfile{2},OutboundMailboxProfile{1});
    auto old=spu.gpr;auto ls=spu.local;const auto flags=spu.floating_status();
    auto r=ch.run(100);
    REQUIRE(r.reason==Stop::channel_wait&&r.retired==1&&r.detail==29&&spu.pc==4&&spu.gpr==old);
    REQUIRE(ch.outbound_count()==1&&ch.inbound_count()==0);
    REQUIRE(ch.host_read_outbound()==0xabcdef01u&&ch.outbound_count()==0);
    r=ch.run(100);REQUIRE(r.reason==Stop::channel_wait&&r.retired==0&&spu.pc==4);
    // Host separately chooses a real response; drain never auto-produces it.
    REQUIRE(ch.host_write_inbound(0x456789abu)==InboundWriteStatus::accepted);
    r=ch.run(100);old[3]={0x456789abu,0,0,0};old[4]={1,0,0,0};old[5]={};
    REQUIRE(r.reason==Stop::signal&&r.retired==4&&spu.gpr==old&&spu.floating_status()==flags);
    REQUIRE(ch.inbound_count()==0&&ch.outbound_count()==0);same_memory(spu.local,ls);
}
void refused_directions_and_isolation(){
    Memory ram(64),other_ram(64);Spu spu,other;fill(spu);fill(other);
    MfcChannels ch(ram,spu,OutboundMailboxProfile{4}),other_ch(other_ram,other,OutboundMailboxProfile{1});
    code(spu,{count(30,3),count(28,3)|(1u<<14),wr(28,3)|(1u<<20),rd(28,3),wr(30,3),wr(28,3)});
    code(other,{wr(28,3)});
    auto old=spu.gpr;const auto flags=spu.floating_status();auto mem=spu.local;
    for(unsigned n=0;n<5;++n){
        spu.pc=4*n;const auto r=ch.run(1);
        REQUIRE(r.reason==(n<3?Stop::unsupported:Stop::channel_fault)&&r.retired==0&&spu.pc==4*n);
        REQUIRE(spu.gpr==old&&spu.floating_status()==flags&&ch.outbound_count()==0);
    }
    same_memory(spu.local,mem);
    REQUIRE(other_ch.run(1).reason==Stop::budget&&other_ch.outbound_count()==1&&ch.outbound_count()==0);
    REQUIRE(other_ch.host_read_outbound()==other.gpr[3][0]);
    spu.pc=20;REQUIRE(ch.run(1).reason==Stop::budget&&ch.outbound_count()==1&&!ch.fault());
    REQUIRE(ch.host_read_outbound()==old[3][0]&&ch.outbound_count()==0);
}
int main()try{
    strict_default();owned_guest_lifecycle();const auto n=queue_oracle();bidirectional_host_lifecycle();refused_directions_and_isolation();
    std::cout<<"SPU outbound mailbox: 5/5 lifecycle groups, "<<n<<" FIFO oracle operations, explicit host drain/ack and full wait, strict default unchanged\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
