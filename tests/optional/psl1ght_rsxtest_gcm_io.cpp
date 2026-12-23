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
        CHECK(m.enable_large_user_arena());if(actual)CHECK(m.enable_large_mmapper_quota() && m.enable_second_mmapper_rsx_io());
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
          proc.enable_second_mmapper_search_map() && proc.enable_second_mmapper_gcm_io());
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
constexpr std::uint64_t ea_base=0x20100000,bytes=0x8000000,ctx=Memory::rsx_device_base,
    dma=Memory::rsx_context_base+0x40,caller=0x10025470;
void verify_maps(Harness& h,std::uint64_t ea,std::uint64_t size){
    const auto count=static_cast<unsigned>(size>>20),first=static_cast<unsigned>(ea>>20);
    for(unsigned i=0;i<3072;++i)
        CHECK(h.m.read(ctx+0x1000+2*i,2)==(i>=first && i<first+count?i-first:UINT16_MAX));
    for(unsigned i=0;i<512;++i)
        CHECK(h.m.read(ctx+0x1000+2*(3072+i),2)==(i<count?first+i:UINT16_MAX));
    for(unsigned i=0;i<count;++i){
        const auto io=std::uint64_t(i)<<20;
        CHECK(h.m.rsx_io_offset(ea+io)==io && h.m.rsx_io_offset(ea+io+0xfffff)==io+0xfffff);
        CHECK(h.m.read_rsx_io_word(io)==h.m.read(ea+io,4) &&
              h.m.read_rsx_io_word(io+0xffffc)==h.m.read(ea+io+0xffffc,4));
    }
    CHECK(!h.m.rsx_io_offset(ea-1) && !h.m.rsx_io_offset(ea+size) && !h.m.read_rsx_io_word(size));
}
void exercise(const std::vector<std::uint8_t>& b,unsigned mode){
    Harness h(b,true,true,true);std::uint64_t retired=0;Lv2Result r{};bool initialized=false;
    for(unsigned i=0;i<100000;++i){
        auto imp=h.proc.imports().at_trap(h.p.pc);const bool init=imp&&imp->nid==0x15bae46b;
        std::uint64_t original=0;
        if(init){
            CHECK(retired==7032 && h.p.gpr[3]==caller && h.p.gpr[4]==0x80000 &&
                  h.p.gpr[5]==bytes && h.p.gpr[6]==ea_base);
            CHECK(h.m.second_mmapper_backing_size()==0x8100000 &&
                  h.m.second_mmapper_map_base()==ea_base && !h.m.has_rsx_context() &&
                  !h.m.has_rsx_device() && !h.m.rsx_local_size() && !h.proc.gcm_first_segment());
            original=h.m.read(caller,4);
            if(mode==1)h.p.gpr[4]=0;
            if(mode==2)h.p.gpr[4]=0x80004;
            if(mode==3)h.p.gpr[4]=bytes+0x8000;
            if(mode==4)h.p.gpr[5]=0;
            if(mode==5)h.p.gpr[5]=bytes+4;
            if(mode==6)h.p.gpr[6]=ea_base+4;
            if(mode==7)h.p.gpr[6]=ea_base+0x200000;
            if(mode==8)h.p.gpr[5]=0x10100000;
            if(mode==9)h.p.gpr[3]=caller+1;
            if(mode==10)h.p.gpr[3]=0x10012e40;
            if(mode==11)h.p.gpr[3]=ea_base;
            if(mode==12)h.p.gpr[6]=0x100000000ull+ea_base;
            if(mode==13)h.p.gpr[6]=ea_base-0x100000;
            if(mode==14)h.p.gpr[6]=ea_base+0x100000; // exact end of backed object
            if(mode==15){h.p.gpr[5]=0x4000000;h.p.gpr[4]=0x10000;}
            if(mode==16)h.p.gpr[4]=0x1000; // below one segment
        }
        const auto cmd=h.p.gpr[4],size=h.p.gpr[5],ea=h.p.gpr[6];const auto quota=h.m.user_memory_size().available;
        // Only snapshot caller bytes on the actual init boundary.
        std::array<std::uint8_t,12> guard{};
        if(init)for(unsigned j=0;j<guard.size();++j)guard[j]=static_cast<std::uint8_t>(h.m.read(caller-4+j,1));
        r=h.proc.run(h.p,h.m,1);retired+=r.cpu.retired;
        if(init){
            const bool valid=mode==0||mode==14||mode==15;
            if(!valid){
                CHECK((r.cpu.reason==Stop::model_limit||r.cpu.reason==Stop::memory) &&
                      !h.m.has_rsx_context()&&!h.m.has_rsx_device()&&!h.m.rsx_local_size() &&
                      !h.proc.gcm_first_segment() && !h.proc.rsx_fifo_stats().maps &&
                      !h.proc.rsx_fifo_stats().resets&&!h.proc.rsx_fifo_stats().publishes);
                CHECK(h.m.read(caller,4)==original && h.m.user_memory_size().available==quota &&
                      h.m.second_mmapper_map_base()==ea_base&&h.m.second_mmapper_backing_size()==0x8100000);
                for(unsigned j=0;j<guard.size();++j)CHECK(h.m.read(caller-4+j,1)==guard[j]);
                for(unsigned j=0;j<128;++j)CHECK(!h.m.rsx_io_offset(ea_base+(std::uint64_t(j)<<20)));
                return;
            }
            CHECK(r.cpu.reason==Stop::budget && h.p.gpr[3]==0 && h.proc.gcm_first_segment());
            const auto g=*h.proc.gcm_first_segment();
            CHECK(g.io==ea && g.io_bytes==size && g.command_bytes==cmd &&
                  g.local_bytes==GcmFirstSegment::modern_local_bytes && h.m.rsx_local_size()==g.local_bytes &&
                  g.context==ctx && g.offset_table==ctx+0x1000 &&
                  h.m.read(caller,4)==ctx && h.m.read(ctx,4)==ea+0x1000 &&
                  h.m.read(ctx+4,4)==ea+0x7ffc && h.m.read(ctx+8,4)==ea+0x1000 &&
                  h.m.read(ctx+12,4)==g.callback && h.m.read(g.callback,4)==g.callback+8 &&
                  h.m.read(g.callback+4,4)==0 && h.m.read(g.callback+8,4)==0x44000002 &&
                  h.m.read(g.callback+12,4)==0x4e800020);
            CHECK(h.m.read(dma,4)==0x1000&&h.m.read(dma+4,4)==0x1000&&h.m.read(dma+8,4)==UINT32_MAX &&
                  h.proc.rsx_fifo_stats().maps==1&&h.proc.rsx_fifo_stats().resets==1&&!h.proc.rsx_fifo_stats().publishes &&
                  h.m.user_memory_size().available==quota);
            for(unsigned j=0;j<4;++j){
                CHECK(h.m.read(caller-4+j,1)==guard[j] && h.m.read(caller+4+j,1)==guard[8+j]);
            }
            verify_maps(h,ea,size);
            if(mode){
                // Atomic reverse-map conflict and invalid spans on an
                // isolated test instance; never modify the actual replay.
                CHECK(h.m.map_rsx_io(0,ea+0x100000,0x100000)==RsxIoResult::conflict);
                CHECK(h.m.map_rsx_io(0x100000,ea+1,0x100000)==RsxIoResult::invalid);
                CHECK(h.m.map_rsx_io(0,ea_base+0x8000000,0x200000)==RsxIoResult::invalid);
                CHECK(h.m.map_rsx_io(Memory::rsx_io_limit,ea,0x100000)==RsxIoResult::invalid);
                verify_maps(h,ea,size);
                return;
            }
            initialized=true;
            std::cout<<"genuine GCM init retired="<<retired<<" command=0x"<<std::hex<<cmd<<" IO=0x"<<size<<" EA=0x"<<ea<<std::dec
                     <<" slots=128 GET=PUT=0x1000 REF=ffffffff pubs=0\n";
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(mode==0 && initialized && retired==7296 && h.proc.import_calls()==53 &&
          r.cpu.reason==Stop::unhandled_import && r.cpu.pc==0x1ff0c98 &&
          r.cpu.opcode==0x44000002 && r.cpu.detail==0xa322db75 &&
          h.p.gpr[3]==0 && h.p.gpr[4]==0xd && h.p.gpr[5]==0 && h.p.gpr[6]==0 &&
          !h.proc.rsx_fifo_stats().publishes);
    std::cout<<"actual retired="<<retired<<" imports="<<h.proc.import_calls()<<" natural videoGetResolutionAvailability NIDa322db75 pc1ff0c98 output0 resolution0xd\n";
}
int main(int argc,char**argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);
    std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};
    for(unsigned mode=0;mode<=16;++mode)exercise(b,mode);
    std::cout<<"large GCM IO checks="<<checks<<"\n";
}
