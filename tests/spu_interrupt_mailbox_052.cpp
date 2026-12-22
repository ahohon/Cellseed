#include "cellseed/mfc.hpp"
#include <cstdint>
#include <deque>
#include <iostream>
#include <random>
#include <stdexcept>
using namespace cellseed;
using U=std::uint32_t;
using Q=Spu::Quad;
#define REQUIRE(e) do{if(!(e)){std::cerr<<"interrupt mailbox check failed line "<<__LINE__<<'\n';throw std::runtime_error(#e);}}while(false)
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
    code(spu,{count(30,3),wr(30,3)});
    MfcChannels channels(ram,spu),ordinary(ram,spu,InboundMailboxProfile{4},OutboundMailboxProfile{4});
    auto old=spu.gpr;auto flags=spu.floating_status();auto mem=spu.local;
    for(auto* c:{&channels,&ordinary}){
        REQUIRE(!c->interrupt_outbound_count()&&!c->interrupt_outbound_capacity()&&!c->host_class2_mailbox_state());
        REQUIRE(!c->host_read_interrupt_outbound()&&!c->host_set_class2_mailbox_mask(true)&&!c->host_write_class2_mailbox_status(true));
        spu.pc=0;auto r=c->run(1);REQUIRE(r.reason==Stop::unsupported&&r.retired==0&&spu.pc==0);
        spu.pc=4;r=c->run(1);REQUIRE(r.reason==Stop::channel_fault&&r.retired==0&&spu.pc==4&&r.detail==30);
        REQUIRE(c->fault()&&c->fault()->kind==MfcFault::wrong_channel);
    }
    spu.pc=0;auto r=spu.run(1);REQUIRE(r.reason==Stop::unsupported&&r.retired==0&&spu.pc==0);
    spu.pc=4;r=spu.run(1);REQUIRE(r.reason==Stop::channel_fault&&r.retired==0&&spu.pc==4);
    REQUIRE(spu.gpr==old&&spu.floating_status()==flags);same_memory(spu.local,mem);
    for(unsigned bad:{0u,5u,0xffffffffu}){
        bool rejected=false;try{MfcChannels invalid(ram,spu,InterruptMailboxProfile{bad});}
        catch(const std::invalid_argument&){rejected=true;} REQUIRE(rejected);
        rejected=false;try{MfcChannels invalid(ram,spu,InboundMailboxProfile{4},OutboundMailboxProfile{4},InterruptMailboxProfile{bad});}
        catch(const std::invalid_argument&){rejected=true;} REQUIRE(rejected);
    }
}
void masked_level_lifecycle(){
    Memory ram(64);Spu spu;fill(spu);
    spu.gpr[1]={0,1,2,3};spu.gpr[2]={0x89abcdefu,4,5,6};spu.gpr[3]={0x12345678u,7,8,9};
    code(spu,{count(30,4),wr(30,1),wr(30,2),count(30,5),wr(30,3),count(30,6),0x2123u});
    MfcChannels ch(ram,spu,InterruptMailboxProfile{2});
    const auto flags=spu.floating_status();auto ls=spu.local;auto old=spu.gpr;
    REQUIRE(ch.interrupt_outbound_capacity()==2&&ch.interrupt_outbound_count()==0&&
            ch.host_class2_mailbox_state()==Class2MailboxState{});
    auto r=ch.run(100);old[4]={2,0,0,0};old[5]={};
    REQUIRE(r.reason==Stop::channel_wait&&r.retired==4&&r.pc==16&&r.opcode==wr(30,3)&&r.detail==30);
    REQUIRE(spu.pc==16&&spu.gpr==old&&spu.floating_status()==flags&&!ch.fault());
    REQUIRE(ch.interrupt_outbound_count()==2&&ch.host_class2_mailbox_state()==(Class2MailboxState{false,true,false,0}));
    // Masked write sets sticky status. Enabling mask raises one host-visible
    // request epoch, not an actual delivered interrupt.
    REQUIRE(ch.host_set_class2_mailbox_mask(true));
    REQUIRE(ch.host_class2_mailbox_state()==(Class2MailboxState{true,true,true,1}));
    for(unsigned i=0;i<3;++i){
        REQUIRE(ch.host_set_class2_mailbox_mask(false)&&ch.host_set_class2_mailbox_mask(true));
        REQUIRE(ch.host_class2_mailbox_state()==(Class2MailboxState{true,true,true,1}));
        r=ch.run(8);REQUIRE(r.reason==Stop::channel_wait&&r.retired==0&&spu.pc==16&&spu.gpr==old);
    }
    // W1C while queue nonempty, level reasserts; each status store
    // opens a new request epoch, including a zero bit store.
    REQUIRE(ch.host_write_class2_mailbox_status(true));
    REQUIRE(ch.host_class2_mailbox_state()==(Class2MailboxState{true,true,true,2}));
    REQUIRE(ch.host_write_class2_mailbox_status(false));
    REQUIRE(ch.host_class2_mailbox_state()==(Class2MailboxState{true,true,true,3}));
    // Host drain of genuine zero data acknowledges slot, not status.
    REQUIRE(ch.host_read_interrupt_outbound()==0&&ch.interrupt_outbound_count()==1);
    REQUIRE(ch.host_class2_mailbox_state()==(Class2MailboxState{true,true,true,3}));
    r=ch.run(1);REQUIRE(r.reason==Stop::budget&&r.retired==1&&spu.pc==20&&ch.interrupt_outbound_count()==2);
    REQUIRE(ch.host_read_interrupt_outbound()==0x89abcdefu&&ch.host_read_interrupt_outbound()==0x12345678u);
    REQUIRE(!ch.host_read_interrupt_outbound()&&ch.host_class2_mailbox_state()==(Class2MailboxState{true,true,true,3}));
    // Empty source, status sticky. A zero status write does not clear
    // pending bit but permits another eligible request.
    REQUIRE(ch.host_write_class2_mailbox_status(false));
    REQUIRE(ch.host_class2_mailbox_state()==(Class2MailboxState{true,true,true,4}));
    REQUIRE(ch.host_write_class2_mailbox_status(true));
    REQUIRE(ch.host_class2_mailbox_state()==(Class2MailboxState{true,false,false,4}));
    r=ch.run(10);old[6]={2,0,0,0};
    REQUIRE(r.reason==Stop::signal&&r.retired==2&&spu.gpr==old&&spu.floating_status()==flags);
    REQUIRE(ch.interrupt_outbound_count()==0);same_memory(spu.local,ls);
}
unsigned queue_and_irq_oracle(){
    std::mt19937 rng(520030);unsigned checks=0;
    for(unsigned capacity=1;capacity<=4;++capacity){
        Memory ram(64);Spu spu;spu.local=Memory(64);fill(spu);
        ram.write(0,4,0xbadf00du);auto ram_before=ram;
        MfcChannels ch(ram,spu,InterruptMailboxProfile{capacity});
        std::deque<U> expected;const auto flags=spu.floating_status();
        bool status=false,mask=false,issued=false;std::uint64_t requests=0;
        auto event=[&](){
            if(!expected.empty())status=true;
            if(status&&mask&&!issued){++requests;issued=true;}
        };
        for(unsigned n=0;n<4096;++n){
            const auto operation=rng()%6;const unsigned d=n%128;
            if(operation==0){
                const auto old=spu.gpr;const auto actual=ch.host_read_interrupt_outbound();
                if(expected.empty())REQUIRE(!actual);
                else {REQUIRE(actual==expected.front());expected.pop_front();}
                REQUIRE(spu.gpr==old);
            }else if(operation==1){
                const auto old=spu.gpr;mask=(rng()&1u)!=0;
                REQUIRE(ch.host_set_class2_mailbox_mask(mask));event();REQUIRE(spu.gpr==old);
            }else if(operation==2){
                const auto old=spu.gpr;const bool clear=(rng()&1u)!=0;
                REQUIRE(ch.host_write_class2_mailbox_status(clear));
                if(clear)status=false;
                issued=false;event();REQUIRE(spu.gpr==old);
            }else if(operation==3||operation==4){
                spu.pc=0;const U word=operation==3?count(30,d):wr(30,d);
                if(operation==4){
                    const U datum=n%17==0?0:static_cast<U>(rng());
                    spu.gpr[d]={datum,~datum,datum+1,datum-1};
                }
                const auto old=spu.gpr;
                spu.local.write(0,4,word);auto ls=spu.local;auto want=old;
                const auto r=ch.run(1);
                const bool blocked=operation==4&&expected.size()==capacity;
                if(blocked){
                    REQUIRE(r.reason==Stop::channel_wait&&r.retired==0&&r.pc==0&&r.opcode==word&&r.detail==30&&spu.pc==0);
                }else{
                    if(operation==3)want[d]={capacity-static_cast<U>(expected.size()),0,0,0};
                    else {expected.push_back(old[d][0]);event();}
                    REQUIRE(r.reason==Stop::budget&&r.retired==1&&r.pc==4&&r.opcode==0&&spu.pc==4);
                }
                REQUIRE(spu.gpr==want&&!ch.fault());same_memory(spu.local,ls);
            }
            // Host status read is nondestructive, match independent model.
            const Class2MailboxState want{mask,status,issued,requests};
            REQUIRE(ch.host_class2_mailbox_state()==want&&ch.host_class2_mailbox_state()==want);
            REQUIRE(ch.interrupt_outbound_count()==expected.size()&&ch.interrupt_outbound_capacity()==capacity);
            REQUIRE(spu.floating_status()==flags);same_memory(ram,ram_before);
            ++checks;
        }
    }
    return checks;
}
void combined_dsync_no_response(){
    Memory ram(64);Spu spu;fill(spu);
    spu.gpr[1]={11,2,3,4};spu.gpr[2]={22,5,6,7};
    code(spu,{wr(28,1),wr(30,2),0x00600000u,rd(29,3),0x2123u});
    MfcChannels ch(ram,spu,InboundMailboxProfile{4},OutboundMailboxProfile{1},InterruptMailboxProfile{1});
    auto old=spu.gpr;auto flags=spu.floating_status();auto ls=spu.local;
    REQUIRE(ch.host_set_class2_mailbox_mask(true));
    auto r=ch.run(100);
    REQUIRE(r.reason==Stop::channel_wait&&r.retired==2&&r.pc==8&&r.detail==28&&spu.gpr==old);
    REQUIRE(ch.outbound_count()==1&&ch.interrupt_outbound_count()==1&&ch.inbound_count()==0);
    REQUIRE(ch.host_class2_mailbox_state()==(Class2MailboxState{true,true,true,1}));
    REQUIRE(ch.host_read_outbound()==11&&ch.outbound_count()==0);
    r=ch.run(100);REQUIRE(r.reason==Stop::channel_wait&&r.retired==0&&r.pc==8&&r.detail==30);
    REQUIRE(ch.host_read_interrupt_outbound()==22&&ch.interrupt_outbound_count()==0);
    REQUIRE(ch.host_class2_mailbox_state()==(Class2MailboxState{true,true,true,1}));
    // DSYNC waits for real drain, not external interrupt handler's W1C.
    r=ch.run(100);REQUIRE(r.reason==Stop::channel_wait&&r.retired==1&&r.pc==12&&r.detail==29&&spu.gpr==old);
    REQUIRE(ch.host_write_class2_mailbox_status(true)&&ch.host_class2_mailbox_state()==(Class2MailboxState{true,false,false,1}));
    r=ch.run(100);REQUIRE(r.reason==Stop::channel_wait&&r.retired==0&&r.pc==12&&r.detail==29&&spu.gpr==old);
    REQUIRE(ch.inbound_count()==0&&spu.floating_status()==flags);same_memory(spu.local,ls);
}
void refused_directions_and_isolation(){
    Memory ram(64),other_ram(64);Spu spu,other;fill(spu);fill(other);
    MfcChannels ch(ram,spu,InterruptMailboxProfile{4}),other_ch(other_ram,other,InterruptMailboxProfile{1});
    code(spu,{count(30,3)|(1u<<14),wr(30,3)|(1u<<20),rd(30,3),wr(28,3),rd(0,3),wr(1,3),wr(30,3)});
    code(other,{wr(30,3)});
    auto old=spu.gpr;const auto flags=spu.floating_status();auto mem=spu.local;
    for(unsigned n=0;n<6;++n){
        spu.pc=4*n;const auto r=ch.run(1);
        REQUIRE(r.reason==(n<2?Stop::unsupported:Stop::channel_fault)&&r.retired==0&&spu.pc==4*n);
        REQUIRE(spu.gpr==old&&spu.floating_status()==flags&&ch.interrupt_outbound_count()==0);
        REQUIRE(ch.host_class2_mailbox_state()==Class2MailboxState{});
    }
    same_memory(spu.local,mem);
    REQUIRE(other_ch.host_set_class2_mailbox_mask(true));
    REQUIRE(other_ch.run(1).reason==Stop::budget&&other_ch.interrupt_outbound_count()==1&&ch.interrupt_outbound_count()==0);
    REQUIRE(other_ch.host_class2_mailbox_state()==(Class2MailboxState{true,true,true,1}));
    REQUIRE(ch.host_class2_mailbox_state()==Class2MailboxState{});
    REQUIRE(other_ch.host_read_interrupt_outbound()==other.gpr[3][0]);
    REQUIRE(other_ch.host_write_class2_mailbox_status(true));
    spu.pc=24;REQUIRE(ch.run(1).reason==Stop::budget&&ch.interrupt_outbound_count()==1&&!ch.fault());
    REQUIRE(ch.host_class2_mailbox_state()==(Class2MailboxState{false,true,false,0}));
    REQUIRE(ch.host_read_interrupt_outbound()==old[3][0]&&ch.interrupt_outbound_count()==0);
    REQUIRE(ch.host_write_class2_mailbox_status(true)&&ch.host_class2_mailbox_state()==Class2MailboxState{});
}
int main()try{
    strict_default();masked_level_lifecycle();const auto n=queue_and_irq_oracle();combined_dsync_no_response();refused_directions_and_isolation();
    std::cout<<"SPU interrupt mailbox: 5/5 lifecycle groups, "<<n<<" FIFO/M-mask/W1C/request oracle operations, explicit privileged drain, no delivered IRQ, strict default unchanged\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
