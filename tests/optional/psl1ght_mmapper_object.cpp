#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <cstdlib>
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
    explicit Harness(std::span<const std::uint8_t> b,bool enable=true,bool tls=true,bool reserve=true)
      :e(load_elf(b,m,options)),proc(e.tls){
        CHECK(e && e.tls && proc.imports().bind(b,m,true).empty());
        CHECK(proc.enable_sparse_spinlock_initialize() && proc.enable_mmapper_address_reservation() &&
            proc.enable_sparse_spinlock_lock() && proc.enable_sparse_spinlock_unlock());
        if(enable)CHECK(proc.enable_mmapper_memory_object());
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
void direct(const std::vector<std::uint8_t>& b){
    {Harness h(b);CHECK(!h.proc.enable_mmapper_memory_object() && h.m.user_memory_size().available==4*size);
     U heap=h.m.allocate_pages(2*size,size);CHECK(heap==0x30000000 && h.m.user_memory_size().available==2*size);
     h.m.write(heap,4,0x99887766);CHECK(h.m.allocate_rsx_local(size) && h.m.map_rsx_context());
     CHECK(h.m.map_rsx_io(0,heap,size)==RsxIoResult::ready && h.m.read_rsx_io_word(0).value()==0x99887766);
     h.m.write(output-4,4,0xdeadbeef);h.m.write(output,4,0xaabbccddu);h.m.write(output+4,4,0xcafefeedu);
     auto regs=h.p.gpr;auto r=h.call();const auto& obj=h.proc.mmapper_memory_object();
     CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1 && h.p.pc==h.trap+4 && obj && obj->id==id &&
        obj->size==size && obj->alignment==size && obj->flags==0x400);
     regs[3]=0;CHECK(h.p.gpr==regs && h.m.read(output,4)==id && h.m.read(output-4,4)==0xdeadbeefu &&
         h.m.read(output+4,4)==0xcafefeedu);
     CHECK(h.m.mmapper_backing_size()==size && h.m.mmapper_backing_zeroed() && h.m.user_memory_size().total==4*size &&
        h.m.user_memory_size().available==size);
     CHECK(h.m.read(heap,4)==0x99887766 && h.m.read_rsx_io_word(0).value()==0x99887766);
     CHECK(h.m.map_rsx_io(size,base,size)==RsxIoResult::invalid && !h.m.rsx_io_offset(base));
     for(U a=base;a<base+0x10000000;a+=0x10000){
        for(const U edge:{a,a+0xffff}){
            std::uint32_t op=0;CHECK(!h.m.covers(edge,1) && !h.m.data_prefix(edge,1,false) &&
              !h.m.data_prefix(edge,1,true) && !h.m.fetch32(edge,op));
        }}
     CHECK(!h.m.covers(id,4));
     Memory dma(256*1024);CHECK(!dma.copy_from(0,h.m,base,4) && !h.m.copy_from(base,dma,0,4));
     CHECK(!h.m.allocate_pages(2*size,size));
     auto next=h.m.allocate_pages(size,size);CHECK(next==0x30200000 && h.m.user_memory_size().available==0 &&
        !h.m.allocate_pages(0x10000,0x10000));
     CHECK(h.m.free_pages(next) && h.m.user_memory_size().available==size);
     CHECK(h.m.unmap_rsx_io(0,size)==RsxIoResult::ready && h.m.free_pages(heap) && h.m.user_memory_size().available==3*size);
     CHECK(h.m.mmapper_backing_size()==size);
     h.reset();h.p.gpr[5]=output+4;auto before=h.p.gpr;r=h.call();
     CHECK(r.cpu.reason==Stop::model_limit && r.cpu.detail==allocation_nid && h.p.gpr==before &&
        h.m.read(output+4,4)==0xcafefeedu && h.proc.mmapper_memory_object()->id==id);}
    {Harness h(b,false);h.m.write(output,4,0xabcdef01u);auto r=h.call();
     CHECK(r.cpu.reason==Stop::unhandled_import && r.cpu.detail==allocation_nid &&
        h.m.read(output,4)==0xabcdef01u && !h.proc.mmapper_memory_object() && !h.m.mmapper_backing_size());}
    {Harness h(b,true,false);auto r=h.call();CHECK(r.cpu.reason==Stop::model_limit &&
        !h.proc.mmapper_memory_object() && !h.m.mmapper_backing_size());}
    {Harness h(b,true,true,false);auto r=h.call();CHECK(r.cpu.reason==Stop::model_limit &&
        !h.proc.mmapper_memory_object() && !h.m.mmapper_backing_size());}
    {Harness h(b);CHECK(h.m.allocate_pages(4*size,size)==0x30000000 && h.m.user_memory_size().available==0);
     h.m.write(output,4,0xabcdef01u);auto r=h.call();CHECK(r.cpu.reason==Stop::model_limit &&
        !h.proc.mmapper_memory_object() && !h.m.mmapper_backing_size() && h.m.read(output,4)==0xabcdef01u);}
    for(const auto& [reg,value]:std::array<std::pair<unsigned,U>,16>{{{3,0},{3,size-1},{3,2*size},{3,0x100000000ull},
        {4,0},{4,0x200},{4,0x40f},{4,0x100000400ull},{5,0},{5,output+1},{5,Memory::stack_end},
        {5,Memory::stack_end+4ull},{5,ro},{5,rw},{5,base},{5,0x100000000ull}}}){
        Harness h(b);h.p.gpr[reg]=value;auto before=h.p.gpr;h.m.write(output,4,0xabcdef01u);auto r=h.call();
        CHECK(r.cpu.reason==Stop::model_limit && r.cpu.detail==allocation_nid && h.p.gpr==before &&
           !h.proc.mmapper_memory_object() && !h.m.mmapper_backing_size() && h.m.user_memory_size().available==4*size &&
           h.m.read(output,4)==0xabcdef01u);
    }
    {Harness h(b);Ppu foreign=h.p;CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit &&
        !h.proc.mmapper_memory_object());Memory other(1u<<25);
     CHECK(h.proc.run(h.p,other,1).cpu.reason==Stop::model_limit && !h.proc.mmapper_memory_object());}
    {Harness h(b);CHECK(h.call().cpu.reason==Stop::budget && h.proc.mmapper_memory_object());
      h.p.pc=0x1000;h.p.gpr[11]=3;h.p.gpr[3]=0;
      CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::guest_exit && !h.proc.mmapper_memory_object() &&
        !h.proc.mmapper_address_reservation() && !h.m.mmapper_backing_size() && h.m.user_memory_size().available==4*size);}
    // No implicit mapping or free sibling after successful allocation.
    {Harness h(b);CHECK(h.call().cpu.reason==Stop::budget);
      h.p.pc=0x1000;h.p.gpr[11]=337;h.p.gpr[3]=base;h.p.gpr[4]=id;h.p.gpr[5]=0x40000;h.p.gpr[6]=output;
      const auto r=h.proc.run(h.p,h.m,1);CHECK(r.cpu.reason==Stop::unhandled_syscall && r.syscall==337 &&
        h.proc.mmapper_memory_object() && !h.m.covers(base,1) && h.m.mmapper_backing_size()==size);}
    PrxImport wrong{"cellGcmSys",allocation_nid,0},container{"sysPrxForUser",0x70258515u,0};
    CHECK(!wrong.mmapper_allocate_memory() && !container.mmapper_allocate_memory() && container.kind()==PrxKind::unsupported);
    std::cout<<"bounded mmapper physical object direct checks="<<checks<<"\n";
}
void actual(const std::vector<std::uint8_t>& b){
    Memory m(1u<<25);auto e=load_elf(b,m,options);CHECK(e && e.tls);
    CHECK(m.enable_large_user_arena());Lv2Process proc(e.tls);
    CHECK(proc.enable_rsx_clear_state());CHECK(proc.enable_sparse_spinlock_initialize());
    CHECK(proc.enable_mmapper_address_reservation());CHECK(proc.enable_sparse_spinlock_lock());
    CHECK(proc.enable_sparse_spinlock_unlock());CHECK(proc.enable_mmapper_memory_object());
    CHECK(proc.imports().bind(b,m,true).empty());
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=read(b,24,8);
    p.gpr[7]=CellTls::thread;p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;p.gpr[12]=0x100000;
    CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    const std::array<std::string_view,1> args{"rsxtimestamp.elf"};CHECK(install_entry_arguments(p,m,args,{}));
    CHECK(proc.prepare_sparse_main_tls(p,m,e) && proc.tls_ready() && m.sparse_initial_tls_active() && p.gpr[13]==CellTls::tp);
    U retired=0;Lv2Result r{};
    while(retired<100000){
        const auto* imp=proc.imports().at_trap(p.pc);std::uint32_t w=0;
        const bool syscall=!imp&&m.fetch32(p.pc,w)&&w==0x44000002;
        if(imp||syscall){
            std::cout<<"NATURAL "<<(imp?"import ":"syscall ");
            if(imp)std::cout<<imp->library<<":0x"<<std::hex<<imp->nid;else std::cout<<std::hex<<p.gpr[11];
            std::cout<<" pc=0x"<<p.pc<<" r3=0x"<<p.gpr[3]<<" r4=0x"<<p.gpr[4]<<" r5=0x"<<p.gpr[5]<<" r6=0x"<<p.gpr[6]<<std::dec<<" after="<<retired<<"\n";
        }
        const auto count=proc.sparse_spinlock_initializations();
        const auto lock_count=proc.sparse_spinlock_locks();
        const auto unlock_count=proc.sparse_spinlock_unlocks();
        const bool has_object=bool(proc.mmapper_memory_object());
        const auto out=p.gpr[5];
        const auto arg=p.gpr[3];
        r=proc.run(p,m,1);retired+=r.cpu.retired;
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
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(proc.mmapper_memory_object() && !proc.gcm_first_segment() && !proc.rsx_fifo_stats().publishes);
    CHECK(retired==1535 && proc.import_calls()==11 && r.cpu.reason==Stop::unhandled_syscall &&
        r.cpu.pc==0x20e2c && r.cpu.opcode==0x44000002 && r.syscall==337);
    CHECK(p.gpr[3]==base && p.gpr[4]==id && p.gpr[5]==0x40000 && p.gpr[6]==0xd0100a40 &&
          m.valid_output(p.gpr[6],4) && m.read(0xd0100a44,4)==id);
    CHECK(m.mmapper_backing_zeroed() && m.user_memory_size().available==31u*1024*1024 &&
          !m.covers(base,1) && !m.covers(base+size-1,1) && !m.covers(id,4));
    CHECK(proc.sparse_spinlock_owned(actual_lock) && m.read(actual_lock,4)==0xabadcafe);
    std::cout<<"NATURAL map precursor syscall="<<r.syscall<<" r3=0x"<<std::hex<<p.gpr[3]
        <<" r4=0x"<<p.gpr[4]<<" r5=0x"<<p.gpr[5]<<" r6=0x"<<p.gpr[6]<<std::dec<<"\n";
    std::cout<<"NATURAL stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<r.cpu.opcode<<" detail=0x"<<r.cpu.detail<<std::dec
        <<" retired="<<retired<<" imports="<<proc.import_calls()<<" initialized="<<proc.sparse_spinlock_initializations()
        <<" acquired="<<proc.sparse_spinlock_locks()<<" released="<<proc.sparse_spinlock_unlocks()<<" GCMcontext="<<bool(proc.gcm_first_segment())<<" accepted_publications="<<proc.rsx_fifo_stats().publishes<<"\n";
    std::cout<<"public mmapper physical object checks="<<checks<<" no game or physical render claim\n";
}
int main(int argc,char** argv){
    CHECK(argc==2);auto b=file(argv[1]);direct(b);actual(b);
}
