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
    explicit Harness(std::span<const std::uint8_t> b,bool enable=true,bool tls=true,bool reserve=true,bool map=true,bool mutex=true,bool lock=true)
      :e(load_elf(b,m,options)),proc(e.tls){
        CHECK(e && e.tls && proc.imports().bind(b,m,true).empty());
        CHECK(proc.enable_sparse_spinlock_initialize() && proc.enable_mmapper_address_reservation() &&
            proc.enable_sparse_spinlock_lock() && proc.enable_sparse_spinlock_unlock());
        if(enable){CHECK(proc.enable_mmapper_memory_object());if(map){CHECK(proc.enable_mmapper_search_map());if(mutex){CHECK(proc.enable_mapped_lwmutex_create());if(lock)CHECK(proc.enable_mapped_lwmutex_lock());}}}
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

constexpr uint32_t lock_nid=0x1573dc3f;
void lock_args(Harness& h){
    CHECK(h.call().cpu.reason==Stop::budget);
    h.p.pc=find_trap(h.proc,lock_nid);h.p.gpr[3]=target;h.p.gpr[4]=0;
}
void direct(const std::vector<std::uint8_t>& b){
    {Harness h(b);prepare(h);h.m.write(target-4,4,0xaabbccdd);h.m.write(target+20,4,0xcafefeed);h.m.write(target+24,4,0xdeadbeef);
     lock_args(h);CHECK(!h.proc.enable_mapped_lwmutex_lock());const auto regs=h.p.gpr;auto want=regs;want[3]=0;
     const auto old=h.m.read(target+8,8),idpad=h.m.read(target+16,8);
     CHECK(h.call().cpu.reason==Stop::budget&&h.p.gpr==want&&h.m.read(target,8)==0x100000000ull&&
         h.m.read(target+8,8)==old&&h.m.read(target+16,8)==idpad&&h.m.read(target-4,4)==0xaabbccdd&&h.m.read(target+24,4)==0xdeadbeef);
     CHECK(!h.m.data_prefix(target,24,false)&&!h.m.data_prefix(target,24,true)&&!h.m.valid_output(target,4));
     Memory dma(256*1024);std::uint32_t op=0;CHECK(!h.m.fetch32(target,op)&&!dma.copy_from(0,h.m,target,24)&&!h.m.copy_from(target,dma,0,24));
     CHECK(h.m.allocate_rsx_local(size)&&h.m.map_rsx_context()&&h.m.map_rsx_io(0,base,size)==RsxIoResult::invalid);
     h.p.pc=find_trap(h.proc,lock_nid);h.p.gpr[3]=target;h.p.gpr[4]=0;auto before=h.p.gpr;
     CHECK(h.call().cpu.reason==Stop::model_limit&&h.p.gpr==before&&h.m.read(target,8)==0x100000000ull&&h.m.read(target+8,8)==old);
    }
    {Harness h(b,true,true,true,true,true,false);prepare(h);lock_args(h);CHECK(h.call().cpu.reason==Stop::memory&&h.m.read(target,8)==0xffffffff00000000ull);}
    {Harness h(b);prepare(h);h.p.pc=find_trap(h.proc,lock_nid);h.p.gpr[3]=target;h.p.gpr[4]=0;
     CHECK(h.call().cpu.reason==Stop::model_limit&&h.proc.lwmutex_queues().empty()&&h.m.read(target,8)==0);}
    for(U ptr:std::array<U,6>{base,base+size-8,base+size,target+1,target+8,0}){
      Harness h(b);prepare(h);lock_args(h);h.p.gpr[3]=ptr;auto regs=h.p.gpr;
      CHECK(h.call().cpu.reason==Stop::memory&&h.p.gpr==regs&&h.m.read(target,8)==0xffffffff00000000ull);}
    for(U timeout:{1ull,1000ull,0xffffffffffffffffull}){
      Harness h(b);prepare(h);lock_args(h);h.p.gpr[4]=timeout;auto regs=h.p.gpr;
      CHECK(h.call().cpu.reason==Stop::model_limit&&h.p.gpr==regs&&h.m.read(target,8)==0xffffffff00000000ull);}
    for(auto [offset,value]:std::array<std::pair<unsigned,U>,8>{{{0,1},{0,2},{0,0xfffffffe},{0,0xfffffffd},{4,1},{8,0x22},{12,1},{16,0x95000002}}}){
      Harness h(b);prepare(h);lock_args(h);h.m.write(target+offset,4,value);auto regs=h.p.gpr;
      auto a=h.m.read(target,8),d=h.m.read(target+8,8),e=h.m.read(target+16,8);
      CHECK(h.call().cpu.reason==Stop::model_limit&&h.p.gpr==regs&&h.m.read(target,8)==a&&h.m.read(target+8,8)==d&&h.m.read(target+16,8)==e&&h.proc.lwmutex_queues().size()==1);}
    {Harness h(b);prepare(h);lock_args(h);Ppu foreign=h.p;CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit&&h.m.read(target,8)==0xffffffff00000000ull);}
    {Harness h(b);prepare(h);lock_args(h);Memory foreign(1u<<25);CHECK(h.proc.run(h.p,foreign,1).cpu.reason==Stop::model_limit&&h.m.read(target,8)==0xffffffff00000000ull);}
    std::cout<<"bounded mapped lwmutex lock direct checks="<<checks<<"\n";
}
void actual(const std::vector<std::uint8_t>& b){
    constexpr bool advance_chmod=true;
    constexpr bool advance=true;
    Memory m(1u<<25);auto e=load_elf(b,m,options);CHECK(e && e.tls);
    CHECK(m.enable_large_user_arena());Lv2Process proc(e.tls);
    CHECK(proc.enable_rsx_clear_state());CHECK(proc.enable_sparse_spinlock_initialize());
    CHECK(proc.enable_mmapper_address_reservation());CHECK(proc.enable_sparse_spinlock_lock());
    CHECK(proc.enable_sparse_spinlock_unlock());CHECK(proc.enable_mmapper_memory_object());CHECK(proc.enable_mmapper_search_map());CHECK(proc.enable_mapped_lwmutex_create());CHECK(proc.enable_mapped_lwmutex_lock());CHECK(proc.enable_rsxtimestamp_ram_output());CHECK(proc.enable_rsxtimestamp_virtual_chmod());
    CHECK(proc.imports().bind(b,m,true).empty());
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=read(b,24,8);
    p.gpr[7]=CellTls::thread;p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;p.gpr[12]=0x100000;
    CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    const std::array<std::string_view,1> args{"rsxtimestamp.elf"};CHECK(install_entry_arguments(p,m,args,{}));
    CHECK(proc.prepare_sparse_main_tls(p,m,e) && proc.tls_ready() && m.sparse_initial_tls_active() && p.gpr[13]==CellTls::tp);
    U retired=0;Lv2Result r{};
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
        U lock_attributes=0,lock_id_pad=0;
        if(mapped_actual_lock){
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
        if(mapped_actual_lock)CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1 && p.gpr[3]==0 &&
            m.read(target,8)==0x100000000ull && m.read(target+8,8)==lock_attributes &&
            m.read(target+16,8)==lock_id_pad && proc.lwmutex_queues().size()==queue_count);
        if(r.cpu.reason!=Stop::budget)break;
    }

    CHECK(retired==4544 && proc.import_calls()==36 && r.cpu.reason==Stop::memory &&
        r.cpu.pc==0x1ff0e88 && r.cpu.detail==0x2f85c0ef && p.gpr[3]==0x1fd15d8 && p.gpr[4]==0x10000300);
    CHECK(m.read(target,8)==0x100000000ull && !m.data_prefix(target,24,false) && !m.data_prefix(target,24,true));
    CHECK(proc.ram_output()&&proc.ram_output()->exists()&&proc.ram_output()->chmods()==1&&proc.ram_output()->live()&&proc.ram_output()->bytes().empty());
    std::cout<<"NATURAL ramfs opens="<<proc.ram_output()->opens()<<" chmods="<<proc.ram_output()->chmods()
        <<" mode="<<std::oct<<proc.ram_output()->mode()<<std::dec<<" bytes="<<proc.ram_output()->bytes().size()<<"\n";
    const auto queues=proc.lwmutex_queues();
    CHECK(std::count_if(queues.begin(),queues.end(),[](const auto& q){return q.control==target;})==1);
    CHECK(!m.data_prefix(target,24,false)&&!m.data_prefix(target,24,true));
    CHECK(!m.mmapper_backing_zeroed() && m.user_memory_size().available==31*size);
    CHECK(proc.mmapper_memory_object() && m.mmapper_mapped() && !proc.gcm_first_segment() && !proc.rsx_fifo_stats().publishes);
    std::cout<<(advance?"NATURAL stop=":"PRIOR milestone=")<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<r.cpu.opcode<<" detail=0x"<<r.cpu.detail<<std::dec
        <<" retired="<<retired<<" imports="<<proc.import_calls()<<" initialized="<<proc.sparse_spinlock_initializations()
        <<" acquired="<<proc.sparse_spinlock_locks()<<" released="<<proc.sparse_spinlock_unlocks()<<" GCMcontext="<<bool(proc.gcm_first_segment())<<" accepted_publications="<<proc.rsx_fifo_stats().publishes<<"\n";
    std::cout<<"public mmapper mapping checks="<<checks<<" no game or physical render claim\n";
}
int main(int argc,char** argv){
    CHECK(argc==2);auto b=file(argv[1]);direct(b);actual(b);
}
