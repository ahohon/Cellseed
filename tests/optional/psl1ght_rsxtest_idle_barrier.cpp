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
    Harness(const std::vector<std::uint8_t>& b,bool enable,bool actual,bool stack_stat,bool availability,bool barrier,std::uint32_t index=255)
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
          proc.enable_second_mmapper_search_map() && proc.enable_second_mmapper_gcm_io() && proc.enable_gcm_label_address());
        }
        if(barrier)CHECK(proc.enable_rsx_idle_barrier_model(index));
        if(availability)CHECK(proc.enable_virtual_video_availability());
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
    void trap(std::uint32_t nid){
        for(std::size_t i=0;i<proc.imports().count();++i){
            const auto pc=PrxImports::arena+i*PrxImports::stride+8;
            auto imp=proc.imports().at_trap(pc);
            if(imp&&imp->nid==nid && imp->library=="cellSysutil"){p.pc=pc;return;}
        }
        std::abort();
    }
};
constexpr std::uint64_t ea=0x20100000,bank=0x60300000,put=Memory::rsx_context_base+0x40;
constexpr std::array<std::uint32_t,12> original{0x00041d6c,0xff0,0x00041d70,0x10000,
        0x00040064,0xff0,0x00040068,1,0x00041d6c,0xff0,0x00041d70,0x20000};
std::uint32_t swap(std::uint32_t x){return (x&0xff00ff00u)|((x>>16)&0xffu)|((x&0xffu)<<16);}
std::array<std::uint32_t,1024> labels(const Memory& m){
    std::array<std::uint32_t,1024> result{};
    for(std::size_t j=0;j<result.size();++j)result[j]=static_cast<std::uint32_t>(m.read(bank+4*j,4));
    return result;
}
void direct(const std::vector<std::uint8_t>& b,unsigned mode){
    // Separate test instances. Only the original unchanged run below is
    // called authentic application progression.
    const std::uint32_t index=mode>=16?std::array<std::uint32_t,5>{0,2,127,254,255}[mode-16]:255;
    Harness h(b,true,true,true,true,mode!=0,index);
    std::uint64_t retired=0;
    for(unsigned i=0;i<100000 && h.p.pc!=0x1afb8;++i){
        auto r=h.proc.run(h.p,h.m,1);retired+=r.cpu.retired;CHECK(r.cpu.reason==Stop::budget);
    }
    CHECK(retired==7672&&h.p.pc==0x1afb8&&h.m.read(put,4)==0x1000&&h.m.read(put+4,4)==0x1000&&
          h.m.read(put+8,4)==UINT32_MAX&&!h.proc.rsx_fifo_stats().publishes);
    for(std::size_t j=0;j<original.size();++j)CHECK(h.m.read(ea+0x1000+4*j,4)==original[j]);
    auto before=labels(h.m);
    auto first=std::uint32_t{1},final=std::uint32_t{2};
    const auto write=[&](unsigned j,std::uint32_t v){h.m.write(ea+0x1000+4*j,4,v);};
    if(mode>=1&&mode<=6)write((mode-1)*2,0x00040104); // wrong header in each of six packets
    if(mode==7)write(1,0xff4); // misaligned slot
    if(mode==8)write(5,0xfe0); // mismatched wait slot
    if(mode==9)write(9,0x10); // reserved flip slot
    if(mode==10)write(7,3); // unresolved acquire
    if(mode==11)h.p.gpr[9]=0x102c; // short final packet
    if(mode==12){ // late REF after a valid-looking complete barrier
        write(12,0x00040050);write(13,0x12345678);
        h.m.write(Memory::rsx_device_base+8,4,ea+0x1038);h.p.gpr[9]=0x1038;
    }
    if(mode==13)write(1,0x1000); // beyond owned bank
    if(mode==14)write(5,0xff1); // unaligned wait
    if(mode==15)write(3,0x20000); // release1 does not satisfy acquire1
    if(mode>=16){
        first=std::array<std::uint32_t,5>{0,UINT32_MAX,0x12345678,0x01000000,0x00ff00ff}[mode-16];
        final=std::array<std::uint32_t,5>{2,0x80abcdef,0x12345678,0xffffffff,0}[mode-16];
        for(unsigned j:{1u,5u,9u})write(j,16*index);
        write(3,swap(first));write(7,first);write(11,swap(final));
    }
    auto r=h.proc.run(h.p,h.m,1);
    auto after=labels(h.m);
    if(mode<16){
        CHECK(r.cpu.reason==Stop::model_limit && !h.proc.rsx_fifo_stats().publishes &&
              h.m.read(put+4,4)==0x1000&&h.m.read(put+8,4)==UINT32_MAX&&before==after);
        CHECK(!h.proc.rsx_idle_barrier_model() || !h.proc.rsx_idle_barrier_model()->committed);
    }else{
        CHECK(r.cpu.reason==Stop::budget && h.proc.rsx_fifo_stats().publishes==1 &&
              h.proc.rsx_idle_barrier_model()->committed);
        const auto w=*h.proc.rsx_idle_barrier_model()->committed;
        CHECK(w.index==index&&w.before==before[4*index]&&w.first_release==first&&w.acquire==first&&w.final_release==final&&
              w.guest_get==0x1030&&w.guest_put==0x1030&&w.guest_ref==UINT32_MAX&&
              h.m.read(put,4)==0x1030&&h.m.read(put+4,4)==0x1030&&h.m.read(put+8,4)==UINT32_MAX);
        before[4*index]=final;CHECK(before==after);
        if(mode==20){
            // A second publication is not an implicit replay of this one-shot
            // idle model. The same real STW runs on an isolated test instance.
            for(std::size_t j=0;j<original.size();++j)h.m.write(ea+0x1030+4*j,4,original[j]);
            h.m.write(Memory::rsx_device_base+8,4,ea+0x1060);h.p.gpr[9]=0x1060;h.p.pc=0x1afb8;
            auto next=h.proc.run(h.p,h.m,1);
            CHECK(next.cpu.reason==Stop::model_limit && h.proc.rsx_fifo_stats().publishes==1 &&
                  h.m.read(put+4,4)==0x1030 && labels(h.m)==after);
        }
    }
}
void actual(const std::vector<std::uint8_t>& b,bool fmadd){
    Harness h(b,true,true,true,true,true);std::uint64_t retired=0;Lv2Result r{};
    std::array<std::uint32_t,1024> before{};bool saw_put=false,commit=false,saw_poll=false,pre_fmadd=false;unsigned fmadd_count=0;
    for(unsigned i=0;i<10000000;++i){
        std::uint32_t opcode=0;bool fetch=h.m.fetch32(h.p.pc,opcode);
        const auto pc=h.p.pc;
        const bool actual_put=pc==0x1afb8 && !saw_put;
        if(actual_put){
            CHECK(fetch&&opcode==0x913f0000&&h.m.read(put,4)==0x1000&&h.m.read(put+4,4)==0x1000);
            for(std::size_t j=0;j<original.size();++j)CHECK(h.m.read(ea+0x1000+4*j,4)==original[j]);
            before=labels(h.m);saw_put=true;
        }
        // Witness actual volatile load consuming the committed logical
        // label, not a forced guest branch or host response.
        bool poll=false;unsigned rt=0;
        if(commit&&fetch&&(opcode>>26)==32){
            unsigned ra=(opcode>>16)&31u;rt=(opcode>>21)&31u;
            const auto address=(ra?h.p.gpr[ra]:0)+static_cast<std::uint64_t>(static_cast<std::int16_t>(opcode));
            poll=address==0x60300ff0;
        }
        const bool observed_fmadd=fetch&&(opcode>>26)==63&&((opcode>>1)&31u)==29;
        const auto f_before=h.p.fpr;const auto fs_before=h.p.fpscr,cr_before=h.p.cr;
        if(observed_fmadd&&!pre_fmadd){
            CHECK(retired==1148912&&h.proc.import_calls()==123&&pc==0x3d2e8&&opcode==0xfc1e083a&&h.p.fpr[0]==0x400921fb54442d18ull&&h.p.fpr[1]==0x3fb921fb60000000ull&&h.p.fpr[30]==0x8000000000000000ull&&h.p.fpscr==0x82004000&&h.p.cr==0x40000204);
            pre_fmadd=true;
            if(!fmadd)break; // preserve the previously proved pre-instruction boundary, no fake unsupported trap
        }
        r=h.proc.run(h.p,h.m,1);retired+=r.cpu.retired;
        if(observed_fmadd){
            const unsigned ftarget=(opcode>>21)&31,ra=(opcode>>16)&31,rb=(opcode>>11)&31,fc=(opcode>>6)&31;
            ++fmadd_count;
            std::cout<<"FMADD actual pc="<<std::hex<<pc<<" opcode="<<opcode<<" A="<<f_before[ra]<<" C="<<f_before[fc]<<" B="<<f_before[rb]<<" FPSCR_before="<<fs_before<<" CR_before="<<cr_before<<" result="<<h.p.fpr[ftarget]<<" FPSCR_after="<<h.p.fpscr<<" CR_after="<<h.p.cr<<std::dec<<" retired="<<retired<<" stop="<<name(r.cpu.reason)<<"\n";
            if(fmadd_count==1)CHECK(retired==1148913&&r.cpu.reason==Stop::budget&&h.p.fpr[0]==f_before[1]&&h.p.fpscr==0x82004000&&h.p.cr==cr_before);
        }
        if(actual_put){
            CHECK(r.cpu.reason==Stop::budget && retired==7673 && h.proc.rsx_fifo_stats().publishes==1 &&
                  h.proc.rsx_idle_barrier_model()->committed);
            const auto w=*h.proc.rsx_idle_barrier_model()->committed;
            CHECK(w.index==255&&w.before==before[1020]&&w.first_release==1&&w.acquire==1&&w.final_release==2&&
                w.guest_put==0x1030&&w.guest_get==0x1030&&w.guest_ref==UINT32_MAX&&
                h.m.read(put,4)==0x1030&&h.m.read(put+4,4)==0x1030&&h.m.read(put+8,4)==UINT32_MAX);
            auto after=labels(h.m);before[1020]=2;CHECK(after==before);
            commit=true;std::cout<<"genuine owned idle commit retired="<<retired<<" slot255 release1=1 acquire=1 final=2 GET=PUT1030 REFffffffff\n";
        }
        if(poll){
            CHECK(r.cpu.reason==Stop::budget&&h.p.gpr[rt]==2);
            saw_poll=true;std::cout<<"actual guest poll read pc=0x"<<std::hex<<pc<<" opcode=0x"<<opcode<<std::dec<<" value=2 retired="<<retired<<"\n";
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(saw_put&&commit&&saw_poll&&pre_fmadd&&h.proc.rsx_fifo_stats().publishes==1&&h.m.read(put,4)==0x1030&&h.m.read(put+4,4)==0x1030&&h.m.read(put+8,4)==UINT32_MAX);
    if(!fmadd){CHECK(retired==1148912&&h.proc.import_calls()==123&&h.p.pc==0x3d2e8&&fmadd_count==0);std::cout<<"natural pre-FMADD boundary retired="<<retired<<" imports="<<h.proc.import_calls()<<" pc=3d2e8 opcode=fc1e083a pubs=1 (idle only)\n";}
    else{CHECK(fmadd_count==1&&retired==1148927&&h.proc.import_calls()==123&&r.cpu.reason==Stop::unsupported&&r.cpu.pc==0x3d324&&r.cpu.opcode==0xed8b433a);std::cout<<"FMADD natural next stop="<<name(r.cpu.reason)<<" retired="<<retired<<" imports="<<h.proc.import_calls()<<" pc="<<std::hex<<r.cpu.pc<<" opcode="<<r.cpu.opcode<<std::dec<<" fmadd_count="<<fmadd_count<<" pubs=1 (idle only)\n";std::cout<<"next FMADDS A="<<std::hex<<h.p.fpr[11]<<" C="<<h.p.fpr[12]<<" B="<<h.p.fpr[8]<<" FPSCR="<<h.p.fpscr<<std::dec<<"\n";}

}
int main(int argc,char**argv){
    CHECK(argc==2||argc==3);const bool fmadd=argc==3&&std::string_view(argv[2])=="--fmadd";CHECK(argc==2||fmadd);std::ifstream in(argv[1],std::ios::binary);CHECK(in);
    std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};
    {Lv2Process p;CHECK(!p.enable_rsx_idle_barrier_model(255));CHECK(p.enable_rsx_clear_state());CHECK(!p.enable_rsx_idle_barrier_model(1)&&!p.enable_rsx_idle_barrier_model(256));}
    if(!fmadd)for(unsigned mode=0;mode<=20;++mode)direct(b,mode);
    actual(b,fmadd);
    std::cout<<"idle barrier checks="<<checks<<"\n";
}
