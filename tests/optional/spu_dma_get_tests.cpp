/* SPDX-License-Identifier: MIT
  One 32-byte GET only, from owned first mapping to private flat LS. */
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
    if(mailbox){switch(profile){case 0:p=std::make_unique<MfcChannels>(m,s,SignalUserEventMailboxProfile{0});break;case 1:p=std::make_unique<MfcChannels>(m,s,SignalUserEventMailboxProfile{0},OwnedMappedDmaSetupProfile{});break;default:p=std::make_unique<MfcChannels>(m,s,SignalUserEventMailboxProfile{0},OwnedMappedDmaGetProfile{});}}
    else{switch(profile){case 0:p=std::make_unique<MfcChannels>(m,s,SignalNotificationProfile{0});break;case 1:p=std::make_unique<MfcChannels>(m,s,SignalNotificationProfile{0},OwnedMappedDmaSetupProfile{});break;default:p=std::make_unique<MfcChannels>(m,s,SignalNotificationProfile{0},OwnedMappedDmaGetProfile{});}}
 }
 void stage(int skip=-1){for(unsigned i=0;i<5;++i){if(int(i)==skip)continue;s.local.write(s.pc,4,wr(16+i,3));s.gpr[3][0]=args[i];auto r=p->run(1);CHECK(r.reason==Stop::budget&&r.retired==1);}}
 void refuse(W word,MfcFault kind,DmaStatus status=DmaStatus::ok){s.local.write(s.pc,4,wr(21,3));s.gpr[3][0]=word;auto before=s.local;auto src=snapshot(m,Memory::mmapper_map_base,Memory::mmapper_object_bytes);auto regs=s.gpr;auto pc=s.pc;auto latches=p->owned_mapped_dma_setup_state();auto complete=p->owned_mapped_get_completed_tags();auto gets=p->counters().gets;auto r=p->run(1);CHECK(r.reason==Stop::channel_fault&&!r.retired&&s.pc==pc&&p->fault()->kind==kind&&p->fault()->dma_status==status&&s.gpr==regs&&s.local.flat_bytes_equal(before)&&snapshot(m,Memory::mmapper_map_base,Memory::mmapper_object_bytes)==src&&p->owned_mapped_dma_setup_state()==latches&&p->owned_mapped_get_completed_tags()==complete&&p->counters().gets==gets&&!p->counters().puts);bytes+=s.local.size()+src.size();++cases;}
 void success(){s.local.write(s.pc,4,wr(21,3));s.gpr[3][0]=0x40;auto before=s.local;auto src=snapshot(m,Memory::mmapper_map_base,Memory::mmapper_object_bytes);auto regs=s.gpr;auto pc=s.pc;std::array<std::uint8_t,32> data{};for(unsigned i=0;i<32;++i)data[i]=src[args[2]-Memory::mmapper_map_base+i];before.copy(args[0],data);CHECK(p->run(1).reason==Stop::budget&&s.pc==pc+4&&s.gpr==regs&&s.local.flat_bytes_equal(before)&&snapshot(m,Memory::mmapper_map_base,Memory::mmapper_object_bytes)==src&&p->owned_mapped_dma_setup_state()==MfcDmaSetupState{}&&p->owned_mapped_get_completed_tags()==2u&&p->counters().gets==1&&!p->counters().puts);bytes+=s.local.size()+src.size();++cases;}
 void status_refusal(){for(unsigned ch:{22u,23u,24u})for(bool read:{false,true}){s.pc=0x40;s.local.write(s.pc,4,read?rd(ch,3):wr(ch,3));s.gpr[3][0]=2;auto regs=s.gpr;auto before=s.local;auto r=p->run(1);CHECK(r.reason==Stop::channel_fault&&!r.retired&&s.pc==0x40&&p->fault()->kind==MfcFault::wrong_channel&&s.gpr==regs&&s.local.flat_bytes_equal(before)&&p->owned_mapped_get_completed_tags()==2u);bytes+=s.local.size();++cases;}}
};
int main(int argc,char** argv){CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};constexpr W M=Memory::mmapper_map_base;const Args a{0xd70,0,M+64,32,1};
 for(bool mb:{false,true}){
    {Harness h(b,mb,1,a);h.stage();h.refuse(0x40,MfcFault::wrong_channel);}
    {Harness h(b,mb,2,a);h.stage();h.success();h.status_refusal();h.refuse(0x40,MfcFault::unsupported_command);}
    {auto end=a;end[0]=Spu::local_size-32;end[2]=M+Memory::mmapper_object_bytes-32;Harness h(b,mb,2,end);h.stage();h.success();}
 }
 for(int skip=0;skip<5;++skip){Harness h(b,false,2,a);h.stage(skip);h.refuse(0x40,MfcFault::missing_parameter);}
 for(W cmd:{0x20u,0x41u,0u}){Harness h(b,true,2,a);h.stage();h.refuse(cmd,MfcFault::unsupported_command);}
 for(auto [i,val,status]:std::array<std::tuple<unsigned,W,DmaStatus>,10>{{{0,0xd71,DmaStatus::bad_alignment},{0,Spu::local_size,DmaStatus::local_range},{0,Spu::local_size-16,DmaStatus::local_range},{1,1,DmaStatus::ram_range},{2,M+65,DmaStatus::bad_alignment},{2,M-32,DmaStatus::ram_range},{2,M+Memory::mmapper_object_bytes-16,DmaStatus::ram_range},{2,0xfffffff0,DmaStatus::ram_range},{3,16,DmaStatus::bad_size},{3,64,DmaStatus::bad_size}}}){auto x=a;x[i]=val;Harness h(b,true,2,x);h.stage();h.refuse(0x40,MfcFault::dma_error,status);}
 {auto x=a;x[4]=0;Harness h(b,true,2,x);h.stage();h.refuse(0x40,MfcFault::bad_tag_id);}
 {Harness h(b,true,2,a);h.stage();h.s.local=Memory(128);h.s.pc=0;h.refuse(0x40,MfcFault::dma_error,DmaStatus::local_range);}
 {Harness h(b,true,2,a);h.stage();auto ls=h.s.local;auto state=h.p->owned_mapped_dma_setup_state();CHECK(h.m.unmap_single_mmapper_object(M));h.s.local.write(h.s.pc,4,wr(21,3));ls.write(h.s.pc,4,wr(21,3));h.s.gpr[3][0]=0x40;CHECK(h.p->run(1).reason==Stop::channel_fault&&h.p->fault()->kind==MfcFault::dma_error&&h.p->owned_mapped_get_completed_tags()==0u&&h.p->owned_mapped_dma_setup_state()==state&&h.s.local.flat_bytes_equal(ls));bytes+=ls.size();++cases;}
 std::cout<<"Owned mapped GET32 cases="<<cases<<" checks="<<checks<<" whole LS/source byte comparisons="<<bytes<<" PASS; one real copied tag1, no guest tag status or PUT\n";
}
