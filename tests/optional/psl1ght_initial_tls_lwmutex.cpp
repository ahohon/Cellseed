#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <algorithm>
#include <fstream>
#include <filesystem>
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
    explicit Harness(std::span<const std::uint8_t> b,bool enable=true,bool tls=true,bool reserve=true,bool map=true,bool mutex=true,bool lock=true,bool tls_mutex=true,bool second=false,bool third=false,bool recursive=false,bool release=false,bool final_unlock=false,bool tls_lock=false,bool stdio_probe=false,bool stdout_error=false,bool tls_recursive=false,bool mapped_tty=false,bool mapped_ramfs=false,bool pad_init=false,bool extra_object=false,bool second_map=false,bool gcm_mmapper=false,bool gcm_label=false,bool gcm_graphics=false,bool pad_info=false,bool sdk_flip=false)
      :e(load_elf(b,m,options)),proc(e.tls){
        CHECK(e && e.tls);
        CHECK(proc.enable_sparse_spinlock_initialize() && proc.enable_mmapper_address_reservation() &&
            proc.enable_sparse_spinlock_lock() && proc.enable_sparse_spinlock_unlock());
        if(enable){CHECK(proc.enable_mmapper_memory_object());if(map){CHECK(proc.enable_mmapper_search_map());if(mutex){CHECK(proc.enable_mapped_lwmutex_create());if(lock){CHECK(proc.enable_mapped_lwmutex_lock());if(tls_mutex)CHECK(proc.enable_initial_tls_lwmutex_create());}}}}
        if(second)CHECK(proc.enable_initial_tls_second_lwmutex_create());
        if(third)CHECK(proc.enable_initial_tls_third_lwmutex_create());
        if(recursive)CHECK(proc.enable_mapped_lwmutex_recursive_lock());
        if(release)CHECK(proc.enable_mapped_lwmutex_recursive_unlock());
        if(final_unlock)CHECK(proc.enable_mapped_lwmutex_final_unlock());
        if(tls_lock)CHECK(proc.enable_initial_tls_second_lwmutex_lock());
        if(stdio_probe)CHECK(proc.enable_rsxtimestamp_ram_output()&&proc.enable_rsxtimestamp_virtual_chmod()&&proc.enable_rsxtimestamp_virtual_fstat());
        if(stdout_error)CHECK(proc.enable_rsxtimestamp_stdout_fstat_error());
        if(tls_recursive)CHECK(proc.enable_initial_tls_owned_lwmutex_operations());
        if(mapped_tty)CHECK(proc.enable_rsxtimestamp_mapped_tty_capture());
        if(mapped_ramfs)CHECK(proc.enable_rsxtimestamp_mapped_ramfs_append());
        if(pad_init)CHECK(proc.enable_rsxtimestamp_disconnected_pad_io());
        if(extra_object)CHECK(proc.enable_extended_mmapper_allocation()&&m.enable_large_user_arena()&&m.enable_extended_mmapper_quota());
        if(second_map)CHECK(proc.enable_second_mmapper_search_map());
        if(gcm_mmapper)CHECK(proc.enable_rsx_clear_state()&&proc.enable_second_mmapper_gcm_io()&&m.enable_second_mmapper_rsx_io());
        if(gcm_label)CHECK(proc.enable_gcm_label_address());
        if(gcm_graphics)CHECK(proc.enable_gcm_graphics_handler());
        if(pad_info)CHECK(proc.enable_rsxtimestamp_disconnected_pad_info());
        if(sdk_flip)CHECK(proc.enable_gcm_sdk_flip_enqueue());
        CHECK(proc.imports().bind(b,m,true).empty());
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
void recursive_direct(const std::vector<std::uint8_t>& b,bool release,bool final_unlock){
    {Lv2Process p;CHECK(!p.enable_mapped_lwmutex_recursive_lock());}
    auto verify=[&](Harness& h,bool accepted,U expected_depth,U expected_rc,Stop reason,std::optional<U> expected_owner={}){
        const auto snapshot=[&](){
            std::array<U,15> words{};
            for(unsigned i=0;i<5;++i)words[i]=h.m.read(target-8+8*i,8);
            for(unsigned i=0;i<3;++i){words[5+i]=h.m.read(tls_target+8*i,8);words[8+i]=h.m.read(tls_second+8*i,8);words[11+i]=h.m.read(tls_third+8*i,8);}
            words[14]=h.m.user_memory_size().available;return words;
        };
        auto words=snapshot();const auto queues=h.proc.lwmutex_queues();
        std::vector<LwMutexQueue> saved(queues.begin(),queues.end());auto regs=h.p.gpr;
        if(accepted){regs[3]=expected_rc;words[2]=(words[2]&0xffffffff00000000ull)|expected_depth;
            if(expected_owner)words[1]=(*expected_owner<<32)|(words[1]&0xffffffffull);}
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
    if(!final_unlock)return;
    {Lv2Process p;CHECK(!p.enable_mapped_lwmutex_final_unlock());}
    const auto prepare_final=[&](Harness& h){
        prepare_release(h);verify(h,true,1,0,Stop::budget);unlock_args(h);verify(h,true,0,0,Stop::budget);unlock_args(h);
        CHECK(h.m.read(target,4)==1 && !h.m.read(target+4,4) && !h.m.read(target+12,4));
    };
    {Harness h(b,true,true,true,true,true,true,true,true,true,true,true,true);prepare_final(h);
     CHECK(!h.proc.enable_mapped_lwmutex_final_unlock());
     h.m.write(target-8,8,0x1122334455667788ull);h.m.write(target+20,4,0xcafefeed);h.m.write(target+24,8,0xdeadbeefabcdef00ull);
     verify(h,true,0,0,Stop::budget,0xffffffffu);
     relock_args(h);verify(h,true,0,0,Stop::budget,1);unlock_args(h);verify(h,true,0,0,Stop::budget,0xffffffffu);
     unlock_args(h);verify(h,false,0,0,Stop::model_limit);
     CHECK(!h.m.data_prefix(target,24,false)&&!h.m.data_prefix(target,24,true)&&!h.m.valid_output(target,4));
     Memory dma(256*1024);std::uint32_t op=0;CHECK(!h.m.fetch32(target,op)&&!dma.copy_from(0,h.m,target,24)&&!h.m.copy_from(target,dma,0,24));
    }
    {Harness h(b,true,true,true,true,true,true,true,true,true,true,true);prepare_final(h);verify(h,false,0,0,Stop::model_limit);}
    {Harness h(b,true,true,true,true,true,true,true,true,true,true,true,true);prepare_recursive(h,false);unlock_args(h);verify(h,false,0,0,Stop::model_limit);}
    for(auto [offset,value]:std::array<std::pair<U,U>,6>{{{0,2},{0,0xffffffffu},{0,0xfffffffeu},{4,1},{8,0x22},{16,0x95009999}}}){
      Harness h(b,true,true,true,true,true,true,true,true,true,true,true,true);prepare_final(h);h.m.write(target+offset,4,value);
      verify(h,false,0,0,Stop::model_limit);
    }
    for(auto [reg,value]:std::array<std::pair<unsigned,U>,3>{{{3,target+8},{3,tls_target},{13,0}}}){
      Harness h(b,true,true,true,true,true,true,true,true,true,true,true,true);prepare_final(h);h.p.gpr[reg]=value;
      verify(h,false,0,0,reg==3?Stop::memory:Stop::model_limit);
    }
    {Harness h(b,true,true,true,true,true,true,true,true,true,true,true,true);prepare_final(h);Ppu foreign=h.p;
      CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit && h.m.read(target,4)==1);}
    {Harness h(b,true,true,true,true,true,true,true,true,true,true,true,true);prepare_final(h);Memory foreign(1u<<25);
      CHECK(h.proc.run(h.p,foreign,1).cpu.reason==Stop::model_limit && h.m.read(target,4)==1);}
    std::cout<<"bounded mapped lwmutex final-release cumulative direct checks="<<checks<<"\n";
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
constexpr U seek_out=0xd01007c0;
void lseek_direct(){
    struct Test {
        Memory m{0x3000}; Ppu p; RamOutput f{RamOutput::Profile::rsxtimestamp_append};
        U clock=0;
        Test(){CHECK(m.map_main_stack());m.set_image_readable({{0x1000,0x400}});m.set_image_writable({{0x1300,0x100}});
            constexpr std::string_view path="/dev_hdd0/tmp/rsxtimestamp.log";
            for(unsigned i=0;i<path.size();++i)m.write(0x1000+i,1,static_cast<unsigned char>(path[i]));
            m.write(0x1000+path.size(),1,0);m.write(0x1300,8,0x41ff001b420a0d43ull);
            m.write(seek_out-8,8,0x1234567887654321ull);m.write(seek_out,8,UINT64_MAX);m.write(seek_out+8,8,0xaabbccddeeff1020ull);
        }
        Stop call(unsigned n,U a=0,U b=0,U c=0,U d=0,U e=0,U g=0){
            p.gpr[3]=a;p.gpr[4]=b;p.gpr[5]=c;p.gpr[6]=d;p.gpr[7]=e;p.gpr[8]=g;return f.syscall(n,p,m,clock);
        }
        void enable(){CHECK(f.enable_virtual_chmod()&&f.enable_virtual_fstat()&&f.enable_virtual_lseek()&&!f.enable_virtual_lseek());}
        void open(){CHECK(call(801,0x1000,0x441,Memory::initial_sp-0x20,0644)==Stop::running&&!p.gpr[3]&&f.exists()&&f.live()&&!f.position());}
        auto snapshot(){return std::array<U,3>{m.read(seek_out-8,8),m.read(seek_out,8),m.read(seek_out+8,8)};}
        auto metadata(){return std::array<U,6>{f.opens(),f.closes(),f.chmods(),f.writes(),f.fstats(),f.mode()};}
        void check_seek(){
            const auto prior=snapshot();const auto calls=f.seeks();const auto meta=metadata();
            const std::vector<std::uint8_t> data(f.bytes().begin(),f.bytes().end());
            CHECK(call(818,3,0,2,seek_out,0x9876,0x5432)==Stop::running&&!p.gpr[3]&&f.seeks()==calls+1);
            CHECK(p.gpr[4]==0&&p.gpr[5]==2&&p.gpr[6]==seek_out&&p.gpr[7]==0x9876&&p.gpr[8]==0x5432&&
                f.position()==data.size()&&m.read(seek_out,8)==data.size()&&m.read(seek_out-8,8)==prior[0]&&m.read(seek_out+8,8)==prior[2]);
            CHECK(metadata()==meta&&f.live()&&f.exists()&&std::equal(data.begin(),data.end(),f.bytes().begin(),f.bytes().end()));
        }
        void wr(U n,U src=0x1300){CHECK(call(803,3,src,n,Memory::initial_sp-0x10)==Stop::running&&!p.gpr[3]&&m.read(Memory::initial_sp-0x10,8)==n);}
    };
    {Test t;CHECK(!t.f.enable_virtual_lseek()&&t.f.enable_virtual_chmod()&&!t.f.enable_virtual_lseek()&&t.f.enable_virtual_fstat());
      t.open();const auto b=t.snapshot();CHECK(!t.f.enable_virtual_lseek()&&t.call(818,3,0,2,seek_out)==Stop::unhandled_syscall&&t.p.gpr[3]==3&&t.snapshot()==b&&!t.f.seeks());}
    {RamOutput old;CHECK(!old.enable_virtual_lseek());Lv2Process p;CHECK(!p.enable_rsxtimestamp_virtual_lseek());}
    {Test t;t.enable();const auto b=t.snapshot();CHECK(t.call(818,3,0,2,seek_out)==Stop::running&&t.p.gpr[3]==0xffffffff8001002aull&&t.snapshot()==b&&!t.f.seeks()&&!t.f.position());}
    {Test t;t.enable();t.clock=1500000;t.open();t.check_seek();
      t.clock=2500000;t.wr(8);CHECK(t.f.position()==8&&t.f.bytes().size()==8);t.check_seek();
      CHECK(t.call(804,3)==Stop::running&&!t.f.live()&&!t.f.position());
      t.clock=3500000;t.open();CHECK(t.f.bytes().size()==8);t.wr(0);CHECK(!t.f.position()&&t.f.bytes().size()==8);
      t.clock=4500000;t.wr(3);CHECK(t.f.position()==11&&t.f.bytes().size()==11);
      CHECK(t.f.bytes()[0]==0x41&&t.f.bytes()[7]==0x43&&t.f.bytes()[8]==0x41&&t.f.bytes()[9]==0xff&&t.f.bytes()[10]==0);
      t.check_seek();
      CHECK(t.call(809,3,stat_out)==Stop::running&&!t.p.gpr[3]&&t.m.read(stat_out+20,8)==4&&t.m.read(stat_out+28,8)==4&&t.m.read(stat_out+36,8)==11&&t.f.position()==11);
      // A seek affects the cursor only, not virtual timestamps or contents.
      t.clock=9000000;t.check_seek();CHECK(t.call(809,3,stat_out)==Stop::running&&!t.p.gpr[3]&&t.m.read(stat_out+20,8)==4&&t.m.read(stat_out+28,8)==4&&t.m.read(stat_out+36,8)==11);
      CHECK(t.call(804,3)==Stop::running&&!t.f.position());t.open();CHECK(!t.f.position());
      const auto prior=t.snapshot();const auto seeks=t.f.seeks();const auto meta=t.metadata();
      for(U fd:std::array<U,4>{0,1,4,0x100000003ull})CHECK(t.call(818,fd,0,2,seek_out)==Stop::running&&t.p.gpr[3]==0xffffffff8001002aull&&t.snapshot()==prior&&!t.f.position()&&t.f.seeks()==seeks&&t.metadata()==meta);
      for(U offset:std::array<U,3>{1,UINT64_MAX,0x100000000ull})CHECK(t.call(818,3,offset,2,seek_out)==Stop::model_limit&&t.p.gpr[3]==3&&t.snapshot()==prior&&!t.f.position()&&t.f.seeks()==seeks&&t.metadata()==meta);
      for(U whence:std::array<U,4>{0,1,3,0x100000002ull})CHECK(t.call(818,3,0,whence,seek_out)==Stop::model_limit&&t.p.gpr[3]==3&&t.snapshot()==prior&&!t.f.position()&&t.f.seeks()==seeks&&t.metadata()==meta);
      for(U dst:std::array<U,7>{0,seek_out+1,seek_out+8,seek_out-8,base,Memory::initial_tls_data,0x100000000ull})
         CHECK(t.call(818,3,0,2,dst)==Stop::model_limit&&t.p.gpr[3]==3&&t.snapshot()==prior&&!t.f.position()&&t.f.seeks()==seeks&&t.metadata()==meta);
      {Memory missing_stack{0x3000};Ppu p;p.gpr[3]=3;p.gpr[5]=2;p.gpr[6]=seek_out;
        CHECK(t.f.syscall(818,p,missing_stack,t.clock)==Stop::running&&p.gpr[3]==0xffffffff8001000dull&&t.snapshot()==prior&&!t.f.position()&&t.f.seeks()==seeks&&t.metadata()==meta);}
      CHECK(t.call(803,3,0x1300,RamOutput::capacity,Memory::initial_sp-0x10)==Stop::model_limit&&!t.f.position()&&t.f.bytes().size()==11);
      CHECK(t.call(803,3,0,1,Memory::initial_sp-0x10)==Stop::running&&t.p.gpr[3]==0xffffffff8001000dull&&!t.f.position()&&t.f.bytes().size()==11);
      t.check_seek();t.f.process_terminated();CHECK(!t.f.live()&&!t.f.position()&&t.f.bytes().size()==11);
      CHECK(t.call(818,3,0,2,seek_out)==Stop::running&&t.p.gpr[3]==0xffffffff8001002aull);
    }
    std::cout<<"bounded virtual rsxtimestamp lseek cumulative direct checks="<<checks<<"\n";
}
void tls_second_lock_direct(const std::vector<std::uint8_t>& b){
    const auto args=[](Harness& h){h.p.pc=find_trap(h.proc,lock_nid);h.p.gpr[3]=tls_second;h.p.gpr[4]=0;};
    const auto prep=[&](Harness& h){prepare_recursive(h);args(h);};
    const auto verify=[&](Harness& h,bool success,Stop reason){
        const auto snapshot=[&](){
            std::array<U,15> words{};
            for(unsigned i=0;i<5;++i)words[i]=h.m.read(tls_second-8+8*i,8);
            for(unsigned i=0;i<3;++i){words[5+i]=h.m.read(tls_target+8*i,8);words[8+i]=h.m.read(tls_third+8*i,8);words[11+i]=h.m.read(target+8*i,8);}
            words[14]=h.m.user_memory_size().available;return words;
        };
        auto words=snapshot();const auto queues=h.proc.lwmutex_queues();std::vector<LwMutexQueue> saved(queues.begin(),queues.end());auto regs=h.p.gpr;
        if(success){regs[3]=0;words[1]=0x100000000ull;}
        CHECK(h.call().cpu.reason==reason&&h.p.gpr==regs&&snapshot()==words);
        const auto after=h.proc.lwmutex_queues();CHECK(after.size()==saved.size());
        for(unsigned i=0;i<saved.size();++i)CHECK(after[i].control==saved[i].control&&after[i].id==saved[i].id&&after[i].attribute==saved[i].attribute&&after[i].name_be==saved[i].name_be);
    };
    {Lv2Process p;CHECK(!p.enable_initial_tls_second_lwmutex_lock());}
    {Harness h(b,true,true,true,true,true,true,true,true,true,true,true,true,true);prep(h);
      CHECK(!h.proc.enable_initial_tls_second_lwmutex_lock());
      h.m.write(tls_second-8,8,0x1122334455667788ull);h.m.write(tls_second+20,4,0xcafefeed);h.m.write(tls_second+24,8,0xdeadbeefabcdef00ull);
      verify(h,true,Stop::budget);
      CHECK(!h.m.data_prefix(tls_second,24,false)&&!h.m.data_prefix(tls_second,24,true)&&!h.m.valid_output(tls_second,4));
      Memory dma(256*1024);std::uint32_t op=0;CHECK(!h.m.fetch32(tls_second,op)&&!dma.copy_from(0,h.m,tls_second,24)&&!h.m.copy_from(tls_second,dma,0,24));
      args(h);verify(h,false,Stop::model_limit);
    }
    {Harness h(b,true,true,true,true,true,true,true,true,true,true,true,true);prep(h);verify(h,false,Stop::memory);}
    {Harness h(b,true,true,true,true,true,true,true,true,true,true,true,true,true);prepare_recursive(h,false);args(h);verify(h,false,Stop::model_limit);}
    {Harness h(b,true,true,true,true,true,true,true,true,true,true,true,true,true);prep(h);h.p.pc=find_trap(h.proc,unlock_nid);verify(h,false,Stop::memory);}
    for(auto [offset,value]:std::array<std::pair<U,U>,6>{{{0,2},{0,0xfffffffeu},{4,1},{8,0x22},{12,1},{16,0x95009999}}}){
      Harness h(b,true,true,true,true,true,true,true,true,true,true,true,true,true);prep(h);h.m.write(tls_second+offset,4,value);
      verify(h,false,Stop::model_limit);
    }
    for(auto [reg,value]:std::array<std::pair<unsigned,U>,5>{{{3,tls_second+8},{3,tls_target},{3,tls_third},{4,1},{13,0}}}){
      Harness h(b,true,true,true,true,true,true,true,true,true,true,true,true,true);prep(h);h.p.gpr[reg]=value;
      verify(h,false,reg==4?Stop::model_limit:Stop::memory);
    }
    {Harness h(b,true,true,true,true,true,true,true,true,true,true,true,true,true);prep(h);Ppu foreign=h.p;
      CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.m.read(tls_second,4)==0xffffffffu);}
    {Harness h(b,true,true,true,true,true,true,true,true,true,true,true,true,true);prep(h);Memory foreign(1u<<25);
      CHECK(h.proc.run(h.p,foreign,1).cpu.reason==Stop::model_limit&&h.m.read(tls_second,4)==0xffffffffu);}
    // The new progression reaches stdio (not a private-file descriptor). The
    // RAMFS must not pretend to know its metadata or write an output structure.
    for(U fd:std::array<U,3>{0,1,2}){
      Harness h(b,true,true,true,true,true,true,true,true,true,true,true,true,true,true);prep(h);
      h.p.pc=0x1000;h.p.gpr[11]=801;h.p.gpr[3]=0x10000020;h.p.gpr[4]=0x441;h.p.gpr[5]=output;h.p.gpr[6]=0644;h.p.gpr[7]=h.p.gpr[8]=0;
      CHECK(h.call().cpu.reason==Stop::budget&&!h.p.gpr[3]&&h.proc.ram_output()->live()&&h.m.read(output,4)==3);
      constexpr U dst=0xd01000e0;std::array<U,15> guard{};
      for(unsigned i=0;i<15;++i){guard[i]=0x10203040+i;h.m.write(dst-4+4*i,4,guard[i]);}
      h.p.pc=0x1000;h.p.gpr[11]=809;h.p.gpr[3]=fd;h.p.gpr[4]=dst;auto regs=h.p.gpr;
      CHECK(h.call().cpu.reason==Stop::model_limit&&h.p.gpr==regs&&h.proc.ram_output()->live()&&!h.proc.ram_output()->fstats()&&h.proc.ram_output()->bytes().empty());
      for(unsigned i=0;i<15;++i)CHECK(h.m.read(dst-4+4*i,4)==guard[i]);
    }
    std::cout<<"bounded second initial TLS lock cumulative direct checks="<<checks<<"\n";
}
void stdout_fstat_error_direct(const std::vector<std::uint8_t>& b){
    {Lv2Process p;CHECK(!p.enable_rsxtimestamp_stdout_fstat_error());}
    const auto prepare=[&](Harness& h){
        prepare_recursive(h);
        h.p.pc=0x1000;h.p.gpr[11]=801;h.p.gpr[3]=0x10000020;h.p.gpr[4]=0x441;h.p.gpr[5]=output;h.p.gpr[6]=0644;h.p.gpr[7]=h.p.gpr[8]=0;
        CHECK(h.call().cpu.reason==Stop::budget&&!h.p.gpr[3]&&h.proc.ram_output()->live()&&h.m.read(output,4)==3);
    };
    constexpr U dst=0xd01000e0;
    const auto check=[&](Harness& h,U fd,U addr,bool accepted){
        std::array<U,15> guard{};for(unsigned i=0;i<15;++i){guard[i]=0x10203040+i;h.m.write(dst-4+4*i,4,guard[i]);}
        const auto* file=h.proc.ram_output();CHECK(file&&file->live());const auto count=h.proc.stdout_fstat_errors();
        const std::array<U,7> before{file->opens(),file->closes(),file->writes(),file->chmods(),file->fstats(),file->seeks(),file->mode()};
        h.p.pc=0x1000;h.p.gpr[11]=809;h.p.gpr[3]=fd;h.p.gpr[4]=addr;h.p.gpr[5]=0xa1a2a3a4;h.p.gpr[6]=0xb1b2b3b4;
        auto regs=h.p.gpr;if(accepted)regs[3]=0xffffffff8001002aull;
        CHECK(h.call().cpu.reason==(accepted?Stop::budget:Stop::model_limit)&&h.p.gpr==regs&&h.proc.stdout_fstat_errors()==count+(accepted?1:0));
        CHECK(file->live()&&file->exists()&&file->bytes().empty()&&file->position()==0);
        CHECK((std::array<U,7>{file->opens(),file->closes(),file->writes(),file->chmods(),file->fstats(),file->seeks(),file->mode()})==before);
        for(unsigned i=0;i<15;++i)CHECK(h.m.read(dst-4+4*i,4)==guard[i]);
    };
    {Harness h(b,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true);prepare(h);
      CHECK(!h.proc.enable_rsxtimestamp_stdout_fstat_error());check(h,1,dst,true);check(h,1,dst,true);}
    {Harness h(b,true,true,true,true,true,true,true,true,true,true,true,true,true,true);prepare(h);check(h,1,dst,false);}
    for(U fd:std::array<U,2>{0,2}){Harness h(b,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true);prepare(h);check(h,fd,dst,false);}
    for(U addr:std::array<U,5>{0,dst+4,dst-4,base,Memory::initial_tls_data}){
      Harness h(b,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true);prepare(h);check(h,1,addr,false);}
    {Harness h(b,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true);prepare(h);
      h.p.pc=0x1000;h.p.gpr[11]=809;h.p.gpr[3]=1;h.p.gpr[4]=dst;Ppu foreign=h.p;
      CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&!h.proc.stdout_fstat_errors());}
    {Harness h(b,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true);prepare(h);
      h.p.pc=0x1000;h.p.gpr[11]=809;h.p.gpr[3]=1;h.p.gpr[4]=dst;Memory foreign(1u<<25);
      CHECK(h.proc.run(h.p,foreign,1).cpu.reason==Stop::model_limit&&!h.proc.stdout_fstat_errors());}
    std::cout<<"bounded stdout raw-fstat error cumulative direct checks="<<checks<<"\n";
}
void tls_owned_operations_direct(const std::vector<std::uint8_t>& b){
    struct OwnedHarness:Harness{
        OwnedHarness(const std::vector<std::uint8_t>& bytes,bool enable=true)
          :Harness(bytes,true,true,true,true,true,true,true,true,true,true,true,true,true,false,false,enable){}
    };
    {Lv2Process p;CHECK(!p.enable_initial_tls_owned_lwmutex_operations());}
    constexpr std::array<U,4> controls{tls_target,tls_second,tls_third,target};
    const auto args=[](Harness& h,U obj,bool unlock=false){h.p.pc=find_trap(h.proc,unlock?unlock_nid:lock_nid);h.p.gpr[3]=obj;h.p.gpr[4]=unlock?0x1234567887654321ull:0;};
    const auto verify=[&](Harness& h,unsigned index,Stop reason,std::optional<U> new_owner={},std::optional<U> new_depth={},U rc=0){
        const auto snapshot=[&](){
            std::array<U,21> words{};
            for(unsigned k=0;k<controls.size();++k)for(unsigned j=0;j<5;++j)words[k*5+j]=h.m.read(controls[k]-8+8*j,8);
            words[20]=h.m.user_memory_size().available;return words;
        };
        auto words=snapshot();const auto queues=h.proc.lwmutex_queues();std::vector<LwMutexQueue> saved(queues.begin(),queues.end());auto regs=h.p.gpr;
        if(reason==Stop::budget){regs[3]=rc;if(new_owner)words[index*5+1]=(*new_owner<<32)|(words[index*5+1]&0xffffffffull);
            if(new_depth)words[index*5+2]=(words[index*5+2]&0xffffffff00000000ull)|*new_depth;}
        CHECK(h.call().cpu.reason==reason&&h.p.gpr==regs&&snapshot()==words);
        const auto after=h.proc.lwmutex_queues();CHECK(after.size()==saved.size());
        for(unsigned j=0;j<saved.size();++j)CHECK(after[j].control==saved[j].control&&after[j].id==saved[j].id&&after[j].attribute==saved[j].attribute&&after[j].name_be==saved[j].name_be);
    };
    for(unsigned index=0;index<3;++index){
        const U obj=controls[index];
        {OwnedHarness h(b);prepare_recursive(h);CHECK(!h.proc.enable_initial_tls_owned_lwmutex_operations());
         // Another owned TLS control may be held independently; its state is
         // covered by every snapshot of the selected control's operations.
         const auto other=(index+1)%3;args(h,controls[other]);verify(h,other,Stop::budget,1,0);
         h.m.write(obj-8,8,0x1122334455667788ull);h.m.write(obj+20,4,0xcafefeed);h.m.write(obj+24,8,0xdeadbeefabcdef00ull);
         args(h,obj);verify(h,index,Stop::budget,1,0);args(h,obj);verify(h,index,Stop::budget,1,1);
         args(h,obj);verify(h,index,Stop::budget,1,2);
         args(h,obj,true);verify(h,index,Stop::budget,1,1);args(h,obj,true);verify(h,index,Stop::budget,1,0);
         args(h,obj,true);verify(h,index,Stop::budget,0xffffffffu,0);args(h,obj,true);verify(h,index,Stop::model_limit);
         CHECK(!h.m.data_prefix(obj,24,false)&&!h.m.data_prefix(obj,24,true)&&!h.m.valid_output(obj,4));
         Memory dma(256*1024);std::uint32_t op=0;CHECK(!h.m.fetch32(obj,op)&&!dma.copy_from(0,h.m,obj,24)&&!h.m.copy_from(obj,dma,0,24));}
        {OwnedHarness h(b);prepare_recursive(h);args(h,obj);verify(h,index,Stop::budget,1,0);h.m.write(obj+12,4,0xfffffffeu);
         args(h,obj);verify(h,index,Stop::budget,1,0xffffffffu);args(h,obj);verify(h,index,Stop::budget,1,0xffffffffu,0xffffffff80010011ull);
         args(h,obj,true);verify(h,index,Stop::budget,1,0xfffffffeu);}
        {OwnedHarness h(b,false);prepare_recursive(h);args(h,obj);if(index==1){verify(h,index,Stop::budget,1,0);args(h,obj);verify(h,index,Stop::model_limit);}else verify(h,index,Stop::memory);}
        {OwnedHarness h(b);prepare_recursive(h,false);args(h,obj);verify(h,index,Stop::model_limit);}
        for(auto [offset,value]:std::array<std::pair<U,U>,6>{{{0,2},{0,0xfffffffeu},{4,1},{8,0x22},{12,1},{16,0x95009999}}}){
          OwnedHarness h(b);prepare_recursive(h);args(h,obj);h.m.write(obj+offset,4,value);verify(h,index,Stop::model_limit);
        }
        for(auto [reg,value]:std::array<std::pair<unsigned,U>,3>{{{3,obj+8},{4,1},{13,0}}}){
          OwnedHarness h(b);prepare_recursive(h);args(h,obj);h.p.gpr[reg]=value;verify(h,index,reg==4?Stop::model_limit:Stop::memory);
        }
        {OwnedHarness h(b);prepare_recursive(h);args(h,obj);Ppu foreign=h.p;CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.m.read(obj,4)==0xffffffffu);}
        {OwnedHarness h(b);prepare_recursive(h);args(h,obj);Memory foreign(1u<<25);CHECK(h.proc.run(h.p,foreign,1).cpu.reason==Stop::model_limit&&h.m.read(obj,4)==0xffffffffu);}
    }
    {OwnedHarness h(b);prepare_recursive(h);constexpr U src=0x20000760,out=0xd00fff70;
      for(unsigned i=0;i<59;++i)h.m.write(src+i,1,i+1);
      h.m.write(out,4,0x12345678);
      CHECK(h.m.covers(src,59)&&!h.m.data_prefix(src,59,false)&&h.m.valid_output(out,4));
      h.p.pc=0x1000;h.p.gpr[11]=403;h.p.gpr[3]=1;h.p.gpr[4]=src;h.p.gpr[5]=59;h.p.gpr[6]=out;auto regs=h.p.gpr;
      CHECK(h.call().cpu.reason==Stop::model_limit&&h.p.gpr==regs&&h.m.read(out,4)==0x12345678&&h.proc.tty().empty());
      for(unsigned i=0;i<59;++i)CHECK(h.m.read(src+i,1)==i+1);}
    std::cout<<"bounded owned startup TLS mutex operations cumulative direct checks="<<checks<<"\n";
}
void mapped_tty_direct(const std::vector<std::uint8_t>& b){
    struct TtyHarness:Harness{
        explicit TtyHarness(const std::vector<std::uint8_t>& bytes,bool enable=true,bool ramfs=false)
          :Harness(bytes,true,true,true,true,true,true,true,true,true,true,true,true,true,ramfs,false,true,enable){}
    };
    {Lv2Process p;CHECK(!p.enable_rsxtimestamp_mapped_tty_capture());}
    constexpr U src=0x20000760,out=0xd00fff70;
    const auto prepare=[&](Harness& h){
        prepare_recursive(h);
        for(unsigned i=0;i<59;++i)h.m.write(src+i,1,i*37+91);
        h.m.write(out-4,4,0x10203040);h.m.write(out,4,0xaabbccdd);h.m.write(out+4,4,0xdeafbeef);
        CHECK(h.m.covers(src,59)&&!h.m.data_prefix(src,59,false)&&h.m.valid_output(out,4));
    };
    const auto args=[](Harness& h,U channel,U addr,U n,U count){h.p.pc=0x1000;h.p.gpr[11]=403;h.p.gpr[3]=channel;h.p.gpr[4]=addr;h.p.gpr[5]=n;h.p.gpr[6]=count;};
    const auto check=[&](Harness& h,U channel,U addr,U n,U count,bool accepted){
        const auto before=std::array<U,3>{h.m.read(out-4,4),h.m.read(out,4),h.m.read(out+4,4)};
        auto prior=h.proc.tty();const std::vector<TtyByte> saved(prior.begin(),prior.end());std::vector<std::uint8_t> source;
        if(h.m.covers(addr,n)&&n<=h.proc.tty_capacity())for(unsigned i=0;i<n;++i)source.push_back(static_cast<std::uint8_t>(h.m.read(addr+i,1)));
        args(h,channel,addr,n,count);auto regs=h.p.gpr;if(accepted)regs[3]=0;
        CHECK(h.call().cpu.reason==(accepted?Stop::budget:Stop::model_limit)&&h.p.gpr==regs);
        auto after=h.proc.tty();CHECK(after.size()==saved.size()+(accepted?n:0));
        for(unsigned i=0;i<saved.size();++i)CHECK(after[i].channel==saved[i].channel&&after[i].value==saved[i].value);
        if(accepted){CHECK(h.m.read(count,4)==n);for(unsigned i=0;i<n;++i)CHECK(after[saved.size()+i].channel==channel&&after[saved.size()+i].value==source[i]);}
        else CHECK(h.m.read(out,4)==before[1]);
        CHECK(h.m.read(out-4,4)==before[0]&&h.m.read(out+4,4)==before[2]);
        for(unsigned i=0;i<source.size();++i)CHECK(h.m.read(addr+i,1)==source[i]);
    };
    {TtyHarness h(b);prepare(h);CHECK(!h.proc.enable_rsxtimestamp_mapped_tty_capture());check(h,1,src,59,out,true);
      constexpr U end=base+size-5;for(unsigned i=0;i<5;++i)h.m.write(end+i,1,0x80+i);
      check(h,1,end,5,out,true);check(h,1,end,0,out,true);CHECK(h.proc.tty().size()==64);
      CHECK(!h.m.data_prefix(src,59,false)&&!h.m.data_prefix(src,59,true)&&!h.m.valid_output(src,4));
      Memory dma(256*1024);std::uint32_t op=0;CHECK(!h.m.fetch32(src,op)&&!dma.copy_from(0,h.m,src,59)&&!h.m.copy_from(src,dma,0,59));
    }
    {TtyHarness h(b,false);prepare(h);check(h,1,src,59,out,false);}
    for(U channel:std::array<U,2>{0,2}){TtyHarness h(b);prepare(h);check(h,channel,src,59,out,false);}
    for(U count:std::array<U,4>{out+1,src,Memory::initial_tls_data,0x10000}){TtyHarness h(b);prepare(h);check(h,1,src,59,count,false);}
    {TtyHarness h(b);prepare(h);check(h,1,base+size-5,6,out,false);}
    {TtyHarness h(b);prepare(h);h.p.gpr[13]=0;check(h,1,src,59,out,false);}
    {TtyHarness h(b);prepare(h);args(h,1,src,59,out);Ppu foreign=h.p;CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.proc.tty().empty());}
    {TtyHarness h(b);prepare(h);args(h,1,src,59,out);Memory foreign(1u<<25);CHECK(h.proc.run(h.p,foreign,1).cpu.reason==Stop::model_limit&&h.proc.tty().empty());}
    {TtyHarness h(b);prepare(h);const auto cap=h.proc.tty_capacity();CHECK(cap==16384);
      for(unsigned i=0;i<cap;++i)h.m.write(src+i,1,i*131+17);
      check(h,1,src,cap,out,true);check(h,1,src,1,out,false);CHECK(h.proc.tty().size()==cap);}
    {TtyHarness h(b,true,true);prepare(h);
      h.p.pc=0x1000;h.p.gpr[11]=801;h.p.gpr[3]=0x10000020;h.p.gpr[4]=0x441;h.p.gpr[5]=output;h.p.gpr[6]=0644;h.p.gpr[7]=h.p.gpr[8]=0;
      CHECK(h.call().cpu.reason==Stop::budget&&!h.p.gpr[3]&&h.proc.ram_output()->live());
      h.p.pc=0x1000;h.p.gpr[11]=803;h.p.gpr[3]=3;h.p.gpr[4]=src;h.p.gpr[5]=59;h.p.gpr[6]=out;auto regs=h.p.gpr;
      const auto count_before=h.m.read(out,8);CHECK(h.call().cpu.reason==Stop::model_limit&&h.p.gpr==regs&&h.m.read(out,8)==count_before&&h.proc.ram_output()->bytes().empty()&&h.proc.tty().empty());}
    std::cout<<"bounded owned mapped TTY capture cumulative direct checks="<<checks<<"\n";
}
void mapped_ramfs_direct(const std::vector<std::uint8_t>& b){
    struct FileHarness:Harness{
        explicit FileHarness(const std::vector<std::uint8_t>& bytes,bool enable=true)
          :Harness(bytes,true,true,true,true,true,true,true,true,true,true,true,true,true,true,false,true,true,enable){}
    };
    {Lv2Process p;CHECK(!p.enable_rsxtimestamp_mapped_ramfs_append());}
    constexpr U src=0x20000350,out=0xd01007c0;
    const auto open=[&](Harness& h){
        h.p.pc=0x1000;h.p.gpr[11]=801;h.p.gpr[3]=0x10000020;h.p.gpr[4]=0x441;h.p.gpr[5]=output;h.p.gpr[6]=0644;h.p.gpr[7]=h.p.gpr[8]=0;
        CHECK(h.call().cpu.reason==Stop::budget&&!h.p.gpr[3]&&h.proc.ram_output()->live()&&h.m.read(output,4)==3);
    };
    const auto prepare=[&](Harness& h){
        prepare_recursive(h);open(h);for(unsigned i=0;i<59;++i)h.m.write(src+i,1,i*37+91);
        h.m.write(out-8,8,0x1020304050607080ull);h.m.write(out,8,0xaabbccddee924005ull);h.m.write(out+8,8,0xdeafbeef01020304ull);
        CHECK(h.m.covers(src,59)&&!h.m.data_prefix(src,59,false)&&h.m.valid_output(out,8));
    };
    const auto args=[](Harness& h,U fd,U addr,U n,U count){h.p.pc=0x1000;h.p.gpr[11]=803;h.p.gpr[3]=fd;h.p.gpr[4]=addr;h.p.gpr[5]=n;h.p.gpr[6]=count;};
    const auto check=[&](Harness& h,U fd,U addr,U n,U count,bool accepted){
        const auto before=std::array<U,3>{h.m.read(out-8,8),h.m.read(out,8),h.m.read(out+8,8)};
        const auto* file=h.proc.ram_output();CHECK(file);const std::vector<std::uint8_t> saved(file->bytes().begin(),file->bytes().end());
        const auto writes=file->writes(),opens=file->opens(),closes=file->closes(),chmods=file->chmods(),fstats=file->fstats(),seeks=file->seeks();const auto mode=file->mode();
        const bool live=file->live();const auto position=file->position();const auto tty=h.proc.tty();
        std::vector<std::uint8_t> source;if(h.m.covers(addr,n)&&n<=RamOutput::capacity)for(unsigned i=0;i<n;++i)source.push_back(static_cast<std::uint8_t>(h.m.read(addr+i,1)));
        args(h,fd,addr,n,count);auto regs=h.p.gpr;if(accepted)regs[3]=0;
        CHECK(h.call().cpu.reason==(accepted?Stop::budget:Stop::model_limit)&&h.p.gpr==regs);
        CHECK(file->bytes().size()==saved.size()+(accepted?n:0)&&std::equal(saved.begin(),saved.end(),file->bytes().begin()));
        CHECK(file->writes()==writes+(accepted?1:0)&&file->opens()==opens&&file->closes()==closes&&file->chmods()==chmods&&file->fstats()==fstats&&file->seeks()==seeks&&file->mode()==mode&&file->live()==live&&h.proc.tty().size()==tty.size());
        if(accepted){CHECK(h.m.read(count,8)==n);CHECK(std::equal(source.begin(),source.end(),file->bytes().begin()+static_cast<std::ptrdiff_t>(saved.size())));}
        else CHECK(h.m.read(out,8)==before[1]&&file->position()==position);
        CHECK(h.m.read(out-8,8)==before[0]&&h.m.read(out+8,8)==before[2]);
        for(unsigned i=0;i<source.size();++i)CHECK(h.m.read(addr+i,1)==source[i]);
    };
    {FileHarness h(b);prepare(h);CHECK(!h.proc.enable_rsxtimestamp_mapped_ramfs_append());check(h,3,src,59,out,true);
      constexpr U end=base+size-5;for(unsigned i=0;i<5;++i)h.m.write(end+i,1,0x80+i);
      check(h,3,end,5,out,true);check(h,3,end,0,out,true);CHECK(h.proc.ram_output()->bytes().size()==64);
      h.p.pc=0x1000;h.p.gpr[11]=804;h.p.gpr[3]=3;CHECK(h.call().cpu.reason==Stop::budget&&!h.p.gpr[3]&&!h.proc.ram_output()->live());open(h);
      check(h,3,src,2,out,true);CHECK(h.proc.ram_output()->bytes().size()==66);
      CHECK(!h.m.data_prefix(src,59,false)&&!h.m.data_prefix(src,59,true)&&!h.m.valid_output(src,4));
      Memory dma(256*1024);std::uint32_t op=0;CHECK(!h.m.fetch32(src,op)&&!dma.copy_from(0,h.m,src,59)&&!h.m.copy_from(src,dma,0,59));
    }
    {FileHarness h(b,false);prepare(h);check(h,3,src,59,out,false);}
    for(U fd:std::array<U,3>{0,1,4}){FileHarness h(b);prepare(h);check(h,fd,src,59,out,false);}
    for(U count:std::array<U,4>{out+1,src,Memory::initial_tls_data,0x10000}){FileHarness h(b);prepare(h);check(h,3,src,59,count,false);}
    {FileHarness h(b);prepare(h);check(h,3,base+size-5,6,out,false);}
    {FileHarness h(b);prepare(h);h.p.gpr[13]=0;check(h,3,src,59,out,false);}
    {FileHarness h(b);prepare(h);h.p.pc=0x1000;h.p.gpr[11]=804;h.p.gpr[3]=3;CHECK(h.call().cpu.reason==Stop::budget&&!h.p.gpr[3]&&!h.proc.ram_output()->live());check(h,3,src,59,out,false);}
    {FileHarness h(b);prepare(h);args(h,3,src,59,out);Ppu foreign=h.p;CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.proc.ram_output()->bytes().empty());}
    {FileHarness h(b);prepare(h);args(h,3,src,59,out);Memory foreign(1u<<25);CHECK(h.proc.run(h.p,foreign,1).cpu.reason==Stop::model_limit&&h.proc.ram_output()->bytes().empty());}
    {FileHarness h(b);prepare(h);constexpr auto cap=RamOutput::capacity;CHECK(cap==size);
      // Entire exact sole owned object; never expand the mapping or RAMFS quota.
      for(unsigned i=0;i<cap;++i)h.m.write(base+i,1,i*131+17);
      check(h,3,base,cap,out,true);check(h,3,src,1,out,false);CHECK(h.proc.ram_output()->bytes().size()==cap);}
    std::cout<<"bounded owned mapped RAMFS append cumulative direct checks="<<checks<<"\n";
}
void disconnected_pad_direct(const std::vector<std::uint8_t>& b){
    auto pad_trap=[](Lv2Process& p)->U{
        for(U i=0;i<p.imports().count();++i){
            const auto pc=PrxImports::arena+i*PrxImports::stride+8;
            const auto* imp=p.imports().at_trap(pc);
            if(imp&&imp->pad_init())return pc;
        }
        std::abort();
    };
    auto make=[&](bool enabled=true){
        return std::make_unique<Harness>(b,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,enabled);
    };
    auto verify_state=[](const Harness& h,U max){
        CHECK(h.proc.disconnected_pad_io()&&h.proc.disconnected_pad_io()->max_connect==max);
        for(unsigned i=0;i<7;++i)CHECK(!h.proc.disconnected_pad_io()->connected[i]&&!h.proc.disconnected_pad_io()->port_settings[i]);
    };
    auto call=[&](Harness& h,U max,Stop reason,U result){
        h.p.pc=pad_trap(h.proc);h.p.gpr[3]=max;
        auto regs=h.p.gpr;
        const auto r=h.call();
        regs[3]=result;
        CHECK(r.cpu.reason==reason&&r.cpu.retired==1&&h.p.gpr==regs);
    };
    {Lv2Process proc;CHECK(!proc.enable_rsxtimestamp_disconnected_pad_io());}
    for(U max=1;max<=7;++max){
        auto h=make();CHECK(!h->proc.disconnected_pad_io());
        for(U invalid:{0ull,128ull,0xffffffffull}){
            call(*h,invalid,Stop::budget,0xffffffff80121102ull);
            CHECK(!h->proc.disconnected_pad_io());
        }
        call(*h,max,Stop::budget,0);verify_state(*h,max);
        for(U repeat:{0ull,1ull,7ull,8ull,128ull}){
            call(*h,repeat,Stop::budget,0xffffffff80121103ull);verify_state(*h,max);
        }
        CHECK(!h->proc.enable_rsxtimestamp_disconnected_pad_io());
    }
    for(U valid_but_outside:{8ull,127ull}){
        auto h=make();call(*h,valid_but_outside,Stop::model_limit,valid_but_outside);CHECK(!h->proc.disconnected_pad_io());
    }
    {auto h=make(false);call(*h,7,Stop::unhandled_import,7);CHECK(!h->proc.disconnected_pad_io());}
    {auto h=make();h->p.gpr[13]=0;call(*h,7,Stop::model_limit,7);CHECK(!h->proc.disconnected_pad_io());}
    {auto h=make();Ppu foreign=h->p;foreign.pc=pad_trap(h->proc);foreign.gpr[3]=7;
      CHECK(h->proc.run(foreign,h->m,1).cpu.reason==Stop::model_limit&&!h->proc.disconnected_pad_io());}
    {auto h=make();call(*h,0x100000007ull,Stop::budget,0);verify_state(*h,7);
      h->p.pc=0x1000;h->p.gpr[11]=3;h->p.gpr[3]=0;CHECK(h->call().cpu.reason==Stop::guest_exit&&!h->proc.disconnected_pad_io());}
    std::cout<<"bounded private disconnected pad initialization cumulative direct checks="<<checks<<"\n";
}
void extended_mmapper_direct(const std::vector<std::uint8_t>& b){
    auto make=[&](bool enabled=true){
        auto h=std::make_unique<Harness>(b,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,enabled);
        prepare(*h);return h;
    };
    auto call=[](Harness& h,U requested,U flags,U out,Stop reason,U result,bool success=false){
        h.p.pc=h.trap;h.p.gpr[3]=requested;h.p.gpr[4]=flags;h.p.gpr[5]=out;
        auto regs=h.p.gpr;
        const auto old_available=h.m.user_memory_size().available;
        const bool accessible=h.m.valid_output(out,4);U before=0;
        if(accessible)before=h.m.read(out,4);
        const auto old_size=h.m.second_mmapper_backing_size();
        const auto r=h.call();regs[3]=result;
        CHECK(r.cpu.reason==reason&&r.cpu.retired==1&&h.p.gpr==regs);
        CHECK(h.proc.mmapper_memory_object()&&h.proc.mmapper_memory_object()->id==id&&h.m.mmapper_mapped()&&h.m.mmapper_backing_size()==size);
        if(success){
            CHECK(h.proc.second_mmapper_object()&&h.proc.second_mmapper_object()->id==0x08000002u&&
              h.proc.second_mmapper_object()->size==requested&&h.proc.second_mmapper_object()->alignment==size&&
              h.proc.second_mmapper_object()->flags==flags&&h.m.second_mmapper_backing_size()==requested&&
              h.m.second_mmapper_backing_zeroed()&&h.m.read(out,4)==0x08000002u&&
              h.m.user_memory_size().available==old_available-requested&&!h.m.covers(base+size,1)&&!h.m.covers(0x08000002u,1));
        }else{
            CHECK(h.m.second_mmapper_backing_size()==old_size&&h.m.user_memory_size().available==old_available);
            if(accessible)CHECK(h.m.read(out,4)==before);
        }
    };
    {Memory m(1u<<25);CHECK(!m.enable_extended_mmapper_quota()&&m.enable_large_user_arena()&&m.enable_extended_mmapper_quota()&&!m.enable_extended_mmapper_quota());
      CHECK(m.user_memory_size().total==64*size&&m.user_memory_size().available==64*size&&!m.allocate_second_mmapper_object(size));}
    {Lv2Process p;CHECK(!p.enable_extended_mmapper_allocation());}
    for(U amount:{size,2*size,33*size,63*size}){
        auto h=make();CHECK(h->m.user_memory_size().total==64*size&&h->m.user_memory_size().available==63*size);
        for(U invalid:{0ull,1ull,0x100001ull}){
            call(*h,invalid,0x400,output+8,Stop::budget,0xffffffff80010010ull);CHECK(!h->proc.second_mmapper_object());
        }
        call(*h,64*size,0x400,output+8,Stop::budget,0xffffffff80010004ull);CHECK(!h->proc.second_mmapper_object());
        call(*h,amount,0x400,output+8,Stop::budget,0,true);
        call(*h,size,0x400,output+8,Stop::model_limit,size);CHECK(h->proc.second_mmapper_object()->size==amount);
    }
    {auto h=make();const auto heap=h->m.allocate_pages(32*size,size);CHECK(heap&&h->m.user_memory_size().available==31*size);
      call(*h,32*size,0x400,output+8,Stop::budget,0xffffffff80010004ull);CHECK(!h->proc.second_mmapper_object());
      call(*h,31*size,0x400,output+8,Stop::budget,0,true);CHECK(!h->m.user_memory_size().available&&!h->m.allocate_pages(size,size));
      h->p.pc=0x1000;h->p.gpr[11]=3;h->p.gpr[3]=0;CHECK(h->call().cpu.reason==Stop::guest_exit&&!h->proc.mmapper_memory_object()&&!h->proc.second_mmapper_object()&&
         !h->m.mmapper_backing_size()&&!h->m.second_mmapper_backing_size()&&h->m.user_memory_size().available==64*size&&!h->m.covers(heap,1));}
    for(const auto bad_out:std::array<U,4>{output+1,base,Memory::stack_end,UINT64_MAX}){
        auto h=make();call(*h,33*size,0x400,bad_out,Stop::model_limit,33*size);CHECK(!h->proc.second_mmapper_object());
    }
    {auto h=make();call(*h,33*size,0x200,output,Stop::model_limit,33*size);CHECK(!h->proc.second_mmapper_object());}
    {auto h=make();call(*h,0x100000000ull,0x400,output,Stop::model_limit,0x100000000ull);CHECK(!h->proc.second_mmapper_object());}
    {auto h=make();h->p.gpr[13]=0;call(*h,33*size,0x400,output,Stop::model_limit,33*size);CHECK(!h->proc.second_mmapper_object());}
    {auto h=make(false);call(*h,33*size,0x400,output,Stop::model_limit,33*size);CHECK(!h->proc.second_mmapper_object());}
    {auto h=make();Ppu foreign=h->p;foreign.pc=h->trap;foreign.gpr[3]=33*size;foreign.gpr[4]=0x400;foreign.gpr[5]=output;
       CHECK(h->proc.run(foreign,h->m,1).cpu.reason==Stop::model_limit&&!h->proc.second_mmapper_object()&&h->m.user_memory_size().available==63*size);}
    std::cout<<"bounded extended mmapper allocation cumulative direct checks="<<checks<<"\n";
}
void second_mmapper_map_direct(const std::vector<std::uint8_t>& b){
    auto make=[&](U amount,bool enabled=true){
        auto h=std::make_unique<Harness>(b,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,enabled);
        prepare(*h);h->reset();h->p.gpr[3]=amount;h->p.gpr[5]=output+8;
        CHECK(h->call().cpu.reason==Stop::budget&&h->proc.second_mmapper_object()&&h->m.second_mmapper_backing_zeroed());
        CHECK(!h->m.second_mmapper_map_base()&&!h->m.covers(base+size,1));
        h->m.write(base+size-8,8,0x76543210fedcba98ull);
        return h;
    };
    auto call=[](Harness& h,U reservation,U obj,U flags,U out,Stop reason,U result){
        h.p.pc=0x1000;h.p.gpr[11]=337;h.p.gpr[3]=reservation;h.p.gpr[4]=obj;h.p.gpr[5]=flags;h.p.gpr[6]=out;
        auto regs=h.p.gpr;const auto available=h.m.user_memory_size().available;
        auto before=h.m.second_mmapper_map_base();
        const bool accessible=h.m.valid_output(out,4);U old=0;if(accessible)old=h.m.read(out,4);
        const auto r=h.call();regs[3]=result;
        CHECK(r.cpu.reason==reason&&r.cpu.retired==1&&h.p.gpr==regs&&h.m.user_memory_size().available==available&&
          h.m.read(base+size-8,8)==0x76543210fedcba98ull);
        if(reason==Stop::budget){
            CHECK(h.m.second_mmapper_map_base()&&*h.m.second_mmapper_map_base()==base+size&&h.m.read(out,4)==base+size);
        }else{
            CHECK(h.m.second_mmapper_map_base()==before);
            if(accessible)CHECK(h.m.read(out,4)==old);
        }
    };
    {Lv2Process p;CHECK(!p.enable_second_mmapper_search_map());}
    for(U amount:{size,2*size,33*size,63*size}){
        auto h=make(amount);const U mapped=base+size;
        CHECK(!h->m.map_second_mmapper_object(base,amount)&&!h->m.second_mmapper_map_base());
        CHECK(!h->m.map_second_mmapper_object(base+size,0x10000000)&&!h->m.second_mmapper_map_base());
        CHECK(!h->m.map_second_mmapper_object(base,0x10000001)&&!h->m.second_mmapper_map_base());
        call(*h,base,0x08000002u,0x40000,output+16,Stop::budget,0);
        CHECK(h->m.covers(mapped,amount)&&!h->m.covers(mapped+amount,1)&&!h->m.covers(mapped-1,2)&&
          !h->m.covers(mapped+amount-1,2)&&!h->m.data_prefix(mapped,amount,false)&&!h->m.data_prefix(mapped,amount,true)&&
          !h->m.valid_output(mapped,4));
        std::uint32_t instruction=0x12345678;CHECK(!h->m.fetch32(mapped,instruction)&&instruction==0x12345678u);
        for(U off=0;off<amount;off+=0x10000){
            CHECK(!h->m.read(mapped+off,8)&&!h->m.read(mapped+off+0xfff8,8));
            h->m.write(mapped+off,8,0x1234567800000000ull|off);
            h->m.write(mapped+off+0xfff8,8,0x8765432100000000ull|off);
            CHECK(h->m.read(mapped+off,8)==(0x1234567800000000ull|off)&&h->m.read(mapped+off+0xfff8,8)==(0x8765432100000000ull|off));
        }
        Memory other(64);other.write(0,8,0xfeedfaceull);
        CHECK(!other.copy_from(0,h->m,mapped,8)&&other.read(0,8)==0xfeedfaceull&&
          !h->m.copy_from(mapped,other,0,8)&&h->m.read(mapped,8)==0x1234567800000000ull);
        call(*h,base,0x08000002u,0x40000,output+16,Stop::model_limit,base);
        CHECK(h->m.read(mapped,8)==0x1234567800000000ull);
    }
    for(U wrong_out:std::array<U,4>{output+1,base,Memory::stack_end,UINT64_MAX}){
        auto h=make(size);call(*h,base,0x08000002u,0x40000,wrong_out,Stop::model_limit,base);
        CHECK(!h->m.second_mmapper_map_base()&&h->m.second_mmapper_backing_zeroed());
    }
    {auto h=make(size);call(*h,base+size,0x08000002u,0x40000,output,Stop::model_limit,base+size);CHECK(!h->m.second_mmapper_map_base());}
    {auto h=make(size);call(*h,base,0x08000003u,0x40000,output,Stop::model_limit,base);CHECK(!h->m.second_mmapper_map_base());}
    {auto h=make(size);call(*h,base,0x08000002u,0x20000,output,Stop::model_limit,base);CHECK(!h->m.second_mmapper_map_base());}
    {auto h=make(size);h->p.gpr[13]=0;call(*h,base,0x08000002u,0x40000,output,Stop::model_limit,base);CHECK(!h->m.second_mmapper_map_base());}
    {auto h=make(size,false);call(*h,base,0x08000002u,0x40000,output,Stop::model_limit,base);CHECK(!h->m.second_mmapper_map_base());}
    {auto h=make(size);Ppu foreign=h->p;foreign.pc=0x1000;foreign.gpr[11]=337;foreign.gpr[3]=base;foreign.gpr[4]=0x08000002u;foreign.gpr[5]=0x40000;foreign.gpr[6]=output;
       CHECK(h->proc.run(foreign,h->m,1).cpu.reason==Stop::model_limit&&!h->m.second_mmapper_map_base());}
    {auto h=make(33*size);call(*h,base,0x08000002u,0x40000,output+16,Stop::budget,0);
      h->p.pc=0x1000;h->p.gpr[11]=3;h->p.gpr[3]=0;CHECK(h->call().cpu.reason==Stop::guest_exit&&
       !h->m.second_mmapper_map_base()&&!h->m.covers(base+size,1)&&!h->m.second_mmapper_backing_size()&&
       !h->proc.second_mmapper_object()&&h->m.user_memory_size().available==64*size);}
    std::cout<<"bounded private second search-and-map cumulative direct checks="<<checks<<"\n";
}
void verify_mmapper_gcm(Lv2Process& proc,const Memory& m,U out,U io,U io_size,U cmd){
    CHECK(proc.gcm_first_segment()&&m.has_rsx_device()&&m.has_rsx_context()&&m.rsx_local_size()==GcmFirstSegment::modern_local_bytes);
    const auto& g=*proc.gcm_first_segment();
    constexpr U context=Memory::rsx_device_base,control=Memory::rsx_context_base+0x40;
    CHECK(g.io==io&&g.io_bytes==io_size&&g.command_bytes==cmd&&g.local_bytes==GcmFirstSegment::modern_local_bytes&&
      g.context==context&&g.offset_table==context+0x1000&&proc.imports().spare_slot()&&g.callback==*proc.imports().spare_slot()&&m.read(out,4)==context);
    CHECK(m.read(context,4)==io+0x1000&&m.read(context+4,4)==io+0x7ffc&&m.read(context+8,4)==io+0x1000&&m.read(context+12,4)==g.callback);
    CHECK(m.read(g.callback,4)==g.callback+8&&!m.read(g.callback+4,4)&&m.read(g.callback+8,4)==0x44000002&&m.read(g.callback+12,4)==0x4e800020);
    CHECK(m.read(control,4)==0x1000&&m.read(control+4,4)==0x1000&&m.read(control+8,4)==0xffffffffu);
    CHECK(proc.rsx_fifo_stats().maps==1&&proc.rsx_fifo_stats().resets==1&&!proc.rsx_fifo_stats().publishes&&!proc.rsx_fifo_stats().unmaps);
    const auto first=io/size,count=io_size/size;
    for(U i=0;i<3072;++i)CHECK(m.read(g.offset_table+2*i,2)==(i>=first&&i-first<count?i-first:0xffff));
    for(U i=0;i<512;++i)CHECK(m.read(g.offset_table+2*(3072+i),2)==(i<count?first+i:0xffff));
    for(U off=0;off<io_size;off+=size){
        CHECK(m.rsx_io_offset(io+off)==off&&m.rsx_io_offset(io+off+size-4)==off+size-4&&
          m.read_rsx_io_word(off)==m.read(io+off,4)&&m.read_rsx_io_word(off+size-4)==m.read(io+off+size-4,4));
    }
    CHECK(!m.rsx_io_offset(io+io_size)&&!m.read_rsx_io_word(io_size)&&!m.rsx_io_offset(base));
}
void second_mmapper_gcm_direct(const std::vector<std::uint8_t>& b){
    auto make=[&](U amount,bool enabled=true){
        auto h=std::make_unique<Harness>(b,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,enabled);
        prepare(*h);h->reset();h->p.gpr[3]=amount;h->p.gpr[5]=output+8;
        CHECK(h->call().cpu.reason==Stop::budget);
        h->p.pc=0x1000;h->p.gpr[11]=337;h->p.gpr[3]=base;h->p.gpr[4]=0x08000002u;h->p.gpr[5]=0x40000;h->p.gpr[6]=output+16;
        CHECK(h->call().cpu.reason==Stop::budget&&h->m.second_mmapper_map_base()==base+size);
        return h;
    };
    auto gcm_trap=[](Lv2Process& p)->U{
        for(U i=0;i<p.imports().count();++i){
            const auto pc=PrxImports::arena+i*PrxImports::stride+8;
            const auto* imp=p.imports().at_trap(pc);
            if(imp&&imp->library=="cellGcmSys"&&imp->nid==0x15bae46b)return pc;
        }
        std::abort();
    };
    auto init=[&](Harness& h,U out,U cmd,U io_size,U io,Stop reason){
        h.p.pc=gcm_trap(h.proc);h.p.gpr[3]=out;h.p.gpr[4]=cmd;h.p.gpr[5]=io_size;h.p.gpr[6]=io;
        auto regs=h.p.gpr;const auto avail=h.m.user_memory_size().available;
        auto slot=h.proc.imports().spare_slot();CHECK(slot&&!h.m.read(*slot,8)&&!h.m.read(*slot+8,8));
        bool writable=h.m.valid_output(out,4);U old=0;if(writable)old=h.m.read(out,4);
        const auto r=h.call();if(reason==Stop::budget)regs[3]=0;
        CHECK(r.cpu.reason==reason&&r.cpu.retired==1&&h.p.gpr==regs&&h.m.user_memory_size().available==avail);
        if(reason==Stop::budget)verify_mmapper_gcm(h.proc,h.m,out,io,io_size,cmd);
        else {
            CHECK(!h.proc.gcm_first_segment()&&!h.m.has_rsx_context()&&!h.m.has_rsx_device()&&!h.m.rsx_local_size()&&
              !h.m.read(*slot,8)&&!h.m.read(*slot+8,8)&&!h.proc.rsx_fifo_stats().maps&&!h.proc.rsx_fifo_stats().publishes);
            if(writable)CHECK(h.m.read(out,4)==old);
        }
    };
    {Lv2Process p;CHECK(!p.enable_second_mmapper_gcm_io());}
    {auto h=make(33*size);const U mapped=base+size;const auto heap=h->m.allocate_pages(2*size,size);
      CHECK(heap&&h->m.map_rsx_device()&&h->m.allocate_rsx_local(size)&&h->m.map_rsx_context());
      CHECK(h->m.rsx_io_backing(mapped,33*size)&&!h->m.rsx_io_backing(base,size)&&!h->m.rsx_io_backing(mapped,34*size)&&!h->m.rsx_io_backing(mapped+1,size));
      CHECK(h->m.map_rsx_io(0,mapped,32*size)==RsxIoResult::ready&&h->m.map_rsx_io(32*size,heap,2*size)==RsxIoResult::ready);
      CHECK(h->m.map_rsx_io(0,mapped,32*size)==RsxIoResult::ready&&h->m.map_rsx_io(size,mapped,2*size)==RsxIoResult::conflict&&
        h->m.map_rsx_io(31*size,heap,2*size)==RsxIoResult::conflict&&h->m.map_rsx_io(34*size,mapped,34*size)==RsxIoResult::invalid);
      for(U i=0;i<32;++i){h->m.write(mapped+i*size,4,0xabcd0000u+i);h->m.write(mapped+(i+1)*size-4,4,0xface0000+i);
        CHECK(h->m.read_rsx_io_word(i*size)==0xabcd0000u+i&&h->m.read_rsx_io_word((i+1)*size-4)==0xface0000+i&&
          h->m.rsx_io_offset(mapped+i*size)==i*size&&h->m.rsx_io_offset(mapped+(i+1)*size-4)==(i+1)*size-4);}
      h->m.write(heap,4,0x11223344);CHECK(h->m.read_rsx_io_word(32*size)==0x11223344u&&h->m.rsx_io_offset(heap)==32*size&&!h->m.free_pages(heap));
      CHECK(!h->m.rsx_io_offset(mapped+32*size)&&!h->m.read_rsx_io_word(34*size)&&!h->m.data_prefix(mapped,size,true));
      CHECK(h->m.unmap_rsx_io(31*size,2*size)==RsxIoResult::ready&&!h->m.read_rsx_io_word(31*size)&&
        !h->m.rsx_io_offset(heap)&&h->m.read_rsx_io_word(0)==0xabcd0000u&&h->m.rsx_io_offset(heap+size)==33*size);
      h->m.close_mmapper_object();CHECK(!h->m.rsx_io_offset(mapped)&&!h->m.read_rsx_io_word(0)&&h->m.rsx_io_offset(heap+size)==33*size);
      CHECK(h->m.unmap_rsx_io(33*size,size)==RsxIoResult::ready&&h->m.free_pages(heap));}
    {auto h=make(size,false);CHECK(h->m.map_rsx_device()&&h->m.allocate_rsx_local(size)&&h->m.map_rsx_context()&&
      !h->m.rsx_io_backing(base+size,size)&&h->m.map_rsx_io(0,base+size,size)==RsxIoResult::invalid);}
    {auto h=make(2*size);init(*h,output+24,0x8000,size,base+size,Stop::budget);
      h->p.pc=0x1000;h->p.gpr[11]=3;h->p.gpr[3]=0;CHECK(h->call().cpu.reason==Stop::guest_exit&&
       !h->m.second_mmapper_map_base()&&!h->m.read_rsx_io_word(0)&&!h->m.has_rsx_context()&&!h->m.rsx_local_size());}
    {auto h=make(size);init(*h,output+24,0x8000,2*size,base+size,Stop::model_limit);}
    {auto h=make(size);init(*h,output+24,0x8000,size,base,Stop::model_limit);}
    {auto h=make(size);init(*h,output+24,0x8001,size,base+size,Stop::model_limit);}
    {auto h=make(size);init(*h,base+size,0x8000,size,base+size,Stop::memory);}
    {auto h=make(size);h->p.gpr[13]=0;init(*h,output+24,0x8000,size,base+size,Stop::model_limit);}
    std::cout<<"bounded private second-mapper RSX IO and GCM cumulative direct checks="<<checks<<"\n";
}
void gcm_label_address_direct(const std::vector<std::uint8_t>& b){
    constexpr U bank=Memory::rsx_context_base+2*Memory::rsx_device_bytes;
    auto find=[](Lv2Process& p,std::uint32_t nid)->U{
        for(U i=0;i<p.imports().count();++i){
            const auto pc=PrxImports::arena+i*PrxImports::stride+8;
            const auto* imp=p.imports().at_trap(pc);
            if(imp&&imp->library=="cellGcmSys"&&imp->nid==nid)return pc;
        }
        std::abort();
    };
    auto make=[&](bool enabled=true,bool context=true){
        auto h=std::make_unique<Harness>(b,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,enabled);
        prepare(*h);h->reset();h->p.gpr[3]=size;h->p.gpr[5]=output+8;
        CHECK(h->call().cpu.reason==Stop::budget);
        h->p.pc=0x1000;h->p.gpr[11]=337;h->p.gpr[3]=base;h->p.gpr[4]=0x08000002u;h->p.gpr[5]=0x40000;h->p.gpr[6]=output+16;
        CHECK(h->call().cpu.reason==Stop::budget);
        if(context){
            h->p.pc=find(h->proc,0x15bae46b);h->p.gpr[3]=output+24;h->p.gpr[4]=0x8000;h->p.gpr[5]=size;h->p.gpr[6]=base+size;
            CHECK(h->call().cpu.reason==Stop::budget&&h->proc.gcm_first_segment());
        }
        return h;
    };
    auto query=[&](Harness& h,U index,Stop reason,U result){
        h.p.pc=find(h.proc,0xf80196c1);h.p.gpr[3]=index;
        auto regs=h.p.gpr;regs[3]=result;
        const auto r=h.call();
        CHECK(r.cpu.reason==reason&&r.cpu.retired==1&&h.p.gpr==regs&&!h.proc.rsx_fifo_stats().publishes);
    };
    {Lv2Process p;CHECK(!p.enable_gcm_label_address());}
    {auto h=make();std::array<U,1024> snapshot{};
      // Verify query transparency for guest-written data, not merely the
      // initial reference-model sentinel values.
      for(U i=0;i<snapshot.size();++i){h->m.write(bank+4*i,4,0x9abc0000+i);snapshot[i]=h->m.read(bank+4*i,4);}
      for(U index=0;index<256;++index){
        query(*h,index,Stop::budget,bank+16*index);
        for(U i=0;i<snapshot.size();++i)CHECK(h->m.read(bank+4*i,4)==snapshot[i]);
        CHECK(h->m.read(Memory::rsx_context_base+0x40,4)==0x1000&&h->m.read(Memory::rsx_context_base+0x44,4)==0x1000&&
          h->m.read(Memory::rsx_context_base+0x48,4)==0xffffffffu);
      }
      query(*h,256,Stop::model_limit,256);
      for(U i=0;i<snapshot.size();++i)CHECK(h->m.read(bank+4*i,4)==snapshot[i]);}
    {auto h=make();query(*h,UINT64_MAX,Stop::model_limit,UINT64_MAX);CHECK(h->m.read(bank+0xff0,4)==0x1337c0d3);}
    {auto h=make(true,false);query(*h,255,Stop::model_limit,255);CHECK(!h->m.covers(bank,1));}
    {auto h=make(false);query(*h,255,Stop::unhandled_import,255);CHECK(h->m.read(bank+0xff0,4)==0x1337c0d3);}
    {auto h=make();h->p.gpr[13]=0;query(*h,255,Stop::model_limit,255);CHECK(h->m.read(bank+0xff0,4)==0x1337c0d3);}
    {auto h=make();Ppu foreign=h->p;foreign.pc=find(h->proc,0xf80196c1);foreign.gpr[3]=255;
      CHECK(h->proc.run(foreign,h->m,1).cpu.reason==Stop::model_limit&&foreign.gpr[3]==255&&h->m.read(bank+0xff0,4)==0x1337c0d3);}
    std::cout<<"bounded private GCM label address cumulative direct checks="<<checks<<"\n";
}
void gcm_graphics_handler_direct(const std::vector<std::uint8_t>& b){
    constexpr U desc0=0x50668,desc1=0x50680;
    auto find=[](Lv2Process& p,std::uint32_t nid)->U{
        for(U i=0;i<p.imports().count();++i){
            const auto pc=PrxImports::arena+i*PrxImports::stride+8;
            const auto* imp=p.imports().at_trap(pc);
            if(imp&&imp->library=="cellGcmSys"&&imp->nid==nid)return pc;
        }
        std::abort();
    };
    auto make=[&](bool enabled=true,bool context=true){
        auto h=std::make_unique<Harness>(b,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,enabled);
        prepare(*h);h->reset();h->p.gpr[3]=size;h->p.gpr[5]=output+8;
        CHECK(h->call().cpu.reason==Stop::budget);
        h->p.pc=0x1000;h->p.gpr[11]=337;h->p.gpr[3]=base;h->p.gpr[4]=0x08000002u;h->p.gpr[5]=0x40000;h->p.gpr[6]=output+16;
        CHECK(h->call().cpu.reason==Stop::budget);
        if(context){
            h->p.pc=find(h->proc,0x15bae46b);h->p.gpr[3]=output+24;h->p.gpr[4]=0x8000;h->p.gpr[5]=size;h->p.gpr[6]=base+size;
            CHECK(h->call().cpu.reason==Stop::budget&&h->proc.gcm_first_segment());
        }
        CHECK(h->m.read(desc0,4)==0x1074c&&h->m.read(desc0+4,4)==0x5dc00&&h->m.read(desc1,4)==0x1079c&&h->m.read(desc1+4,4)==0x5dc00);
        if(enabled)CHECK(h->proc.imports().callback_module_descriptor(desc0,h->m.read(desc0,4),h->m.read(desc0+4,4))&&
          h->proc.imports().callback_module_descriptor(desc1,h->m.read(desc1,4),h->m.read(desc1+4,4)));
        return h;
    };
    auto reg=[&](Harness& h,U desc,Stop reason){
        h.p.pc=find(h.proc,0xd01b570d);h.p.gpr[3]=desc;
        const auto regs=h.p.gpr;
        const auto state=h.proc.gcm_graphics_handler();
        const auto before0=h.m.read(desc0,8),before1=h.m.read(desc1,8);
        const auto r=h.call();
        if(r.cpu.reason!=reason)std::cerr<<"GRAPHICS direct desc=0x"<<std::hex<<desc<<" expected "<<name(reason)<<" got "<<name(r.cpu.reason)
          <<" first descriptor=0x"<<before0<<" second=0x"<<before1<<std::dec<<"\n";
        CHECK(r.cpu.reason==reason&&r.cpu.retired==1&&h.p.gpr==regs&&h.m.read(desc0,8)==before0&&h.m.read(desc1,8)==before1&&!h.proc.rsx_fifo_stats().publishes);
        if(reason==Stop::budget){
            CHECK(state&&h.proc.gcm_graphics_handler());
            const auto& g=*h.proc.gcm_graphics_handler();
            if(desc){
                CHECK(g.handler&&g.handler->descriptor==desc&&g.handler->entry==h.m.read(desc,4)&&g.handler->toc==h.m.read(desc+4,4)&&
                      g.registrations==state->registrations+1&&g.unregistrations==state->unregistrations);
            }else CHECK(!g.handler&&g.registrations==state->registrations&&g.unregistrations==state->unregistrations+1);
        }else CHECK(h.proc.gcm_graphics_handler()==state);
        if(h.proc.gcm_first_segment())CHECK(h.m.read(Memory::rsx_context_base+0x40,4)==0x1000&&h.m.read(Memory::rsx_context_base+0x44,4)==0x1000&&h.m.read(Memory::rsx_context_base+0x48,4)==0xffffffffu);
    };
    {Lv2Process p;CHECK(!p.enable_gcm_graphics_handler());}
    {auto h=make();reg(*h,desc0,Stop::budget);reg(*h,desc1,Stop::budget);reg(*h,0,Stop::budget);reg(*h,0,Stop::budget);reg(*h,desc0,Stop::budget);
      CHECK(h->proc.gcm_graphics_handler()->registrations==3&&h->proc.gcm_graphics_handler()->unregistrations==2);
      h->p.pc=0x1000;h->p.gpr[11]=3;h->p.gpr[3]=0;CHECK(h->call().cpu.reason==Stop::guest_exit&&!h->proc.gcm_graphics_handler()->handler);}
    for(U invalid:std::array<U,3>{desc1+1,Memory::stack_end-4,UINT64_MAX}){
        auto h=make();reg(*h,desc0,Stop::budget);reg(*h,invalid,invalid==UINT64_MAX?Stop::model_limit:Stop::memory);
        CHECK(h->proc.gcm_graphics_handler()->handler->descriptor==desc0);
    }
    {auto h=make();reg(*h,desc0,Stop::budget);h->m.write(desc1,4,base+size);reg(*h,desc1,Stop::model_limit);}
    {auto h=make();reg(*h,desc0,Stop::budget);h->m.write(desc1,4,0x1074c);h->m.write(desc1-16,8,0x1074c);
     reg(*h,desc1,Stop::model_limit);CHECK(h->proc.gcm_graphics_handler()->handler->descriptor==desc0);}
    {auto h=make();reg(*h,desc0,Stop::budget);h->m.write(desc1+4,4,0x5dc04);h->m.write(desc1-8,8,0x5dc04);reg(*h,desc1,Stop::model_limit);}
    {auto h=make(true,false);reg(*h,desc0,Stop::model_limit);CHECK(!h->proc.gcm_graphics_handler()->handler);}
    {auto h=make(false);reg(*h,desc0,Stop::unhandled_import);CHECK(!h->proc.gcm_graphics_handler());}
    {auto h=make();reg(*h,desc0,Stop::budget);h->p.gpr[13]=0;reg(*h,desc1,Stop::model_limit);}
    {auto h=make();reg(*h,desc0,Stop::budget);Ppu foreign=h->p;foreign.pc=find(h->proc,0xd01b570d);foreign.gpr[3]=desc1;
      const auto before=h->proc.gcm_graphics_handler();CHECK(h->proc.run(foreign,h->m,1).cpu.reason==Stop::model_limit&&h->proc.gcm_graphics_handler()==before);}
    std::cout<<"bounded private GCM graphics handler registration cumulative direct checks="<<checks<<"\n";
}
void disconnected_pad_info_direct(const std::vector<std::uint8_t>& b){
    constexpr U out=output-0x300;
    constexpr auto bytes=Lv2Process::DisconnectedPadIo::old_info_bytes;
    static_assert(bytes==648);
    auto find=[](Lv2Process& p,bool init)->U{
        for(U i=0;i<p.imports().count();++i){
            const auto pc=PrxImports::arena+i*PrxImports::stride+8;
            const auto* imp=p.imports().at_trap(pc);
            if(imp&&(init?imp->pad_init():imp->pad_info()))return pc;
        }
        std::abort();
    };
    auto make=[&](U max=7,bool enabled=true,bool init=true){
        auto h=std::make_unique<Harness>(b,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,false,false,false,false,false,enabled);
        if(init){h->p.pc=find(h->proc,true);h->p.gpr[3]=max;CHECK(h->call().cpu.reason==Stop::budget&&h->proc.disconnected_pad_io());}
        CHECK(h->m.data_prefix(out-4,bytes+8,true)==bytes+8);
        return h;
    };
    auto query=[&](Harness& h,U pointer,Stop reason,U result,bool success=false){
        for(U i=0;i<bytes;++i)h.m.write(out+i,1,0x80+(i&0x7f));
        h.m.write(out-4,4,0x12345678);h.m.write(out+bytes,4,0x87654321);
        const auto old=h.proc.disconnected_pad_io();
        h.p.pc=find(h.proc,false);h.p.gpr[3]=pointer;
        auto regs=h.p.gpr;regs[3]=result;
        const auto r=h.call();
        CHECK(r.cpu.reason==reason&&r.cpu.retired==1&&h.p.gpr==regs&&h.m.read(out-4,4)==0x12345678&&h.m.read(out+bytes,4)==0x87654321);
        CHECK(bool(h.proc.disconnected_pad_io())==bool(old));
        if(old)CHECK(h.proc.disconnected_pad_io()->max_connect==old->max_connect&&h.proc.disconnected_pad_io()->connected==old->connected&&
                     h.proc.disconnected_pad_io()->port_settings==old->port_settings);
        if(success){
            CHECK(old&&pointer==out&&h.m.read(out,4)==old->max_connect);
            for(U i=4;i<bytes;++i)CHECK(!h.m.read(out+i,1));
        }else for(U i=0;i<bytes;++i)CHECK(h.m.read(out+i,1)==0x80+(i&0x7f));
    };
    {Lv2Process p;CHECK(!p.enable_rsxtimestamp_disconnected_pad_info());}
    for(U max=1;max<=7;++max){
        auto h=make(max);query(*h,out,Stop::budget,0,true);query(*h,out,Stop::budget,0,true);
        query(*h,0,Stop::budget,0xffffffff80121102ull);
    }
    {auto h=make(7,true,false);query(*h,out,Stop::budget,0xffffffff80121104ull);query(*h,0,Stop::budget,0xffffffff80121104ull);}
    for(U bad:std::array<U,5>{out+1,Memory::stack_end-4,UINT64_MAX,0x1000,base}){
        auto h=make();query(*h,bad,Stop::memory,bad);
    }
    {auto h=make(7,false);query(*h,out,Stop::unhandled_import,out);}
    {auto h=make();h->p.gpr[13]=0;query(*h,out,Stop::model_limit,out);}
    {auto h=make();Ppu foreign=h->p;foreign.pc=find(h->proc,false);foreign.gpr[3]=out;h->m.write(out,4,0xabcd1234);
      CHECK(h->proc.run(foreign,h->m,1).cpu.reason==Stop::model_limit&&foreign.gpr[3]==out&&h->m.read(out,4)==0xabcd1234);}
    std::cout<<"bounded private old padInfo cumulative direct checks="<<checks<<"\n";
}
void gcm_sdk_flip_direct(const std::vector<std::uint8_t>& b){
    constexpr U ctx=Memory::rsx_device_base,ctrl=Memory::rsx_context_base+0x40;
    constexpr U start=base+size+0x1000,end=base+size+0x7ffc;
    auto find=[](Lv2Process& p,std::uint32_t nid)->U{
        for(U i=0;i<p.imports().count();++i){
            const auto pc=PrxImports::arena+i*PrxImports::stride+8;
            const auto* imp=p.imports().at_trap(pc);
            if(imp&&imp->library=="cellGcmSys"&&imp->nid==nid)return pc;
        }
        std::abort();
    };
    auto make=[&](bool enabled=true,bool reset=true){
        auto h=std::make_unique<Harness>(b,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,true,enabled);
        prepare(*h);h->reset();h->p.gpr[3]=size;h->p.gpr[5]=output+8;
        CHECK(h->call().cpu.reason==Stop::budget);
        h->p.pc=0x1000;h->p.gpr[11]=337;h->p.gpr[3]=base;h->p.gpr[4]=0x08000002u;h->p.gpr[5]=0x40000;h->p.gpr[6]=output+16;
        CHECK(h->call().cpu.reason==Stop::budget);
        h->p.pc=find(h->proc,0x15bae46b);h->p.gpr[3]=output+24;h->p.gpr[4]=0x8000;h->p.gpr[5]=size;h->p.gpr[6]=base+size;
        CHECK(h->call().cpu.reason==Stop::budget&&h->proc.gcm_first_segment());
        for(U buffer_id:std::array<U,2>{0,7}){
            h->p.pc=find(h->proc,0xa53d12ae);h->p.gpr[3]=buffer_id;h->p.gpr[4]=0x10000+buffer_id*0x10000;
            h->p.gpr[5]=0x100;h->p.gpr[6]=64;h->p.gpr[7]=64;
            CHECK(h->call().cpu.reason==Stop::budget&&h->proc.display_setup()->buffers[buffer_id]);
        }
        if(reset){h->p.pc=find(h->proc,0xb2e761d4);CHECK(h->call().cpu.reason==Stop::budget&&h->proc.flip_waiting()->status_known&&!h->proc.flip_waiting()->done);}
        for(U at=start;at<start+64;at+=4)h->m.write(at,4,0xabcdef00+(at-start)/4);
        h->m.write(ctx+8,4,start+16); // existing CPU-built unpublished words
        return h;
    };
    auto invoke=[&](Harness& h,U context,U buffer_id,Stop reason,U result,bool append=false){
        h.p.pc=find(h.proc,0xdc09357e);h.p.gpr[3]=context;h.p.gpr[4]=buffer_id;
        auto expected=h.p.gpr;expected[3]=result;
        const auto old=*h.proc.flip_append();
        const auto current=h.m.read(ctx+8,4),begin=h.m.read(ctx,4),finish=h.m.read(ctx+4,4),callback=h.m.read(ctx+12,4);
        std::array<U,16> words{};
        for(U i=0;i<words.size();++i)words[i]=h.m.read(start+i*4,4);
        const auto label=h.m.read(Memory::rsx_context_base+2*Memory::rsx_device_bytes+0xff0,4);
        const auto resets=h.proc.flip_waiting()->resets;
        const auto r=h.call();
        if(r.cpu.reason!=reason)std::cerr<<"SDK flip expected "<<name(reason)<<" got "<<name(r.cpu.reason)<<" arg "<<buffer_id<<"\n";
        CHECK(r.cpu.reason==reason&&r.cpu.retired==1&&h.p.gpr==expected);
        if(append){
            CHECK(current>=start&&current+8<=start+64&&h.m.read(ctx+8,4)==current+8);
            words[(current-start)/4]=0x0004feacu;words[(current-start)/4+1]=buffer_id;
            CHECK(h.proc.flip_append()->commands==old.commands+1&&h.proc.flip_append()->last_ea==current&&h.proc.flip_append()->last_id==buffer_id);
        }else CHECK(h.m.read(ctx+8,4)==current&&h.proc.flip_append()->commands==old.commands&&h.proc.flip_append()->last_ea==old.last_ea&&h.proc.flip_append()->last_id==old.last_id);
        for(U i=0;i<words.size();++i)CHECK(h.m.read(start+i*4,4)==words[i]&&h.m.read_rsx_io_word(0x1000+i*4)==words[i]);
        CHECK(h.m.read(ctx,4)==begin&&h.m.read(ctx+4,4)==finish&&h.m.read(ctx+12,4)==callback&&
            h.m.read(ctrl,4)==0x1000&&h.m.read(ctrl+4,4)==0x1000&&h.m.read(ctrl+8,4)==0xffffffffu&&
            h.m.read(Memory::rsx_context_base+2*Memory::rsx_device_bytes+0xff0,4)==label&&
            !h.proc.rsx_fifo_stats().publishes&&!h.proc.rsx_state_reject()&&
            !h.proc.flip_waiting()->done&&h.proc.flip_waiting()->resets==resets&&!h.proc.flip_waiting()->completed_queries);
    };
    {Lv2Process p;CHECK(!p.enable_gcm_sdk_flip_enqueue());}
    {auto h=make();invoke(*h,ctx,0,Stop::budget,0,true);invoke(*h,ctx,7,Stop::model_limit,ctx);}
    {auto h=make();invoke(*h,ctx,7,Stop::budget,0,true);}
    for(U buffer_id:std::array<U,2>{8,255}){auto h=make();invoke(*h,ctx,buffer_id,Stop::budget,0xffffffff802100ffull);}
    for(U buffer_id:std::array<U,3>{1,256,UINT64_MAX}){auto h=make();invoke(*h,ctx,buffer_id,Stop::model_limit,ctx);}
    {auto h=make();invoke(*h,ctx+16,0,Stop::model_limit,ctx+16);}
    {auto h=make();h->m.write(ctx+8,4,end-8);h->m.write(end-8,4,0xface1234);h->m.write(end-4,4,0xcafe4321);
      invoke(*h,ctx,0,Stop::model_limit,ctx);CHECK(h->m.read(end-8,4)==0xface1234&&h->m.read(end-4,4)==0xcafe4321);}
    {auto h=make(true,false);invoke(*h,ctx,0,Stop::model_limit,ctx);}
    {auto h=make(false);invoke(*h,ctx,0,Stop::unhandled_import,ctx);}
    {auto h=make();h->p.gpr[13]=0;invoke(*h,ctx,0,Stop::model_limit,ctx);}
    {auto h=make();Ppu foreign=h->p;foreign.pc=find(h->proc,0xdc09357e);foreign.gpr[3]=ctx;foreign.gpr[4]=0;
      CHECK(h->proc.run(foreign,h->m,1).cpu.reason==Stop::model_limit&&!h->proc.flip_append()->commands&&h->m.read(ctx+8,4)==start+16);}
    std::cout<<"bounded private SDK flip enqueue cumulative direct checks="<<checks<<"\n";
}

void actual(const std::vector<std::uint8_t>& b,bool second,bool third,bool recursive,bool release,bool stat,bool seek,bool final_unlock,bool tls_lock,bool stdout_error,bool lwax,bool tls_recursive,bool mapped_tty,bool mapped_ramfs,bool pad_init,bool extra_object,bool second_map,bool gcm_mmapper,bool gcm_label,bool gcm_graphics,bool pad_info,bool sdk_flip,bool xrgb_model,bool backend_model,bool readback_model,bool post_observe,bool post_wait_model,bool post_sleep_model,bool post_completion_model,bool post_timestamp_model,bool post_two_frame_model,bool post_repeat_model,const char* capture_path){
    constexpr bool advance_chmod=true;
    constexpr bool advance=true;
    Memory m(1u<<25);auto e=load_elf(b,m,options);CHECK(e && e.tls);
    CHECK(m.enable_large_user_arena());if(extra_object)CHECK(m.enable_extended_mmapper_quota());if(gcm_mmapper)CHECK(m.enable_second_mmapper_rsx_io());Lv2Process proc(e.tls);
    CHECK(readback_model?proc.enable_rsx_xrgb_headless_readback(255):backend_model?proc.enable_rsx_xrgb_backend_label_model(255):xrgb_model?proc.enable_rsx_xrgb_preserve_storage_model():proc.enable_rsx_clear_state());if(post_wait_model)CHECK(proc.enable_gcm_xrgb_wait_flip_enqueue());if(post_sleep_model)CHECK(proc.enable_rsx_xrgb_poll_sleep());if(post_completion_model)CHECK(proc.enable_rsx_xrgb_completion_model());if(post_timestamp_model)CHECK(proc.enable_rsx_xrgb_logical_timestamp_reads());if(post_two_frame_model)CHECK(proc.enable_rsx_xrgb_sequential_frames());if(post_repeat_model)CHECK(proc.enable_rsx_xrgb_repeatable_frames(4));CHECK(proc.enable_sparse_spinlock_initialize());
    CHECK(proc.enable_mmapper_address_reservation());CHECK(proc.enable_sparse_spinlock_lock());
    CHECK(proc.enable_sparse_spinlock_unlock());CHECK(proc.enable_mmapper_memory_object());CHECK(proc.enable_mmapper_search_map());CHECK(proc.enable_mapped_lwmutex_create());CHECK(proc.enable_mapped_lwmutex_lock());CHECK(proc.enable_initial_tls_lwmutex_create());CHECK(proc.enable_rsxtimestamp_ram_output());CHECK(proc.enable_rsxtimestamp_virtual_chmod());
    if(second)CHECK(proc.enable_initial_tls_second_lwmutex_create());
    if(third)CHECK(proc.enable_initial_tls_third_lwmutex_create());
    if(recursive)CHECK(proc.enable_mapped_lwmutex_recursive_lock());
    if(release)CHECK(proc.enable_mapped_lwmutex_recursive_unlock());
    if(stat)CHECK(proc.enable_rsxtimestamp_virtual_fstat());
    if(seek)CHECK(proc.enable_rsxtimestamp_virtual_lseek());
    if(final_unlock)CHECK(proc.enable_mapped_lwmutex_final_unlock());
    if(tls_lock)CHECK(proc.enable_initial_tls_second_lwmutex_lock());
    if(stdout_error)CHECK(proc.enable_rsxtimestamp_stdout_fstat_error());
    if(tls_recursive)CHECK(proc.enable_initial_tls_owned_lwmutex_operations());
    if(mapped_tty)CHECK(proc.enable_rsxtimestamp_mapped_tty_capture());
    if(mapped_ramfs)CHECK(proc.enable_rsxtimestamp_mapped_ramfs_append());
    if(pad_init)CHECK(proc.enable_rsxtimestamp_disconnected_pad_io());
    if(extra_object)CHECK(proc.enable_extended_mmapper_allocation());
    if(second_map)CHECK(proc.enable_second_mmapper_search_map());
    if(gcm_mmapper)CHECK(proc.enable_second_mmapper_gcm_io());
    if(gcm_label)CHECK(proc.enable_gcm_label_address());
    if(gcm_graphics)CHECK(proc.enable_gcm_graphics_handler());
    if(pad_info)CHECK(proc.enable_rsxtimestamp_disconnected_pad_info());
    if(sdk_flip)CHECK(proc.enable_gcm_sdk_flip_enqueue());
    CHECK(proc.imports().bind(b,m,true).empty());
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=read(b,24,8);
    p.gpr[7]=CellTls::thread;p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;p.gpr[12]=0x100000;
    CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    const std::array<std::string_view,1> args{"rsxtimestamp.elf"};CHECK(install_entry_arguments(p,m,args,{}));
    CHECK(proc.prepare_sparse_main_tls(p,m,e) && proc.tls_ready() && m.sparse_initial_tls_active() && p.gpr[13]==CellTls::tp);
    std::vector<std::pair<U,std::uint32_t>> model_before;
    U retired=0,reacquisitions=0,recursive_releases=0,final_releases=0,mapped_acquisitions=0,lwax_count=0,tls_reacquisitions=0,tty_writes=0,tls_releases=0,tls_acquisitions=0,tls_final_releases=0,file_writes=0,pad_inits=0,label_queries=0,label_stores=0,graphics_registrations=0,pad_info_queries=0;Lv2Result r{};bool prior_lwax_checkpoint=false;
    while(retired<100000){
        if(!advance_chmod && retired==4165){CHECK(p.pc==0x21474);break;}
        if(!advance && retired==4130){CHECK(p.pc==0x21348);break;}
        const auto* imp=proc.imports().at_trap(p.pc);std::uint32_t w=0;
        const bool syscall=!imp&&m.fetch32(p.pc,w)&&w==0x44000002;
        if(stdout_error&&!lwax&&p.pc==0x2249c&&w==0x7d2a1aaa){
            // Old natural unsupported boundary is now a checkpoint before the
            // newly implemented architectural instruction, not a fake refusal.
            CHECK(retired==6657);prior_lwax_checkpoint=true;break;
        }
        const bool observed_lwax=!imp&&(w>>26)==31&&((w>>1)&1023u)==341u;
        std::array<U,32> lwax_regs{};U lwax_ea=0,lwax_word=0;unsigned lwax_rt=0;
        auto lwax_old=p;
        if(observed_lwax){
            CHECK(lwax&&!(w&1));lwax_rt=(w>>21)&31u;const auto ra=(w>>16)&31u,rb=(w>>11)&31u;
            lwax_ea=(ra?p.gpr[ra]:0)+p.gpr[rb];lwax_word=m.read(lwax_ea,4);lwax_regs=p.gpr;
            lwax_regs[lwax_rt]=lwax_word|((lwax_word&0x80000000ull)?0xffffffff00000000ull:0ull);
            if(!lwax_count)CHECK(retired==6657&&p.pc==0x2249c&&w==0x7d2a1aaa);
            std::cout<<"NATURAL LWAX pc=0x"<<std::hex<<p.pc<<" EA=0x"<<lwax_ea<<" word=0x"<<lwax_word<<" RT=0x"<<lwax_regs[lwax_rt]<<std::dec<<" after="<<retired<<"\n";
        }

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
              (m.read(target,8)==0x0000000100000000ull||(mapped_tty&&m.read(target,8)==0xffffffff00000000ull))&&m.read(target+12,4)==reacquisitions-recursive_releases&&m.read(target+8,4)==q->attribute&&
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
        const bool observed_mapped_tty=syscall&&p.gpr[11]==403&&p.gpr[4]>=0x20000000;
        U tty_before=0,tty_out=0,tty_src=0;std::size_t old_tty_size=0;std::array<U,32> tty_regs{};std::vector<std::uint8_t> tty_source;
        if(observed_mapped_tty){
            CHECK(tls_recursive&&p.gpr[3]==1&&p.gpr[5]>0&&p.gpr[5]<=proc.tty_capacity()&&m.covers(p.gpr[4],p.gpr[5])&&
              !m.data_prefix(p.gpr[4],p.gpr[5],false)&&m.valid_output(p.gpr[6],4));
            if(!tty_writes)CHECK(retired==8402&&p.gpr[4]==0x20000760&&p.gpr[5]==59&&p.gpr[6]==0xd00fff70);
            tty_src=p.gpr[4];tty_out=p.gpr[6];tty_before=m.read(tty_out,4);tty_regs=p.gpr;old_tty_size=proc.tty().size();
            tty_source.resize(static_cast<std::size_t>(p.gpr[5]));
            for(unsigned i=0;i<tty_source.size();++i)tty_source[i]=static_cast<std::uint8_t>(m.read(tty_src+i,1));
        }
        const bool observed_mapped_file_write=syscall&&p.gpr[11]==803&&p.gpr[4]>=0x20000000;
        U file_count_before=0,before_file_writes=0;std::array<U,32> file_regs{};std::vector<std::uint8_t> file_source,file_before;
        if(observed_mapped_file_write){
            CHECK(mapped_tty&&p.gpr[3]==3&&p.gpr[4]>=base&&p.gpr[4]-base<size&&p.gpr[5]&&p.gpr[5]<=size-(p.gpr[4]-base)&&
                m.covers(p.gpr[4],p.gpr[5])&&!m.data_prefix(p.gpr[4],p.gpr[5],false)&&m.valid_output(p.gpr[6],8));
            if(!file_writes)CHECK(retired==10584&&p.gpr[4]==0x20000350&&p.gpr[5]==59&&p.gpr[6]==0xd01007c0);
            else CHECK(gcm_graphics);
            file_before.assign(proc.ram_output()->bytes().begin(),proc.ram_output()->bytes().end());
            before_file_writes=proc.ram_output()->writes();
            file_count_before=m.read(p.gpr[6],8);file_regs=p.gpr;file_source.resize(static_cast<std::size_t>(p.gpr[5]));
            for(unsigned i=0;i<file_source.size();++i)file_source[i]=static_cast<std::uint8_t>(m.read(p.gpr[4]+i,1));
        }
        const bool observed_stat=syscall&&p.gpr[11]==809&&p.gpr[3]==3;
        const bool observed_standard_stat=syscall&&p.gpr[11]==809&&p.gpr[3]<3;
        std::array<U,15> stat_before{};std::array<U,32> stat_regs{};U before_fstats=0;
        if(observed_stat){
            CHECK(release&&retired==5319&&p.gpr[3]==3&&p.gpr[4]==stat_out&&proc.ram_output()&&proc.ram_output()->live()&&
                proc.ram_output()->mode()==0644&&proc.ram_output()->bytes().empty()&&proc.clock_us()==0);
            CHECK(m.data_prefix(stat_out,52,true)==52&&stat_out>=m.main_stack_begin()&&stat_out+52<=Memory::stack_end);
            for(unsigned i=0;i<15;++i)stat_before[i]=m.read(stat_out-4+4*i,4);
            stat_regs=p.gpr;before_fstats=proc.ram_output()->fstats();
        }
        constexpr U standard_stat_out=0xd01000e0;
        std::array<U,15> standard_before{};std::array<U,32> standard_regs{};U before_standard_fstats=0;
        if(observed_standard_stat){
            CHECK(tls_lock&&retired==6628&&p.gpr[3]==1&&p.gpr[4]==standard_stat_out&&proc.ram_output()&&
                proc.ram_output()->live()&&m.data_prefix(standard_stat_out,52,true)==52);
            for(unsigned i=0;i<15;++i)standard_before[i]=m.read(standard_stat_out-4+4*i,4);
            standard_regs=p.gpr;before_standard_fstats=proc.ram_output()->fstats();
        }
        constexpr std::array<U,4> tls_controls{tls_target,tls_second,tls_third,target};
        const auto control_it=std::find(tls_controls.begin(),tls_controls.begin()+3,target_before);
        const bool actual_tls_op=imp&&(imp->nid==lock_nid||imp->nid==unlock_nid)&&control_it!=tls_controls.begin()+3;
        const bool actual_tls_unlock=actual_tls_op&&imp->nid==unlock_nid;
        const auto tls_index=static_cast<unsigned>(control_it-tls_controls.begin());
        std::array<U,20> tls_lock_before{};std::array<U,32> tls_lock_regs{};U tls_owner=0,tls_depth=0;
        if(actual_tls_op){
            const auto queues=proc.lwmutex_queues();const auto q=std::find_if(queues.begin(),queues.end(),[&](const auto& entry){return entry.control==target_before;});
            tls_owner=m.read(target_before,4);tls_depth=m.read(target_before+12,4);
            CHECK(final_unlock&&q!=queues.end()&&q->attribute==0x12&&!q->name_be&&m.owned_initial_tls_range(target_before,24)&&
                !m.read(target_before+4,4)&&m.read(target_before+8,4)==q->attribute&&m.read(target_before+16,4)==q->id&&
                (actual_tls_unlock||!p.gpr[4])&&(tls_owner==1||(tls_owner==0xffffffffu&&!tls_depth)));
            for(unsigned k=0;k<tls_controls.size();++k)for(unsigned j=0;j<5;++j)tls_lock_before[k*5+j]=m.read(tls_controls[k]-8+8*j,8);
            tls_lock_regs=p.gpr;
        }
        const bool observed_seek=syscall&&p.gpr[11]==818;
        std::array<U,3> seek_before{};std::array<U,32> seek_regs{};U before_seeks=0,before_position=0;std::vector<std::uint8_t> seek_file_before;
        if(observed_seek){
            CHECK(stat&&(retired==6027||mapped_tty)&&p.gpr[3]==3&&!p.gpr[4]&&p.gpr[5]==2&&p.gpr[6]==seek_out&&proc.ram_output()&&
                proc.ram_output()->live()&&(gcm_graphics||proc.ram_output()->bytes().empty()));
            seek_file_before.assign(proc.ram_output()->bytes().begin(),proc.ram_output()->bytes().end());
            CHECK(m.data_prefix(seek_out,8,true)==8&&m.valid_output(seek_out,8)&&seek_out>=m.main_stack_begin()&&seek_out+8<=Memory::stack_end);
            for(unsigned i=0;i<3;++i)seek_before[i]=m.read(seek_out-8+8*i,8);
            seek_regs=p.gpr;before_seeks=proc.ram_output()->seeks();before_position=proc.ram_output()->position();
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
        const bool observed_pad_init=imp&&imp->pad_init();
        const bool observed_second_object=pad_init&&imp&&imp->mmapper_allocate_memory()&&proc.mmapper_memory_object();
        const bool observed_second_map=extra_object&&syscall&&p.gpr[11]==337&&proc.second_mmapper_object();
        const bool observed_gcm_init=second_map&&imp&&imp->library=="cellGcmSys"&&imp->nid==0x15bae46b;
        const bool observed_label=gcm_mmapper&&imp&&imp->gcm_label_address();
        const bool observed_graphics_handler=gcm_label&&imp&&imp->gcm_graphics_handler();
        const bool observed_pad_info=gcm_graphics&&imp&&imp->pad_info();
        const bool observed_set_flip=pad_info&&imp&&imp->library=="cellGcmSys"&&imp->nid==0xdc09357e;
        if(observed_set_flip)CHECK(retired==21886&&p.gpr[3]==Memory::rsx_device_base&&!p.gpr[4]&&proc.gcm_first_segment());
        std::array<std::uint8_t,Lv2Process::DisconnectedPadIo::old_info_bytes> pad_info_before{};
        U pad_info_out=0,pad_before_guard=0,pad_after_guard=0;
        if(observed_pad_info){
            if(!pad_info_queries)CHECK(retired==19714&&p.gpr[3]==0xd0100b30);
            CHECK(m.data_prefix(p.gpr[3],pad_info_before.size(),true)==pad_info_before.size());
            pad_info_out=p.gpr[3];pad_before_guard=m.read(pad_info_out-4,4);pad_after_guard=m.read(pad_info_out+pad_info_before.size(),4);
            for(unsigned i=0;i<pad_info_before.size();++i)pad_info_before[i]=static_cast<std::uint8_t>(m.read(pad_info_out+i,1));
        }
        U graphics_desc=0,graphics_words=0;
        if(observed_graphics_handler){
            CHECK(retired==13786&&p.gpr[3]==0x50668&&m.data_prefix(p.gpr[3],8,false)==8);
            graphics_desc=p.gpr[3];graphics_words=m.read(graphics_desc,8);
            CHECK(proc.imports().callback_target(graphics_words>>32)&&graphics_words==0x0001074c0005dc00ull&&
                m.read(graphics_desc-16,8)==0x1074c&&m.read(graphics_desc-8,8)==0x5dc00);
            if(gcm_graphics)CHECK(proc.imports().callback_module_descriptor(graphics_desc,graphics_words>>32,static_cast<std::uint32_t>(graphics_words)));
        }

        constexpr U label_address=Memory::rsx_context_base+2*Memory::rsx_device_bytes+0xff0;
        const bool had_label_bank=bool(proc.gcm_first_segment());
        const auto label_before=had_label_bank?m.read(label_address,4):0;
        if(observed_label)CHECK((label_queries||retired==13730)&&p.gpr[3]==0xff&&proc.gcm_first_segment());
        U gcm_out=0,gcm_out_before=0;
        if(observed_gcm_init){
            CHECK(retired==12246&&p.gpr[3]==0x10011190&&p.gpr[4]==size&&p.gpr[5]==32*size&&p.gpr[6]==base+size&&
              m.covers(p.gpr[6],p.gpr[5])&&!m.data_prefix(p.gpr[6],p.gpr[5],true)&&m.valid_output(p.gpr[3],4)&&
              !proc.gcm_first_segment()&&!m.has_rsx_context()&&!m.has_rsx_device()&&!m.rsx_local_size());
            gcm_out=p.gpr[3];gcm_out_before=m.read(gcm_out,4);
        }
        U second_map_out=0,second_map_before=0;
        if(observed_second_map){
            CHECK(retired==11108&&p.gpr[3]==base&&p.gpr[4]==0x08000002u&&p.gpr[5]==0x40000&&p.gpr[6]==0xd0100720&&
                m.second_mmapper_backing_zeroed()&&!m.covers(base+size,1));
            second_map_out=p.gpr[6];second_map_before=m.read(second_map_out,4);
        }
        U second_object_out=0,second_object_before=0;
        if(observed_second_object){
            CHECK(retired==11092&&p.gpr[3]==0x02100000&&p.gpr[4]==0x400&&p.gpr[5]==0xd0100724&&
                proc.mmapper_memory_object()->id==0x08000001&&m.user_memory_size().available==(extra_object?63:31)*size);
            second_object_out=p.gpr[5];second_object_before=m.read(second_object_out,4);
        }
        auto pad_regs=p.gpr;
        if(observed_pad_init)CHECK(mapped_ramfs&&!proc.disconnected_pad_io()&&retired==10741&&p.gpr[3]==7);
        // Observe complete live buffers/report records immediately before the
        // genuine guest PUT store. No seeding, FIFO injection or publication.
        if(xrgb_model && p.pc==0x11790 && retired==21950){
            CHECK(proc.display_setup()&&proc.display_setup()->buffers[0]&&proc.display_setup()->buffers[1]);
            const auto snapshot=[&](U address,U bytes){CHECK(m.covers(address,bytes));for(U off=0;off<bytes;off+=4)
                model_before.emplace_back(address+off,static_cast<std::uint32_t>(m.read(address+off,4)));};
            for(unsigned index=0;index<2;++index){const auto& buf=*proc.display_setup()->buffers[index];
                CHECK(buf.width==1280&&buf.height==720&&buf.pitch==5120);
                snapshot(U(Memory::rsx_local_base)+buf.offset,U(buf.pitch)*buf.height);}
            snapshot(U(Memory::rsx_local_base)+0x0ee72f40u,5120ull*720);
            snapshot(U(Memory::rsx_context_base)+2*Memory::rsx_device_bytes,0x9400);
        }
        r=proc.run(p,m,1);retired+=r.cpu.retired;
        if(observed_set_flip){
            if(!sdk_flip)CHECK(r.cpu.reason==Stop::unhandled_import&&r.cpu.retired==1&&p.gpr==pad_regs);
            else {pad_regs[3]=0;CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==1&&p.gpr==pad_regs);
                const auto& g=*proc.gcm_first_segment();CHECK(m.read(g.context+8,4)==g.io+0x10e4);
                CHECK(m.read_rsx_io_word(0x10dc)==0x0004feacu&&m.read_rsx_io_word(0x10e0)==0);
                CHECK(m.read(Memory::rsx_context_base+0x40,4)==0x1000&&m.read(Memory::rsx_context_base+0x44,4)==0x1000&&m.read(Memory::rsx_context_base+0x48,4)==0xffffffffu&&!proc.rsx_fifo_stats().publishes);
                CHECK(proc.flip_append()&&proc.flip_append()->commands==1&&proc.flip_append()->last_ea==g.io+0x10dc&&!proc.flip_append()->last_id);
                std::cout<<"NATURAL SDK flip enqueue-only 2 words; guest publication pending, no GET movement or frame\n";
            }
        }
        if(observed_pad_info){
            if(pad_info){
                pad_regs[3]=0;CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==1&&p.gpr==pad_regs&&proc.disconnected_pad_io()&&
                 m.read(pad_info_out,4)==proc.disconnected_pad_io()->max_connect&&
                 m.read(pad_info_out-4,4)==pad_before_guard&&m.read(pad_info_out+pad_info_before.size(),4)==pad_after_guard);
                for(unsigned i=4;i<pad_info_before.size();++i)CHECK(!m.read(pad_info_out+i,1));
                ++pad_info_queries;
                std::cout<<"NATURAL old padInfo max="<<m.read(pad_info_out,4)<<" connected=0 info=0, full bytes="<<pad_info_before.size()<<" after="<<retired<<"\n";
            }else{
                CHECK(r.cpu.reason==Stop::unhandled_import&&r.cpu.retired==1&&p.gpr==pad_regs);
                for(unsigned i=0;i<pad_info_before.size();++i)CHECK(m.read(pad_info_out+i,1)==pad_info_before[i]);
            }
        }
        if(observed_graphics_handler){
            if(gcm_graphics){
                CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==1&&p.gpr==pad_regs&&m.read(graphics_desc,8)==graphics_words&&proc.gcm_graphics_handler()&&
                 proc.gcm_graphics_handler()->handler&&proc.gcm_graphics_handler()->handler->descriptor==graphics_desc&&
                 proc.gcm_graphics_handler()->handler->entry==graphics_words>>32&&proc.gcm_graphics_handler()->handler->toc==static_cast<std::uint32_t>(graphics_words)&&
                 proc.gcm_graphics_handler()->registrations==1&&!proc.gcm_graphics_handler()->unregistrations&&!proc.rsx_fifo_stats().publishes);
                ++graphics_registrations;
                std::cout<<"NATURAL registered guest graphics exception OPD=0x"<<std::hex<<graphics_desc<<" entry=0x"<<(graphics_words>>32)
                  <<" TOC=0x"<<static_cast<std::uint32_t>(graphics_words)<<std::dec<<" no invocation or IRQ\n";
            }else CHECK(r.cpu.reason==Stop::unhandled_import&&r.cpu.retired==1&&p.gpr==pad_regs);
        }
        if(observed_label){
            if(gcm_label){
                pad_regs[3]=label_address;
                CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==1&&p.gpr==pad_regs&&m.read(label_address,4)==label_before&&label_before==0x1337c0d3&&retired==13731);
                ++label_queries;
                std::cout<<"NATURAL label query index=255 guest address=0x"<<std::hex<<label_address<<" unchanged value=0x"<<label_before<<std::dec<<"\n";
            }else CHECK(r.cpu.reason==Stop::unhandled_import&&r.cpu.retired==1&&p.gpr==pad_regs);
        }
        if(gcm_label&&had_label_bank&&m.read(label_address,4)!=label_before&&readback_model&&proc.rsx_fifo_stats().publishes){
            // This is the ordered backend release caused by the genuine PUT
            // transaction, not the earlier CPU initialization of label 255.
            CHECK(!imp&&!syscall&&r.cpu.reason==Stop::budget&&r.cpu.retired==1&&retired==21951&&p.pc==0x11794&&label_before==0&&m.read(label_address,4)==1);
            CHECK(proc.rsx_xrgb_backend_label_model()&&proc.rsx_xrgb_backend_label_model()->committed_release);
            const auto& rel=*proc.rsx_xrgb_backend_label_model()->committed_release;
            CHECK(rel.index==255&&rel.encoded==0x00010000&&rel.before==0&&rel.value==1);
            std::cout<<"NATURAL genuine PUT committed ordered backend label255=1 (not CPU label store or flip DONE)\n";
        }else if(gcm_label&&had_label_bank&&m.read(label_address,4)!=label_before){
            CHECK(!imp&&!syscall&&r.cpu.reason==Stop::budget&&r.cpu.retired==1&&w==0x912a0000&&
                lwax_old.gpr[10]==label_address&&static_cast<std::uint32_t>(lwax_old.gpr[9])==0&&
                label_before==0x1337c0d3&&!m.read(label_address,4)&&retired==13741);
            ++label_stores;
            std::cout<<"NATURAL CPU label store opcode=0x"<<std::hex<<w<<" previous=0x"<<label_before
              <<" new=0x"<<m.read(label_address,4)<<std::dec<<" after="<<retired<<"\n";
        }
        if(observed_gcm_init){
            if(gcm_mmapper){
                pad_regs[3]=0;
                CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==1&&p.gpr==pad_regs&&proc.gcm_init_probe());
                verify_mmapper_gcm(proc,m,gcm_out,base+size,32*size,size);
                const auto& g=*proc.gcm_first_segment();
                std::cout<<"NATURAL initialized real model GCM first segment context=0x"<<std::hex<<g.context<<" begin=0x"<<m.read(g.context,4)
                  <<" end=0x"<<m.read(g.context+4,4)<<" callback=0x"<<g.callback<<" control PUT=0x"<<m.read(Memory::rsx_context_base+0x40,4)
                  <<" GET=0x"<<m.read(Memory::rsx_context_base+0x44,4)<<" REF=0x"<<m.read(Memory::rsx_context_base+0x48,4)<<std::dec
                  <<" IO bytes="<<g.io_bytes<<" local model bytes="<<g.local_bytes<<" accepted publications=0\n";
            }else CHECK(r.cpu.reason==Stop::model_limit&&r.cpu.retired==1&&p.gpr==pad_regs&&m.read(gcm_out,4)==gcm_out_before&&
                !proc.gcm_first_segment()&&!m.has_rsx_context()&&!m.has_rsx_device()&&!m.rsx_local_size()&&proc.gcm_init_probe());
            const auto& v=*proc.gcm_init_probe();
            CHECK(v.output==gcm_out&&v.command_bytes==size&&v.io_bytes==32*size&&v.io_address==base+size&&
                v.output32_writable&&v.window32&&v.io_address_1m&&v.io_size_1m&&v.command_within_io&&!v.io_readable&&!v.io_writable);
            if(!gcm_mmapper)std::cout<<"NATURAL actual GCM init arguments validated; CPU-backed IO=32MiB, HLE/RSX admission not yet supported; no context committed\n";
        }
        if(observed_second_map){
            if(second_map){
                pad_regs[3]=0;
                CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==1&&p.gpr==pad_regs&&m.read(second_map_out,4)==base+size&&
                    m.second_mmapper_map_base()&&*m.second_mmapper_map_base()==base+size&&m.second_mmapper_backing_zeroed()&&
                    m.covers(base+size,33*size)&&!m.covers(base+34*size,1)&&!m.covers(base+size-1,2)&&m.user_memory_size().available==30*size);
                std::cout<<"NATURAL second mapped object base=0x"<<std::hex<<*m.second_mmapper_map_base()<<std::dec<<" bytes="<<m.second_mmapper_backing_size()<<"\n";
            }else CHECK(r.cpu.reason==Stop::model_limit&&r.cpu.retired==1&&p.gpr==pad_regs&&
                m.read(second_map_out,4)==second_map_before&&m.second_mmapper_backing_zeroed()&&!m.covers(base+size,1)&&m.user_memory_size().available==30*size);
        }
        if(observed_second_object){
            if(extra_object){
                pad_regs[3]=0;
                CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==1&&p.gpr==pad_regs&&
                    m.read(second_object_out,4)==0x08000002u&&proc.second_mmapper_object()&&proc.second_mmapper_object()->id==0x08000002u&&
                    proc.second_mmapper_object()->size==33*size&&proc.second_mmapper_object()->alignment==size&&proc.second_mmapper_object()->flags==0x400&&
                    m.second_mmapper_backing_size()==33*size&&m.second_mmapper_backing_zeroed()&&
                    m.user_memory_size().available==30*size&&!m.covers(base+size,1));
                std::cout<<"NATURAL second physical object=0x08000002 bytes="<<m.second_mmapper_backing_size()<<" shared quota available="<<m.user_memory_size().available<<"\n";
            }else CHECK(r.cpu.reason==Stop::model_limit&&r.cpu.retired==1&&p.gpr==pad_regs&&
                m.read(second_object_out,4)==second_object_before&&proc.mmapper_memory_object()->id==0x08000001&&m.user_memory_size().available==31*size);
        }
        if(observed_pad_init){
            if(pad_init){
                pad_regs[3]=0;
                CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==1&&p.gpr==pad_regs&&proc.disconnected_pad_io()&&proc.disconnected_pad_io()->max_connect==7);
                for(unsigned i=0;i<7;++i)CHECK(!proc.disconnected_pad_io()->connected[i]&&!proc.disconnected_pad_io()->port_settings[i]);
                ++pad_inits;
                std::cout<<"NATURAL initialized disconnected virtual pad ports=7 connected=0 after="<<retired<<"\n";
            }else CHECK(r.cpu.reason==Stop::unhandled_import&&p.gpr==pad_regs&&!proc.disconnected_pad_io());
        }
        if(observed_lwax){
            CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==1&&p.gpr==lwax_regs&&m.read(lwax_ea,4)==lwax_word&&
                p.pc==lwax_old.pc+4&&p.cr==lwax_old.cr&&p.xer==lwax_old.xer&&p.lr==lwax_old.lr&&p.ctr==lwax_old.ctr&&p.fpr==lwax_old.fpr&&p.vr==lwax_old.vr&&p.vscr==lwax_old.vscr&&p.fpscr==lwax_old.fpscr);
            ++lwax_count;
        }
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
            CHECK(m.user_memory_size().total==(extra_object?64:32)*size && m.user_memory_size().available==(extra_object?63:31)*size);
        }
        if(!has_map && m.mmapper_mapped()){
            CHECK(syscall && number==337 && map_out==0xd0100a40 && p.gpr[3]==0 &&
                m.read(map_out,4)==base && m.mmapper_backing_zeroed() &&
                m.user_memory_size().available==(extra_object?63:31)*size && m.covers(base,size) &&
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
                CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==1&&!p.gpr[3]&&!p.gpr[4]&&proc.lwmutex_queues().size()==queue_count&&m.read(target+16,8)==later_words[2]);
                if(later_words[0]==0xffffffff00000000ull){
                    CHECK(mapped_tty&&m.read(target,8)==0x100000000ull&&m.read(target+8,8)==later_words[1]);++mapped_acquisitions;
                }else{CHECK(m.read(target,8)==later_words[0]&&m.read(target+8,8)==later_words[1]+1);++reacquisitions;}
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
        if(observed_mapped_tty){
            if(mapped_tty){
                tty_regs[3]=0;CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==1&&p.gpr==tty_regs&&m.read(tty_out,4)==tty_source.size()&&proc.tty().size()==old_tty_size+tty_source.size());
                for(unsigned i=0;i<tty_source.size();++i)CHECK(proc.tty()[old_tty_size+i].channel==1&&proc.tty()[old_tty_size+i].value==tty_source[i]);
                ++tty_writes;
            }else CHECK(r.cpu.reason==Stop::model_limit&&r.cpu.retired==1&&p.gpr==tty_regs&&m.read(tty_out,4)==tty_before&&proc.tty().empty());
            for(unsigned i=0;i<tty_source.size();++i)CHECK(m.read(tty_src+i,1)==tty_source[i]);
        }
        if(observed_mapped_file_write){
            if(mapped_ramfs){
                file_regs[3]=0;CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==1&&p.gpr==file_regs&&m.read(p.gpr[6],8)==file_source.size()&&
                  proc.ram_output()->live()&&proc.ram_output()->bytes().size()==file_before.size()+file_source.size()&&
                  proc.ram_output()->writes()==before_file_writes+1&&proc.ram_output()->position()==file_before.size()+file_source.size());
                CHECK(std::equal(file_before.begin(),file_before.end(),proc.ram_output()->bytes().begin())&&
                  std::equal(file_source.begin(),file_source.end(),proc.ram_output()->bytes().begin()+static_cast<std::ptrdiff_t>(file_before.size()),proc.ram_output()->bytes().end()));++file_writes;
            }else CHECK(r.cpu.reason==Stop::model_limit&&r.cpu.retired==1&&p.gpr==file_regs&&m.read(p.gpr[6],8)==file_count_before&&
                proc.ram_output()->live()&&proc.ram_output()->bytes().empty()&&!proc.ram_output()->writes());
            for(unsigned i=0;i<file_source.size();++i)CHECK(m.read(p.gpr[4]+i,1)==file_source[i]);
        }
        if(observed_standard_stat){
            if(stdout_error){
                standard_regs[3]=0xffffffff8001002aull;
                CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1 && p.gpr==standard_regs && proc.stdout_fstat_errors()==1);
            }else CHECK(r.cpu.reason==Stop::model_limit&&r.cpu.retired==1&&p.gpr==standard_regs&&!proc.stdout_fstat_errors());
            CHECK(proc.ram_output()->fstats()==before_standard_fstats);
            for(unsigned i=0;i<15;++i)CHECK(m.read(standard_stat_out-4+4*i,4)==standard_before[i]);
        }
        if(actual_tls_op){
            if(tls_recursive||(tls_lock&&!actual_tls_unlock&&target_before==tls_second&&tls_owner==0xffffffffu)){
                tls_lock_regs[3]=0;const auto i=tls_index*5;
                if(actual_tls_unlock){
                    CHECK(tls_owner==1);
                    if(tls_depth){tls_lock_before[i+2]-=1;++tls_releases;}
                    else {tls_lock_before[i+1]=0xffffffff00000000ull;++tls_final_releases;}
                }else if(tls_owner==0xffffffffu){tls_lock_before[i+1]=0x100000000ull;++tls_acquisitions;}
                else if(tls_depth==UINT32_MAX)tls_lock_regs[3]=0xffffffff80010011ull;
                else {tls_lock_before[i+2]+=1;++tls_reacquisitions;}
                CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==1&&p.gpr==tls_lock_regs&&proc.lwmutex_queues().size()==queue_count);
            }else CHECK(r.cpu.reason==(lwax?Stop::model_limit:Stop::memory)&&r.cpu.retired==1&&p.gpr==tls_lock_regs&&proc.lwmutex_queues().size()==queue_count);
            for(unsigned k=0;k<tls_controls.size();++k)for(unsigned j=0;j<5;++j)CHECK(m.read(tls_controls[k]-8+8*j,8)==tls_lock_before[k*5+j]);
        }
        if(observed_seek){
            if(seek){
                seek_regs[3]=0;CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1&&p.gpr==seek_regs&&proc.ram_output()->seeks()==before_seeks+1);
                CHECK(m.read(seek_out,8)==seek_file_before.size()&&m.read(seek_out-8,8)==seek_before.front()&&m.read(seek_out+8,8)==seek_before.back()&&
                    proc.ram_output()->position()==seek_file_before.size()&&proc.ram_output()->live()&&proc.ram_output()->opens()==1&&proc.ram_output()->chmods()==1&&
                    proc.ram_output()->fstats()==1&&std::equal(seek_file_before.begin(),seek_file_before.end(),proc.ram_output()->bytes().begin(),proc.ram_output()->bytes().end())&&proc.ram_output()->mode()==0644);
            }else{
                CHECK(r.cpu.reason==Stop::unhandled_syscall&&p.gpr==seek_regs&&proc.ram_output()->seeks()==before_seeks&&proc.ram_output()->position()==before_position);
                for(unsigned i=0;i<3;++i)CHECK(m.read(seek_out-8+8*i,8)==seek_before[i]);
            }
        }
        if(mapped_unlock){
            if(release&&recursive_releases<reacquisitions){
                CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1 && !p.gpr[3] && proc.lwmutex_queues().size()==queue_count &&
                    m.read(target,8)==unlock_words[0]&&m.read(target+8,8)==unlock_words[1]-1&&m.read(target+16,8)==unlock_words[2]);
                ++recursive_releases;
            }else if(final_unlock){
                CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1 && !p.gpr[3] && proc.lwmutex_queues().size()==queue_count &&
                    m.read(target,8)==0xffffffff00000000ull&&m.read(target+8,8)==unlock_words[1]&&m.read(target+16,8)==unlock_words[2]);
                ++final_releases;
            }else{
                CHECK(r.cpu.reason==(release?Stop::model_limit:Stop::memory)&&r.cpu.retired==1&&p.gpr[3]==target&&proc.lwmutex_queues().size()==queue_count);
                for(unsigned i=0;i<3;++i)CHECK(m.read(target+8*i,8)==unlock_words[i]);
            }
        }
        if(readback_model&&proc.rsx_fifo_stats().publishes){
            // Halt the observer immediately after genuine guest PUT acceptance.
            // No subsequent guest instruction, flip completion or interrupt is run.
            CHECK(proc.rsx_fifo_stats().publishes==1&&r.cpu.reason==Stop::budget&&r.cpu.retired==1&&p.pc==0x11794);
            break;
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
    if(stat&&!seek){
        CHECK(retired==6028&&proc.import_calls()==46&&r.cpu.reason==Stop::unhandled_syscall&&r.cpu.pc==0x21150&&
            r.cpu.opcode==0x44000002&&p.gpr[11]==818&&p.gpr[3]==3&&!p.gpr[4]&&p.gpr[5]==2&&p.gpr[6]==0xd01007c0&&
            reacquisitions==3&&recursive_releases==2&&m.read(target+12,4)==1&&proc.ram_output()->fstats()==1);
    }
    if(final_unlock&&!tls_lock){
        CHECK(retired==6494&&proc.import_calls()==49&&r.cpu.reason==Stop::memory&&r.cpu.pc==0x1ff0ea8&&
            r.cpu.opcode==0x44000002&&r.cpu.detail==lock_nid&&p.gpr[3]==tls_second&&!p.gpr[4]&&
            reacquisitions==3&&recursive_releases==3&&final_releases==1&&m.read(target,8)==0xffffffff00000000ull&&
            m.read(target+8,4)==0x12&&!m.read(target+12,4)&&m.read(tls_second,8)==0xffffffff00000000ull&&
            m.read(tls_second+8,4)==0x12&&!m.read(tls_second+12,4));
    }
    if(tls_lock&&!stdout_error){
        CHECK(retired==6629&&proc.import_calls()==49&&r.cpu.reason==Stop::model_limit&&r.cpu.pc==0x216a4&&r.cpu.opcode==0x44000002&&
          p.gpr[11]==809&&p.gpr[3]==1&&p.gpr[4]==0xd01000e0&&final_releases==1&&m.read(target,8)==0xffffffff00000000ull&&
          m.read(tls_second,8)==0x100000000ull&&m.read(tls_second+8,4)==0x12&&!m.read(tls_second+12,4)&&proc.ram_output()->fstats()==1);
    }
    if(stdout_error&&!lwax){
        CHECK(prior_lwax_checkpoint&&retired==6657&&proc.import_calls()==49&&r.cpu.reason==Stop::budget&&p.pc==0x2249c&&
          m.read(p.pc,4)==0x7d2a1aaa&&p.gpr[4]==0xffffffff8001002aull&&proc.stdout_fstat_errors()==1&&
          m.read(tls_second,8)==0x100000000ull&&proc.ram_output()->fstats()==1);
    }
    if(lwax&&!tls_recursive){
        CHECK(retired==8284&&proc.import_calls()==52&&r.cpu.reason==Stop::model_limit&&r.cpu.pc==0x1ff0ea8&&
          r.cpu.opcode==0x44000002&&r.cpu.detail==lock_nid&&p.gpr[3]==tls_second&&!p.gpr[4]&&lwax_count==2&&
          m.read(tls_second,8)==0x100000000ull&&m.read(tls_second+8,4)==0x12&&!m.read(tls_second+12,4));
    }
    if(tls_recursive&&!mapped_tty){
        CHECK(retired==8403&&proc.import_calls()==52&&r.cpu.reason==Stop::model_limit&&r.cpu.pc==0x215ec&&r.cpu.opcode==0x44000002&&
          p.gpr[11]==403&&p.gpr[3]==1&&p.gpr[4]==0x20000760&&p.gpr[5]==59&&p.gpr[6]==0xd00fff70&&
          tls_reacquisitions==1&&m.read(tls_second,8)==0x100000000ull&&m.read(tls_second+12,4)==1&&proc.tty().empty());
    }
    if(mapped_tty&&!mapped_ramfs){
        CHECK(retired==10585&&proc.import_calls()==59&&r.cpu.reason==Stop::model_limit&&r.cpu.pc==0x215b0&&r.cpu.opcode==0x44000002&&
            p.gpr[11]==803&&p.gpr[3]==3&&p.gpr[4]==0x20000350&&p.gpr[5]==59&&p.gpr[6]==0xd01007c0&&tty_writes==1&&proc.tty().size()==59&&
            mapped_acquisitions==2&&tls_acquisitions==2&&tls_reacquisitions==1&&tls_releases==1&&tls_final_releases==2&&proc.ram_output()->bytes().empty());
        constexpr char hex[]="0123456789abcdef";std::cout<<"NATURAL private TTY capture hex=";
        for(const auto& byte:proc.tty()){CHECK(byte.channel==1);std::cout<<hex[byte.value>>4]<<hex[byte.value&15];}std::cout<<"\n";
    }
    if(mapped_ramfs){
        if(!pad_init)CHECK(retired==10742&&proc.import_calls()==61&&r.cpu.reason==Stop::unhandled_import&&r.cpu.pc==0x1ff0758&&r.cpu.opcode==0x44000002&&
            r.cpu.detail==0x1cf98800&&p.gpr[3]==7&&tty_writes==1&&file_writes==1&&proc.tty().size()==59&&proc.ram_output()->bytes().size()==59&&proc.ram_output()->position()==59);
        if(pad_init&&!extra_object)CHECK(pad_inits==1&&proc.disconnected_pad_io()&&proc.disconnected_pad_io()->max_connect==7&&
            retired==11093&&proc.import_calls()==65&&r.cpu.reason==Stop::model_limit&&r.cpu.pc==0x1ff0ed8&&
            r.cpu.opcode==0x44000002&&r.cpu.detail==allocation_nid&&p.gpr[3]==0x02100000&&p.gpr[4]==0x400&&p.gpr[5]==0xd0100724&&
            tty_writes==1&&file_writes==1&&proc.tty().size()==59&&proc.ram_output()->bytes().size()==59&&proc.ram_output()->position()==59);
        if(extra_object&&!second_map)CHECK(pad_inits==1&&proc.disconnected_pad_io()&&proc.second_mmapper_object()&&
            retired==11109&&proc.import_calls()==65&&r.cpu.reason==Stop::model_limit&&r.cpu.pc==0x20e2c&&r.cpu.opcode==0x44000002&&
            p.gpr[11]==337&&p.gpr[3]==base&&p.gpr[4]==0x08000002u&&p.gpr[5]==0x40000&&p.gpr[6]==0xd0100720&&
            tty_writes==1&&file_writes==1&&proc.tty().size()==59&&proc.ram_output()->bytes().size()==59&&proc.ram_output()->position()==59);
        if(second_map&&!gcm_mmapper)CHECK(pad_inits==1&&proc.disconnected_pad_io()&&proc.second_mmapper_object()&&m.second_mmapper_map_base()&&
            *m.second_mmapper_map_base()==base+size&&retired==12247&&proc.import_calls()==76&&r.cpu.reason==Stop::model_limit&&
            r.cpu.pc==0x1ff0258&&r.cpu.opcode==0x44000002&&r.cpu.detail==0x15bae46b&&p.gpr[3]==0x10011190&&p.gpr[4]==size&&p.gpr[5]==32*size&&p.gpr[6]==base+size&&
            tty_writes==1&&file_writes==1&&proc.tty().size()==59&&proc.ram_output()->bytes().size()==59&&proc.ram_output()->position()==59);
        if(gcm_mmapper&&!gcm_label){
            CHECK(retired==13731&&proc.import_calls()==94&&r.cpu.reason==Stop::unhandled_import&&r.cpu.pc==0x1ff0158&&
                r.cpu.opcode==0x44000002&&r.cpu.detail==0xf80196c1&&p.gpr[3]==0xff&&proc.gcm_first_segment()&&
                tty_writes==1&&file_writes==1&&proc.tty().size()==59&&proc.ram_output()->bytes().size()==59&&proc.ram_output()->position()==59);
            CHECK(m.read(0x10011190,4)==Memory::rsx_device_base&&m.read(0x100111f0,4)==Memory::rsx_local_base&&
                m.read(0x100111f4,4)==base+size&&m.read(0x100111f8,4)==GcmFirstSegment::modern_local_bytes&&
                m.read(0x100111fc,4)==32*size&&m.read(0x10011200,4)==650000000&&m.read(0x10011204,4)==500000000);
            const auto& d=proc.display_setup();
            const DisplayBufferDescriptor first{0x0f57afc0,0x1400,1280,720},second_buffer{0x0f1f6f80,0x1400,1280,720};
            CHECK(d&&d->requested_flip_mode==2&&d->mode_requests==1&&d->buffer_updates==2&&d->buffers[0]==first&&d->buffers[1]==second_buffer);
            for(unsigned i=2;i<d->buffers.size();++i)CHECK(!d->buffers[i]);
            constexpr U ctx=Memory::rsx_device_base,ctrl=Memory::rsx_context_base+0x40;
            const auto current=m.read(ctx+8,4);
            CHECK(current>=base+size+0x1000&&current<=base+size+0x7ffc&&!(current&3)&&
                m.read(ctrl,4)==0x1000&&m.read(ctrl+4,4)==0x1000&&m.read(ctrl+8,4)==0xffffffffu&&!proc.rsx_fifo_stats().publishes);
            std::cout<<"NATURAL actual display descriptors 2 x 1280x720 pitch=5120; context current=0x"<<std::hex<<current
             <<" PUT=0x"<<m.read(ctrl,4)<<" GET=0x"<<m.read(ctrl+4,4)<<std::dec<<" accepted publications=0\n";
        }
        for(unsigned i=0;i<59;++i)CHECK(proc.tty()[i].channel==1&&proc.tty()[i].value==proc.ram_output()->bytes()[i]);
        constexpr char hex[]="0123456789abcdef";std::cout<<"NATURAL private stdout and RAMFS log identical hex=";
        for(const auto byte:proc.ram_output()->bytes())std::cout<<hex[byte>>4]<<hex[byte&15];
        std::cout<<"\n";
    }
    CHECK(m.read(tls_target,8)==0xffffffff00000000ull&&m.read(tls_target+8,4)==0x12&&
       !m.read(tls_target+12,4)&&!m.data_prefix(tls_target,24,false)&&!m.data_prefix(tls_target,24,true));
    CHECK(proc.ram_output()&&proc.ram_output()->exists()&&proc.ram_output()->chmods()==1&&proc.ram_output()->live()&&(mapped_ramfs||proc.ram_output()->bytes().empty()));
    std::cout<<"NATURAL ramfs opens="<<proc.ram_output()->opens()<<" chmods="<<proc.ram_output()->chmods()
        <<" mode="<<std::oct<<proc.ram_output()->mode()<<std::dec<<" bytes="<<proc.ram_output()->bytes().size()<<"\n";
    if(seek&&!final_unlock){
        CHECK(retired==6268&&proc.import_calls()==48&&r.cpu.reason==Stop::model_limit&&r.cpu.pc==0x1ff0ec8&&
            r.cpu.opcode==0x44000002&&r.cpu.detail==unlock_nid&&p.gpr[3]==target&&p.gpr[4]==target&&
            reacquisitions==3&&recursive_releases==3&&m.read(target,4)==1&&!m.read(target+12,4)&&
            proc.ram_output()->seeks()==1&&proc.ram_output()->position()==0);
    }
    const auto queues=proc.lwmutex_queues();
    CHECK(std::count_if(queues.begin(),queues.end(),[](const auto& q){return q.control==target;})==1);
    CHECK(std::count_if(queues.begin(),queues.end(),[](const auto& q){return q.control==tls_second;})==(second?1:0));
    CHECK(std::count_if(queues.begin(),queues.end(),[](const auto& q){return q.control==tls_third;})==(third?1:0));
    CHECK(!m.data_prefix(target,24,false)&&!m.data_prefix(target,24,true));
    CHECK(!m.mmapper_backing_zeroed() && m.user_memory_size().available==(extra_object?30:31)*size);
    if(gcm_label&&!gcm_graphics){
        CHECK(retired==13787&&proc.import_calls()==96&&r.cpu.reason==Stop::unhandled_import&&r.cpu.pc==0x1ff0408&&
            r.cpu.opcode==0x44000002&&r.cpu.detail==0xd01b570d&&p.gpr[3]==0x50668&&label_queries==1&&label_stores==1&&
            !m.read(Memory::rsx_context_base+2*Memory::rsx_device_bytes+0xff0,4)&&proc.flip_waiting()&&
            proc.flip_waiting()->status_known&&!proc.flip_waiting()->done&&proc.flip_waiting()->resets==1&&
            !proc.flip_waiting()->completed_queries&&!proc.rsx_fifo_stats().publishes&&
            proc.tty().size()==59&&proc.ram_output()->bytes().size()==59&&proc.ram_output()->position()==59);
        std::cout<<"NATURAL label queries="<<label_queries<<" CPU stores="<<label_stores<<" flip reset waiting, no completion\n";
    }
    if(gcm_graphics&&!pad_info){
        constexpr std::string_view expected="rsxtimestamp started (log: /dev_hdd0/tmp/rsxtimestamp.log)\ndisplay 1280x720, running 1800 frames (START to stop early)\n";
        CHECK(expected.size()==119&&retired==19715&&proc.import_calls()==108&&r.cpu.reason==Stop::unhandled_import&&r.cpu.pc==0x1ff0708&&
            r.cpu.opcode==0x44000002&&r.cpu.detail==0x3aaad464&&p.gpr[3]==0xd0100b30&&graphics_registrations==1&&
            label_queries==1&&label_stores==1&&tty_writes==2&&file_writes==2&&proc.tty().size()==expected.size()&&
            proc.ram_output()->bytes().size()==expected.size()&&proc.ram_output()->position()==expected.size()&&
            proc.ram_output()->writes()==2&&proc.gcm_graphics_handler()&&proc.gcm_graphics_handler()->handler&&
            proc.gcm_graphics_handler()->handler->descriptor==0x50668&&proc.gcm_graphics_handler()->handler->entry==0x1074c&&
            proc.gcm_graphics_handler()->handler->toc==0x5dc00&&proc.gcm_graphics_handler()->registrations==1&&!proc.gcm_graphics_handler()->unregistrations&&
            proc.flip_waiting()&&proc.flip_waiting()->status_known&&!proc.flip_waiting()->done&&proc.flip_waiting()->resets==1&&
            !proc.flip_waiting()->completed_queries&&proc.sysutil_pending()&&!proc.sysutil_pending()->pending&&proc.sysutil_pending()->empty_polls==1);
        for(unsigned i=0;i<expected.size();++i)CHECK(proc.tty()[i].channel==1&&proc.tty()[i].value==static_cast<std::uint8_t>(expected[i])&&
            proc.ram_output()->bytes()[i]==static_cast<std::uint8_t>(expected[i]));
        std::cout<<"NATURAL graphics handler registrations="<<graphics_registrations<<" label queries="<<label_queries<<" CPU stores="<<label_stores
            <<" exact retained stdout/RAMFS=119 bytes; guest announced intended 1800 frames, no actual frame\n";
    }
    if(pad_info){
        if(!sdk_flip) CHECK(retired==21887&&proc.import_calls()==109&&r.cpu.reason==Stop::unhandled_import&&r.cpu.pc==0x1ff0398&&
            r.cpu.opcode==0x44000002&&r.cpu.detail==0xdc09357e&&p.gpr[3]==Memory::rsx_device_base&&!p.gpr[4]&&
            pad_info_queries==1&&graphics_registrations==1&&proc.gcm_first_segment()&&proc.display_setup()&&proc.display_setup()->buffers[0]&&
            proc.tty().size()==119&&proc.ram_output()->bytes().size()==119&&tty_writes==2&&file_writes==2&&!proc.rsx_fifo_stats().publishes&&!proc.rsx_state_reject());
        if(sdk_flip&&!readback_model)CHECK(retired==21951&&proc.import_calls()==111&&r.cpu.reason==Stop::model_limit&&r.cpu.pc==0x11790&&r.cpu.opcode==0x913f0000&&
            pad_info_queries==1&&graphics_registrations==1&&proc.gcm_first_segment()&&proc.display_setup()&&proc.display_setup()->buffers[0]&&
            proc.tty().size()==119&&proc.ram_output()->bytes().size()==119&&tty_writes==2&&file_writes==2&&!proc.rsx_fifo_stats().publishes&&
            proc.flip_append()&&proc.flip_append()->commands==1&&proc.flip_waiting()&&!proc.flip_waiting()->done&&!proc.flip_waiting()->completed_queries&&
            proc.rsx_state_reject());
        if(readback_model){
            CHECK(retired==21951&&proc.import_calls()==111&&r.cpu.reason==Stop::budget&&p.pc==0x11794&&
                pad_info_queries==1&&graphics_registrations==1&&proc.gcm_first_segment()&&proc.display_setup()&&proc.display_setup()->buffers[0]&&
                proc.tty().size()==119&&proc.ram_output()->bytes().size()==119&&tty_writes==2&&file_writes==2&&proc.rsx_fifo_stats().publishes==1&&
                proc.flip_append()&&proc.flip_append()->commands==1&&proc.flip_waiting()&&!proc.flip_waiting()->done&&!proc.flip_waiting()->completed_queries&&!proc.rsx_state_reject());
        }
        for(unsigned i=0;i<119;++i)CHECK(proc.tty()[i].channel==1&&proc.tty()[i].value==proc.ram_output()->bytes()[i]);
        std::cout<<"NATURAL padInfo queries="<<pad_info_queries<<" graphics handler registrations="<<graphics_registrations<<"\n";
        if(proc.gcm_first_segment()&&m.has_rsx_context()){
            const auto& g=*proc.gcm_first_segment();
            constexpr U ctrl=Memory::rsx_context_base+0x40;
            const auto put=m.read(ctrl,4),get=m.read(ctrl+4,4);
            const auto current=m.read(g.context+8,4);
            if(!sdk_flip)CHECK(g.io==base+size&&m.read(g.context,4)==g.io+0x1000&&current==g.io+0x10dc&&
                put==0x1000&&get==0x1000&&m.read(ctrl+8,4)==0xffffffffu);
            else if(readback_model){
                CHECK(g.io==base+size&&m.read(g.context,4)==g.io+0x1000&&current==g.io+0x10e4&&put==0x10e4&&get==0x10e4&&m.read(ctrl+8,4)==0xffffffffu);
                CHECK(proc.rsx_xrgb_headless_readback()&&proc.rsx_xrgb_headless_readback()->pending&&!proc.rsx_xrgb_headless_readback()->captured);
                const auto& pending=*proc.rsx_xrgb_headless_readback()->pending;
                const auto& desc=pending.selected.descriptor;
                CHECK(pending.selected.id==0&&desc.offset==0x0f57afc0&&desc.width==1280&&desc.height==720&&desc.pitch==5120&&pending.flip_io==0x10dc&&
                    pending.backend_index==255&&pending.backend_value==1&&pending.begin_tick==1&&pending.end_tick==3&&pending.raw_x_uncalibrated&&pending.logical_timing_only);
                CHECK(proc.rsx_xrgb_preserve_storage_model()&&proc.rsx_xrgb_preserve_storage_model()->committed_clear&&proc.rsx_xrgb_preserve_storage_model()->raw_x_uncalibrated&&proc.rsx_xrgb_preserve_storage_model()->committed_rgb_pixels==921600);
                const auto& witness=*proc.rsx_xrgb_preserve_storage_model()->committed_clear;
                CHECK(witness.rgb==0x00fe0100&&witness.zstencil==0xffffff00&&witness.depth_offset==0x0ee72f40&&witness.command==0xf3);
                CHECK(proc.rsx_local_report_model()&&proc.rsx_local_report_model()->committed_events==3&&proc.rsx_local_report_model()->ticks[0]==1&&proc.rsx_local_report_model()->ticks[1]==3);
                CHECK(proc.rsx_xrgb_backend_label_model()&&proc.rsx_xrgb_backend_label_model()->committed_release);
                CHECK(model_before.size()==3*921600+0x9400/4);
                constexpr U bank=Memory::rsx_context_base+2*Memory::rsx_device_bytes;
                const U color=U(Memory::rsx_local_base)+desc.offset,depth=U(Memory::rsx_local_base)+witness.depth_offset;
                for(const auto& [address,word]:model_before){
                    U expected=word;
                    if(address>=color&&address<color+3686400)expected=(word&0xff000000u)|0x00fe0100u;
                    else if(address>=depth&&address<depth+3686400)expected=0xffffff00u;
                    else if(address==bank+0xff0)expected=1;
                    else if(address>=bank+0x1400&&address<bank+0x1420){const U rel=address-(bank+0x1400);expected=(rel==4)?1:(rel==20)?3:0;}
                    CHECK(m.read(address,4)==expected);
                }
                CHECK(proc.latch_rsx_xrgb_readback(m));
                const auto& readback=*proc.rsx_xrgb_headless_readback();
                CHECK(readback.captured&&!readback.pending&&readback.rgb_pixels.size()==2764800&&readback.captured->raw_x_uncalibrated&&readback.captured->logical_timing_only);
                CHECK(!proc.latch_rsx_xrgb_readback(m)&&!proc.flip_waiting()->done&&!proc.flip_waiting()->completed_queries&&m.read(ctrl+4,4)==0x10e4&&m.read(bank+0xff0,4)==1);
                // Compare every post-commit captured byte to actual owned guest VRAM.
                std::vector<std::uint8_t> xrgb_bytes,z_bytes;
                if(capture_path){xrgb_bytes.reserve(3686400);z_bytes.reserve(3686400);}
                for(U i=0;i<921600;++i){
                    for(unsigned c=0;c<3;++c)CHECK(readback.rgb_pixels[3*i+c]==m.read(color+4*i+c+1,1));
                    if(capture_path)for(unsigned c=0;c<4;++c){xrgb_bytes.push_back(static_cast<std::uint8_t>(m.read(color+4*i+c,1)));z_bytes.push_back(static_cast<std::uint8_t>(m.read(depth+4*i+c,1)));}
                }
                if(capture_path){
                    const std::string prefix(capture_path),rgb=prefix+".rgb",raw=prefix+".xrgb-be",z=prefix+".z24s8";
                    CHECK(!std::filesystem::exists(rgb)&&!std::filesystem::exists(raw)&&!std::filesystem::exists(z));
                    const auto write=[&](const std::string& path,const auto& bytes){std::ofstream f(path,std::ios::binary);CHECK(f);f.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));CHECK(f);};
                    write(rgb,readback.rgb_pixels);write(raw,xrgb_bytes);write(z,z_bytes);
                }
                std::cout<<"NATURAL genuine guest PUT accepted: 57 words; one owned model clear + logical reports 1/3 + backend label255=1 + host-only readback 1280x720 RGB from VRAM; X raw storage uncalibrated; no guest DONE, IRQ, present or physical timing\n";
            }
            else {const auto& reject=*proc.rsx_state_reject();CHECK(g.io==base+size&&m.read(g.context,4)==g.io+0x1000&&current==g.io+0x10e4&&
                put==0x10e4&&get==0x1000&&m.read(ctrl+8,4)==0xffffffffu&&
                m.read_rsx_io_word(0x10dc)==0x0004feacu&&m.read_rsx_io_word(0x10e0)==0&&
                !m.read(Memory::rsx_context_base+2*Memory::rsx_device_bytes+0xff0,4));
                if(xrgb_model){
                    std::cout<<"NATURAL opt-in XRGB model reject io=0x"<<std::hex<<reject.io<<" method=0x"<<reject.method<<" value=0x"<<reject.value<<std::dec<<" staged clear="<<reject.staged_clear_operations<<" staged rgb="<<reject.staged_color_pixels<<" staged depth="<<reject.staged_depth_pixels<<std::endl;
                    if(backend_model){CHECK(reject.io==0x10dc&&reject.header==0x0004feacu&&reject.method==0xfeac&&reject.value==0&&proc.rsx_xrgb_backend_label_model()&&!proc.rsx_xrgb_backend_label_model()->committed_release);}
                    else CHECK(reject.io==0x10cc&&reject.header==0x00041d6cu&&reject.method==0x1d6c&&reject.value==0xff0);
                    CHECK(reject.staged_clear_operations==1&&reject.staged_color_pixels==921600&&reject.staged_depth_pixels==921600);
                    CHECK(proc.rsx_xrgb_preserve_storage_model()&&!proc.rsx_xrgb_preserve_storage_model()->committed_clear&&!proc.rsx_xrgb_preserve_storage_model()->raw_x_uncalibrated&&!proc.rsx_xrgb_preserve_storage_model()->committed_rgb_pixels);
                    CHECK(proc.rsx_local_report_model()&&!proc.rsx_local_report_model()->committed_events&&!proc.rsx_local_report_model()->ticks[0]&&!proc.rsx_local_report_model()->ticks[1]);
                    CHECK(model_before.size()==3*921600+0x9400/4);
                    for(const auto& [address,word]:model_before)CHECK(m.read(address,4)==word);
                    std::cout<<"NATURAL model rollback checked "<<model_before.size()<<" unchanged live buffer/report words; no frame, no committed model clear or timing\n";
                }else{CHECK(reject.io==0x1000&&reject.header==0x00041800u&&reject.method==0x1800&&reject.value==0x01000000u&&!reject.staged_packets&&!reject.staged_writes&&
                   !reject.staged_clear_packets&&!reject.staged_color_pixels&&!reject.staged_depth_pixels);}
            }
            std::cout<<"NATURAL FIFO current=0x"<<std::hex<<current<<" PUT=0x"<<put<<" GET=0x"<<get<<" REF=0x"<<m.read(ctrl+8,4)<<std::dec<<"\n";
            // Read the actual CPU-built prefix and the explicit SDK enqueue words.
            // The guest itself writes PUT in sdk_flip; parser refusal preserves GET.
            for(U at=0x1000;at<(sdk_flip?0x10e4:0x10dc);at+=4){
                const auto word=m.read_rsx_io_word(at);CHECK(word&&*word==m.read(g.io+at,4));
                std::cout<<"NATURAL queued FIFO word io=0x"<<std::hex<<at<<" value=0x"<<*word<<std::dec<<"\n";
            }
            if(put>get&&put-get<=0x1000&&!((put|get)&3))for(U at=get;at<put;at+=4){const auto w=m.read_rsx_io_word(at);if(!w)break;std::cout<<"NATURAL FIFO word io=0x"<<std::hex<<at<<" value=0x"<<*w<<std::dec<<"\n";}
            if(const auto& reject=proc.rsx_state_reject();reject)std::cout<<"NATURAL RSX reject io=0x"<<std::hex<<reject->io<<" header=0x"<<reject->header<<" method=0x"<<reject->method<<" value=0x"<<reject->value<<std::dec<<" staged packets="<<reject->staged_packets<<"\n";
        }
    }
    CHECK(proc.mmapper_memory_object() && m.mmapper_mapped() && bool(proc.gcm_first_segment())==gcm_mmapper && proc.rsx_fifo_stats().publishes==(readback_model?1u:0u));
    std::cout<<(readback_model?"OBSERVER halt-after-accepted-PUT=":prior_lwax_checkpoint?"PRIOR checkpoint-before-LWAX=":advance?"NATURAL stop=":"PRIOR milestone=")<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<r.cpu.opcode<<" detail=0x"<<r.cpu.detail<<std::dec
        <<" retired="<<retired<<" imports="<<proc.import_calls()<<" initialized="<<proc.sparse_spinlock_initializations()
        <<" acquired="<<proc.sparse_spinlock_locks()<<" released="<<proc.sparse_spinlock_unlocks()<<" GCMcontext="<<bool(proc.gcm_first_segment())<<" accepted_publications="<<proc.rsx_fifo_stats().publishes<<"\n";
    if(post_observe&&!post_repeat_model){
        CHECK(proc.rsx_xrgb_headless_readback()->captured&&!proc.flip_waiting()->done);
        const auto& g=*proc.gcm_first_segment();
        constexpr U ctrl=Memory::rsx_context_base+0x40,bank=Memory::rsx_context_base+2*Memory::rsx_device_bytes;
        std::vector<std::uint32_t> first_live_raw;
        if(post_two_frame_model){
            const auto& d=proc.rsx_xrgb_headless_readback()->captured->selected.descriptor;
            const auto color_base=U(Memory::rsx_local_base)+d.offset;
            first_live_raw.reserve(static_cast<std::size_t>(d.width)*d.height);
            for(unsigned y=0;y<d.height;++y)for(unsigned x=0;x<d.width;++x)first_live_raw.push_back(static_cast<std::uint32_t>(m.read(color_base+U(y)*d.pitch+4*x,4)));
        }

        for(unsigned n=0;n<(post_timestamp_model?12000u:2048u);++n){
            const auto pc=p.pc;std::uint32_t w=0;const auto* imp=proc.imports().at_trap(pc);const bool fetched=m.fetch32(pc,w);CHECK(imp||fetched);
            std::cout<<"POST before pc=0x"<<std::hex<<pc<<" opcode=0x"<<w<<" r3=0x"<<p.gpr[3]<<" r4=0x"<<p.gpr[4]<<" r11=0x"<<p.gpr[11];
            if(imp)std::cout<<" import="<<imp->library<<":0x"<<imp->nid;
            std::cout<<std::dec<<" after="<<retired<<"\n";
            if(imp&&imp->gcm_wait_flip()){
                const auto current=m.read(g.context+8,4);
                std::cout<<"WAIT guard gcm ctx prefix="<<m.data_prefix(g.context,16,true)<<" current prefix="<<m.data_prefix(current,12,true)<<" covers="<<m.covers(current,12)
                    <<" io="<<std::hex<<g.io<<" begin="<<m.read(g.context,4)<<" end="<<m.read(g.context+4,4)<<" callback="<<m.read(g.context+12,4)<<" actual_cb="<<g.callback
                    <<" offsets="<<m.rsx_io_offset(current).value_or(UINT32_MAX)<<","<<m.rsx_io_offset(current+4).value_or(UINT32_MAX)<<","<<m.rsx_io_offset(current+8).value_or(UINT32_MAX)<<std::dec<<"\n";
            }
            r=proc.run(p,m,1);retired+=r.cpu.retired;
            if(imp&&imp->gcm_timestamp()&&r.cpu.reason==Stop::budget){
                CHECK(post_timestamp_model&&proc.rsx_xrgb_logical_timestamp_reads()->logical_timing_only);
                CHECK(p.gpr[3]==1u||p.gpr[3]==3u);
                std::cout<<"POST timestamp getter actual committed ordinal "<<p.gpr[3]<<" (not physical ns)\n";
            }
            if(imp&&imp->gcm_wait_flip()&&r.cpu.reason==Stop::budget){
                CHECK(proc.gcm_xrgb_wait_flip_ea()==g.io+0x10e4&&m.read(g.context+8,4)==g.io+0x10f0);
                CHECK(m.read_rsx_io_word(0x10e4)==0x00080064&&m.read_rsx_io_word(0x10e8)==0x10&&m.read_rsx_io_word(0x10ec)==0);
                CHECK(m.read(bank+0x10,4)==0x1337c0d3&&p.gpr[3]==g.context);
                std::cout<<"POST reference wait enqueue 3 words, no publication or completion\n";
            }
            if(!post_completion_model || !proc.rsx_xrgb_completion_model()->completed)CHECK(!proc.flip_waiting()->done&&!proc.flip_waiting()->completed_queries);
            if(post_two_frame_model&&proc.rsx_xrgb_sequential_frames()->second.pending){
                const auto& seq=*proc.rsx_xrgb_sequential_frames();
                CHECK(proc.rsx_fifo_stats().publishes==2&&r.cpu.reason==Stop::budget&&r.cpu.retired==1&&seq.first_history);
                CHECK(retired==24566&&proc.import_calls()==126&&pc==0x11790&&w==0x913f0000u&&p.pc==0x11794);
                CHECK(seq.first_history->reports.ticks[0]==1&&seq.first_history->reports.ticks[1]==3&&seq.first_history->reports.committed_events==3&&seq.first_history->label.value==1);
                CHECK(proc.rsx_local_report_model()->ticks[0]==4&&proc.rsx_local_report_model()->ticks[1]==6&&proc.rsx_local_report_model()->committed_events==6&&proc.rsx_local_report_model()->committed_depth_clears==2);

                const auto& f=*seq.second.pending;
                CHECK(f.selected.id==1&&f.selected.descriptor.offset==0x0f1f6f80u&&f.selected.descriptor.width==1280&&f.selected.descriptor.height==720);
                CHECK(f.begin_tick==4&&f.end_tick==6&&f.backend_index==255&&f.backend_value==2&&f.raw_x_uncalibrated&&f.logical_timing_only);
                CHECK(!proc.flip_waiting()->done&&proc.flip_waiting()->completed_queries==1&&!proc.rsx_xrgb_completion_model()->pending);
                CHECK(m.read(ctrl,4)==f.guest_put&&m.read(ctrl+4,4)==f.guest_get&&m.read(ctrl+8,4)==UINT32_MAX&&m.read(bank+0xff0,4)==2&&m.read(bank+0x10,8)==0&&m.read(bank+0x18,8)==0);
                CHECK(proc.latch_rsx_xrgb_readback(m)&&seq.second.captured&&!seq.second.pending&&seq.second.rgb_pixels.size()==2764800);
                const auto& d=seq.second.captured->selected.descriptor;
                const auto& first=proc.rsx_xrgb_headless_readback()->captured->selected.descriptor;
                const auto color_base=U(Memory::rsx_local_base)+d.offset,first_base=U(Memory::rsx_local_base)+first.offset;
                const auto zbase=U(Memory::rsx_local_base)+proc.rsx_xrgb_preserve_storage_model()->committed_clear->depth_offset;
                std::vector<std::uint8_t> second_raw,z;
                if(capture_path){second_raw.reserve(3686400);z.reserve(3686400);}
                for(unsigned y=0;y<d.height;++y)for(unsigned x=0;x<d.width;++x){
                    const auto i=y*d.width+x;const auto at=color_base+U(y)*d.pitch+4*x,first_at=first_base+U(y)*first.pitch+4*x;
                    CHECK(m.read(first_at,4)==first_live_raw[i]&&(m.read(at,4)&0xffffffu)==0x00fd0200u&&m.read(zbase+U(y)*d.pitch+4*x,4)==0xffffff00u);
                    for(unsigned c=0;c<3;++c)CHECK(seq.second.rgb_pixels[3*i+c]==m.read(at+1+c,1));
                    if(capture_path)for(unsigned c=0;c<4;++c){second_raw.push_back(static_cast<std::uint8_t>(m.read(at+c,1)));z.push_back(static_cast<std::uint8_t>(m.read(zbase+U(y)*d.pitch+4*x+c,1)));}
                }
                CHECK(model_before.size()==3*921600+0x9400/4);
                for(const auto& [address,word]:model_before){
                    U expected_word=word;
                    if(address>=first_base&&address<first_base+3686400)expected_word=(word&0xff000000u)|0x00fe0100u;
                    else if(address>=color_base&&address<color_base+3686400)expected_word=(word&0xff000000u)|0x00fd0200u;
                    else if(address>=zbase&&address<zbase+3686400)expected_word=0xffffff00u;
                    else if(address>=bank+0x10&&address<bank+0x20)expected_word=0;
                    else if(address==bank+0xff0)expected_word=2;
                    else if(address>=bank+0x1400&&address<bank+0x1420){const U rel=address-(bank+0x1400);expected_word=(rel==4)?4:(rel==20)?6:0;}
                    CHECK(m.read(address,4)==expected_word);
                }
                std::cout<<"SECOND full backing comparison checked "<<model_before.size()<<" original words; both raw X bytes preserved, report bank changes only declared fields\n";
                CHECK(!proc.latch_rsx_xrgb_readback(m)&&!proc.flip_waiting()->done);
                if(capture_path){
                    const auto write=[&](const std::string& path,const auto& bytes){CHECK(!std::filesystem::exists(path));std::ofstream fstream(path,std::ios::binary);CHECK(fstream);fstream.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));CHECK(fstream);};
                    const std::string prefix=std::string(capture_path)+".second";
                    write(prefix+".rgb",seq.second.rgb_pixels);write(prefix+".xrgb-be",second_raw);write(prefix+".z24s8",z);
                }
                for(U at=0x10e4;at<f.guest_put;at+=4){const auto packet_word=m.read_rsx_io_word(at);CHECK(packet_word&&*packet_word==m.read(g.io+at,4));std::cout<<"SECOND published word io=0x"<<std::hex<<at<<" value=0x"<<*packet_word<<std::dec<<"\n";}
                std::cout<<"SECOND accepted actual guest PUT; distinct registered buffer1, 1280x720 RGBfd0200, preserved first capture, report ordinals4/6, label255=2, WAITING; no guest completion or physical present\n";
                break;
            }
            CHECK(proc.rsx_fifo_stats().publishes==1);
            if(!post_two_frame_model || r.cpu.reason==Stop::budget)CHECK(m.read(ctrl,4)==0x10e4);
            CHECK(m.read(ctrl+4,4)==0x10e4&&m.read(ctrl+8,4)==UINT32_MAX&&m.read(bank+0xff0,4)==1);

            if(post_sleep_model&&r.cpu.reason==Stop::timer_wait){
                CHECK(retired==22140&&proc.import_calls()==117&&r.syscall==141&&r.cpu.pc==0x214a4&&p.gpr[3]==200);
                CHECK(proc.wake_us()==200&&proc.clock_us()==0&&proc.flip_waiting()->waiting_queries==1&&!proc.flip_waiting()->done);
                const auto before=p.gpr;const auto resume_pc=p.pc;
                if(post_completion_model){
                    const auto& f=*proc.rsx_xrgb_headless_readback()->captured;
                    constexpr U due=137; // arbitrary explicitly supplied diagnostic time, not measured vsync
                    CHECK(proc.schedule_rsx_xrgb_completion(p,m,f.selected.id,f.flip_io,due));
                    CHECK(!proc.advance_to(200)&&proc.advance_to(due-1)&&!proc.deliver_rsx_xrgb_completion(p,m));
                    CHECK(!proc.flip_waiting()->done&&m.read(bank+0x10,4)==0x1337c0d3&&proc.advance_to(due));
                    CHECK(proc.deliver_rsx_xrgb_completion(p,m)&&proc.flip_waiting()->done&&proc.clock_us()==due&&proc.wake_us()==200);
                    CHECK(!proc.deliver_rsx_xrgb_completion(p,m)&&proc.rsx_xrgb_completion_model()->completed->logical_timing_only&&proc.rsx_xrgb_completion_model()->completed->raw_x_uncalibrated);
                    for(unsigned i=0;i<4;++i)CHECK(!m.read(bank+0x10+4*i,4));
                    std::cout<<"POST explicit caller-chosen logical completion at virtual137us, slot1 reset, no physical vblank/IRQ/present\n";
                }
                CHECK(!proc.advance_to(201)&&proc.advance_to(199)&&!proc.advance_to(198));
                CHECK(proc.run(p,m,0).cpu.reason==Stop::timer_wait&&p.gpr==before&&p.pc==resume_pc);
                CHECK(proc.advance_to(200));r=proc.run(p,m,0);
                auto expected_regs=before;expected_regs[3]=0;
                CHECK(r.cpu.reason==Stop::budget&&!r.cpu.retired&&p.gpr==expected_regs&&p.pc==resume_pc&&!proc.wake_us());
                CHECK(proc.rsx_xrgb_poll_sleep()->requested==1&&proc.rsx_xrgb_poll_sleep()->completed==1&&proc.flip_waiting()->done==post_completion_model&&m.read(bank+0x10,4)==(post_completion_model?0u:0x1337c0d3u));
                std::cout<<"POST first virtual sleep actually waits, host advances to 200us, PPU wake only; no additional signal\n";
            }
            if(r.cpu.reason!=Stop::budget)break;
        }
        if(post_two_frame_model){
            CHECK(proc.rsx_xrgb_logical_timestamp_reads()->counts[0]==1&&proc.rsx_xrgb_logical_timestamp_reads()->counts[1]==1);
            CHECK(proc.clock_us()==200&&proc.flip_waiting()->completed_queries==1&&proc.flip_waiting()->resets==2&&!proc.flip_waiting()->done);
        }else if(post_timestamp_model){
            CHECK(proc.rsx_xrgb_logical_timestamp_reads()->counts[0]==1&&proc.rsx_xrgb_logical_timestamp_reads()->counts[1]==1);
            CHECK(proc.clock_us()==200&&proc.flip_waiting()->completed_queries==1&&proc.flip_waiting()->resets==2&&!proc.flip_waiting()->done);
            CHECK(retired==24502&&proc.import_calls()==124&&r.cpu.reason==Stop::model_limit&&r.cpu.pc==0x1ff0398&&r.cpu.opcode==0x44000002&&r.cpu.detail==0xdc09357e&&p.gpr[3]==g.context&&p.gpr[4]==1);
            CHECK(m.read(g.context+8,4)==g.io+0x11cc&&m.read(bank+0x10,4)==0&&m.read(bank+0xff0,4)==1);
            for(U at=0x10e4;at<0x11cc;at+=4){const auto w=m.read_rsx_io_word(at);CHECK(w&&*w==m.read(g.io+at,4));std::cout<<"SECOND queued word io=0x"<<std::hex<<at<<" value=0x"<<*w<<std::dec<<"\n";}

        }else if(post_completion_model){
            CHECK(proc.rsx_xrgb_completion_model()->completed&&!proc.rsx_xrgb_completion_model()->pending&&proc.rsx_xrgb_poll_sleep()->completed==1&&proc.clock_us()==200);
            CHECK(proc.flip_waiting()->completed_queries==1&&proc.flip_waiting()->resets==2&&!proc.flip_waiting()->done);
            CHECK(retired==22232&&proc.import_calls()==120&&r.cpu.reason==Stop::unhandled_import&&r.cpu.pc==0x1ff0218&&r.cpu.opcode==0x44000002&&r.cpu.detail==0x5a41c10f&&p.gpr[3]==0);
            CHECK(m.read(bank+0x10,4)==0&&m.read(bank+0xff0,4)==1&&m.read(g.context+8,4)==g.io+0x10f0);
        }else if(post_sleep_model){
            CHECK(retired==22254&&proc.import_calls()==119&&r.cpu.reason==Stop::model_limit&&r.cpu.pc==0x214a4&&p.gpr[11]==141&&p.gpr[3]==200);
            CHECK(proc.clock_us()==200&&proc.flip_waiting()->waiting_queries==2&&!proc.flip_waiting()->done&&proc.rsx_xrgb_poll_sleep()->completed==1);
        }else if(post_wait_model){
            CHECK(retired==22140&&proc.import_calls()==117&&r.cpu.reason==Stop::model_limit&&r.cpu.pc==0x214a4&&r.cpu.opcode==0x44000002&&p.gpr[11]==141&&p.gpr[3]==200);
            CHECK(proc.gcm_xrgb_wait_flip_ea()==g.io+0x10e4&&m.read(g.context+8,4)==g.io+0x10f0&&proc.flip_waiting()->waiting_queries==1&&!proc.clock_us());
            CHECK(m.read_rsx_io_word(0x10e4)==0x00080064&&m.read_rsx_io_word(0x10e8)==0x10&&m.read_rsx_io_word(0x10ec)==0);
        }else{
            CHECK(retired==21972&&proc.import_calls()==112&&r.cpu.reason==Stop::unhandled_import&&r.cpu.pc==0x1ff04c8&&r.cpu.opcode==0x44000002&&r.cpu.detail==0x983fb9aa&&p.gpr[3]==g.context);
            CHECK(!proc.gcm_xrgb_wait_flip_ea()&&m.read(g.context+8,4)==g.io+0x10e4&&!proc.flip_waiting()->waiting_queries&&!proc.clock_us());
        }
        std::cout<<(post_two_frame_model&&proc.rsx_fifo_stats().publishes==2?"POST observer halt-after-second-accepted-PUT=":"POST natural stop=")<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<r.cpu.opcode<<" detail=0x"<<r.cpu.detail
            <<" r3=0x"<<p.gpr[3]<<" r4=0x"<<p.gpr[4]<<" current=0x"<<m.read(g.context+8,4)<<" label1=0x"<<m.read(bank+0x10,4)
            <<" label255=0x"<<m.read(bank+0xff0,4)<<" PUT=0x"<<m.read(ctrl,4)<<" GET=0x"<<m.read(ctrl+4,4)<<" REF=0x"<<m.read(ctrl+8,4)
            <<std::dec<<" retired="<<retired<<" imports="<<proc.import_calls()<<" waiting_queries="<<proc.flip_waiting()->waiting_queries<<" clock_us="<<proc.clock_us()<<" done="<<proc.flip_waiting()->done<<"\n";
    }
    if(post_repeat_model){
        // No synthetic publication. Observe the unchanged original guest and
        // supply only explicitly chosen virtual event times during actual PPU waits.
        constexpr U ctrl=Memory::rsx_context_base+0x40,bank=Memory::rsx_context_base+2*Memory::rsx_device_bytes;
        const auto& g=*proc.gcm_first_segment();
        const auto& model=*proc.rsx_xrgb_repeatable_frames();
        CHECK(model.limit==4&&proc.rsx_fifo_stats().publishes==1&&proc.current_xrgb_readback()->captured);
        for(unsigned n=0;n<40000;++n){
            const auto prior_count=proc.rsx_fifo_stats().publishes,pc=p.pc;
            std::uint32_t opcode=0;const auto* imp=proc.imports().at_trap(pc);
            const bool fetched=m.fetch32(pc,opcode);CHECK(imp||fetched);
            const auto arg=p.gpr[3],arg2=p.gpr[4];
            r=proc.run(p,m,1);retired+=r.cpu.retired;
            if(imp&&imp->gcm_timestamp()&&r.cpu.reason==Stop::budget){
                CHECK(arg<2&&p.gpr[3]==(prior_count-1)*3+(arg?3u:1u));
                std::cout<<"EPOCH "<<prior_count<<" timestamp "<<arg<<" actual logical ordinal="<<p.gpr[3]<<"\n";
            }
            if(r.cpu.reason==Stop::timer_wait){
                const auto& f=*proc.current_xrgb_readback()->captured;
                const auto start=proc.clock_us(),due=start+97+prior_count*7,deadline=start+200;
                CHECK(r.syscall==141&&arg==200&&proc.wake_us()==deadline&&!proc.flip_waiting()->done);
                CHECK(proc.schedule_rsx_xrgb_completion(p,m,f.selected.id,f.flip_io,due));
                CHECK(!proc.advance_to(deadline)&&proc.advance_to(due-1)&&!proc.deliver_rsx_xrgb_completion(p,m));
                CHECK(proc.advance_to(due)&&proc.deliver_rsx_xrgb_completion(p,m)&&proc.flip_waiting()->done);
                CHECK(!proc.deliver_rsx_xrgb_completion(p,m)&&proc.wake_us()==deadline);
                CHECK(proc.advance_to(deadline-1)&&proc.run(p,m,0).cpu.reason==Stop::timer_wait);
                CHECK(proc.advance_to(deadline));r=proc.run(p,m,0);CHECK(r.cpu.reason==Stop::budget&&!r.cpu.retired&&p.gpr[3]==0);
                std::cout<<"EPOCH "<<prior_count<<" explicit host-chosen virtual event "<<due<<", PPU wake "<<deadline<<" (not physical timing)\n";
            }
            const auto count=proc.rsx_fifo_stats().publishes;
            if(count>prior_count){
                CHECK(count==prior_count+1&&count<=model.limit&&pc==0x11790&&opcode==0x913f0000u&&p.pc==0x11794&&r.cpu.reason==Stop::budget);
                const auto* active=proc.current_xrgb_readback();CHECK(active&&active->pending&&!active->captured&&!proc.flip_waiting()->done);
                const auto frame=*active->pending;
                CHECK(frame.selected.id==(count-1)%2&&frame.begin_tick==3*count-2&&frame.end_tick==3*count&&frame.backend_value==count);
                CHECK(frame.selected.descriptor.width==1280&&frame.selected.descriptor.height==720&&frame.raw_x_uncalibrated&&frame.logical_timing_only);
                CHECK(m.read(ctrl,4)==frame.guest_put&&m.read(ctrl+4,4)==frame.guest_get&&frame.guest_get==frame.guest_put&&m.read(ctrl+8,4)==UINT32_MAX);
                CHECK(proc.latch_rsx_xrgb_readback(m)&&active->captured&&!active->pending&&!proc.flip_waiting()->done);
                CHECK(model.completed_epochs[count-2]&&model.completed_epochs[count-2]->prior.reports.committed_events==3*(count-1));
                const auto& d=frame.selected.descriptor;
                const auto base2=U(Memory::rsx_local_base)+d.offset;
                const auto zbase=U(Memory::rsx_local_base)+proc.rsx_xrgb_preserve_storage_model()->committed_clear->depth_offset;
                const auto rgb_word=static_cast<std::uint32_t>((255-count)<<16)|(static_cast<std::uint32_t>(count)<<8);
                std::vector<std::uint8_t> raw,z;
                if(capture_path){raw.reserve(3686400);z.reserve(3686400);}
                CHECK(active->rgb_pixels.size()==2764800&&model_before.size()==3*921600+0x9400/4);
                for(unsigned y=0;y<d.height;++y)for(unsigned x=0;x<d.width;++x){
                    const auto i=y*d.width+x;const auto at=base2+U(y)*d.pitch+4*x,za=zbase+U(y)*d.pitch+4*x;
                    CHECK((m.read(at,4)&0xffffffu)==rgb_word&&m.read(za,4)==0xffffff00u);
                    const auto& old=model_before[921600*frame.selected.id+i];CHECK(old.first==at&&(m.read(at,4)&0xff000000u)==(old.second&0xff000000u));
                    for(unsigned c=0;c<3;++c)CHECK(active->rgb_pixels[3*i+c]==m.read(at+1+c,1));
                    if(capture_path)for(unsigned c=0;c<4;++c){raw.push_back(static_cast<std::uint8_t>(m.read(at+c,1)));z.push_back(static_cast<std::uint8_t>(m.read(za+c,1)));}
                }
                // Validate every archival RGB frame remains immutable even when
                // its underlying buffer is legitimately reused in a later epoch.
                for(unsigned k=1;k<=count;++k){
                    const auto& h=k==1?*proc.rsx_xrgb_headless_readback():model.additional[k-2];
                    CHECK(h.captured&&h.rgb_pixels.size()==2764800&&h.captured->raw_x_uncalibrated&&h.captured->logical_timing_only);
                    for(unsigned i=0;i<921600;++i){CHECK(h.rgb_pixels[3*i]==255-k&&h.rgb_pixels[3*i+1]==k&&h.rgb_pixels[3*i+2]==0);}
                }
                if(capture_path){
                    const auto write=[&](const std::string& path,const auto& bytes){CHECK(!std::filesystem::exists(path));std::ofstream f(path,std::ios::binary);CHECK(f);f.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));CHECK(f);};
                    const std::string prefix=std::string(capture_path)+".frame-"+std::to_string(count);
                    write(prefix+".rgb",active->rgb_pixels);write(prefix+".xrgb-be",raw);write(prefix+".z24s8",z);
                }
                std::cout<<"EPOCH "<<count<<" accepted genuine CPU PUT=0x"<<std::hex<<frame.guest_put<<" buffer="<<frame.selected.id<<" rgb=0x"<<rgb_word<<std::dec
                    <<" retired="<<retired<<" imports="<<proc.import_calls()<<" report="<<frame.begin_tick<<"/"<<frame.end_tick<<" label="<<frame.backend_value<<" WAITING\n";
                const auto& prev=*model.completed_epochs[count-2];
                const auto& previous=count==2?*proc.rsx_xrgb_headless_readback():model.additional[count-3];
                CHECK(prev.completion.buffer_id==previous.captured->selected.id&&prev.completion.guest_put==previous.captured->guest_put);
                for(U at=previous.captured->guest_put;at<frame.guest_put;at+=4){const auto w=m.read_rsx_io_word(at);CHECK(w);std::cout<<"EPOCH "<<count<<" FIFO io=0x"<<std::hex<<at<<" value=0x"<<*w<<std::dec<<"\n";}
            }
            if(r.cpu.reason!=Stop::budget){
                std::cout<<"EPOCH natural boundary "<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<r.cpu.opcode<<" detail=0x"<<r.cpu.detail
                    <<" r3=0x"<<arg<<" r4=0x"<<arg2<<" put=0x"<<m.read(ctrl,4)<<" get=0x"<<m.read(ctrl+4,4)<<" current=0x"<<m.read(g.context+8,4)<<std::dec
                    <<" retired="<<retired<<" imports="<<proc.import_calls()<<" accepted="<<proc.rsx_fifo_stats().publishes<<" clock="<<proc.clock_us()<<" done="<<proc.flip_waiting()->done<<"\n";
                break;
            }
        }
        CHECK(retired==32347&&proc.import_calls()==169&&r.cpu.reason==Stop::model_limit&&r.cpu.pc==0x1ff0398&&r.cpu.detail==0xdc09357e);
        CHECK(proc.rsx_fifo_stats().publishes==4&&proc.flip_waiting()->completed_queries==4&&proc.flip_waiting()->resets==5&&!proc.flip_waiting()->done&&proc.clock_us()==800);
        CHECK(m.read(ctrl,4)==0x13b4&&m.read(ctrl+4,4)==0x13b4&&m.read(ctrl+8,4)==UINT32_MAX&&m.read(g.context+8,4)==g.io+0x149c&&m.read(bank+0xff0,4)==4);
        const auto color0=U(Memory::rsx_local_base)+proc.rsx_xrgb_headless_readback()->captured->selected.descriptor.offset;
        const auto color1=U(Memory::rsx_local_base)+model.additional[0].captured->selected.descriptor.offset;
        const auto zbase=U(Memory::rsx_local_base)+proc.rsx_xrgb_preserve_storage_model()->committed_clear->depth_offset;
        for(const auto& [address,word]:model_before){
            U expected_word=word;
            if(address>=color0&&address<color0+3686400)expected_word=(word&0xff000000u)|0x00fc0300u;
            else if(address>=color1&&address<color1+3686400)expected_word=(word&0xff000000u)|0x00fb0400u;
            else if(address>=zbase&&address<zbase+3686400)expected_word=0xffffff00u;
            else if(address>=bank+0x10&&address<bank+0x20)expected_word=0;
            else if(address==bank+0xff0)expected_word=4;
            else if(address>=bank+0x1400&&address<bank+0x1420){const U rel=address-(bank+0x1400);expected_word=(rel==4)?10:(rel==20)?12:0;}
            CHECK(m.read(address,4)==expected_word);
        }
        std::cout<<"EPOCH full backing comparison "<<model_before.size()<<" original words, raw X preserved on both banks; exact declared final report/label fields\n";
        std::cout<<"EPOCH final accepted="<<proc.rsx_fifo_stats().publishes<<" completed queries="<<proc.flip_waiting()->completed_queries
            <<" resets="<<proc.flip_waiting()->resets<<" clock virtual us="<<proc.clock_us()<<" no physical timing/game\n";
    }
    std::cout<<"public mmapper mapping checks="<<checks<<" no game or physical render claim\n";
}
int main(int argc,char** argv){
    CHECK(argc==2 || ((argc==3||argc==4) && (std::string_view(argv[2])=="--second"||std::string_view(argv[2])=="--third"||std::string_view(argv[2])=="--recursive"||std::string_view(argv[2])=="--recursive-unlock"||std::string_view(argv[2])=="--fstat"||std::string_view(argv[2])=="--lseek"||std::string_view(argv[2])=="--final-unlock"||std::string_view(argv[2])=="--tls-second-lock"||std::string_view(argv[2])=="--stdout-fstat-error"||std::string_view(argv[2])=="--lwax"||std::string_view(argv[2])=="--tls-owned-operations"||std::string_view(argv[2])=="--mapped-tty"||std::string_view(argv[2])=="--mapped-ramfs"||std::string_view(argv[2])=="--pad-init"||std::string_view(argv[2])=="--extended-mmapper"||std::string_view(argv[2])=="--second-map"||std::string_view(argv[2])=="--gcm-mmapper"||std::string_view(argv[2])=="--gcm-label"||std::string_view(argv[2])=="--gcm-graphics"||std::string_view(argv[2])=="--pad-info"||std::string_view(argv[2])=="--sdk-flip"||std::string_view(argv[2])=="--sdk-flip-xrgb-model"||std::string_view(argv[2])=="--sdk-flip-backend-model"||std::string_view(argv[2])=="--sdk-flip-xrgb-readback"||std::string_view(argv[2])=="--sdk-flip-xrgb-post-put"||std::string_view(argv[2])=="--sdk-flip-xrgb-wait-enqueue"||std::string_view(argv[2])=="--sdk-flip-xrgb-poll-sleep"||std::string_view(argv[2])=="--sdk-flip-xrgb-completion"||std::string_view(argv[2])=="--sdk-flip-xrgb-logical-timestamp"||std::string_view(argv[2])=="--sdk-flip-xrgb-two-frame"||std::string_view(argv[2])=="--sdk-flip-xrgb-repeatable")));
    CHECK(argc!=4||std::string_view(argv[2])=="--sdk-flip-xrgb-readback"||std::string_view(argv[2])=="--sdk-flip-xrgb-two-frame"||std::string_view(argv[2])=="--sdk-flip-xrgb-repeatable");
    auto b=file(argv[1]);direct(b);const bool second=argc>=3,post_repeat_model=second&&std::string_view(argv[2])=="--sdk-flip-xrgb-repeatable",post_two_frame_model=second&&std::string_view(argv[2])=="--sdk-flip-xrgb-two-frame",post_timestamp_model=post_repeat_model||post_two_frame_model||(second&&std::string_view(argv[2])=="--sdk-flip-xrgb-logical-timestamp"),post_completion_model=post_timestamp_model||(second&&std::string_view(argv[2])=="--sdk-flip-xrgb-completion"),post_sleep_model=post_completion_model||(second&&std::string_view(argv[2])=="--sdk-flip-xrgb-poll-sleep"),post_wait_model=post_sleep_model||(second&&std::string_view(argv[2])=="--sdk-flip-xrgb-wait-enqueue"),post_observe=post_wait_model||(second&&std::string_view(argv[2])=="--sdk-flip-xrgb-post-put"),readback_model=post_observe||(second&&std::string_view(argv[2])=="--sdk-flip-xrgb-readback"),backend_model=readback_model||(second&&std::string_view(argv[2])=="--sdk-flip-backend-model"),xrgb_model=backend_model||(second&&std::string_view(argv[2])=="--sdk-flip-xrgb-model"),sdk_flip=xrgb_model||(second&&std::string_view(argv[2])=="--sdk-flip"),pad_info=sdk_flip||(second&&std::string_view(argv[2])=="--pad-info"),gcm_graphics=pad_info||(second&&std::string_view(argv[2])=="--gcm-graphics"),gcm_label=gcm_graphics||(second&&std::string_view(argv[2])=="--gcm-label"),gcm_mmapper=gcm_label||(second&&std::string_view(argv[2])=="--gcm-mmapper"),second_map=gcm_mmapper||(second&&std::string_view(argv[2])=="--second-map"),extra_object=second_map||(second&&std::string_view(argv[2])=="--extended-mmapper"),pad_init=extra_object||(second&&std::string_view(argv[2])=="--pad-init"),mapped_ramfs=pad_init||(second&&std::string_view(argv[2])=="--mapped-ramfs"),mapped_tty=mapped_ramfs||(second&&std::string_view(argv[2])=="--mapped-tty"),tls_recursive=mapped_tty||(second&&std::string_view(argv[2])=="--tls-owned-operations"),lwax=tls_recursive||(second&&std::string_view(argv[2])=="--lwax"),stdout_error=lwax||(second&&std::string_view(argv[2])=="--stdout-fstat-error"),tls_lock=stdout_error||(second&&std::string_view(argv[2])=="--tls-second-lock"),final_unlock=tls_lock||(second&&std::string_view(argv[2])=="--final-unlock"),seek=final_unlock||(second&&std::string_view(argv[2])=="--lseek"),stat=seek||(second&&std::string_view(argv[2])=="--fstat"),release=stat||(second&&std::string_view(argv[2])=="--recursive-unlock"),recursive=release||(second&&std::string_view(argv[2])=="--recursive"),third=recursive||(second&&std::string_view(argv[2])=="--third");
    if(second)second_direct(b);
    if(third)third_direct(b);
    if(recursive)recursive_direct(b,release,final_unlock);
    if(stat)fstat_direct();
    if(seek)lseek_direct();
    if(tls_lock)tls_second_lock_direct(b);
    if(stdout_error)stdout_fstat_error_direct(b);
    if(tls_recursive)tls_owned_operations_direct(b);
    if(mapped_tty)mapped_tty_direct(b);
    if(mapped_ramfs)mapped_ramfs_direct(b);
    if(pad_init)disconnected_pad_direct(b);
    if(extra_object)extended_mmapper_direct(b);
    if(second_map)second_mmapper_map_direct(b);
    if(gcm_mmapper)second_mmapper_gcm_direct(b);
    if(gcm_label)gcm_label_address_direct(b);
    if(gcm_graphics)gcm_graphics_handler_direct(b);
    if(pad_info)disconnected_pad_info_direct(b);
    if(sdk_flip)gcm_sdk_flip_direct(b);
    actual(b,second,third,recursive,release,stat,seek,final_unlock,tls_lock,stdout_error,lwax,tls_recursive,mapped_tty,mapped_ramfs,pad_init,extra_object,second_map,gcm_mmapper,gcm_label,gcm_graphics,pad_info,sdk_flip,xrgb_model,backend_model,readback_model,post_observe,post_wait_model,post_sleep_model,post_completion_model,post_timestamp_model,post_two_frame_model,post_repeat_model,argc==4?argv[3]:nullptr);
}
