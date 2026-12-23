#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;
using U=std::uint64_t;
std::uint64_t checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
constexpr U ro=0x10000000,rw=0x10010000,actual_lock=0x100512a8;
constexpr std::uint32_t initialize_nid=0x8c2bb498;
constexpr ElfOptions options{false,true,false,true};
U read(std::span<const std::uint8_t> b,U at,unsigned n){
    U r=0;for(unsigned i=0;i<n;++i)r=(r<<8)|b[at+i];return r;
}
std::vector<std::uint8_t> file(const char* path){
    std::ifstream in(path,std::ios::binary);CHECK(in);return {std::istreambuf_iterator<char>(in),{}};
}
constexpr U output=Memory::initial_sp-0x20,base=0x20000000,size=0x100000,id=0x08000001,reservation_out=0x10051248;
constexpr std::uint32_t allocation_nid=0xb257540b;
U find_trap(Lv2Process& p,std::uint32_t nid){
    for(std::size_t i=0;i<p.imports().count();++i){
        auto pc=PrxImports::arena+i*PrxImports::stride+8;
        const auto* imp=p.imports().at_trap(pc);
        if(imp && imp->library=="sysPrxForUser" && imp->nid==nid)return pc;
    }
    std::abort();
}
struct Harness {
    Memory m{1u<<25};ElfResult e;Lv2Process proc;Ppu p;U trap;
    explicit Harness(std::span<const std::uint8_t> b,bool enable=true,bool tls=true,bool reserve=true,bool map=true,bool mutex=true,bool lock=true,bool tls_mutex=true,bool second=false,bool third=false,bool recursive=false,bool release=false)
      :e(load_elf(b,m,options)),proc(e.tls){
        CHECK(e && e.tls && proc.imports().bind(b,m,true).empty());
        CHECK(proc.enable_sparse_spinlock_initialize() && proc.enable_mmapper_address_reservation() &&
            proc.enable_sparse_spinlock_lock() && proc.enable_sparse_spinlock_unlock());
        if(enable){CHECK(proc.enable_mmapper_memory_object());if(map){CHECK(proc.enable_mmapper_search_map());if(mutex){CHECK(proc.enable_mapped_lwmutex_create());if(lock){CHECK(proc.enable_mapped_lwmutex_lock());if(tls_mutex)CHECK(proc.enable_initial_tls_lwmutex_create());}}}}
        if(second)CHECK(proc.enable_initial_tls_second_lwmutex_create());
        if(third)CHECK(proc.enable_initial_tls_third_lwmutex_create());
        if(recursive)CHECK(proc.enable_mapped_lwmutex_recursive_lock());
        if(release)CHECK(proc.enable_mapped_lwmutex_recursive_unlock());
        CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;p.pc=e.entry;p.gpr[2]=e.toc;
        if(tls)CHECK(proc.prepare_sparse_main_tls(p,m,e));
        m.write(0x1000,4,0x44000002);trap=find_trap(proc,allocation_nid);
        if(reserve){p.pc=0x1000;p.gpr[11]=330;p.gpr[3]=0x10000000;p.gpr[4]=0x40f;p.gpr[5]=0;p.gpr[6]=reservation_out;
          CHECK(proc.run(p,m,1).cpu.reason==Stop::budget && m.read(reservation_out,4)==base);}
        reset();
    }
    void reset(){p.pc=trap;p.gpr[3]=size;p.gpr[4]=0x400;p.gpr[5]=output;}
    Lv2Result call(){return proc.run(p,m,1);}
};

void map_args(Harness& h){
    h.p.pc=0x1000;h.p.gpr[11]=337;h.p.gpr[3]=base;h.p.gpr[4]=id;h.p.gpr[5]=0x40000;h.p.gpr[6]=output;
}

constexpr U target=base+0xe0,attr=0x10000300;
constexpr uint32_t create_nid=0x2f85c0ef;
void prepare(Harness& h){
    CHECK(h.call().cpu.reason==Stop::budget);map_args(h);CHECK(h.call().cpu.reason==Stop::budget);
    h.p.pc=find_trap(h.proc,create_nid);h.p.gpr[3]=target;h.p.gpr[4]=attr;
    CHECK(h.m.read(attr,4)==2&&h.m.read(attr+4,4)==0x10&&h.m.read(attr+8,8)==0);
}

constexpr uint32_t lock_nid=0x1573dc3f,unlock_nid=0x1bc200f4;
void lock_args(Harness& h){
    CHECK(h.call().cpu.reason==Stop::budget);
    h.p.pc=find_trap(h.proc,lock_nid);h.p.gpr[3]=target;h.p.gpr[4]=0;
}

constexpr U tls_target=Memory::initial_tls_data+0x5d8;
constexpr U tls_second=Memory::initial_tls_data+0x698;
constexpr U tls_third=Memory::initial_tls_data+0x758;
void tls_args(Harness& h){
    h.p.pc=find_trap(h.proc,create_nid);h.p.gpr[3]=tls_target;h.p.gpr[4]=attr;
}
void direct(const std::vector<std::uint8_t>& b){
    {Harness h(b);tls_args(h);CHECK(h.m.owned_initial_tls_range(tls_target,24)&&h.p.gpr[13]==Memory::initial_tls_tp);
     CHECK(!h.proc.enable_initial_tls_lwmutex_create());
     CHECK(h.m.owned_initial_tls_range(Memory::initial_tls_data,0x780)&&!h.m.owned_initial_tls_range(Memory::initial_tls_data-1,1)&&
       !h.m.owned_initial_tls_range(Memory::initial_tls_data+0x780,1)&&!h.m.owned_initial_tls_range(tls_target,0)&&
       !h.m.owned_initial_tls_range(tls_target,UINT64_MAX));
     h.m.write(tls_target-4,4,0xaabbccdd);h.m.write(tls_target+20,4,0xcafefeed);h.m.write(tls_target+24,4,0xdeadbeef);
     auto regs=h.p.gpr;regs[3]=0;CHECK(h.call().cpu.reason==Stop::budget && h.p.gpr==regs && h.proc.lwmutex_queues().size()==1);
     const auto q=h.proc.lwmutex_queues()[0];
     CHECK(q.control==tls_target&&q.attribute==0x12&&q.id==0x95000001&&!q.name_be&&
       h.m.read(tls_target,8)==0xffffffff00000000ull&&h.m.read(tls_target+8,4)==0x12&&
       !h.m.read(tls_target+12,4)&&h.m.read(tls_target+16,4)==q.id&&h.m.read(tls_target+20,4)==0xcafefeed&&
       h.m.read(tls_target-4,4)==0xaabbccdd&&h.m.read(tls_target+24,4)==0xdeadbeef);
     CHECK(!h.m.data_prefix(tls_target,24,false)&&!h.m.data_prefix(tls_target,24,true)&&!h.m.valid_output(tls_target,4));
     Memory dma(256*1024);std::uint32_t op=0;CHECK(!h.m.fetch32(tls_target,op)&&!dma.copy_from(0,h.m,tls_target,24)&&!h.m.copy_from(tls_target,dma,0,24));
     tls_args(h);auto before=h.p.gpr;CHECK(h.call().cpu.reason==Stop::model_limit&&h.p.gpr==before&&h.proc.lwmutex_queues().size()==1);
    }
    {Harness h(b,true,true,true,true,true,true,false);tls_args(h);CHECK(h.call().cpu.reason==Stop::memory&&!h.proc.lwmutex_queues().size());}
    {Harness h(b,true,false);tls_args(h);CHECK(!h.m.owned_initial_tls_range(tls_target,24)&&h.call().cpu.reason==Stop::memory&&!h.proc.lwmutex_queues().size());}
    for(auto [reg,v]:std::array<std::pair<unsigned,U>,10>{{{3,tls_target+1},{3,tls_target+8},{3,Memory::initial_tls_data},
      {3,Memory::initial_tls_data+0x778},{3,Memory::initial_tls_data+0x780},{3,Memory::initial_tls_region},
      {4,attr+4},{4,tls_target},{13,0},{13,Memory::initial_tls_tp+8}}}){
      Harness h(b);tls_args(h);h.p.gpr[reg]=v;auto regs=h.p.gpr;
      CHECK(h.call().cpu.reason==Stop::memory&&h.p.gpr==regs&&h.m.read(tls_target,8)==0&&h.proc.lwmutex_queues().empty());
    }
    for(U offset:{0,4,8,12,16}){
      Harness h(b);tls_args(h);h.m.write(tls_target+offset,4,1);auto regs=h.p.gpr;
      CHECK(h.call().cpu.reason==Stop::model_limit&&h.p.gpr==regs&&h.m.read(tls_target+offset,4)==1&&h.proc.lwmutex_queues().empty());
    }
    {Harness h(b);tls_args(h);Ppu foreign=h.p;CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.proc.lwmutex_queues().empty());}
    {Harness h(b);tls_args(h);Memory foreign(1u<<25);CHECK(h.proc.run(h.p,foreign,1).cpu.reason==Stop::model_limit&&h.proc.lwmutex_queues().empty());}
    {Harness h(b);tls_args(h);CHECK(h.call().cpu.reason==Stop::budget);h.p.pc=find_trap(h.proc,lock_nid);h.p.gpr[3]=tls_target;h.p.gpr[4]=0;
      CHECK(h.call().cpu.reason==Stop::memory&&h.m.read(tls_target,8)==0xffffffff00000000ull);}
    {Harness h(b);tls_args(h);CHECK(h.call().cpu.reason==Stop::budget);h.p.pc=0x1000;h.p.gpr[11]=3;h.p.gpr[3]=0;
     CHECK(h.call().cpu.reason==Stop::guest_exit&&h.proc.lwmutex_queues().empty());}
    {auto short_tls=b;bool changed=false;
     const auto phoff=read(short_tls,32,8),entsz=read(short_tls,54,2),num=read(short_tls,56,2);
     for(U i=0;i<num;++i){const auto at=phoff+i*entsz;if(read(short_tls,at,4)==7){
       CHECK(read(short_tls,at+40,8)==0x780);
       for(unsigned j=0;j<8;++j)short_tls[at+40+j]=static_cast<uint8_t>(0x5d0ull>>(56-8*j));
       changed=true;break;}}
     CHECK(changed);Harness h(short_tls);tls_args(h);
     CHECK(h.m.owned_initial_tls_range(Memory::initial_tls_data,0x5d0)&&!h.m.owned_initial_tls_range(tls_target,24)&&
       h.call().cpu.reason==Stop::memory&&h.proc.lwmutex_queues().empty());
    }
    std::cout<<"bounded initial TLS lwmutex create direct checks="<<checks<<"\n";
}
void second_args(Harness& h){
    tls_args(h);h.p.gpr[3]=tls_second;
}
void first_prepare(Harness& h){
    tls_args(h);
    CHECK(h.call().cpu.reason==Stop::budget && h.p.gpr[3]==0 && h.proc.lwmutex_queues().size()==1);
    second_args(h);
}
void second_direct(const std::vector<std::uint8_t>& b){
    {Lv2Process p;CHECK(!p.enable_initial_tls_second_lwmutex_create());}
    {Harness h(b,true,true,true,true,true,true,true,true);
     CHECK(!h.proc.enable_initial_tls_second_lwmutex_create());
     CHECK(h.m.owned_initial_tls_range(tls_second,24)&&h.p.gpr[13]==Memory::initial_tls_tp);
     first_prepare(h);
     const auto first=h.proc.lwmutex_queues()[0];
     std::array<U,3> first_words{h.m.read(tls_target,8),h.m.read(tls_target+8,8),h.m.read(tls_target+16,8)};
     CHECK(first.control==tls_target&&first.attribute==0x12&&first.id==0x95000001);
     h.m.write(tls_second-4,4,0xaabbccdd);h.m.write(tls_second+20,4,0xcafefeed);h.m.write(tls_second+24,4,0xdeadbeef);
     auto regs=h.p.gpr;regs[3]=0;CHECK(h.call().cpu.reason==Stop::budget&&h.p.gpr==regs&&h.proc.lwmutex_queues().size()==2);
     const auto q=h.proc.lwmutex_queues()[1];
     CHECK(q.control==tls_second&&q.attribute==0x12&&q.id==0x95000002&&!q.name_be&&
       h.m.read(tls_second,8)==0xffffffff00000000ull&&h.m.read(tls_second+8,4)==0x12&&
       !h.m.read(tls_second+12,4)&&h.m.read(tls_second+16,4)==q.id&&h.m.read(tls_second+20,4)==0xcafefeed&&
       h.m.read(tls_second-4,4)==0xaabbccdd&&h.m.read(tls_second+24,4)==0xdeadbeef);
     for(unsigned i=0;i<3;++i)CHECK(h.m.read(tls_target+8*i,8)==first_words[i]);
     CHECK(!h.m.data_prefix(tls_second,24,false)&&!h.m.data_prefix(tls_second,24,true)&&!h.m.valid_output(tls_second,4));
     Memory dma(256*1024);std::uint32_t op=0;CHECK(!h.m.fetch32(tls_second,op)&&!dma.copy_from(0,h.m,tls_second,24)&&!h.m.copy_from(tls_second,dma,0,24));
     second_args(h);auto before=h.p.gpr;CHECK(h.call().cpu.reason==Stop::model_limit&&h.p.gpr==before&&h.proc.lwmutex_queues().size()==2);
    }
    {Harness h(b);first_prepare(h);CHECK(h.call().cpu.reason==Stop::memory&&h.proc.lwmutex_queues().size()==1);}
    {Harness h(b,true,true,true,true,true,true,true,true);second_args(h);
     CHECK(h.call().cpu.reason==Stop::memory&&h.proc.lwmutex_queues().empty());}
    for(auto [reg,v]:std::array<std::pair<unsigned,U>,9>{{{3,tls_second+1},{3,tls_second+8},{3,tls_second-8},{3,Memory::initial_tls_data+0x758},
      {3,Memory::initial_tls_data+0x778},{4,attr+4},{4,tls_second},{13,0},{13,Memory::initial_tls_tp+8}}}){
      Harness h(b,true,true,true,true,true,true,true,true);first_prepare(h);h.p.gpr[reg]=v;auto regs=h.p.gpr;
      CHECK(h.call().cpu.reason==Stop::memory&&h.p.gpr==regs&&h.m.read(tls_second,8)==0&&h.proc.lwmutex_queues().size()==1);
    }
    for(U offset:{0,4,8,12,16}){
      Harness h(b,true,true,true,true,true,true,true,true);first_prepare(h);h.m.write(tls_second+offset,4,1);auto regs=h.p.gpr;
      CHECK(h.call().cpu.reason==Stop::model_limit&&h.p.gpr==regs&&h.m.read(tls_second+offset,4)==1&&h.proc.lwmutex_queues().size()==1);
    }
    {Harness h(b,true,true,true,true,true,true,true,true);first_prepare(h);Ppu foreign=h.p;
     CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.proc.lwmutex_queues().size()==1);}
    {Harness h(b,true,true,true,true,true,true,true,true);first_prepare(h);Memory foreign(1u<<25);
     CHECK(h.proc.run(h.p,foreign,1).cpu.reason==Stop::model_limit&&h.proc.lwmutex_queues().size()==1);}
    {Harness h(b,true,true,true,true,true,true,true,true);first_prepare(h);CHECK(h.call().cpu.reason==Stop::budget);
     h.p.pc=find_trap(h.proc,lock_nid);h.p.gpr[3]=tls_second;h.p.gpr[4]=0;
     CHECK(h.call().cpu.reason==Stop::memory&&h.m.read(tls_second,8)==0xffffffff00000000ull);}
    {Harness h(b,true,true,true,true,true,true,true,true);first_prepare(h);CHECK(h.call().cpu.reason==Stop::budget);
     h.p.pc=0x1000;h.p.gpr[11]=3;h.p.gpr[3]=0;
     CHECK(h.call().cpu.reason==Stop::guest_exit&&h.proc.lwmutex_queues().empty());}
    {auto short_tls=b;bool changed=false;
     const auto phoff=read(short_tls,32,8),entsz=read(short_tls,54,2),num=read(short_tls,56,2);
     for(U i=0;i<num;++i){const auto at=phoff+i*entsz;if(read(short_tls,at,4)==7){
       CHECK(read(short_tls,at+40,8)==0x780);
       for(unsigned j=0;j<8;++j)short_tls[at+40+j]=static_cast<uint8_t>(0x698ull>>(56-8*j));
       changed=true;break;}}
     CHECK(changed);Harness h(short_tls,true,true,true,true,true,true,true,true);first_prepare(h);
     CHECK(h.m.owned_initial_tls_range(Memory::initial_tls_data,0x698)&&!h.m.owned_initial_tls_range(tls_second,24)&&
       h.call().cpu.reason==Stop::memory&&h.proc.lwmutex_queues().size()==1);
    }
    std::cout<<"bounded second initial TLS lwmutex create cumulative direct checks="<<checks<<"\n";
}
void third_args(Harness& h){
    tls_args(h);h.p.gpr[3]=tls_third;
}
void second_prepare(Harness& h){
    first_prepare(h);
    CHECK(h.call().cpu.reason==Stop::budget && h.p.gpr[3]==0 && h.proc.lwmutex_queues().size()==2);
    third_args(h);
}
void third_direct(const std::vector<std::uint8_t>& b){
    {Lv2Process p;CHECK(!p.enable_initial_tls_third_lwmutex_create());}
    {Harness h(b,true,true,true,true,true,true,true,true,true);
     CHECK(!h.proc.enable_initial_tls_third_lwmutex_create());
     CHECK(h.m.owned_initial_tls_range(tls_third,24)&&h.p.gpr[13]==Memory::initial_tls_tp);
     second_prepare(h);
     const auto first=h.proc.lwmutex_queues()[0],second=h.proc.lwmutex_queues()[1];
     const std::array<U,6> earlier_words{h.m.read(tls_target,8),h.m.read(tls_target+8,8),h.m.read(tls_target+16,8),
       h.m.read(tls_second,8),h.m.read(tls_second+8,8),h.m.read(tls_second+16,8)};
     CHECK(first.control==tls_target&&first.attribute==0x12&&first.id==0x95000001&&
          second.control==tls_second&&second.attribute==0x12&&second.id==0x95000002);
     h.m.write(tls_third-4,4,0xaabbccdd);h.m.write(tls_third+20,4,0xcafefeed);h.m.write(tls_third+24,4,0xdeadbeef);
     auto regs=h.p.gpr;regs[3]=0;CHECK(h.call().cpu.reason==Stop::budget&&h.p.gpr==regs&&h.proc.lwmutex_queues().size()==3);
     const auto q=h.proc.lwmutex_queues()[2];
     CHECK(q.control==tls_third&&q.attribute==0x12&&q.id==0x95000003&&!q.name_be&&
       h.m.read(tls_third,8)==0xffffffff00000000ull&&h.m.read(tls_third+8,4)==0x12&&
       !h.m.read(tls_third+12,4)&&h.m.read(tls_third+16,4)==q.id&&h.m.read(tls_third+20,4)==0xcafefeed&&
       h.m.read(tls_third-4,4)==0xaabbccdd&&h.m.read(tls_third+24,4)==0xdeadbeef);
     for(unsigned i=0;i<3;++i){CHECK(h.m.read(tls_target+8*i,8)==earlier_words[i]);
       CHECK(h.m.read(tls_second+8*i,8)==earlier_words[3+i]);}
     CHECK(!h.m.data_prefix(tls_third,24,false)&&!h.m.data_prefix(tls_third,24,true)&&!h.m.valid_output(tls_third,4));
     Memory dma(256*1024);std::uint32_t op=0;CHECK(!h.m.fetch32(tls_third,op)&&!dma.copy_from(0,h.m,tls_third,24)&&!h.m.copy_from(tls_third,dma,0,24));
     third_args(h);auto before=h.p.gpr;CHECK(h.call().cpu.reason==Stop::model_limit&&h.p.gpr==before&&h.proc.lwmutex_queues().size()==3);
    }
    {Harness h(b,true,true,true,true,true,true,true,true);second_prepare(h);CHECK(h.call().cpu.reason==Stop::memory&&h.proc.lwmutex_queues().size()==2);}
    {Harness h(b,true,true,true,true,true,true,true,true,true);third_args(h);
     CHECK(h.call().cpu.reason==Stop::memory&&h.proc.lwmutex_queues().empty());}
    {Harness h(b,true,true,true,true,true,true,true,true,true);first_prepare(h);third_args(h);
     CHECK(h.call().cpu.reason==Stop::memory&&h.proc.lwmutex_queues().size()==1);}
    for(auto [reg,v]:std::array<std::pair<unsigned,U>,8>{{{3,tls_third+1},{3,tls_third+8},{3,tls_third-8},
      {3,Memory::initial_tls_data+0x778},{4,attr+4},{4,tls_third},{13,0},{13,Memory::initial_tls_tp+8}}}){
      Harness h(b,true,true,true,true,true,true,true,true,true);second_prepare(h);h.p.gpr[reg]=v;auto regs=h.p.gpr;
      CHECK(h.call().cpu.reason==Stop::memory&&h.p.gpr==regs&&h.m.read(tls_third,8)==0&&h.proc.lwmutex_queues().size()==2);
    }
    for(U offset:{0,4,8,12,16}){
      Harness h(b,true,true,true,true,true,true,true,true,true);second_prepare(h);h.m.write(tls_third+offset,4,1);auto regs=h.p.gpr;
      CHECK(h.call().cpu.reason==Stop::model_limit&&h.p.gpr==regs&&h.m.read(tls_third+offset,4)==1&&h.proc.lwmutex_queues().size()==2);
    }
    {Harness h(b,true,true,true,true,true,true,true,true,true);second_prepare(h);Ppu foreign=h.p;
     CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.proc.lwmutex_queues().size()==2);}
    {Harness h(b,true,true,true,true,true,true,true,true,true);second_prepare(h);Memory foreign(1u<<25);
     CHECK(h.proc.run(h.p,foreign,1).cpu.reason==Stop::model_limit&&h.proc.lwmutex_queues().size()==2);}
    {Harness h(b,true,true,true,true,true,true,true,true,true);second_prepare(h);CHECK(h.call().cpu.reason==Stop::budget);
     h.p.pc=find_trap(h.proc,lock_nid);h.p.gpr[3]=tls_third;h.p.gpr[4]=0;
     CHECK(h.call().cpu.reason==Stop::memory&&h.m.read(tls_third,8)==0xffffffff00000000ull);}
    {Harness h(b,true,true,true,true,true,true,true,true,true);second_prepare(h);CHECK(h.call().cpu.reason==Stop::budget);
     h.p.pc=0x1000;h.p.gpr[11]=3;h.p.gpr[3]=0;
     CHECK(h.call().cpu.reason==Stop::guest_exit&&h.proc.lwmutex_queues().empty());}
    {auto short_tls=b;bool changed=false;
     const auto phoff=read(short_tls,32,8),entsz=read(short_tls,54,2),num=read(short_tls,56,2);
     for(U i=0;i<num;++i){const auto at=phoff+i*entsz;if(read(short_tls,at,4)==7){
       CHECK(read(short_tls,at+40,8)==0x780);
       for(unsigned j=0;j<8;++j)short_tls[at+40+j]=static_cast<uint8_t>(0x758ull>>(56-8*j));
       changed=true;break;}}
     CHECK(changed);Harness h(short_tls,true,true,true,true,true,true,true,true,true);second_prepare(h);
     CHECK(h.m.owned_initial_tls_range(Memory::initial_tls_data,0x758)&&!h.m.owned_initial_tls_range(tls_third,24)&&
       h.call().cpu.reason==Stop::memory&&h.proc.lwmutex_queues().size()==2);
    }
    std::cout<<"bounded third initial TLS lwmutex create cumulative direct checks="<<checks<<"\n";
}
void relock_args(Harness& h){
    h.p.pc=find_trap(h.proc,lock_nid);h.p.gpr[3]=target;h.p.gpr[4]=0;
}
void prepare_recursive(Harness& h,bool with_tls=true){
    prepare(h);lock_args(h);CHECK(h.call().cpu.reason==Stop::budget && !h.p.gpr[3]);
    if(with_tls){
        for(const auto control:{tls_target,tls_second,tls_third}){
            tls_args(h);h.p.gpr[3]=control;CHECK(h.call().cpu.reason==Stop::budget && !h.p.gpr[3]);
        }
        CHECK(h.proc.lwmutex_queues().size()==4);
    }
    relock_args(h);
    CHECK(h.m.read(target,8)==0x100000000ull && !h.m.read(target+12,4));
}
void recursive_direct(const std::vector<std::uint8_t>& b,bool release){
    {Lv2Process p;CHECK(!p.enable_mapped_lwmutex_recursive_lock());}
    auto verify=[&](Harness& h,bool accepted,U expected_depth,U expected_rc,Stop reason){
        const auto snapshot=[&](){
            std::array<U,15> words{};
            for(unsigned i=0;i<5;++i)words[i]=h.m.read(target-8+8*i,8);
            for(unsigned i=0;i<3;++i){words[5+i]=h.m.read(tls_target+8*i,8);words[8+i]=h.m.read(tls_second+8*i,8);words[11+i]=h.m.read(tls_third+8*i,8);}
            words[14]=h.m.user_memory_size().available;return words;
        };
        auto words=snapshot();const auto queues=h.proc.lwmutex_queues();
        std::vector<LwMutexQueue> saved(queues.begin(),queues.end());auto regs=h.p.gpr;
        if(accepted){regs[3]=expected_rc;words[2]=(words[2]&0xffffffff00000000ull)|expected_depth;}
        CHECK(h.call().cpu.reason==reason && h.p.gpr==regs && snapshot()==words);
        const auto after=h.proc.lwmutex_queues();CHECK(after.size()==saved.size());
        for(unsigned i=0;i<saved.size();++i)CHECK(after[i].control==saved[i].control && after[i].id==saved[i].id&&
            after[i].attribute==saved[i].attribute&&after[i].name_be==saved[i].name_be);
    };
    {Harness h(b,true,true,true,true,true,true,true,true,true,true);prepare_recursive(h);
     CHECK(!h.proc.enable_mapped_lwmutex_recursive_lock());
     h.m.write(target-8,8,0x1122334455667788ull);h.m.write(target+20,4,0xcafefeed);h.m.write(target+24,8,0xdeadbeefabcdef00ull);
     verify(h,true,1,0,Stop::budget);relock_args(h);verify(h,true,2,0,Stop::budget);
     h.m.write(target+12,4,0xfffffffeu);relock_args(h);verify(h,true,0xffffffffu,0,Stop::budget);
     relock_args(h);verify(h,true,0xffffffffu,0xffffffff80010011ull,Stop::budget);
     h.p.pc=find_trap(h.proc,unlock_nid);h.p.gpr[3]=target;verify(h,false,0,0,Stop::memory);
     CHECK(!h.m.data_prefix(target,24,false)&&!h.m.data_prefix(target,24,true)&&!h.m.valid_output(target,4));
     Memory dma(256*1024);std::uint32_t op=0;CHECK(!h.m.fetch32(target,op)&&!dma.copy_from(0,h.m,target,24)&&!h.m.copy_from(target,dma,0,24));
    }
    {Harness h(b,true,true,true,true,true,true,true,true,true);prepare_recursive(h);verify(h,false,0,0,Stop::model_limit);}
    {Harness h(b,true,true,true,true,true,true,true,true,true,true);prepare_recursive(h,false);verify(h,false,0,0,Stop::model_limit);}
    for(auto [offset,value]:std::array<std::pair<U,U>,5>{{{0,2},{0,0xfffffffeu},{4,1},{8,0x22},{16,0x95009999}}}){
      Harness h(b,true,true,true,true,true,true,true,true,true,true);prepare_recursive(h);h.m.write(target+offset,4,value);
      verify(h,false,0,0,Stop::model_limit);
    }
    for(auto [reg,value]:std::array<std::pair<unsigned,U>,4>{{{3,target+8},{3,tls_target},{4,1},{13,0}}}){
      Harness h(b,true,true,true,true,true,true,true,true,true,true);prepare_recursive(h);h.p.gpr[reg]=value;
      verify(h,false,0,0,reg==3?Stop::memory:Stop::model_limit);
    }
    {Harness h(b,true,true,true,true,true,true,true,true,true,true);prepare_recursive(h);Ppu foreign=h.p;
      CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit && !h.m.read(target+12,4));}
    {Harness h(b,true,true,true,true,true,true,true,true,true,true);prepare_recursive(h);Memory foreign(1u<<25);
      CHECK(h.proc.run(h.p,foreign,1).cpu.reason==Stop::model_limit && !h.m.read(target+12,4));}
    std::cout<<"bounded mapped recursive lwmutex lock cumulative direct checks="<<checks<<"\n";
    if(!release)return;
    const auto unlock_args=[&](Harness& h){h.p.pc=find_trap(h.proc,unlock_nid);h.p.gpr[3]=target;h.p.gpr[4]=0x1234567887654321ull;};
    const auto prepare_release=[&](Harness& h){
        prepare_recursive(h);verify(h,true,1,0,Stop::budget);relock_args(h);verify(h,true,2,0,Stop::budget);
        unlock_args(h);
    };
    {Lv2Process p;CHECK(!p.enable_mapped_lwmutex_recursive_unlock());}
    {Harness h(b,true,true,true,true,true,true,true,true,true,true,true);prepare_release(h);
     CHECK(!h.proc.enable_mapped_lwmutex_recursive_unlock());
     h.m.write(target-8,8,0x1122334455667788ull);h.m.write(target+20,4,0xcafefeed);h.m.write(target+24,8,0xdeadbeefabcdef00ull);
     verify(h,true,1,0,Stop::budget);unlock_args(h);verify(h,true,0,0,Stop::budget);
     CHECK(h.m.read(target,4)==1 && !h.m.read(target+4,4));
     unlock_args(h);verify(h,false,0,0,Stop::model_limit);
     CHECK(!h.m.data_prefix(target,24,false)&&!h.m.data_prefix(target,24,true)&&!h.m.valid_output(target,4));
     Memory dma(256*1024);std::uint32_t op=0;CHECK(!h.m.fetch32(target,op)&&!dma.copy_from(0,h.m,target,24)&&!h.m.copy_from(target,dma,0,24));
    }
    {Harness h(b,true,true,true,true,true,true,true,true,true,true);prepare_release(h);verify(h,false,0,0,Stop::memory);}
    {Harness h(b,true,true,true,true,true,true,true,true,true,true,true);prepare_recursive(h,false);h.m.write(target+12,4,2);unlock_args(h);verify(h,false,0,0,Stop::model_limit);}
    for(auto [offset,value]:std::array<std::pair<U,U>,6>{{{0,2},{0,0xffffffffu},{0,0xfffffffeu},{4,1},{8,0x22},{16,0x95009999}}}){
      Harness h(b,true,true,true,true,true,true,true,true,true,true,true);prepare_release(h);h.m.write(target+offset,4,value);
      verify(h,false,0,0,Stop::model_limit);
    }
    for(auto [reg,value]:std::array<std::pair<unsigned,U>,3>{{{3,target+8},{3,tls_target},{13,0}}}){
      Harness h(b,true,true,true,true,true,true,true,true,true,true,true);prepare_release(h);h.p.gpr[reg]=value;
      verify(h,false,0,0,reg==3?Stop::memory:Stop::model_limit);
    }
    {Harness h(b,true,true,true,true,true,true,true,true,true,true,true);prepare_release(h);Ppu foreign=h.p;
      CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit && h.m.read(target+12,4)==2);}
    {Harness h(b,true,true,true,true,true,true,true,true,true,true,true);prepare_release(h);Memory foreign(1u<<25);
      CHECK(h.proc.run(h.p,foreign,1).cpu.reason==Stop::model_limit && h.m.read(target+12,4)==2);}
    std::cout<<"bounded mapped recursive lwmutex release cumulative direct checks="<<checks<<"\n";
}
constexpr U stat_out=0xd0100700;
void fstat_direct(){
    struct Test {
        Memory m{0x3000}; Ppu p; RamOutput f{RamOutput::Profile::rsxtimestamp_append};
        U clock=0;
        Test(){CHECK(m.map_main_stack());m.set_image_readable({{0x1000,0x400}});m.set_image_writable({{0x1300,0x100}});
            constexpr std::string_view path="/dev_hdd0/tmp/rsxtimestamp.log";
            for(unsigned i=0;i<path.size();++i)m.write(0x1000+i,1,static_cast<unsigned char>(path[i]));
            m.write(0x1000+path.size(),1,0);m.write(0x1300,8,0x41ff001b420a0d43ull);
            for(unsigned i=0;i<60;++i)m.write(stat_out-4+i,1,(i*37+91)&0xffu);
        }
        Stop call(unsigned n,U a=0,U b=0,U c=0,U d=0,U e=0,U g=0){
            p.gpr[3]=a;p.gpr[4]=b;p.gpr[5]=c;p.gpr[6]=d;p.gpr[7]=e;p.gpr[8]=g;return f.syscall(n,p,m,clock);
        }
        void enable(){CHECK(f.enable_virtual_chmod()&&f.enable_virtual_fstat()&&!f.enable_virtual_fstat());}
        void open(){CHECK(call(801,0x1000,0x441,Memory::initial_sp-0x20,0644)==Stop::running&&!p.gpr[3]&&f.exists()&&f.live());}
        auto snapshot(){std::array<U,15> words{};for(unsigned i=0;i<15;++i)words[i]=m.read(stat_out-4+4*i,4);return words;}
        void check_stat(U a,U mtime,U c,U bytes){
            const auto prior=snapshot();const auto calls=f.fstats();const auto before=f.bytes().size();
            const auto opens=f.opens(),writes=f.writes(),closes=f.closes(),chmods=f.chmods();
            CHECK(call(809,3,stat_out,0x1234,0x5678,0x9abc,0xdef0)==Stop::running&&!p.gpr[3]&&f.fstats()==calls+1);
            CHECK(p.gpr[4]==stat_out&&p.gpr[5]==0x1234&&p.gpr[6]==0x5678&&p.gpr[7]==0x9abc&&p.gpr[8]==0xdef0);
            CHECK(m.read(stat_out,4)==0100644&&m.read(stat_out+4,4)==0&&m.read(stat_out+8,4)==0&&m.read(stat_out+12,8)==a&&
                m.read(stat_out+20,8)==mtime&&m.read(stat_out+28,8)==c&&m.read(stat_out+36,8)==bytes&&m.read(stat_out+44,8)==4096);
            CHECK(snapshot().front()==prior.front()&&snapshot().back()==prior.back()&&f.live()&&f.exists()&&f.mode()==0644&&
                f.bytes().size()==before&&f.opens()==opens&&f.writes()==writes&&f.closes()==closes&&f.chmods()==chmods);
        }
    };
    {Test t;CHECK(!t.f.enable_virtual_fstat());auto before=t.snapshot();t.open();CHECK(!t.f.enable_virtual_fstat());
      CHECK(t.call(809,3,stat_out)==Stop::unhandled_syscall&&t.p.gpr[3]==3&&!t.f.fstats()&&t.snapshot()==before);}
    {RamOutput old;CHECK(!old.enable_virtual_fstat());Lv2Process p;CHECK(!p.enable_rsxtimestamp_virtual_fstat());}
    {Test t;t.enable();const auto b=t.snapshot();CHECK(t.call(809,3,stat_out)==Stop::running&&t.p.gpr[3]==0xffffffff8001002aull&&t.snapshot()==b&&!t.f.fstats());}
    {Test t;t.enable();constexpr U epoch=0x100000000ull;
      t.clock=epoch*1000000+1500000;t.open();t.check_stat(epoch+1,epoch+1,epoch+1,0);
      CHECK(!t.f.enable_virtual_fstat());
      t.clock=epoch*1000000+2500000;CHECK(t.call(834,0x1000,0644)==Stop::running&&!t.p.gpr[3]);t.check_stat(epoch+1,epoch+1,epoch+2,0);
      t.clock=epoch*1000000+3500000;CHECK(t.call(803,3,0x1300,8,Memory::initial_sp-0x10)==Stop::running&&!t.p.gpr[3]);
      t.check_stat(epoch+1,epoch+3,epoch+3,8);
      CHECK(t.f.bytes().size()==8&&t.f.bytes()[0]==0x41&&t.f.bytes()[7]==0x43);
      t.clock=epoch*1000000+4500000;CHECK(t.call(803,3,0x1300,0,Memory::initial_sp-0x10)==Stop::running&&!t.p.gpr[3]);
      t.check_stat(epoch+1,epoch+3,epoch+3,8);
      const auto before=t.snapshot();const auto calls=t.f.fstats();
      for(U x:{0ull,1ull,4ull,0x100000003ull})CHECK(t.call(809,x,stat_out)==Stop::running&&t.p.gpr[3]==0xffffffff8001002aull&&t.snapshot()==before&&t.f.fstats()==calls);
      for(U x:std::array<U,7>{0,stat_out+1,stat_out+4,stat_out-4,base,Memory::initial_tls_data,0x100000000ull})
        CHECK(t.call(809,3,x)==Stop::model_limit&&t.p.gpr[3]==3&&t.snapshot()==before&&t.f.fstats()==calls);
      {Memory missing_stack{0x3000};Ppu p;p.gpr[3]=3;p.gpr[4]=stat_out;
        CHECK(t.f.syscall(809,p,missing_stack,t.clock)==Stop::running&&p.gpr[3]==0xffffffff8001000dull&&t.snapshot()==before&&t.f.fstats()==calls);}
      CHECK(t.call(804,3)==Stop::running&&!t.f.live());CHECK(t.call(809,3,stat_out)==Stop::running&&t.p.gpr[3]==0xffffffff8001002aull&&t.f.fstats()==calls&&t.snapshot()==before);
      t.clock=epoch*1000000+5500000;t.open();t.check_stat(epoch+1,epoch+3,epoch+3,8);
    }
    std::cout<<"bounded virtual rsxtimestamp fstat cumulative direct checks="<<checks<<"\n";
}
void actual(const std::vector<std::uint8_t>& b,bool second,bool third,bool recursive,bool release,bool stat){
    constexpr bool advance_chmod=true;
    constexpr bool advance=true;
    Memory m(1u<<25);auto e=load_elf(b,m,options);CHECK(e && e.tls);
    CHECK(m.enable_large_user_arena());Lv2Process proc(e.tls);
    CHECK(proc.enable_rsx_clear_state());CHECK(proc.enable_sparse_spinlock_initialize());
    CHECK(proc.enable_mmapper_address_reservation());CHECK(proc.enable_sparse_spinlock_lock());
    CHECK(proc.enable_sparse_spinlock_unlock());CHECK(proc.enable_mmapper_memory_object());CHECK(proc.enable_mmapper_search_map());CHECK(proc.enable_mapped_lwmutex_create());CHECK(proc.enable_mapped_lwmutex_lock());CHECK(proc.enable_initial_tls_lwmutex_create());CHECK(proc.enable_rsxtimestamp_ram_output());CHECK(proc.enable_rsxtimestamp_virtual_chmod());
    if(second)CHECK(proc.enable_initial_tls_second_lwmutex_create());
    if(third)CHECK(proc.enable_initial_tls_third_lwmutex_create());
    if(recursive)CHECK(proc.enable_mapped_lwmutex_recursive_lock());
    if(release)CHECK(proc.enable_mapped_lwmutex_recursive_unlock());
    if(stat)CHECK(proc.enable_rsxtimestamp_virtual_fstat());
    CHECK(proc.imports().bind(b,m,true).empty());
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=read(b,24,8);
    p.gpr[7]=CellTls::thread;p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;p.gpr[12]=0x100000;
    CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    const std::array<std::string_view,1> args{"rsxtimestamp.elf"};CHECK(install_entry_arguments(p,m,args,{}));
    CHECK(proc.prepare_sparse_main_tls(p,m,e) && proc.tls_ready() && m.sparse_initial_tls_active() && p.gpr[13]==CellTls::tp);
    U retired=0,reacquisitions=0,recursive_releases=0;Lv2Result r{};
    while(retired<100000){
        if(!advance_chmod && retired==4165){CHECK(p.pc==0x21474);break;}
        if(!advance && retired==4130){CHECK(p.pc==0x21348);break;}
        const auto* imp=proc.imports().at_trap(p.pc);std::uint32_t w=0;
        const bool syscall=!imp&&m.fetch32(p.pc,w)&&w==0x44000002;
        if(imp||syscall){
            std::cout<<"NATURAL "<<(imp?"import ":"syscall ");
            if(imp)std::cout<<imp->library<<":0x"<<std::hex<<imp->nid;else std::cout<<std::dec<<p.gpr[11]<<std::hex;
            std::cout<<" pc=0x"<<p.pc<<" r3=0x"<<p.gpr[3]<<" r4=0x"<<p.gpr[4]<<" r5=0x"<<p.gpr[5]<<" r6=0x"<<p.gpr[6]<<std::dec<<" after="<<retired<<"\n";
        }
        const auto count=proc.sparse_spinlock_initializations();
        const auto lock_count=proc.sparse_spinlock_locks();
        const auto unlock_count=proc.sparse_spinlock_unlocks();
        const bool has_object=bool(proc.mmapper_memory_object());
        const bool has_map=m.mmapper_mapped();
        const auto queue_count=proc.lwmutex_queues().size();
        const auto target_before=p.gpr[3];
        const bool mapped_actual_lock=imp&&imp->nid==lock_nid&&target_before==target;
        const bool mapped_first_actual_lock=mapped_actual_lock&&retired==4252;
        const bool mapped_later_actual_lock=mapped_actual_lock&&!mapped_first_actual_lock;
        std::array<U,3> later_words{};
        if(mapped_later_actual_lock){
            const auto queues=proc.lwmutex_queues();
            const auto q=std::find_if(queues.begin(),queues.end(),[](const auto& entry){return entry.control==target;});
            CHECK(third&&(reacquisitions==0?retired==5000:reacquisitions==1?recursive&&retired==5114:stat)&&!p.gpr[4]&&q!=queues.end()&&q->attribute==0x12&&!q->name_be&&
              m.read(target,8)==0x0000000100000000ull&&m.read(target+12,4)==reacquisitions-recursive_releases&&m.read(target+8,4)==q->attribute&&
              m.read(target+16,4)==q->id);
            for(unsigned i=0;i<3;++i)later_words[i]=m.read(target+8*i,8);
            std::cout<<"MAPPED subsequent lock owner=0x"<<std::hex<<m.read(target,4)<<" waiters=0x"<<m.read(target+4,4)
               <<" depth=0x"<<m.read(target+12,4)<<" attr=0x"<<m.read(target+8,4)<<std::dec<<std::endl;
        }
        const bool mapped_unlock=imp&&imp->nid==unlock_nid&&target_before==target;
        std::array<U,3> unlock_words{};
        if(mapped_unlock){
            CHECK(recursive&&(!recursive_releases?retired==5225:release)&&reacquisitions>=2&&m.read(target,8)==0x100000000ull&&m.read(target+12,4)==reacquisitions-recursive_releases);
            for(unsigned i=0;i<3;++i)unlock_words[i]=m.read(target+8*i,8);
        }
        const bool observed_stat=syscall&&p.gpr[11]==809;
        std::array<U,15> stat_before{};std::array<U,32> stat_regs{};U before_fstats=0;
        if(observed_stat){
            CHECK(release&&retired==5319&&p.gpr[3]==3&&p.gpr[4]==stat_out&&proc.ram_output()&&proc.ram_output()->live()&&
                proc.ram_output()->mode()==0644&&proc.ram_output()->bytes().empty()&&proc.clock_us()==0);
            CHECK(m.data_prefix(stat_out,52,true)==52&&stat_out>=m.main_stack_begin()&&stat_out+52<=Memory::stack_end);
            for(unsigned i=0;i<15;++i)stat_before[i]=m.read(stat_out-4+4*i,4);
            stat_regs=p.gpr;before_fstats=proc.ram_output()->fstats();
        }
        U lock_attributes=0,lock_id_pad=0;
        if(mapped_first_actual_lock){
            CHECK(!p.gpr[4] && m.read(target,8)==0xffffffff00000000ull && m.read(target+12,4)==0);
            lock_attributes=m.read(target+8,8);lock_id_pad=m.read(target+16,8);
        }
        const auto map_out=p.gpr[6],number=p.gpr[11],fd_out=p.gpr[5];
        const auto out=p.gpr[5];
        const auto arg=p.gpr[3];
        const bool mcrf_actual=p.pc==0x21348;
        const auto cr_before=p.cr,xer_before=p.xer;
        r=proc.run(p,m,1);retired+=r.cpu.retired;
        if(mcrf_actual){
            CHECK(advance && w==0x4e000000 && p.pc==0x2134c &&
                r.cpu.reason==Stop::budget && r.cpu.retired==1 && p.xer==xer_before &&
                p.cr==((cr_before&~0x0000f000u)|((cr_before>>16)&0x0000f000u)));
        }
        if(proc.sparse_spinlock_initializations()!=count){
            CHECK(imp && imp->sparse_spinlock_initialize() && p.gpr[3]==arg && m.read(arg,4)==0 &&
                 proc.sparse_spinlock_initializations()==count+1);
        }
        if(proc.sparse_spinlock_locks()!=lock_count){
            CHECK(imp && imp->sparse_spinlock_lock() && p.gpr[3]==arg && m.read(arg,4)==0xabadcafe &&
                proc.sparse_spinlock_owned(arg) && proc.sparse_spinlock_locks()==lock_count+1);
        }
        if(proc.sparse_spinlock_unlocks()!=unlock_count){
            CHECK(imp && imp->sparse_spinlock_unlock() && p.gpr[3]==arg && m.read(arg,4)==0 &&
                !proc.sparse_spinlock_owned(arg) && proc.sparse_spinlock_unlocks()==unlock_count+1);
        }
        if(!has_object && proc.mmapper_memory_object()){
            const auto& obj=*proc.mmapper_memory_object();
            CHECK(imp && imp->mmapper_allocate_memory() && obj.id==0x08000001 && obj.size==0x100000 &&
                obj.flags==0x400 && obj.alignment==0x100000 && p.gpr[3]==0 && m.read(out,4)==obj.id &&
                m.mmapper_backing_size()==obj.size && m.mmapper_backing_zeroed() &&
                !m.covers(obj.id,1) && !m.covers(0x20000000,1));
            CHECK(m.user_memory_size().total==32u*1024*1024 && m.user_memory_size().available==31u*1024*1024);
        }
        if(!has_map && m.mmapper_mapped()){
            CHECK(syscall && number==337 && map_out==0xd0100a40 && p.gpr[3]==0 &&
                m.read(map_out,4)==base && m.mmapper_backing_zeroed() &&
                m.user_memory_size().available==31*size && m.covers(base,size) &&
                !m.covers(base+size,1) && !m.valid_output(base,4));
        }
        if(target_before==target && imp && imp->nid==create_nid && r.cpu.reason==Stop::budget){
            CHECK(proc.lwmutex_queues().size()==queue_count+1);
            const auto& q=proc.lwmutex_queues().back();
            CHECK(q.control==target && q.attribute==0x12 && !q.name_be &&
                m.read(target,8)==0xffffffff00000000ull && m.read(target+8,4)==0x12 &&
                m.read(target+12,4)==0 && m.read(target+16,4)==q.id && !m.read(target+20,4) && p.gpr[3]==0);
        }
        if(syscall && number==801){
            CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1 && fd_out==0xd0100950 &&
                p.gpr[3]==0 && m.read(fd_out,4)==3 && proc.ram_output()->exists() &&
                proc.ram_output()->live() && proc.ram_output()->opens()==1 &&
                proc.ram_output()->bytes().empty());
        }
        if(syscall && number==834){
            CHECK(advance_chmod && r.cpu.reason==Stop::budget && r.cpu.retired==1 && p.gpr[3]==0 &&
                proc.ram_output()->mode()==0644 && proc.ram_output()->chmods()==1);
        }
        if(mapped_first_actual_lock)CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1 && p.gpr[3]==0 &&
            m.read(target,8)==0x100000000ull && m.read(target+8,8)==lock_attributes &&
            m.read(target+16,8)==lock_id_pad && proc.lwmutex_queues().size()==queue_count);
        if(target_before==tls_target && imp && imp->nid==create_nid && r.cpu.reason==Stop::budget){
            CHECK(proc.lwmutex_queues().size()==queue_count+1&&m.owned_initial_tls_range(tls_target,24)&&p.gpr[3]==0);
            const auto& q=proc.lwmutex_queues().back();
            CHECK(q.control==tls_target&&q.attribute==0x12&&!q.name_be&&m.read(tls_target,8)==0xffffffff00000000ull&&
                 m.read(tls_target+8,4)==0x12&&!m.read(tls_target+12,4)&&m.read(tls_target+16,4)==q.id&&!m.read(tls_target+20,4));
        }
        if(target_before==tls_second && imp && imp->nid==create_nid && r.cpu.reason==Stop::budget){
            CHECK(second&&proc.lwmutex_queues().size()==queue_count+1&&m.owned_initial_tls_range(tls_second,24)&&p.gpr[3]==0);
            const auto& q=proc.lwmutex_queues().back();
            CHECK(q.control==tls_second&&q.attribute==0x12&&!q.name_be&&m.read(tls_second,8)==0xffffffff00000000ull&&
                 m.read(tls_second+8,4)==0x12&&!m.read(tls_second+12,4)&&m.read(tls_second+16,4)==q.id&&!m.read(tls_second+20,4));
        }
        if(target_before==tls_third && imp && imp->nid==create_nid && r.cpu.reason==Stop::budget){
            CHECK(third&&proc.lwmutex_queues().size()==queue_count+1&&m.owned_initial_tls_range(tls_third,24)&&p.gpr[3]==0);
            const auto& q=proc.lwmutex_queues().back();
            CHECK(q.control==tls_third&&q.attribute==0x12&&!q.name_be&&m.read(tls_third,8)==0xffffffff00000000ull&&
                 m.read(tls_third+8,4)==0x12&&!m.read(tls_third+12,4)&&m.read(tls_third+16,4)==q.id&&!m.read(tls_third+20,4));
        }
        if(mapped_later_actual_lock){
            if(recursive){
                CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==1&&!p.gpr[3]&&!p.gpr[4]&&
                    proc.lwmutex_queues().size()==queue_count && m.read(target,8)==later_words[0]&&
                    m.read(target+8,8)==later_words[1]+1 && m.read(target+16,8)==later_words[2]);
                ++reacquisitions;
            }else{
                CHECK(r.cpu.reason==Stop::model_limit&&r.cpu.retired==1&&p.gpr[3]==target&&!p.gpr[4]&&
                     proc.lwmutex_queues().size()==queue_count);
                for(unsigned i=0;i<3;++i)CHECK(m.read(target+8*i,8)==later_words[i]);
            }
        }
        if(observed_stat){
            if(stat){
                stat_regs[3]=0;CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1&&p.gpr==stat_regs&&proc.ram_output()->fstats()==before_fstats+1);
                CHECK(m.read(stat_out,4)==0100644&&m.read(stat_out+4,4)==0&&m.read(stat_out+8,4)==0&&
                    m.read(stat_out+12,8)==0&&m.read(stat_out+20,8)==0&&m.read(stat_out+28,8)==0&&m.read(stat_out+36,8)==0&&m.read(stat_out+44,8)==4096);
                CHECK(m.read(stat_out-4,4)==stat_before.front()&&m.read(stat_out+52,4)==stat_before.back());
                CHECK(proc.ram_output()->live()&&proc.ram_output()->opens()==1&&proc.ram_output()->chmods()==1&&proc.ram_output()->bytes().empty()&&proc.ram_output()->mode()==0644);
            }else{
                CHECK(r.cpu.reason==Stop::unhandled_syscall&&p.gpr==stat_regs&&proc.ram_output()->fstats()==before_fstats);
                for(unsigned i=0;i<15;++i)CHECK(m.read(stat_out-4+4*i,4)==stat_before[i]);
            }
        }
        if(mapped_unlock){
            if(release&&recursive_releases<reacquisitions){
                CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1 && !p.gpr[3] && proc.lwmutex_queues().size()==queue_count &&
                    m.read(target,8)==unlock_words[0]&&m.read(target+8,8)==unlock_words[1]-1&&m.read(target+16,8)==unlock_words[2]);
                ++recursive_releases;
            }else{
                CHECK(r.cpu.reason==(release?Stop::model_limit:Stop::memory)&&r.cpu.retired==1&&p.gpr[3]==target&&proc.lwmutex_queues().size()==queue_count);
                for(unsigned i=0;i<3;++i)CHECK(m.read(target+8*i,8)==unlock_words[i]);
            }
        }
        if(r.cpu.reason!=Stop::budget)break;
    }

    if(!second)CHECK(retired==4680&&proc.import_calls()==37&&r.cpu.reason==Stop::memory&&r.cpu.pc==0x1ff0e88&&
       r.cpu.detail==0x2f85c0ef&&p.gpr[3]==0x1fd1698&&p.gpr[4]==0x10000300&&m.owned_initial_tls_range(p.gpr[3],24));
    else if(!third) {
        constexpr U third_target=tls_third;
        std::cout<<"THIRD pc=0x"<<std::hex<<r.cpu.pc<<" op=0x"<<r.cpu.opcode<<" detail=0x"<<r.cpu.detail
            <<" r3=0x"<<p.gpr[3]<<" r4=0x"<<p.gpr[4]<<" b0=0x"<<m.read(third_target,8)<<" b8=0x"<<m.read(third_target+8,8)
            <<" b16=0x"<<m.read(third_target+16,8)<<std::dec<<" owned="<<m.owned_initial_tls_range(third_target,24)
            <<" retired="<<retired<<" imports="<<proc.import_calls()<<" stop="<<name(r.cpu.reason)<<std::endl;
        CHECK(retired==4816&&proc.import_calls()==38&&r.cpu.reason==Stop::memory&&r.cpu.pc==0x1ff0e88&&
            r.cpu.opcode==0x44000002&&r.cpu.detail==create_nid&&p.gpr[3]==third_target&&p.gpr[4]==attr&&
            m.owned_initial_tls_range(third_target,24)&&m.read(third_target,8)==0&&m.read(third_target+8,8)==0&&m.read(third_target+16,8)==0);
        CHECK(m.read(tls_second,8)==0xffffffff00000000ull&&m.read(tls_second+8,4)==0x12&&
            !m.read(tls_second+12,4)&&m.read(tls_second+16,4)!=m.read(tls_target+16,4)&&
            !m.data_prefix(tls_second,24,false)&&!m.data_prefix(tls_second,24,true));
    }
    else if(!recursive){
        CHECK(retired==5001&&proc.import_calls()==40&&r.cpu.reason==Stop::model_limit&&r.cpu.pc==0x1ff0ea8&&
            r.cpu.opcode==0x44000002&&r.cpu.detail==lock_nid&&p.gpr[3]==target&&!p.gpr[4]);
        CHECK(m.read(tls_third,8)==0xffffffff00000000ull&&m.read(tls_third+8,4)==0x12&&!m.read(tls_third+12,4)&&
          m.read(tls_third+16,4)!=m.read(tls_target+16,4)&&m.read(tls_third+16,4)!=m.read(tls_second+16,4)&&
          !m.data_prefix(tls_third,24,false)&&!m.data_prefix(tls_third,24,true));
    }
    if(recursive&&!release){
        CHECK(retired==5226&&proc.import_calls()==42&&r.cpu.reason==Stop::memory&&r.cpu.pc==0x1ff0ec8&&
            r.cpu.opcode==0x44000002&&r.cpu.detail==unlock_nid&&p.gpr[3]==target&&reacquisitions==2&&
            m.read(target,8)==0x100000000ull&&m.read(target+8,4)==0x12&&m.read(target+12,4)==2);
        CHECK(m.read(tls_third,8)==0xffffffff00000000ull&&m.read(tls_third+8,4)==0x12&&!m.read(tls_third+12,4)&&
          m.read(tls_third+16,4)!=m.read(tls_target+16,4)&&m.read(tls_third+16,4)!=m.read(tls_second+16,4));
    }
    if(release&&!stat){
        CHECK(retired==5320&&proc.import_calls()==42&&r.cpu.reason==Stop::unhandled_syscall&&r.cpu.pc==0x216a4&&
          r.cpu.opcode==0x44000002&&p.gpr[11]==809&&p.gpr[3]==3&&p.gpr[4]==0xd0100700&&reacquisitions==2&&recursive_releases==1&&
          m.read(target,8)==0x100000000ull&&m.read(target+8,4)==0x12&&m.read(target+12,4)==1);
    }
    if(stat){
        CHECK(retired==6028&&proc.import_calls()==46&&r.cpu.reason==Stop::unhandled_syscall&&r.cpu.pc==0x21150&&
            r.cpu.opcode==0x44000002&&p.gpr[11]==818&&p.gpr[3]==3&&!p.gpr[4]&&p.gpr[5]==2&&p.gpr[6]==0xd01007c0&&
            reacquisitions==3&&recursive_releases==2&&m.read(target+12,4)==1&&proc.ram_output()->fstats()==1);
    }
    CHECK(m.read(tls_target,8)==0xffffffff00000000ull&&m.read(tls_target+8,4)==0x12&&
       !m.read(tls_target+12,4)&&!m.data_prefix(tls_target,24,false)&&!m.data_prefix(tls_target,24,true));
    CHECK(proc.ram_output()&&proc.ram_output()->exists()&&proc.ram_output()->chmods()==1&&proc.ram_output()->live()&&proc.ram_output()->bytes().empty());
    std::cout<<"NATURAL ramfs opens="<<proc.ram_output()->opens()<<" chmods="<<proc.ram_output()->chmods()
        <<" mode="<<std::oct<<proc.ram_output()->mode()<<std::dec<<" bytes="<<proc.ram_output()->bytes().size()<<"\n";
    const auto queues=proc.lwmutex_queues();
    CHECK(std::count_if(queues.begin(),queues.end(),[](const auto& q){return q.control==target;})==1);
    CHECK(std::count_if(queues.begin(),queues.end(),[](const auto& q){return q.control==tls_second;})==(second?1:0));
    CHECK(std::count_if(queues.begin(),queues.end(),[](const auto& q){return q.control==tls_third;})==(third?1:0));
    CHECK(!m.data_prefix(target,24,false)&&!m.data_prefix(target,24,true));
    CHECK(!m.mmapper_backing_zeroed() && m.user_memory_size().available==31*size);
    CHECK(proc.mmapper_memory_object() && m.mmapper_mapped() && !proc.gcm_first_segment() && !proc.rsx_fifo_stats().publishes);
    std::cout<<(advance?"NATURAL stop=":"PRIOR milestone=")<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<r.cpu.opcode<<" detail=0x"<<r.cpu.detail<<std::dec
        <<" retired="<<retired<<" imports="<<proc.import_calls()<<" initialized="<<proc.sparse_spinlock_initializations()
        <<" acquired="<<proc.sparse_spinlock_locks()<<" released="<<proc.sparse_spinlock_unlocks()<<" GCMcontext="<<bool(proc.gcm_first_segment())<<" accepted_publications="<<proc.rsx_fifo_stats().publishes<<"\n";
    std::cout<<"public mmapper mapping checks="<<checks<<" no game or physical render claim\n";
}
int main(int argc,char** argv){
    CHECK(argc==2 || (argc==3 && (std::string_view(argv[2])=="--second"||std::string_view(argv[2])=="--third"||std::string_view(argv[2])=="--recursive"||std::string_view(argv[2])=="--recursive-unlock"||std::string_view(argv[2])=="--fstat")));
    auto b=file(argv[1]);direct(b);const bool second=argc==3,stat=second&&std::string_view(argv[2])=="--fstat",release=stat||(second&&std::string_view(argv[2])=="--recursive-unlock"),recursive=release||(second&&std::string_view(argv[2])=="--recursive"),third=recursive||(second&&std::string_view(argv[2])=="--third");
    if(second)second_direct(b);
    if(third)third_direct(b);
    if(recursive)recursive_direct(b,release);
    if(stat)fstat_direct();
    actual(b,second,third,recursive,release,stat);
}
