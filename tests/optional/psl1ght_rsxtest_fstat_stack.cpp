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
struct Harness{
    Memory m{1u<<25};ElfResult e;Lv2Process proc;Ppu p;
    Harness(const std::vector<std::uint8_t>& b,bool enable,bool actual,bool stack_stat)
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
        if(stack_stat)CHECK(proc.enable_stdout_fstat_owned_stack() && !proc.enable_stdout_fstat_owned_stack());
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
    Harness h(b,true,true,mode!=1&&mode!=2);
    // Run authentic startup until the first map; direct calls below use
    // test-instance registers and have no second allocation or app progress.
    for(unsigned i=0;i<10000&&!h.m.mmapper_mapped();++i)
        CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget);
    CHECK(h.m.mmapper_mapped() && h.proc.stdout_fstat_errors()==0);
    CHECK(!h.proc.enable_stdout_fstat_owned_stack());
    h.p.pc=0x2acdc;h.p.gpr[11]=809;h.p.gpr[3]=1;
    const auto valid=mode==2?0xd01000e0u:0xd0100670u;
    h.p.gpr[4]=valid;
    for(unsigned i=0;i<60;++i)h.m.write(valid-4+i,1,0x71u+i);
    if(mode==3)h.p.gpr[4]=valid+1;
    if(mode==4)h.p.gpr[4]=Memory::stack_end-48;
    if(mode==5)h.p.gpr[4]=0;
    if(mode==6)h.p.gpr[3]=2;
    if(mode==7)h.p.gpr[13]=0;
    if(mode==8)h.p.gpr[4]=0x10012e40;
    if(mode==10)h.p.gpr[4]=Memory::stack_begin-4;
    Lv2Result r{};
    if(mode==9){Ppu foreign=h.p;r=h.proc.run(foreign,h.m,1);}
    else r=h.proc.run(h.p,h.m,1);
    std::cerr<<"mode="<<mode<<" reason="<<int(r.cpu.reason)<<" sys="<<r.syscall<<" pc="<<std::hex<<r.cpu.pc<<" r3="<<h.p.gpr[3]<<std::dec<<" errors="<<h.proc.stdout_fstat_errors()<<"\n";
    if(mode==0||mode==2){
        CHECK(r.cpu.reason==Stop::budget && static_cast<std::uint32_t>(h.p.gpr[3])==0x8001002au &&
              h.proc.stdout_fstat_errors()==1);
    }else CHECK((r.cpu.reason==Stop::memory||r.cpu.reason==Stop::model_limit) && h.proc.stdout_fstat_errors()==0);
    for(unsigned i=0;i<60;++i)CHECK(h.m.read(valid-4+i,1)==0x71u+i);
}
void actual(const std::vector<std::uint8_t>& b){
    Harness h(b,true,true,true);std::uint64_t retired=0;Lv2Result r{};unsigned seen=0;
    for(unsigned i=0;i<100000;++i){
        std::uint32_t opcode=0;const bool f=h.m.fetch32(h.p.pc,opcode)&&opcode==0x44000002&&h.p.gpr[11]==809&&h.p.gpr[3]==1;
        const auto out=h.p.gpr[4];std::array<std::uint8_t,60> before{};
        if(f){
            CHECK(!(out&3)&&h.m.data_prefix(out,52,true)==52);
            for(unsigned k=0;k<before.size();++k)before[k]=static_cast<std::uint8_t>(h.m.read(out-4+k,1));
            std::cout<<"genuine fstat fd1 output=0x"<<std::hex<<out<<std::dec<<" pc=0x"<<std::hex<<h.p.pc<<std::dec<<"\n";
        }
        r=h.proc.run(h.p,h.m,1);retired+=r.cpu.retired;
        if(f){
            CHECK(r.cpu.reason==Stop::budget&&static_cast<std::uint32_t>(h.p.gpr[3])==0x8001002au);
            for(unsigned k=0;k<before.size();++k)CHECK(h.m.read(out-4+k,1)==before[k]);
            ++seen;std::cout<<"actual EBADF retired="<<retired<<" unchanged bytes=60\n";
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    std::cout<<"actual retired="<<retired<<" imports="<<h.proc.import_calls()<<" reason="<<int(r.cpu.reason)<<" pc="<<std::hex<<r.cpu.pc<<" opcode="<<r.cpu.opcode<<" detail="<<r.cpu.detail<<std::dec<<" syscall="<<r.syscall<<"\n";
    if(auto imp=h.proc.imports().at_trap(r.cpu.pc))std::cout<<imp->library<<" nid="<<std::hex<<imp->nid<<std::dec<<"\n";
    for(unsigned i=3;i<13;++i)std::cout<<"r"<<std::dec<<i<<"="<<std::hex<<h.p.gpr[i]<<" ";
    std::cout<<std::dec<<"\n";
    CHECK(seen==1 && h.proc.stdout_fstat_errors()==seen && !h.proc.gcm_first_segment() && !h.proc.rsx_fifo_stats().publishes);
    CHECK(retired==7033 && h.proc.import_calls()==50 && r.cpu.reason==Stop::model_limit &&
          r.cpu.pc==0x1ff0258 && r.cpu.opcode==0x44000002 && r.cpu.detail==0x15bae46b &&
          h.p.gpr[3]==0x10025470 && h.p.gpr[4]==0x80000 && h.p.gpr[5]==0x8000000 && h.p.gpr[6]==0x20100000);
}
int main(int argc,char**argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);
    std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};
    {Lv2Process p;CHECK(!p.enable_stdout_fstat_owned_stack());}
    for(unsigned mode=0;mode<11;++mode)direct(b,mode);
    actual(b);
    std::cout<<"stdout fstat owned stack checks="<<checks<<"\n";
}
