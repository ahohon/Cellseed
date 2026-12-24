/* SPDX-License-Identifier: MIT
  Tests parameter latches only. No command execution or mapped memory access is admitted by this profile. */
#include "cellseed/elf.hpp"
#include "cellseed/mfc.hpp"
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
using namespace cellseed;
using U=std::uint64_t;using W=std::uint32_t;
U checks=0,cases=0,bytes=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<__LINE__<<": " #x "\n";std::abort();}}while(false)
constexpr W wr(unsigned ch,unsigned reg){return 0x21a00000u|(ch<<7)|reg;}
constexpr W rd(unsigned ch,unsigned reg){return 0x01a00000u|(ch<<7)|reg;}
std::vector<std::uint8_t> snapshot(const Memory&m,U a,U n){std::vector<std::uint8_t> v(n);for(U i=0;i<n;++i)v[i]=std::uint8_t(m.read(a+i,1));return v;}
std::unique_ptr<MfcChannels> ports(Memory&m,Spu&s,bool mailbox,bool enable){if(mailbox){if(enable)return std::make_unique<MfcChannels>(m,s,SignalUserEventMailboxProfile{0},OwnedMappedDmaSetupProfile{});return std::make_unique<MfcChannels>(m,s,SignalUserEventMailboxProfile{0});}if(enable)return std::make_unique<MfcChannels>(m,s,SignalNotificationProfile{0},OwnedMappedDmaSetupProfile{});return std::make_unique<MfcChannels>(m,s,SignalNotificationProfile{0});}
int main(int argc,char** argv){CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};
  Memory m(1u<<25);auto e=load_elf(b,m,{false,true,false,true,true});CHECK(e&&e.tls&&m.map_main_stack(Memory::stack_bytes));CHECK(m.prepare_sparse_initial_tls(e.tls->va,e.tls->filesz,e.tls->memsz));CHECK(m.allocate_mmapper_object(Memory::mmapper_object_bytes));CHECK(m.map_mmapper_object(Memory::mmapper_map_base));
  for(unsigned i=0;i<32;++i){m.write(Memory::mmapper_map_base+64+i,1,(i*17u)&255u);}
  const auto original=snapshot(m,Memory::mmapper_map_base,Memory::mmapper_object_bytes);
  for(bool mb:{false,true})for(bool gate:{false,true}){
    Spu s;auto p=ports(m,s,mb,gate);auto expected=MfcDmaSetupState{};std::array<W,5> vals{0xd70,0,Memory::mmapper_map_base+64,32,1};
    for(unsigned ch=16;ch<=20;++ch){s.local.write((ch-16)*4,4,wr(ch,3));s.gpr[3]={vals[ch-16],0x1234,0xdeadbeef,0xffffffff};auto old=s.gpr;auto ls=snapshot(s.local,0,Spu::local_size);auto r=p->run(1);if(gate){switch(ch){case 16:expected.lsa=vals[0];break;case 17:expected.eah=vals[1];break;case 18:expected.eal=vals[2];break;case 19:expected.size=vals[3];break;case 20:expected.tag=vals[4];break;}CHECK(r.reason==Stop::budget&&r.retired==1&&s.pc==(ch-15)*4&&p->owned_mapped_dma_setup_state()==expected);}else{CHECK(r.reason==Stop::channel_fault&&!r.retired&&p->fault()->kind==MfcFault::wrong_channel&&!p->owned_mapped_dma_setup_state());s.pc+=4;}CHECK(s.gpr==old&&snapshot(s.local,0,Spu::local_size)==ls);CHECK(!p->counters().gets&&!p->counters().puts);bytes+=ls.size();++cases;}
    for(unsigned ch:{21u,22u,23u,24u})for(bool read:{false,true}){s.pc=0x40; s.local.write(s.pc,4,read?rd(ch,3):wr(ch,3));s.gpr[3][0]=0x40;auto old=s.gpr;auto ls=snapshot(s.local,0,Spu::local_size);auto r=p->run(1);CHECK(r.reason==Stop::channel_fault&&!r.retired&&s.pc==0x40&&p->fault()->kind==MfcFault::wrong_channel&&s.gpr==old&&snapshot(s.local,0,Spu::local_size)==ls);CHECK(!p->counters().gets&&!p->counters().puts);if(gate)CHECK(p->owned_mapped_dma_setup_state()==expected);bytes+=ls.size();++cases;}
    if(gate){s.pc=0x40;s.local.write(s.pc,4,wr(20,3));s.gpr[3][0]=32;auto r=p->run(1);CHECK(r.reason==Stop::channel_fault&&!r.retired&&p->fault()->kind==MfcFault::bad_tag_id&&p->owned_mapped_dma_setup_state()==expected);++cases;}
  }
  CHECK(snapshot(m,Memory::mmapper_map_base,Memory::mmapper_object_bytes)==original);bytes+=original.size();
  {Spu s;auto p=ports(m,s,true,true);CHECK(m.unmap_single_mmapper_object(Memory::mmapper_map_base));s.local.write(0,4,wr(16,3));s.gpr[3][0]=0xd70;auto r=p->run(1);CHECK(r.reason==Stop::channel_fault&&!r.retired&&p->fault()->kind==MfcFault::dma_error&&p->owned_mapped_dma_setup_state()==MfcDmaSetupState{});bool threw=false;try{auto q=ports(m,s,true,true);(void)q;}catch(const std::invalid_argument&){threw=true;}CHECK(threw);++cases;}
  std::cout<<"Owned mapped DMA setup direct cases="<<cases<<" checks="<<checks<<" unchanged_bytes="<<bytes<<" PASS; only WRCH16..20 latched, no command/status/copy\n";
}
