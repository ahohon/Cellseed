#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include "cellseed/sparse_startup.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <cstdlib>
using namespace cellseed;
unsigned checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
void exercise(const std::vector<std::uint8_t>& b,unsigned mode){
    constexpr ElfOptions opt{false,true,false,true,true};
    Memory m(1u<<25);auto e=load_elf(b,m,opt);
    CHECK(e);
    CHECK(e.process_parameters && e.tls);
    const auto pp=*e.process_parameters;
    CHECK(pp.version==0x9000&&pp.sdk_version==0x192001&&pp.primary_prio==1001&&
          pp.primary_stacksize==Memory::stack_bytes&&pp.malloc_pagesize==0x100000);
    Ppu p;Lv2Process proc(e.tls);
    CHECK(m.enable_large_user_arena());
    CHECK(mode==0?m.enable_extended_mmapper_quota():m.enable_large_mmapper_quota());
    CHECK(!m.enable_extended_mmapper_quota() && !m.enable_large_mmapper_quota());
    CHECK(m.user_memory_size().total==(mode==0?64u:160u)*1024u*1024u);
    CHECK(proc.enable_rsx_clear_state() && proc.enable_sparse_spinlock_initialize() &&
          proc.enable_mmapper_address_reservation() && proc.enable_sparse_spinlock_lock() &&
          proc.enable_sparse_spinlock_unlock() && proc.enable_mmapper_memory_object());
    CHECK(proc.enable_mmapper_search_map() && proc.enable_mapped_lwmutex_create() &&
          proc.enable_mapped_lwmutex_lock() && proc.enable_initial_tls_lwmutex_create() &&
          proc.enable_rsxtimestamp_ram_output() && proc.enable_rsxtimestamp_virtual_chmod() &&
          proc.enable_initial_tls_second_lwmutex_create() && proc.enable_initial_tls_third_lwmutex_create() &&
          proc.enable_mapped_lwmutex_recursive_lock() && proc.enable_mapped_lwmutex_recursive_unlock() &&
          proc.enable_rsxtimestamp_virtual_fstat() && proc.enable_rsxtimestamp_virtual_lseek() &&
          proc.enable_mapped_lwmutex_final_unlock() && proc.enable_initial_tls_second_lwmutex_lock() &&
          proc.enable_rsxtimestamp_stdout_fstat_error() && proc.enable_initial_tls_owned_lwmutex_operations() &&
          proc.enable_rsxtimestamp_mapped_tty_capture() && proc.enable_rsxtimestamp_mapped_ramfs_append() &&
          proc.enable_rsxtimestamp_disconnected_pad_io() &&
          proc.enable_extended_mmapper_allocation() && proc.enable_second_mmapper_search_map());
    CHECK(proc.imports().bind(b,m,true).empty());
    p.pc=e.entry;p.gpr[2]=e.toc;
    for(unsigned i=24;i<32;++i)p.gpr[11]=(p.gpr[11]<<8)|b[i];
    p.gpr[7]=CellTls::thread;p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;
    p.gpr[10]=e.tls->memsz;p.gpr[12]=pp.malloc_pagesize;
    CHECK(m.map_main_stack(pp.primary_stacksize));p.gpr[1]=Memory::initial_sp;
    const std::array<std::string_view,1> args{"rsxtest.elf"};CHECK(install_entry_arguments(p,m,args,{}));
    CHECK(proc.prepare_sparse_main_tls(p,m,e) && m.main_stack_begin()==Memory::stack_begin);
    std::uint64_t retired=0;Lv2Result r{};bool allocated=false,mapped=false;
    for(unsigned i=0;i<100000;++i){
        const auto* imp=proc.imports().at_trap(p.pc);
        const bool second=imp && imp->nid==0xb257540b && p.gpr[3]==0x8100000;
        const auto output=second?p.gpr[5]:0;
        const auto before=second?m.read(output,4):0;
        if(second && mode==1){
            CHECK(m.mmapper_mapped() && !m.second_mmapper_backing_size() && !m.second_mmapper_map_base());
            const auto quota=m.user_memory_size();
            CHECK(quota.available==159u*1024u*1024u);
            for(const auto n:{std::uint64_t{0},std::uint64_t{1},std::uint64_t{0x8100001},std::uint64_t{160}*1024*1024,UINT64_MAX}){
                CHECK(!m.allocate_second_mmapper_object(n));
                CHECK(!m.second_mmapper_backing_size() && !m.second_mmapper_map_base() &&
                      m.user_memory_size().available==quota.available && m.read(output,4)==before);
            }
            // Independent direct quota edge uses the full available 159MiB,
            // not the actual sample's 129MiB. No host mapping or PID bypass.
            CHECK(m.allocate_second_mmapper_object(quota.available));
            CHECK(m.user_memory_size().available==0 && m.second_mmapper_backing_zeroed() &&
                  !m.second_mmapper_map_base() && !m.allocate_second_mmapper_object(0x100000));
            const auto base=m.map_second_mmapper_object(0x20000000,0x10000000);
            CHECK(base==0x20100000 && m.second_mmapper_map_base()==base);
            const auto last=std::uint64_t(*base)+quota.available-1;
            CHECK(m.read(*base,1)==0 && m.read(last,1)==0 && !m.covers(last+1,1));
            m.write(*base,1,0x91);m.write(last,1,0x19);
            CHECK(m.read(*base,1)==0x91 && m.read(last,1)==0x19);
            m.close_mmapper_object();CHECK(m.user_memory_size().available==quota.total &&
                 !m.covers(*base,1) && !m.covers(last,1));
            std::cout<<"bounded allocation edge: 159MiB, quota exhaustion, exact map/guards and cleanup PASS\n";
            return;
        }
        r=proc.run(p,m,1);retired+=r.cpu.retired;
        if(second && mode==0){
            CHECK(r.cpu.reason==Stop::budget && static_cast<std::uint32_t>(p.gpr[3])==0x80010004u &&
                  !proc.second_mmapper_object() && !m.second_mmapper_backing_size() && !m.second_mmapper_map_base() &&
                  m.user_memory_size().available==63u*1024u*1024u && m.read(output,4)==before);
            std::cout<<"legacy 64MiB quota actual guest returns CELL_ENOMEM without mutation\n";
            return;
        }
        if(second && r.cpu.reason==Stop::budget){
            CHECK(proc.second_mmapper_object() && proc.second_mmapper_object()->size==0x8100000 &&
                  m.second_mmapper_backing_size()==0x8100000 && m.second_mmapper_backing_zeroed() &&
                  !m.second_mmapper_map_base() && m.user_memory_size().total==Memory::large_mmapper_quota_bytes &&
                  m.user_memory_size().available==30u*1024u*1024u);
            CHECK(m.read(output,4)==0x08000002 && p.gpr[3]==0 && !allocated);
            allocated=true;
            std::cout<<"allocated 129MiB actual retired="<<retired<<" no map yet, quota 30MiB left\n";
        }
        if(allocated && !mapped && m.second_mmapper_map_base()){
            CHECK(*m.second_mmapper_map_base()==0x20100000 && m.covers(0x20100000,0x8100000) &&
                  !m.covers(0x28200000,1));
            mapped=true;std::cout<<"actual second mapping retired="<<retired<<" base=0x20100000\n";
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    std::cout<<"retired="<<retired<<" reason="<<int(r.cpu.reason)<<" pc="<<std::hex<<r.cpu.pc<<" opcode="<<r.cpu.opcode<<" detail="<<r.cpu.detail
             <<" syscall="<<r.syscall<<std::dec<<" imports="<<proc.import_calls()<<" gcm="<<bool(proc.gcm_first_segment())<<" pubs="<<proc.rsx_fifo_stats().publishes<<"\n";
    if(auto imp=proc.imports().at_trap(r.cpu.pc))std::cout<<imp->library<<" nid="<<std::hex<<imp->nid<<std::dec<<"\n";
    for(unsigned i=3;i<13;++i)std::cout<<"r"<<std::dec<<i<<"="<<std::hex<<p.gpr[i]<<" ";
    std::cout<<std::dec<<"\n";
    CHECK(mode==2 && allocated && mapped && retired==5359 && proc.import_calls()==42 &&
          r.cpu.reason==Stop::memory && r.cpu.pc==0x1ff0e88 && r.cpu.opcode==0x44000002 &&
          r.cpu.detail==0x2f85c0ef && p.gpr[3]==0x1fd15d8 && p.gpr[4]==0x10012e40 &&
          !proc.gcm_first_segment() && !proc.rsx_fifo_stats().publishes);
    const auto attr=p.gpr[4];
    std::cout<<"actual attribute "<<std::hex<<m.read(attr,4)<<","<<m.read(attr+4,4)<<","<<m.read(attr+8,8)<<std::dec<<" readonly="<<(!m.data_prefix(attr,16,true))<<"\n";
}
int main(int argc,char**argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);
    std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};
    {
        Memory m(1u<<25);CHECK(!m.enable_large_mmapper_quota());
        auto e=load_elf(b,m,{false,true,false,true});
        CHECK(!e && !m.has_sparse_image());std::cout<<"strict="<<e.error<<"\n";
        CHECK(m.enable_large_user_arena() && m.user_memory_size().total==32u*1024u*1024u);
    }
    for(unsigned mode=0;mode<3;++mode)exercise(b,mode);
    std::cout<<"large mapper checks="<<checks<<"\n";
}

