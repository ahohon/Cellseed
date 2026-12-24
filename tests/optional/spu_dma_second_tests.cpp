/* SPDX-License-Identifier: MIT
  Separate 2-epoch GET32/GET16 and true completed tag1 queries. */
#include "cellseed/elf.hpp"
#include "cellseed/mfc.hpp"
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <tuple>
using namespace cellseed;using U=std::uint64_t;using W=std::uint32_t;
U checks=0,cases=0,bytes=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<__LINE__<<": " #x "\n";std::abort();}}while(false)
constexpr W wr(unsigned ch,unsigned reg){return 0x21a00000u|(ch<<7)|reg;}
constexpr W rd(unsigned ch,unsigned reg){return 0x01a00000u|(ch<<7)|reg;}
std::vector<std::uint8_t> snapshot(const Memory&m,U a,U n){std::vector<std::uint8_t> v(n);for(U i=0;i<n;++i)v[i]=std::uint8_t(m.read(a+i,1));return v;}
using Args=std::array<W,5>;
struct Harness {
 Memory m; Spu s; std::unique_ptr<MfcChannels> p; Args args;
 explicit Harness(std::span<const std::uint8_t>b,bool mailbox,unsigned profile,Args a):m(1u<<25),args(a){
    auto e=load_elf(b,m,{false,true,false,true,true});CHECK(e&&e.tls&&m.map_main_stack(Memory::stack_bytes));CHECK(m.prepare_sparse_initial_tls(e.tls->va,e.tls->filesz,e.tls->memsz));CHECK(m.allocate_mmapper_object(Memory::mmapper_object_bytes)&&m.map_mmapper_object(Memory::mmapper_map_base));
    for(unsigned i=0;i<32;++i){m.write(Memory::mmapper_map_base+64+i,1,(i*17u+37u)&255u);m.write(Memory::mmapper_map_base+Memory::mmapper_object_bytes-32+i,1,(i*11u+91u)&255u);}
    if(mailbox){switch(profile){case 0:p=std::make_unique<MfcChannels>(m,s,SignalUserEventMailboxProfile{0});break;case 1:p=std::make_unique<MfcChannels>(m,s,SignalUserEventMailboxProfile{0},OwnedMappedDmaSetupProfile{});break;case 2:p=std::make_unique<MfcChannels>(m,s,SignalUserEventMailboxProfile{0},OwnedMappedDmaGetProfile{});break;case 3:p=std::make_unique<MfcChannels>(m,s,SignalUserEventMailboxProfile{0},OwnedMappedDmaTagProfile{});break;default:p=std::make_unique<MfcChannels>(m,s,SignalUserEventMailboxProfile{0},OwnedMappedDmaSecondGetProfile{});}}
    else{switch(profile){case 0:p=std::make_unique<MfcChannels>(m,s,SignalNotificationProfile{0});break;case 1:p=std::make_unique<MfcChannels>(m,s,SignalNotificationProfile{0},OwnedMappedDmaSetupProfile{});break;case 2:p=std::make_unique<MfcChannels>(m,s,SignalNotificationProfile{0},OwnedMappedDmaGetProfile{});break;case 3:p=std::make_unique<MfcChannels>(m,s,SignalNotificationProfile{0},OwnedMappedDmaTagProfile{});break;default:p=std::make_unique<MfcChannels>(m,s,SignalNotificationProfile{0},OwnedMappedDmaSecondGetProfile{});}}
 }
 void stage(int skip=-1){for(unsigned i=0;i<5;++i){if(int(i)==skip)continue;s.local.write(s.pc,4,wr(16+i,3));s.gpr[3][0]=args[i];auto r=p->run(1);CHECK(r.reason==Stop::budget&&r.retired==1);}}
 void refuse(W word,MfcFault kind,DmaStatus status=DmaStatus::ok){s.local.write(s.pc,4,wr(21,3));s.gpr[3][0]=word;auto before=s.local;auto src=snapshot(m,Memory::mmapper_map_base,Memory::mmapper_object_bytes);auto regs=s.gpr;auto pc=s.pc;auto latches=p->owned_mapped_dma_setup_state();auto complete=p->owned_mapped_get_completed_tags();auto gets=p->counters().gets;auto ts=p->owned_mapped_tag_state();auto r=p->run(1);CHECK(r.reason==Stop::channel_fault&&!r.retired&&s.pc==pc&&p->fault()->kind==kind&&p->fault()->dma_status==status&&s.gpr==regs&&s.local.flat_bytes_equal(before)&&snapshot(m,Memory::mmapper_map_base,Memory::mmapper_object_bytes)==src&&p->owned_mapped_dma_setup_state()==latches&&p->owned_mapped_tag_state()==ts&&p->owned_mapped_get_completed_tags()==complete&&p->counters().gets==gets&&!p->counters().puts);bytes+=s.local.size()+src.size();++cases;}
 void success(){s.local.write(s.pc,4,wr(21,3));s.gpr[3][0]=0x40;auto before=s.local;auto src=snapshot(m,Memory::mmapper_map_base,Memory::mmapper_object_bytes);auto regs=s.gpr;auto pc=s.pc;auto gets=p->counters().gets;auto state=p->owned_mapped_tag_state();CHECK(args[3]==16||args[3]==32);std::array<std::uint8_t,32> data{};for(unsigned i=0;i<args[3];++i)data[i]=src[args[2]-Memory::mmapper_map_base+i];before.copy(args[0],std::span<const std::uint8_t>(data).first(args[3]));CHECK(p->run(1).reason==Stop::budget&&s.pc==pc+4&&s.gpr==regs&&s.local.flat_bytes_equal(before)&&snapshot(m,Memory::mmapper_map_base,Memory::mmapper_object_bytes)==src&&p->owned_mapped_dma_setup_state()==MfcDmaSetupState{}&&p->owned_mapped_get_completed_tags()==2u&&p->counters().gets==gets+1&&!p->counters().puts&&p->owned_mapped_tag_state()==state);bytes+=s.local.size()+src.size();++cases;}
 void channel_refuse(unsigned ch,W val,bool read,MfcFault kind,DmaStatus status=DmaStatus::ok){s.pc=0x40;s.local.write(s.pc,4,read?rd(ch,3):wr(ch,3));s.gpr[3][0]=val;auto old=s.gpr;auto before=s.local;auto t=p->owned_mapped_tag_state();auto completed=p->owned_mapped_get_completed_tags();auto gets=p->counters().gets;auto src=snapshot(m,Memory::mmapper_map_base,Memory::mmapper_object_bytes);auto r=p->run(1);CHECK(r.reason==Stop::channel_fault&&!r.retired&&s.pc==0x40&&p->fault()->kind==kind&&p->fault()->dma_status==status&&s.gpr==old&&s.local.flat_bytes_equal(before)&&snapshot(m,Memory::mmapper_map_base,Memory::mmapper_object_bytes)==src&&p->owned_mapped_tag_state()==t&&p->owned_mapped_get_completed_tags()==completed&&p->counters().gets==gets&&!p->counters().puts);bytes+=s.local.size()+src.size();++cases;}
 void channel_admit(unsigned ch,W val,bool read,MfcOwnedMappedTagState expected){s.pc=0x40;s.local.write(s.pc,4,read?rd(ch,3):wr(ch,3));s.gpr[3]={val,11,22,33};auto old=s.gpr;auto gets=p->counters().gets;if(read)old[3]={2,0,0,0};auto before=s.local;auto src=snapshot(m,Memory::mmapper_map_base,Memory::mmapper_object_bytes);auto r=p->run(1);CHECK(r.reason==Stop::budget&&r.retired==1&&s.pc==0x44&&s.gpr==old&&s.local.flat_bytes_equal(before)&&snapshot(m,Memory::mmapper_map_base,Memory::mmapper_object_bytes)==src&&p->owned_mapped_tag_state()==expected&&p->owned_mapped_get_completed_tags()==2u&&p->counters().gets==gets&&!p->counters().puts);bytes+=s.local.size()+src.size();++cases;}

};
int main(int argc,char** argv){CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};constexpr W M=Memory::mmapper_map_base;const Args a{0xd70,0,M+64,32,1},second{0x3ffc0,0,M+80,16,1};
 auto query=[](Harness& h,unsigned epoch){h.channel_admit(22,2,false,{2,std::nullopt,epoch-1});h.channel_admit(23,2,false,{2,2,epoch-1});h.channel_admit(24,0,true,{2,std::nullopt,epoch});};
 auto first=[&](Harness& h){h.stage();h.success();query(h,1);};
 for(bool mb:{false,true}){
  {Harness h(b,mb,3,a);first(h);h.args=second;h.stage();h.refuse(0x40,MfcFault::unsupported_command);}
  {Harness h(b,mb,4,second);h.stage();h.refuse(0x40,MfcFault::dma_error,DmaStatus::bad_size);}
  {Harness h(b,mb,4,a);h.stage();h.success();h.args=second;h.stage();h.refuse(0x40,MfcFault::unsupported_command);h.channel_admit(22,2,false,{2,std::nullopt,0});h.channel_admit(23,2,false,{2,2,0});h.refuse(0x40,MfcFault::unsupported_command);h.channel_admit(24,0,true,{2,std::nullopt,1});h.success();query(h,2);h.channel_refuse(24,0,true,MfcFault::no_status);h.channel_refuse(23,2,false,MfcFault::no_status);h.stage();h.refuse(0x40,MfcFault::unsupported_command);h.refuse(0x20,MfcFault::unsupported_command);}
  {Harness h(b,mb,4,a);first(h);h.args={Spu::local_size-16,0,M+Memory::mmapper_object_bytes-16,16,1};h.stage();h.success();query(h,2);}
  for(const auto& [bad,status]:std::array<std::pair<Args,DmaStatus>,8>{{
      {{0x3ffc0,0,M+80,32,1},DmaStatus::bad_size},{{0x3ffc0,0,M+80,0,1},DmaStatus::bad_size},
      {{0x3ffc1,0,M+80,16,1},DmaStatus::bad_alignment},{{0x3ffc0,0,M+81,16,1},DmaStatus::bad_alignment},
      {{0x40000,0,M+80,16,1},DmaStatus::local_range},{{0x3ffc0,1,M+80,16,1},DmaStatus::ram_range},
      {{0x3ffc0,0,M+Memory::mmapper_object_bytes,16,1},DmaStatus::ram_range},{{0x3ffc0,0,M-16,16,1},DmaStatus::ram_range}}}){
    Harness h(b,mb,4,a);first(h);h.args=bad;h.stage();h.refuse(0x40,MfcFault::dma_error,status);
  }
  {Harness h(b,mb,4,a);first(h);h.args=second;h.args[4]=2;h.stage();h.refuse(0x40,MfcFault::bad_tag_id);}
  for(int missing=0;missing<5;++missing){Harness h(b,mb,4,a);first(h);h.args=second;h.stage(missing);h.refuse(0x40,MfcFault::missing_parameter);}
  {Harness h(b,mb,4,a);first(h);h.args=second;h.stage();h.refuse(0x20,MfcFault::unsupported_command);h.success();query(h,2);}
 }
 {Harness h(b,true,4,a);first(h);h.args=second;h.stage();CHECK(h.m.unmap_single_mmapper_object(M));h.s.local.write(h.s.pc,4,wr(21,3));h.s.gpr[3][0]=0x40;auto ls=h.s.local;auto old=h.s.gpr;auto state=h.p->owned_mapped_tag_state();auto latch=h.p->owned_mapped_dma_setup_state();auto pc=h.s.pc;auto r=h.p->run(1);CHECK(r.reason==Stop::channel_fault&&!r.retired&&h.s.pc==pc&&h.p->fault()->kind==MfcFault::dma_error&&h.p->fault()->dma_status==DmaStatus::ram_range&&h.s.gpr==old&&h.s.local.flat_bytes_equal(ls)&&h.p->owned_mapped_tag_state()==state&&h.p->owned_mapped_dma_setup_state()==latch&&h.p->counters().gets==1);bytes+=ls.size();++cases;}
 std::cout<<"Owned mapped two GET epochs cases="<<cases<<" checks="<<checks<<" whole LS/source byte comparisons="<<bytes<<" PASS; GET32 then GET16 after actual consumed ALL status, no PUT/third transfer\n";
}
