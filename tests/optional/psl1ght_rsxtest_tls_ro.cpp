#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <array>
#include <fstream>
#include <iostream>
#include <iterator>
#include <cstdlib>
using namespace cellseed;
unsigned checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
constexpr auto target=Memory::initial_tls_data+0x5d8;
constexpr std::uint64_t attr=0x10012e40,attr_file=0x82e40;
struct Harness{
    Memory m{1u<<25};ElfResult e;Lv2Process proc;Ppu p;
    Harness(const std::vector<std::uint8_t>& b,bool enable,bool actual)
      :e(load_elf(b,m,{false,true,false,true,true})),proc(e.tls){
        CHECK(e&&e.tls&&e.process_parameters);
        CHECK(m.enable_large_user_arena());if(actual)CHECK(m.enable_large_mmapper_quota());
        CHECK(proc.enable_rsx_clear_state() && proc.enable_sparse_spinlock_initialize() &&
          proc.enable_mmapper_address_reservation() && proc.enable_sparse_spinlock_lock() &&
          proc.enable_sparse_spinlock_unlock() && proc.enable_mmapper_memory_object() &&
          proc.enable_mmapper_search_map() && proc.enable_mapped_lwmutex_create() &&
          proc.enable_mapped_lwmutex_lock() && proc.enable_initial_tls_lwmutex_create());
        if(enable)CHECK(proc.enable_tls_ro_lwmutex_attributes() && !proc.enable_tls_ro_lwmutex_attributes());
        if(actual){
          CHECK(proc.enable_rsxtimestamp_ram_output() && proc.enable_rsxtimestamp_virtual_chmod() &&
          proc.enable_initial_tls_second_lwmutex_create() && proc.enable_initial_tls_third_lwmutex_create() &&
          proc.enable_mapped_lwmutex_recursive_lock() && proc.enable_mapped_lwmutex_recursive_unlock() &&
          proc.enable_rsxtimestamp_virtual_fstat() && proc.enable_rsxtimestamp_virtual_lseek() &&
          proc.enable_mapped_lwmutex_final_unlock() && proc.enable_initial_tls_second_lwmutex_lock() &&
          proc.enable_rsxtimestamp_stdout_fstat_error() && proc.enable_initial_tls_owned_lwmutex_operations() &&
          proc.enable_rsxtimestamp_mapped_tty_capture() && proc.enable_rsxtimestamp_mapped_ramfs_append() &&
          proc.enable_rsxtimestamp_disconnected_pad_io() && proc.enable_extended_mmapper_allocation() &&
          proc.enable_second_mmapper_search_map());
        }
        CHECK(proc.imports().bind(b,m,true).empty());
        p.pc=e.entry;p.gpr[2]=e.toc;
        for(unsigned i=24;i<32;++i)p.gpr[11]=(p.gpr[11]<<8)|b[i];
        p.gpr[7]=CellTls::thread;p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;
        p.gpr[10]=e.tls->memsz;p.gpr[12]=e.process_parameters->malloc_pagesize;
        CHECK(m.map_main_stack(e.process_parameters->primary_stacksize));p.gpr[1]=Memory::initial_sp;
        const std::array<std::string_view,1> args{"rsxtest.elf"};CHECK(install_entry_arguments(p,m,args,{}));
        CHECK(proc.prepare_sparse_main_tls(p,m,e));
    }
    void trap(){
        for(std::size_t i=0;i<proc.imports().count();++i){
            const auto pc=PrxImports::arena+i*PrxImports::stride+8;
            auto imp=proc.imports().at_trap(pc);
            if(imp&&imp->nid==0x2f85c0ef && imp->library=="sysPrxForUser"){p.pc=pc;return;}
        }
        std::abort();
    }
};
void direct(const std::vector<std::uint8_t>& b,unsigned mode){
    auto test=b;
    // Test input copies only; real execution below always uses original.
    if(mode==6)test[attr_file+3]=1; // FIFO not admitted by this bounded startup policy
    if(mode==7)test[attr_file+7]=0x20; // nonrecursive
    if(mode==8)test[attr_file+8]=0x41; // named
    Harness h(test,mode!=1,false);
    CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget);
    CHECK(!h.proc.enable_tls_ro_lwmutex_attributes());
    h.trap();h.p.gpr[3]=target;h.p.gpr[4]=attr;
    CHECK(h.m.data_prefix(attr,16,false)==16 && !h.m.data_prefix(attr,16,true));
    CHECK(h.m.owned_initial_tls_range(target,24));
    if(mode==2)h.p.gpr[4]=attr+1;
    if(mode==3)h.p.gpr[4]=Memory::sparse_image_end-4;
    if(mode==4)h.p.gpr[3]=target+8;
    if(mode==5)h.p.gpr[13]=0;
    if(mode==9){ // fully valid-looking but writable attribute copy on owned stack
        h.p.gpr[4]=Memory::initial_sp-0x40;h.m.write(h.p.gpr[4],4,2);h.m.write(h.p.gpr[4]+4,4,0x10);h.m.write(h.p.gpr[4]+8,8,0);
    }
    if(mode==10)h.m.write(target+12,4,7);
    if(mode==11)h.p.gpr[4]=0x10020000; // writable high sparse region
    std::array<std::uint8_t,40> before{};
    for(unsigned i=0;i<before.size();++i)before[i]=static_cast<std::uint8_t>(h.m.read(target-8+i,1));
    Lv2Result r{};
    if(mode==12){Ppu foreign=h.p;r=h.proc.run(foreign,h.m,1);}
    else r=h.proc.run(h.p,h.m,1);
    if(!mode){
        CHECK(r.cpu.reason==Stop::budget && h.p.gpr[3]==0 && h.proc.lwmutex_queues().size()==1);
        CHECK(h.m.read(target,8)==0xffffffff00000000ull && h.m.read(target+8,4)==0x12 &&
              h.m.read(target+12,4)==0 && h.m.read(target+16,4)==h.proc.lwmutex_queues()[0].id &&
              h.proc.lwmutex_queues()[0].control==target && !h.proc.lwmutex_queues()[0].name_be);
        for(unsigned i=0;i<8;++i)CHECK(h.m.read(target-8+i,1)==before[i]);
        for(unsigned i=28;i<40;++i)CHECK(h.m.read(target-8+i,1)==before[i]);
        // The real queue cannot be replaced by duplicated create.
        h.trap();h.p.gpr[3]=target;h.p.gpr[4]=attr;
        CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::model_limit && h.proc.lwmutex_queues().size()==1);
    }else{
        CHECK((r.cpu.reason==Stop::memory||r.cpu.reason==Stop::model_limit) && h.proc.lwmutex_queues().empty());
        for(unsigned i=0;i<before.size();++i)CHECK(h.m.read(target-8+i,1)==before[i]);
    }
}
void actual(const std::vector<std::uint8_t>& b){
    Harness h(b,true,true);std::uint64_t retired=0;Lv2Result r{};unsigned created=0;
    for(unsigned i=0;i<100000;++i){
        auto imp=h.proc.imports().at_trap(h.p.pc);auto t=h.p.gpr[3],a=h.p.gpr[4];
        bool tls=imp&&imp->nid==0x2f85c0ef&&t>=target&&t<=target+0x180;
        if(tls){
            CHECK(t==target+created*0xc0 && a==attr && h.m.read(a,4)==2&&h.m.read(a+4,4)==0x10&&!h.m.read(a+8,8));
            CHECK(h.m.owned_initial_tls_range(t,24)&&!h.m.read(t,8)&&!h.m.read(t+8,8)&&!h.m.read(t+16,4));
        }
        r=h.proc.run(h.p,h.m,1);retired+=r.cpu.retired;
        if(tls){
            CHECK(r.cpu.reason==Stop::budget && h.p.gpr[3]==0 && h.proc.lwmutex_queues().size()==5+created);
            CHECK(h.m.read(t,8)==0xffffffff00000000ull && h.m.read(t+8,4)==0x12 && h.m.read(t+12,4)==0 &&
                  h.m.read(t+16,4)==h.proc.lwmutex_queues().back().id);
            std::cout<<"genuine TLS create retired="<<retired<<" control=0x"<<std::hex<<t<<" attr=0x"<<a<<std::dec<<" queue="<<h.proc.lwmutex_queues().size()<<"\n";
            ++created;
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    std::cerr<<"observed created="<<created<<" retired="<<retired<<" imports="<<h.proc.import_calls()<<" reason="<<int(r.cpu.reason)<<" pc="<<std::hex<<r.cpu.pc<<" opcode="<<r.cpu.opcode<<" detail="<<r.cpu.detail<<" syscall="<<std::dec<<r.syscall<<std::hex<<" r3="<<h.p.gpr[3]<<std::dec<<"\n";
    CHECK(created==3 && retired==5806 && h.proc.import_calls()==45 && r.cpu.reason==Stop::model_limit &&
          r.cpu.pc==0x2acdc && r.cpu.opcode==0x44000002 && r.syscall==809 && h.p.gpr[3]==1 &&
          !h.proc.gcm_first_segment() && !h.proc.rsx_fifo_stats().publishes);
    std::cout<<"actual retired="<<retired<<" imports="<<h.proc.import_calls()<<" natural raw809 pc=0x2acdc fd=1\n";
}
int main(int argc,char**argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);
    std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};
    {Lv2Process p;CHECK(!p.enable_tls_ro_lwmutex_attributes());}
    for(unsigned mode=0;mode<13;++mode)direct(b,mode);
    actual(b);
    std::cout<<"TLS immutable attribute checks="<<checks<<"\n";
}
