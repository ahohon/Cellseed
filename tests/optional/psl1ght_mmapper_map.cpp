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
    explicit Harness(std::span<const std::uint8_t> b,bool enable=true,bool tls=true,bool reserve=true,bool map=true)
      :e(load_elf(b,m,options)),proc(e.tls){
        CHECK(e && e.tls && proc.imports().bind(b,m,true).empty());
        CHECK(proc.enable_sparse_spinlock_initialize() && proc.enable_mmapper_address_reservation() &&
            proc.enable_sparse_spinlock_lock() && proc.enable_sparse_spinlock_unlock());
        if(enable){CHECK(proc.enable_mmapper_memory_object());if(map)CHECK(proc.enable_mmapper_search_map());}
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
void direct(const std::vector<std::uint8_t>& b){
    {Harness h(b);CHECK(!h.proc.enable_mmapper_search_map());
     U heap=h.m.allocate_pages(size,size);CHECK(heap==0x30000000);
     h.m.write(heap,4,0x76543210);CHECK(h.call().cpu.reason==Stop::budget && h.m.mmapper_backing_zeroed());
     const auto available=h.m.user_memory_size().available;CHECK(available==2*size);
     h.m.write(output-4,4,0xdeadbeef);h.m.write(output+4,4,0xcafefeed);map_args(h);
     auto regs=h.p.gpr;auto r=h.call();regs[3]=0;
     CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1 && h.p.gpr==regs && h.m.read(output,4)==base &&
        h.m.read(output-4,4)==0xdeadbeef && h.m.read(output+4,4)==0xcafefeed);
     CHECK(h.m.mmapper_mapped() && h.m.mmapper_backing_zeroed() && h.m.user_memory_size().available==available);
     for(U a=base;a<base+size;a+=8)CHECK(h.m.read(a,8)==0);
     for(U a=base;a<base+size;a+=8){h.m.write(a,8,a^0xdeadbeef01234567ull);CHECK(h.m.read(a,8)==(a^0xdeadbeef01234567ull));}
     CHECK(!h.m.mmapper_backing_zeroed());
     for(U a=base+size;a<base+0x10000000;a+=0x10000)for(U edge:{a,a+0xffff}){
        std::uint32_t op=0;CHECK(!h.m.covers(edge,1) && !h.m.fetch32(edge,op) && !h.m.data_prefix(edge,1,false));}
     for(U a=base;a<base+size;a+=0x1000){std::uint32_t op=0;
        CHECK(!h.m.fetch32(a,op)&&!h.m.valid_output(a,4)&&!h.m.data_prefix(a,4,false)&&!h.m.data_prefix(a,4,true));}
     CHECK(!h.m.covers(base-1,2) && !h.m.covers(base+size-1,2) && !h.m.covers(id,4));
     CHECK(h.m.allocate_rsx_local(size)&&h.m.map_rsx_context());
     CHECK(h.m.map_rsx_io(0,base,size)==RsxIoResult::invalid && !h.m.rsx_io_offset(base));
     Memory dma(256*1024);CHECK(!dma.copy_from(0,h.m,base,4) && !h.m.copy_from(base,dma,0,4));
     CHECK(h.m.read(heap,4)==0x76543210 && h.m.user_memory_size().available==available);
     h.p.pc=0x1000;h.p.gpr[11]=3;h.p.gpr[3]=0;
     CHECK(h.call().cpu.reason==Stop::guest_exit && !h.m.mmapper_mapped() && !h.m.mmapper_backing_size() &&
       !h.m.covers(base,1) && !h.proc.mmapper_memory_object() && !h.proc.mmapper_address_reservation());
    }
    for(const auto& [reg,value]:std::array<std::pair<unsigned,U>,18>{{{3,0},{3,base+size},{3,base+1},{3,0x100000000ull},
        {4,0},{4,id+1},{4,id|0x100000000ull},{5,0},{5,0x80000},{5,0xc0000},{5,0x100040000ull},
        {6,0},{6,output+1},{6,Memory::stack_end},{6,ro},{6,rw},{6,base},{6,0x100000000ull}}}){
        Harness h(b);CHECK(h.call().cpu.reason==Stop::budget);map_args(h);h.p.gpr[reg]=value;
        const auto regs=h.p.gpr;const auto avail=h.m.user_memory_size().available;h.m.write(output,4,0xcafefeed);
        const auto r=h.call();CHECK(r.cpu.reason==Stop::model_limit && r.syscall==337 && h.p.gpr==regs &&
          !h.m.mmapper_mapped() && h.m.mmapper_backing_zeroed() && h.m.user_memory_size().available==avail &&
          h.m.read(output,4)==0xcafefeed);
    }
    {Harness h(b);map_args(h);CHECK(h.call().cpu.reason==Stop::model_limit&&!h.m.mmapper_mapped());}
    {Harness h(b,true,true,true,false);CHECK(h.call().cpu.reason==Stop::budget);map_args(h);
     CHECK(h.call().cpu.reason==Stop::unhandled_syscall&&!h.m.mmapper_mapped());}
    {Harness h(b);CHECK(h.call().cpu.reason==Stop::budget);map_args(h);CHECK(h.call().cpu.reason==Stop::budget);
     h.m.write(base,8,0x1234567887654321ull);map_args(h);h.m.write(output,4,0xaabbccdd);
     CHECK(h.call().cpu.reason==Stop::model_limit && h.m.read(base,8)==0x1234567887654321ull &&
         h.m.read(output,4)==0xaabbccdd && h.m.mmapper_mapped());}
    {Harness h(b);CHECK(h.call().cpu.reason==Stop::budget);map_args(h);Ppu foreign=h.p;
     CHECK(h.proc.run(foreign,h.m,1).cpu.reason==Stop::model_limit && !h.m.mmapper_mapped());}
    {Harness h(b);CHECK(h.call().cpu.reason==Stop::budget);map_args(h);Memory foreign(1u<<25);
     CHECK(h.proc.run(h.p,foreign,1).cpu.reason==Stop::model_limit && !h.m.mmapper_mapped());}
    std::cout<<"bounded mmapper mapping direct checks="<<checks<<"\n";
}
void actual(const std::vector<std::uint8_t>& b){
    Memory m(1u<<25);auto e=load_elf(b,m,options);CHECK(e && e.tls);
    CHECK(m.enable_large_user_arena());Lv2Process proc(e.tls);
    CHECK(proc.enable_rsx_clear_state());CHECK(proc.enable_sparse_spinlock_initialize());
    CHECK(proc.enable_mmapper_address_reservation());CHECK(proc.enable_sparse_spinlock_lock());
    CHECK(proc.enable_sparse_spinlock_unlock());CHECK(proc.enable_mmapper_memory_object());CHECK(proc.enable_mmapper_search_map());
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
            if(imp)std::cout<<imp->library<<":0x"<<std::hex<<imp->nid;else std::cout<<std::dec<<p.gpr[11];
            std::cout<<" pc=0x"<<p.pc<<" r3=0x"<<p.gpr[3]<<" r4=0x"<<p.gpr[4]<<" r5=0x"<<p.gpr[5]<<" r6=0x"<<p.gpr[6]<<std::dec<<" after="<<retired<<"\n";
        }
        const auto count=proc.sparse_spinlock_initializations();
        const auto lock_count=proc.sparse_spinlock_locks();
        const auto unlock_count=proc.sparse_spinlock_unlocks();
        const bool has_object=bool(proc.mmapper_memory_object());
        const bool has_map=m.mmapper_mapped();
        const auto map_out=p.gpr[6],number=p.gpr[11];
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
        if(!has_map && m.mmapper_mapped()){
            CHECK(syscall && number==337 && map_out==0xd0100a40 && p.gpr[3]==0 &&
                m.read(map_out,4)==base && m.mmapper_backing_zeroed() &&
                m.user_memory_size().available==31*size && m.covers(base,size) &&
                !m.covers(base+size,1) && !m.valid_output(base,4));
        }
        if(r.cpu.reason!=Stop::budget)break;
    }

    CHECK(retired==3936 && proc.import_calls()==32 && r.cpu.reason==Stop::memory &&
        r.cpu.pc==0x1ff0e88 && r.cpu.detail==0x2f85c0ef && p.gpr[3]==0x200000e0 &&
        m.covers(p.gpr[3],24) && !m.data_prefix(p.gpr[3],24,true));
    CHECK(!m.mmapper_backing_zeroed() && m.user_memory_size().available==31*size);
    CHECK(proc.mmapper_memory_object() && m.mmapper_mapped() && !proc.gcm_first_segment() && !proc.rsx_fifo_stats().publishes);
    std::cout<<"NATURAL stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<r.cpu.opcode<<" detail=0x"<<r.cpu.detail<<std::dec
        <<" retired="<<retired<<" imports="<<proc.import_calls()<<" initialized="<<proc.sparse_spinlock_initializations()
        <<" acquired="<<proc.sparse_spinlock_locks()<<" released="<<proc.sparse_spinlock_unlocks()<<" GCMcontext="<<bool(proc.gcm_first_segment())<<" accepted_publications="<<proc.rsx_fifo_stats().publishes<<"\n";
    std::cout<<"public mmapper mapping checks="<<checks<<" no game or physical render claim\n";
}
int main(int argc,char** argv){
    CHECK(argc==2);auto b=file(argv[1]);direct(b);actual(b);
}
