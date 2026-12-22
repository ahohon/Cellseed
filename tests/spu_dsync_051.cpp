#include "cellseed/mfc.hpp"
#include <cstdint>
#include <iostream>
#include <stdexcept>
using namespace cellseed;
using U=std::uint32_t;
using Q=Spu::Quad;
#define REQUIRE(e) do{if(!(e)){std::cerr<<"DSYNC check failed line "<<__LINE__<<'\n';throw std::runtime_error(#e);}}while(false)
constexpr U rd(unsigned ch,unsigned d){return 0x01a00000u|(ch<<7)|d;}
constexpr U wr(unsigned ch,unsigned d){return 0x21a00000u|(ch<<7)|d;}
constexpr U store(unsigned rt,unsigned ra){return 0x24000000u|(ra<<7)|rt;}
constexpr U load(unsigned rt,unsigned ra){return 0x34000000u|(ra<<7)|rt;}
constexpr U dsync=0x00600000u;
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
void strict_default_and_controls(){
    Memory ram(64);Spu spu;fill(spu);
    code(spu,{dsync});
    MfcChannels channels(ram,spu),in_only(ram,spu,InboundMailboxProfile{4});
    auto old=spu.gpr;auto flags=spu.floating_status();auto mem=spu.local;
    auto r=spu.run(1);REQUIRE(r.reason==Stop::unsupported&&r.retired==0&&spu.pc==0);
    r=channels.run(1);REQUIRE(r.reason==Stop::unsupported&&r.retired==0&&spu.pc==0);
    r=in_only.run(1);REQUIRE(r.reason==Stop::unsupported&&r.retired==0&&spu.pc==0);
    REQUIRE(spu.gpr==old&&spu.floating_status()==flags);same_memory(spu.local,mem);
    MfcChannels out(ram,spu,OutboundMailboxProfile{1});
    r=out.run(1);REQUIRE(r.reason==Stop::budget&&r.retired==1&&spu.pc==4);
    REQUIRE(spu.gpr==old&&spu.floating_status()==flags);same_memory(spu.local,mem);
    // Exact opcode only. All 21 otherwise ignored/reserved field bits
    // are intentionally rejected in this bounded subset; SYNC/SYNC.C
    // (different semantics) remain unsupported.
    for(unsigned b=0;b<21;++b){
        spu.pc=0;spu.local.write(0,4,dsync|(1u<<b));auto ls=spu.local;
        r=out.run(1);
        REQUIRE(r.reason==Stop::unsupported&&r.retired==0&&r.pc==0&&spu.pc==0&&spu.gpr==old);
        REQUIRE(spu.floating_status()==flags);same_memory(spu.local,ls);
    }
    for(U bad:{0x007fffffu,0x00400000u,0x00500000u}){
        spu.pc=0;spu.local.write(0,4,bad);auto ls=spu.local;
        r=out.run(1);
        REQUIRE(r.reason==Stop::unsupported&&r.retired==0&&spu.pc==0&&spu.gpr==old);
        REQUIRE(spu.floating_status()==flags);same_memory(spu.local,ls);
    }
}
void memory_dma_and_ack_barrier(){
    Memory ram(128);Spu spu;fill(spu);
    for(unsigned i=0;i<4;++i)ram.write(0x20+i*4,4,0x11111111u*(i+1));
    spu.gpr[1]={0x80,0,0,0};spu.gpr[2]={0x20,0,0,0};spu.gpr[3]={16,0,0,0};
    spu.gpr[4]={2,0,0,0};spu.gpr[5]={0x40,0,0,0};
    spu.gpr[10]={0x10203040u,0x50607080u,0x90a0b0c0u,0xd0e0f000u};
    spu.gpr[11]={0x90,0,0,0};spu.gpr[12]={0x89abcdefu,9,10,11};
    spu.gpr[13]={0x40,0,0,0};spu.gpr[14]={0x20,0,0,0};
    spu.gpr[15]={4,0,0,0};spu.gpr[16]={2,0,0,0};
    code(spu,{wr(16,1),wr(18,2),wr(19,3),wr(20,4),wr(21,5), // GET, complete
              store(10,11), // LS write
              wr(16,11),wr(18,13),wr(19,3),wr(20,4),wr(21,14), // PUT, complete
              wr(22,15),wr(23,16),wr(28,12),dsync,rd(24,17),load(18,11),0x2123u});
    MfcChannels channels(ram,spu,InboundMailboxProfile{4},OutboundMailboxProfile{1});
    const auto flags=spu.floating_status();auto old=spu.gpr;
    auto r=channels.run(100);
    REQUIRE(r.reason==Stop::channel_wait&&r.retired==14&&r.pc==56&&r.opcode==dsync&&r.detail==28);
    REQUIRE(spu.pc==56&&spu.gpr==old&&spu.floating_status()==flags&&!channels.fault());
    REQUIRE(channels.outbound_count()==1&&channels.inbound_count()==0&&channels.counters().gets==1&&channels.counters().puts==1);
    for(unsigned i=0;i<4;++i){
        REQUIRE(spu.local.read(0x80+i*4,4)==ram.read(0x20+i*4,4));
        REQUIRE(spu.local.read(0x90+i*4,4)==old[10][i]&&ram.read(0x40+i*4,4)==old[10][i]);
    }
    auto ls=spu.local;auto ram_before=ram;
    for(unsigned n=0;n<5;++n){
        r=channels.run(8);
        REQUIRE(r.reason==Stop::channel_wait&&r.retired==0&&r.pc==56&&spu.gpr==old);
        REQUIRE(spu.floating_status()==flags&&channels.outbound_count()==1&&!channels.fault());
        REQUIRE(channels.counters().gets==1&&channels.counters().puts==1);
        same_memory(spu.local,ls);same_memory(ram,ram_before);
    }
    REQUIRE(channels.host_read_outbound()==old[12][0]&&channels.outbound_count()==0);
    REQUIRE(!channels.host_read_outbound()&&channels.inbound_count()==0);
    r=channels.run(1);REQUIRE(r.reason==Stop::budget&&r.retired==1&&spu.pc==60);
    REQUIRE(spu.gpr==old&&spu.floating_status()==flags&&!channels.fault());
    same_memory(spu.local,ls);same_memory(ram,ram_before);
    REQUIRE(channels.counters().gets==1&&channels.counters().puts==1);
    // Unread completed tag status is not a pending transfer, remains readable.
    r=channels.run(10);old[17]={4,0,0,0};old[18]=old[10];
    REQUIRE(r.reason==Stop::signal&&r.retired==3&&r.pc==68&&r.detail==0x2123&&spu.pc==72);
    REQUIRE(spu.gpr==old&&spu.floating_status()==flags);
    same_memory(spu.local,ls);same_memory(ram,ram_before);
}
void inbound_queue_not_a_prior_access(){
    Memory ram(64);Spu spu;fill(spu);
    code(spu,{dsync,rd(29,3),0x2123u});
    MfcChannels ch(ram,spu,InboundMailboxProfile{4},OutboundMailboxProfile{1});
    auto old=spu.gpr;const auto flags=spu.floating_status();auto ls=spu.local;
    REQUIRE(ch.host_write_inbound(0x1234u)==InboundWriteStatus::accepted);
    auto r=ch.run(1);
    REQUIRE(r.reason==Stop::budget&&r.retired==1&&spu.pc==4&&ch.inbound_count()==1&&spu.gpr==old);
    r=ch.run(10);old[3]={0x1234u,0,0,0};
    REQUIRE(r.reason==Stop::signal&&r.retired==2&&ch.inbound_count()==0&&spu.gpr==old);
    REQUIRE(spu.floating_status()==flags);same_memory(spu.local,ls);
}
void multiple_outbound_pending(){
    Memory ram(64);Spu spu;fill(spu);
    spu.gpr[1][0]=11;spu.gpr[2][0]=22;
    code(spu,{wr(28,1),wr(28,2),dsync,0x2123u});
    MfcChannels ch(ram,spu,OutboundMailboxProfile{2});
    const auto old=spu.gpr;const auto flags=spu.floating_status();auto ls=spu.local;
    auto r=ch.run(8);
    REQUIRE(r.reason==Stop::channel_wait&&r.retired==2&&r.pc==8&&ch.outbound_count()==2);
    REQUIRE(ch.host_read_outbound()==11&&ch.outbound_count()==1);
    r=ch.run(8);REQUIRE(r.reason==Stop::channel_wait&&r.retired==0&&spu.pc==8&&spu.gpr==old);
    REQUIRE(ch.host_read_outbound()==22&&ch.outbound_count()==0);
    r=ch.run(8);REQUIRE(r.reason==Stop::signal&&r.retired==2&&r.pc==12&&spu.gpr==old);
    REQUIRE(spu.floating_status()==flags);same_memory(spu.local,ls);
}
int main()try{
    strict_default_and_controls();memory_dma_and_ack_barrier();inbound_queue_not_a_prior_access();multiple_outbound_pending();
    std::cout<<"SPU DSYNC: 4/4 bounded synchronization lifecycle groups, 24 unsupported encodings, synchronous LS/DMA and explicit outbound drain, strict default unchanged\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
