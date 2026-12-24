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
    Harness(const std::vector<std::uint8_t>& b,bool enable,bool actual,bool stack_stat,bool availability,bool barrier,std::uint32_t index=255,bool pad_info=false)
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
        if(pad_info)CHECK(proc.enable_rsxtimestamp_disconnected_pad_info());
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
void actual(const std::vector<std::uint8_t>& b,bool fmadd,bool fmadds,bool rsqrt,bool mfocrf,bool cror,bool pad_info,bool vrefp,bool lbzx_replay){
    Harness h(b,true,true,true,true,true,255,pad_info);if(rsqrt)CHECK(h.p.enable_analytical_vrsqrte()&&!h.p.uncalibrated_vrsqrte_used());if(mfocrf)CHECK(h.p.enable_mfocrf_defined_mask()&&!h.p.mfocrf_undefined_representative_used());if(vrefp)CHECK(h.p.enable_analytical_vrefp()&&!h.p.uncalibrated_vrefp_used());std::uint64_t retired=0;Lv2Result r{};
    std::array<std::uint32_t,1024> before{};bool saw_put=false,commit=false,saw_poll=false,pre_fmadd=false,pre_fmadds=false;unsigned fmadd_count=0,fmadds_count=0,rsqrt_count=0,mfocrf_count=0,consumer_count=0,cror_count=0;bool pre_cror=false;unsigned pad_init_count=0,pad_info_count=0,vrefp_count=0,import_witnesses=0;bool pre_lbzx=false;unsigned lbzx_count=0;std::array<std::uint32_t,815> second_before{};std::array<std::uint32_t,1024> second_labels{};bool saw_second=false;
    struct MeshSpan {std::uint32_t off,bytes,count;bool indices;const char* path;};
    constexpr std::array<MeshSpan,11> spans{{
        {0x0ee49300,1058*48,1058,false,"sphere-vertices.bin"},
        {0x0ee46280,6144*2,1058,true,"sphere-indices.bin"},
        {0x0ee39600,1089*48,1089,false,"donut-vertices.bin"},
        {0x0ee36580,6144*2,1089,true,"donut-indices.bin"},
        {0x0ee62bf0,65536+32,0,false,"texture-with-guards.bin"},
        {0x0ee72c70,640+32,0,false,"fragment-with-guards.bin"},
        {0x0ee62b70,80+32,0,false,"font-fragment-with-guards.bin"},
        {0x0ee5eaf0,16384+32,0,false,"font-texture-with-guards.bin"},
        {0x0ee5ba70,16*12+32,0,false,"font-position-with-guards.bin"},
        {0x0ee599f0,16*8+32,0,false,"font-uv-with-guards.bin"},
        {0x0ee55970,16*16+32,0,false,"font-color-with-guards.bin"}}};
    std::array<std::vector<std::uint8_t>,11> mesh{};

    for(unsigned i=0;i<10000000;++i){
        std::uint32_t opcode=0;bool fetch=h.m.fetch32(h.p.pc,opcode);
        const auto pc=h.p.pc;
        const bool actual_put=pc==0x1afb8 && !saw_put;
        const bool second_put=lbzx_replay&&pc==0x1afb8&&saw_put;
        if(second_put){
            CHECK(!saw_second&&fetch&&opcode==0x913f0000&&h.p.gpr[9]==0x1cec&&h.p.gpr[31]==put&&h.m.read(put,4)==0x1030&&h.m.read(put+4,4)==0x1030&&h.proc.rsx_fifo_stats().publishes==1);
            for(unsigned k=0;k<second_before.size();++k)second_before[k]=static_cast<std::uint32_t>(h.m.read(ea+0x1030+4*k,4));
            
            CHECK(retired==5212038&&h.proc.import_calls()==153);
            auto packet=[&](unsigned at,unsigned method,std::initializer_list<std::uint32_t> vals){
                const auto k=(at-0x1030)/4;CHECK(second_before[k]==(std::uint32_t(vals.size())<<18|method));
                unsigned j=1;for(auto val:vals)CHECK(second_before[k+j++]==val);
            };
            packet(0x1200,0x1a00,{0x0ee62c00,0x0001a529});packet(0x120c,0x1a10,{0x0000aae4});
            packet(0x1214,0x1a18,{0x00800080});packet(0x121c,0x1840,{0x00100200});
            packet(0x1224,0x1a0c,{0x80060000});packet(0x122c,0x1a14,{0x02022000});packet(0x1234,0x1a08,{0x10030303});
            packet(0x1670,0x08e4,{0x0ee72c81});packet(0x1ad4,0x08e4,{0x0ee72c81});
            packet(0x12c4,0x1740,{0x3032}); packet(0x12cc,0x1680,{0x0ee49300});
            packet(0x12d4,0x1748,{0x3032}); packet(0x12dc,0x1688,{0x0ee49310});
            packet(0x12e4,0x1760,{0x3022}); packet(0x12ec,0x16a0,{0x0ee49320});
            packet(0x16a8,0x181c,{0x0ee46280,0x10}); packet(0x16b4,0x1808,{5});
            packet(0x1728,0x1740,{0x3032}); packet(0x1730,0x1680,{0x0ee39600});
            packet(0x1738,0x1748,{0x3032}); packet(0x1740,0x1688,{0x0ee39610});
            packet(0x1748,0x1760,{0x3022}); packet(0x1750,0x16a0,{0x0ee39620});
            packet(0x1b0c,0x181c,{0x0ee36580,0x10});
            packet(0x1b8c,0x0314,{0x03020302,0x03030303});packet(0x1b98,0x0320,{0x80068006});
            packet(0x1ba0,0x0310,{1});packet(0x1ba8,0x0374,{0});packet(0x1bb0,0x0a74,{0});
            packet(0x1c10,0x08e4,{0x0ee62b81});packet(0x1c18,0x0b40,{1});packet(0x1c20,0x1d60,{0x02000440});
            packet(0x1c28,0x1a00,{0x0ee5eb00,0x0001a129});packet(0x1c34,0x1a10,{0x0000aaff});packet(0x1c3c,0x1a18,{0x00800080});packet(0x1c44,0x1840,{0x00100080});packet(0x1c4c,0x1a0c,{0x80060000});packet(0x1c54,0x1a14,{0x02052000});packet(0x1c5c,0x1a08,{0x10010101});
            packet(0x1c64,0x1740,{0x0c32});packet(0x1c6c,0x1680,{0x0ee5ba80});packet(0x1c74,0x1760,{0x0822});packet(0x1c7c,0x16a0,{0x0ee59a00});packet(0x1c84,0x174c,{0x1042});packet(0x1c8c,0x168c,{0x0ee55980});packet(0x1ca4,0x1808,{8});packet(0x1cac,0x1814,{0x0f000000});
            for(unsigned a=0;a<spans.size();++a){
                const auto& d=spans[a];const auto addr=std::uint64_t(Memory::rsx_local_base)+d.off;
                CHECK(d.off<=h.m.rsx_local_size()&&d.bytes<=h.m.rsx_local_size()-d.off&&h.m.data_prefix(addr,d.bytes,false)==d.bytes);
                for(unsigned j=0;j<a;++j)CHECK(d.off>=spans[j].off+spans[j].bytes||spans[j].off>=d.off+d.bytes);
                auto& out=mesh[a];out.resize(d.bytes);unsigned nz=0,max_index=0;
                for(unsigned j=0;j<d.bytes;++j){out[j]=static_cast<std::uint8_t>(h.m.read(addr+j,1));nz+=out[j]!=0;}
                CHECK(nz>0);
                if(d.indices)for(unsigned j=0;j<d.bytes;j+=2){const auto idx=(unsigned(out[j])<<8)|out[j+1];CHECK(idx<d.count);max_index=std::max(max_index,idx);}
                std::cout<<"NATURAL guest-backed mesh "<<d.path<<" local=0x"<<std::hex<<d.off<<std::dec<<" bytes="<<d.bytes<<" nonzero="<<nz<<" max_index="<<max_index<<" prePUT retired="<<retired<<"\n";
            }
            second_labels=labels(h.m);saw_second=true;std::cout<<"NATURAL second guest PUT store preflight PC1afb8 actual r9=1cec, GET=PUT1030, queued815 words before execution\n";
        }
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
        const bool observed_fmadds=fetch&&(opcode>>26)==59&&((opcode>>1)&31u)==29;
        const auto f_before=h.p.fpr;const auto fs_before=h.p.fpscr,cr_before=h.p.cr;
        const bool observed_estimate=fmadds&&fetch&&(opcode>>26)==4&&(opcode&2047u)==330;
        const bool observed_vrefp=pad_info&&fetch&&(opcode>>26)==4&&(opcode&2047u)==266;
        const auto estimate_vr=(observed_estimate||observed_vrefp)?h.p.vr:decltype(h.p.vr){};
        const auto estimate_vscr=h.p.vscr;
        const bool observed_mfocrf=mfocrf&&fetch&&(opcode>>26)==31&&((opcode>>1)&1023u)==19&&(opcode&(1u<<20));
        const bool observed_cror=mfocrf&&fetch&&(opcode>>26)==19&&((opcode>>1)&1023u)==449;
        if(observed_cror&&!pre_cror){CHECK(retired==1163537&&pc==0x3cd2c&&opcode==0x4c411b82&&h.p.cr==0x80000204&&!h.p.mfocrf_pending());pre_cror=true;if(!cror)break;}
        const auto pending_before=h.p.mfocrf_pending();const auto g_before=h.p.gpr;
        const auto* observed_import=pad_info?h.proc.imports().at_trap(pc):nullptr;
        if(vrefp&&observed_import){++import_witnesses;std::cout<<"NATURAL import "<<observed_import->library<<":"<<std::hex<<observed_import->nid<<" pc="<<pc<<" r3="<<h.p.gpr[3]<<" r4="<<h.p.gpr[4]<<" r5="<<h.p.gpr[5]<<" r6="<<h.p.gpr[6]<<std::dec<<" retired_before="<<retired<<"\n";}
        if(vrefp&&!pre_lbzx&&pc==0x29418&&fetch&&opcode==0x7d3fd8ae){
            CHECK(retired==5185598&&h.proc.import_calls()==146&&import_witnesses==146&&vrefp_count==1&&!h.p.mfocrf_pending());
            const auto address=h.p.gpr[31]+h.p.gpr[27];CHECK(h.m.covers(address,1));
            std::cout<<"NATURAL pre-LBZX already-supported published instruction PC="<<std::hex<<pc<<" r31="<<h.p.gpr[31]<<" r27="<<h.p.gpr[27]<<" EA="<<address<<" byte="<<h.m.read(address,1)<<std::dec<<" retired="<<retired<<"\n";
            pre_lbzx=true;if(!lbzx_replay)break; // retrospective source-local stop; published LBZX is already exact
        }
        const bool observed_pad_init=observed_import&&observed_import->pad_init();
        const bool observed_pad_info=observed_import&&observed_import->pad_info();
        std::array<std::uint8_t,16> pad_guards{};
        const auto pad_out=h.p.gpr[3];
        if(observed_pad_info){
            CHECK(h.proc.disconnected_pad_io()&&pad_out>=h.m.main_stack_begin()+8&&pad_out<=Memory::stack_end-656&&h.m.data_prefix(pad_out,648,true)==648);
            for(unsigned guard_i=0;guard_i<8;++guard_i){pad_guards[guard_i]=static_cast<std::uint8_t>(h.m.read(pad_out-8+guard_i,1));pad_guards[8+guard_i]=static_cast<std::uint8_t>(h.m.read(pad_out+648+guard_i,1));}
            if(!pad_info_count)CHECK(retired==5171338&&pc==0x1ff0708&&pad_out==0xd0100b40&&h.p.gpr[1]==0xd01009c0);
        }
        if(observed_mfocrf&&mfocrf_count==0)CHECK(retired==1150374&&pc==0x15f88&&opcode==0x7d380026&&h.p.cr==0x20000204&&h.p.gpr[9]==0xd0100970);
        if(observed_fmadd&&!pre_fmadd){
            CHECK(retired==1148912&&h.proc.import_calls()==123&&pc==0x3d2e8&&opcode==0xfc1e083a&&h.p.fpr[0]==0x400921fb54442d18ull&&h.p.fpr[1]==0x3fb921fb60000000ull&&h.p.fpr[30]==0x8000000000000000ull&&h.p.fpscr==0x82004000&&h.p.cr==0x40000204);
            pre_fmadd=true;
            if(!fmadd)break; // preserve the previously proved pre-instruction boundary, no fake unsupported trap
        }
        if(observed_fmadds&&!pre_fmadds){
            CHECK(retired==1148927&&h.proc.import_calls()==123&&pc==0x3d324&&opcode==0xed8b433a&&h.p.fpr[11]==0x3f83bd3ce0000000ull&&h.p.fpr[12]==0x3ec5d38b60000000ull&&h.p.fpr[8]==0xbf29f64440000000ull&&h.p.fpscr==0x82064000);
            pre_fmadds=true;
            if(!fmadds)break; // preserve the previously proved pre-FMADDS boundary
        }
        const bool observed_lbzx=lbzx_replay&&fetch&&(opcode>>26)==31&&((opcode>>1)&1023u)==87&&!(opcode&1);
        const unsigned lb_rt=(opcode>>21)&31,lb_ra=(opcode>>16)&31,lb_rb=(opcode>>11)&31;
        const auto lb_ea=(lb_ra?h.p.gpr[lb_ra]:0)+h.p.gpr[lb_rb];
        const bool lb_backed=observed_lbzx&&h.m.covers(lb_ea,1);
        const auto lb_value=lb_backed?h.m.read(lb_ea,1):0;
        r=h.proc.run(h.p,h.m,1);retired+=r.cpu.retired;
        if(second_put){
            CHECK(r.cpu.reason==Stop::model_limit&&r.cpu.retired==1&&retired==5212039&&h.m.read(put,4)==0x1cec&&h.m.read(put+4,4)==0x1030&&h.proc.rsx_fifo_stats().publishes==1&&labels(h.m)==second_labels);
            for(unsigned k=0;k<second_before.size();++k)CHECK(h.m.read(ea+0x1030+4*k,4)==second_before[k]);
            for(unsigned a=0;a<spans.size();++a){
                const auto& d=spans[a];const auto addr=std::uint64_t(Memory::rsx_local_base)+d.off;
                CHECK(h.m.data_prefix(addr,d.bytes,false)==d.bytes);
                for(unsigned j=0;j<d.bytes;++j)CHECK(h.m.read(addr+j,1)==mesh[a][j]);
                std::ofstream out(d.path,std::ios::binary);CHECK(out.good());
                out.write(reinterpret_cast<const char*>(mesh[a].data()),std::streamsize(mesh[a].size()));CHECK(out.good());
            }
            std::cout<<"NATURAL all mesh snapshots preserved across genuine second PUT refusal; no render\n";
            const auto& reject=h.proc.rsx_state_reject();CHECK(reject&&reject->io==0x10bc&&reject->method==0x368&&reject->value==0x1d01);
            std::cout<<"NATURAL second PUT refusal verified words=815 label_words=1024 unchanged, staged_packets="<<reject->staged_packets<<" staged_writes="<<reject->staged_writes<<" staged_surface_packets="<<reject->staged_surface_packets<<" staged_primitive_packets="<<reject->staged_primitive_packets<<" staged_color_pixels="<<reject->staged_color_pixels<<" staged_depth_pixels="<<reject->staged_depth_pixels<<"\n";
        }
        if(observed_lbzx){++lbzx_count;auto expected=g_before;if(lb_backed)expected[lb_rt]=lb_value;
            CHECK(r.cpu.reason==(lb_backed?Stop::budget:Stop::memory)&&h.p.gpr==expected&&h.p.cr==cr_before&&h.p.fpscr==fs_before&&h.p.fpr==f_before);
            if(lbzx_count==1)CHECK(retired==5185599&&pc==0x29418&&lb_ea==0x1000038b&&lb_value==0x5b);
            std::cout<<"LBZX reused pc="<<std::hex<<pc<<" opcode="<<opcode<<" EA="<<lb_ea<<" byte="<<lb_value<<std::dec<<" retired="<<retired<<" stop="<<name(r.cpu.reason)<<"\n";
        }
        if(observed_vrefp){
            const unsigned vtarget=(opcode>>21)&31,vsource=(opcode>>11)&31;
            const auto lane=[](const Ppu::Vector& v,unsigned offset){std::uint32_t word=0;for(unsigned j=0;j<4;++j)word=word<<8|v[offset+j];return word;};
            if(!vrefp){CHECK(r.cpu.reason==Stop::model_limit&&r.cpu.retired==0&&h.p.pc==pc&&h.p.vr==estimate_vr&&h.p.vscr==estimate_vscr&&h.p.fpscr==fs_before&&h.p.cr==cr_before&&!h.p.uncalibrated_vrefp_used());
                std::cout<<"VREFP source V2="<<std::hex;for(unsigned lane_i=0;lane_i<16;lane_i+=4)std::cout<<lane(h.p.vr[2],lane_i)<<",";std::cout<<" VSCR="<<h.p.vscr<<std::dec<<" atomic refusal\n";
            }else{
                ++vrefp_count;if(vrefp_count==1){CHECK(pc==0x1aa18&&retired==5181822&&r.cpu.reason==Stop::budget&&h.p.uncalibrated_vrefp_used());for(unsigned j=0;j<16;j+=4)CHECK(lane(estimate_vr[vsource],j)==0x3f800000&&lane(h.p.vr[vtarget],j)==0x3f800000);}
                CHECK(h.p.vscr==estimate_vscr&&h.p.fpscr==fs_before&&h.p.cr==cr_before);
                std::cout<<"VREFP model pc="<<std::hex<<pc<<" opcode="<<opcode<<" source=";for(unsigned lane_i=0;lane_i<16;lane_i+=4)std::cout<<lane(estimate_vr[vsource],lane_i)<<",";std::cout<<" result=";for(unsigned lane_i=0;lane_i<16;lane_i+=4)std::cout<<lane(h.p.vr[vtarget],lane_i)<<",";std::cout<<" VSCR="<<h.p.vscr<<std::dec<<" retired="<<retired<<" taint="<<h.p.uncalibrated_vrefp_used()<<" stop="<<name(r.cpu.reason)<<"\n";
            }
        }
        if(observed_pad_init){
            ++pad_init_count;CHECK(r.cpu.reason==Stop::budget&&h.p.gpr[3]==0&&h.proc.disconnected_pad_io()&&h.proc.disconnected_pad_io()->max_connect==g_before[3]);
            std::cout<<"NATURAL padInit max="<<g_before[3]<<" retired="<<retired<<" no controller attached\n";
        }
        if(observed_pad_info){
            ++pad_info_count;CHECK(r.cpu.reason==Stop::budget&&h.p.gpr[3]==0&&h.proc.disconnected_pad_io()&&h.m.read(pad_out,4)==h.proc.disconnected_pad_io()->max_connect);
            for(unsigned j=4;j<648;++j)CHECK(h.m.read(pad_out+j,1)==0);
            for(unsigned j=0;j<8;++j)CHECK(h.m.read(pad_out-8+j,1)==pad_guards[j]&&h.m.read(pad_out+648+j,1)==pad_guards[8+j]);
            for(bool connected:h.proc.disconnected_pad_io()->connected)CHECK(!connected);
            std::cout<<"NATURAL padInfo output="<<std::hex<<pad_out<<std::dec<<" max="<<h.m.read(pad_out,4)<<" connected="<<h.m.read(pad_out+4,4)<<" all remaining644 bytes zero,16 guards unchanged, retired="<<retired<<"\n";
        }
        if(observed_cror){
            ++cror_count;const unsigned bt=(opcode>>21)&31,ba=(opcode>>16)&31,bb=(opcode>>11)&31;
            const auto mask=std::uint32_t{1}<<(31u-bt);const auto value=((cr_before>>(31u-ba))|(cr_before>>(31u-bb)))&1u;
            CHECK(r.cpu.reason==Stop::budget&&h.p.cr==((cr_before&~mask)|(value<<(31u-bt)))&&h.p.gpr==g_before&&h.p.fpr==f_before&&h.p.fpscr==fs_before&&!h.p.mfocrf_pending());
            std::cout<<"CROR actual pc="<<std::hex<<pc<<" opcode="<<opcode<<" CR_before="<<cr_before<<" CR_after="<<h.p.cr<<std::dec<<" retired="<<retired<<"\n";
        }
        if(observed_mfocrf){
            ++mfocrf_count;const unsigned target=(opcode>>21)&31,fxm=(opcode>>12)&255;
            if(r.cpu.reason==Stop::budget){const auto& pending=h.p.mfocrf_pending();CHECK(pending&&pending->target==target&&pending->next_pc==pc+4&&h.p.mfocrf_undefined_representative_used()&&h.p.cr==cr_before&&h.p.fpscr==fs_before);auto expected=g_before;expected[target]=cr_before&pending->defined_mask;CHECK(h.p.gpr==expected);
                std::cout<<"MFOCRF model pc="<<std::hex<<pc<<" opcode="<<opcode<<" CR="<<cr_before<<" FXM="<<fxm<<" target="<<target<<" defined_mask="<<pending->defined_mask<<" representative="<<h.p.gpr[target]<<std::dec<<" retired="<<retired<<" sticky="<<h.p.mfocrf_undefined_representative_used()<<"\n";
            }
        }
        if(pending_before){
            if(r.cpu.reason==Stop::budget){++consumer_count;CHECK(!h.p.mfocrf_pending()&&h.p.mfocrf_undefined_representative_used());if(consumer_count==1)CHECK(pc==0x15f8c&&opcode==0x55290ffe&&h.p.gpr[9]==0&&retired==1150376);std::cout<<"MFOCRF defined consumer pc="<<std::hex<<pc<<" opcode="<<opcode<<" result="<<h.p.gpr[pending_before->target]<<std::dec<<" retired="<<retired<<" pending=0 sticky=1\n";}
            else{CHECK(r.cpu.reason==Stop::model_limit&&h.p.mfocrf_pending()==pending_before&&h.p.gpr==g_before);std::cout<<"MFOCRF pending undefined consumer refused pc="<<std::hex<<pc<<" opcode="<<opcode<<std::dec<<"\n";}
        }
        if(observed_estimate){
            const unsigned vtarget=(opcode>>21)&31,vsource=(opcode>>11)&31;
            const auto lane=[](const Ppu::Vector& v,unsigned offset){std::uint32_t word=0;for(unsigned j=0;j<4;++j)word=word<<8|v[offset+j];return word;};
            if(!rsqrt){CHECK(r.cpu.reason==Stop::model_limit&&r.cpu.retired==0&&h.p.pc==pc&&h.p.vr==estimate_vr&&h.p.vscr==estimate_vscr&&h.p.fpscr==fs_before&&h.p.cr==cr_before&&!h.p.uncalibrated_vrsqrte_used());
                std::cout<<"VRSQRTEFP source V2="<<std::hex;for(unsigned lane_i=0;lane_i<16;lane_i+=4)std::cout<<lane(h.p.vr[2],lane_i)<<",";std::cout<<" VSCR="<<h.p.vscr<<std::dec<<" atomic refusal\n";
            }else{
                ++rsqrt_count;
                if(rsqrt_count==1){CHECK(pc==0x1aa40&&retired==1149774&&r.cpu.reason==Stop::budget&&h.p.uncalibrated_vrsqrte_used());for(unsigned iword=0;iword<16;iword+=4)CHECK(lane(estimate_vr[vsource],iword)==0x41100000&&lane(h.p.vr[vtarget],iword)==0x3eaaaaab);}
                CHECK(h.p.vscr==estimate_vscr&&h.p.fpscr==fs_before&&h.p.cr==cr_before);
                std::cout<<"VRSQRTEFP model pc="<<std::hex<<pc<<" opcode="<<opcode<<" source=";for(unsigned lane_i=0;lane_i<16;lane_i+=4)std::cout<<lane(estimate_vr[vsource],lane_i)<<",";std::cout<<" result=";for(unsigned lane_i=0;lane_i<16;lane_i+=4)std::cout<<lane(h.p.vr[vtarget],lane_i)<<",";std::cout<<" VSCR="<<h.p.vscr<<std::dec<<" retired="<<retired<<" taint="<<h.p.uncalibrated_vrsqrte_used()<<" stop="<<name(r.cpu.reason)<<"\n";
            }
        }
        if(observed_fmadds){
            const unsigned ftarget=(opcode>>21)&31,ra=(opcode>>16)&31,rb=(opcode>>11)&31,fc=(opcode>>6)&31;
            ++fmadds_count;
            std::cout<<"FMADDS actual pc="<<std::hex<<pc<<" opcode="<<opcode<<" A="<<f_before[ra]<<" C="<<f_before[fc]<<" B="<<f_before[rb]<<" FPSCR_before="<<fs_before<<" CR_before="<<cr_before<<" result="<<h.p.fpr[ftarget]<<" FPSCR_after="<<h.p.fpscr<<" CR_after="<<h.p.cr<<std::dec<<" retired="<<retired<<" stop="<<name(r.cpu.reason)<<"\n";
        }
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
    CHECK(saw_put&&commit&&saw_poll&&pre_fmadd&&h.proc.rsx_fifo_stats().publishes==1&&h.m.read(put+4,4)==0x1030&&h.m.read(put+8,4)==UINT32_MAX);if(!rsqrt)CHECK(h.m.read(put,4)==0x1030);
    if(!fmadd){CHECK(retired==1148912&&h.proc.import_calls()==123&&h.p.pc==0x3d2e8&&fmadd_count==0);std::cout<<"natural pre-FMADD boundary retired="<<retired<<" imports="<<h.proc.import_calls()<<" pc=3d2e8 opcode=fc1e083a pubs=1 (idle only)\n";}
    else if(!fmadds){CHECK(pre_fmadds&&fmadd_count==1&&retired==1148927&&h.proc.import_calls()==123&&h.p.pc==0x3d324);std::cout<<"FMADD natural pre-FMADDS boundary retired="<<retired<<" imports="<<h.proc.import_calls()<<" pc=3d324 opcode=ed8b433a"<<" fmadd_count="<<fmadd_count<<" pubs=1 (idle only)\n";std::cout<<"next FMADDS A="<<std::hex<<h.p.fpr[11]<<" C="<<h.p.fpr[12]<<" B="<<h.p.fpr[8]<<" FPSCR="<<h.p.fpscr<<std::dec<<"\n";}
    else if(!rsqrt){CHECK(pre_fmadds&&fmadds_count==12&&fmadd_count==4&&retired==1149773&&h.proc.import_calls()==123&&r.cpu.reason==Stop::model_limit&&r.cpu.pc==0x1aa40&&r.cpu.opcode==0x1020114a);std::cout<<"FMADDS natural next stop="<<name(r.cpu.reason)<<" retired="<<retired<<" imports="<<h.proc.import_calls()<<" pc="<<std::hex<<r.cpu.pc<<" opcode="<<r.cpu.opcode<<std::dec<<" fmadd_count="<<fmadd_count<<" fmadds_count="<<fmadds_count<<" pubs="<<h.proc.rsx_fifo_stats().publishes<<"\n";}
    else if(!mfocrf){CHECK(rsqrt_count==1&&fmadd_count==4&&fmadds_count==15&&retired==1150374&&h.proc.import_calls()==123&&r.cpu.reason==Stop::unsupported&&r.cpu.pc==0x15f88&&r.cpu.opcode==0x7d380026&&h.p.uncalibrated_vrsqrte_used()&&h.m.read(put,4)==0x1030);std::cout<<"VRSQRTEFP model natural next stop="<<name(r.cpu.reason)<<" retired="<<retired<<" imports="<<h.proc.import_calls()<<" pc="<<std::hex<<r.cpu.pc<<" opcode="<<r.cpu.opcode<<" PUT="<<h.m.read(put,4)<<" GET="<<h.m.read(put+4,4)<<" detail="<<r.cpu.detail<<std::dec<<" rsqrt_count="<<rsqrt_count<<" pubs="<<h.proc.rsx_fifo_stats().publishes<<" taint="<<h.p.uncalibrated_vrsqrte_used()<<"\n";std::cout<<"next MFOCRF CR="<<std::hex<<h.p.cr<<" r9="<<h.p.gpr[9]<<std::dec<<"\n";}
    else if(!cror){CHECK(pre_cror&&mfocrf_count==6&&consumer_count==6&&!h.p.mfocrf_pending()&&fmadd_count==42&&fmadds_count==102&&rsqrt_count==7&&retired==1163537&&h.proc.import_calls()==123&&h.p.pc==0x3cd2c&&h.p.mfocrf_undefined_representative_used()&&h.p.uncalibrated_vrsqrte_used()&&h.m.read(put,4)==0x1030);std::cout<<"MFOCRF natural pre-CROR boundary retired="<<retired<<" imports="<<h.proc.import_calls()<<" pc=3cd2c opcode=4c411b82 PUT="<<std::hex<<h.m.read(put,4)<<" GET="<<h.m.read(put+4,4)<<std::dec<<" mfocrf_count="<<mfocrf_count<<" consumer_count="<<consumer_count<<" pending="<<bool(h.p.mfocrf_pending())<<" pubs="<<h.proc.rsx_fifo_stats().publishes<<" estimate_taint="<<h.p.uncalibrated_vrsqrte_used()<<" undefined_taint="<<h.p.mfocrf_undefined_representative_used()<<"\n";std::cout<<"next CROR CR="<<std::hex<<h.p.cr<<std::dec<<"\n";}
    else if(!pad_info){CHECK(pre_cror&&cror_count==8&&fmadd_count==9785&&fmadds_count==36397&&rsqrt_count==1024&&mfocrf_count==32&&consumer_count==32&&!h.p.mfocrf_pending()&&h.p.mfocrf_undefined_representative_used()&&h.p.uncalibrated_vrsqrte_used()&&retired==5171339&&h.proc.import_calls()==143&&r.cpu.reason==Stop::unhandled_import&&r.cpu.pc==0x1ff0708&&r.cpu.detail==0x3aaad464&&h.m.read(put,4)==0x1030);std::cout<<"CROR natural next stop="<<name(r.cpu.reason)<<" retired="<<retired<<" imports="<<h.proc.import_calls()<<" pc="<<std::hex<<r.cpu.pc<<" opcode="<<r.cpu.opcode<<" PUT="<<h.m.read(put,4)<<" GET="<<h.m.read(put+4,4)<<" detail="<<r.cpu.detail<<std::dec<<" cror_count="<<cror_count<<" pubs="<<h.proc.rsx_fifo_stats().publishes<<" estimate_taint="<<h.p.uncalibrated_vrsqrte_used()<<" undefined_taint="<<h.p.mfocrf_undefined_representative_used()<<"\n";const auto* imp=h.proc.imports().at_trap(r.cpu.pc);CHECK(imp&&imp->nid==0x3aaad464);const auto out=h.p.gpr[3];std::cout<<"next pad info library="<<imp->library<<" r3="<<std::hex<<out<<" r4="<<h.p.gpr[4]<<" sp="<<h.p.gpr[1]<<std::dec<<" old-info writable="<<h.m.data_prefix(out,648,true)<<" bytes\n";}
    else if(!vrefp){CHECK(pad_init_count==1&&pad_info_count==1&&retired==5181821&&h.proc.import_calls()==143&&r.cpu.reason==Stop::model_limit&&r.cpu.pc==0x1aa18&&r.cpu.opcode==0x1000110a&&h.p.mfocrf_undefined_representative_used()&&h.p.uncalibrated_vrsqrte_used());std::cout<<"PadInfo natural next stop="<<name(r.cpu.reason)<<" retired="<<retired<<" imports="<<h.proc.import_calls()<<" pc="<<std::hex<<r.cpu.pc<<" opcode="<<r.cpu.opcode<<" PUT="<<h.m.read(put,4)<<" GET="<<h.m.read(put+4,4)<<" detail="<<r.cpu.detail<<std::dec<<" pad_init_count="<<pad_init_count<<" pad_info_count="<<pad_info_count<<" pubs="<<h.proc.rsx_fifo_stats().publishes<<" estimate_taint="<<h.p.uncalibrated_vrsqrte_used()<<" undefined_taint="<<h.p.mfocrf_undefined_representative_used()<<"\n";if(const auto* imp=h.proc.imports().at_trap(r.cpu.pc))std::cout<<"next import library="<<imp->library<<" nid="<<std::hex<<imp->nid<<" r3="<<h.p.gpr[3]<<" r4="<<h.p.gpr[4]<<" r5="<<h.p.gpr[5]<<" r6="<<h.p.gpr[6]<<std::dec<<"\n";}
    else if(!lbzx_replay){CHECK(pre_lbzx&&vrefp_count==1&&h.p.uncalibrated_vrefp_used()&&h.p.mfocrf_undefined_representative_used()&&h.p.uncalibrated_vrsqrte_used()&&h.p.pc==0x29418&&r.cpu.reason==Stop::budget);const auto wp=h.m.read(put,4),rp=h.m.read(put+4,4);std::cout<<"VREFP model natural pre-LBZX boundary retired="<<retired<<" imports="<<h.proc.import_calls()<<" pc=29418 opcode=7d3fd8ae PUT="<<std::hex<<wp<<" GET="<<rp<<std::dec<<" vrefp_count="<<vrefp_count<<" pubs="<<h.proc.rsx_fifo_stats().publishes<<" rsqrt_taint="<<h.p.uncalibrated_vrsqrte_used()<<" reciprocal_taint="<<h.p.uncalibrated_vrefp_used()<<" undefined_taint="<<h.p.mfocrf_undefined_representative_used()<<"\n";
        if(const auto* imp=h.proc.imports().at_trap(r.cpu.pc))std::cout<<"next import library="<<imp->library<<" nid="<<std::hex<<imp->nid<<" r3="<<h.p.gpr[3]<<" r4="<<h.p.gpr[4]<<" r5="<<h.p.gpr[5]<<" r6="<<h.p.gpr[6]<<std::dec<<"\n";
        if(wp>rp&&!(wp&3)&&!(rp&3)&&wp-rp<=0x100000&&h.m.covers(ea+rp,wp-rp)){
            std::cout<<"NATURAL FIFO pending words="<<(wp-rp)/4<<" io_from="<<std::hex<<rp<<" io_to="<<wp<<std::dec<<"\n";
            for(std::uint64_t io=rp;io<wp;io+=4)std::cout<<"FIFO_WORD "<<std::hex<<io<<" "<<h.m.read(ea+io,4)<<std::dec<<"\n";
        }
        if(const auto& reject=h.proc.rsx_state_reject();reject)std::cout<<"RSX reject io="<<std::hex<<reject->io<<" method="<<reject->method<<" value="<<reject->value<<std::dec<<"\n";
    }
    else{CHECK(pre_lbzx&&saw_second&&lbzx_count==48&&retired==5212039&&h.proc.import_calls()==153&&import_witnesses==153&&r.cpu.reason==Stop::model_limit&&h.p.uncalibrated_vrefp_used()&&h.p.mfocrf_undefined_representative_used()&&h.p.uncalibrated_vrsqrte_used()&&r.cpu.reason!=Stop::budget);const auto wp=h.m.read(put,4),rp=h.m.read(put+4,4);std::cout<<"LBZX reuse natural next stop="<<name(r.cpu.reason)<<" retired="<<retired<<" imports="<<h.proc.import_calls()<<" pc="<<std::hex<<r.cpu.pc<<" opcode="<<r.cpu.opcode<<" PUT="<<wp<<" GET="<<rp<<" detail="<<r.cpu.detail<<std::dec<<" lbzx_count="<<lbzx_count<<" pubs="<<h.proc.rsx_fifo_stats().publishes<<" rsqrt_taint="<<h.p.uncalibrated_vrsqrte_used()<<" reciprocal_taint="<<h.p.uncalibrated_vrefp_used()<<" undefined_taint="<<h.p.mfocrf_undefined_representative_used()<<"\n";
        if(const auto* imp=h.proc.imports().at_trap(r.cpu.pc))std::cout<<"next import library="<<imp->library<<" nid="<<std::hex<<imp->nid<<" r3="<<h.p.gpr[3]<<" r4="<<h.p.gpr[4]<<" r5="<<h.p.gpr[5]<<" r6="<<h.p.gpr[6]<<std::dec<<"\n";
        if(wp>rp&&!(wp&3)&&!(rp&3)&&wp-rp<=0x100000&&h.m.covers(ea+rp,wp-rp)){
            std::cout<<"NATURAL FIFO pending words="<<(wp-rp)/4<<" io_from="<<std::hex<<rp<<" io_to="<<wp<<std::dec<<"\n";
            for(std::uint64_t io=rp;io<wp;io+=4)std::cout<<"FIFO_WORD "<<std::hex<<io<<" "<<h.m.read(ea+io,4)<<std::dec<<"\n";
        }
        if(const auto& reject=h.proc.rsx_state_reject();reject)std::cout<<"RSX reject io="<<std::hex<<reject->io<<" method="<<reject->method<<" value="<<reject->value<<std::dec<<"\n";
    }

}
int main(int argc,char**argv){
    CHECK(argc==2||argc==3);const bool lbzx_replay=argc==3&&std::string_view(argv[2])=="--lbzx-replay";const bool vrefp=lbzx_replay||(argc==3&&std::string_view(argv[2])=="--vrefp-analytical");const bool pad_info=vrefp||(argc==3&&std::string_view(argv[2])=="--pad-info");const bool cror=pad_info||(argc==3&&std::string_view(argv[2])=="--cror");const bool mfocrf=cror||(argc==3&&std::string_view(argv[2])=="--mfocrf-defined-mask");const bool rsqrt=mfocrf||(argc==3&&std::string_view(argv[2])=="--rsqrt-analytical");const bool fmadds=rsqrt||(argc==3&&std::string_view(argv[2])=="--fmadds");const bool fmadd=fmadds||(argc==3&&std::string_view(argv[2])=="--fmadd");CHECK(argc==2||fmadd);std::ifstream in(argv[1],std::ios::binary);CHECK(in);
    std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};
    {Lv2Process p;CHECK(!p.enable_rsx_idle_barrier_model(255));CHECK(p.enable_rsx_clear_state());CHECK(!p.enable_rsx_idle_barrier_model(1)&&!p.enable_rsx_idle_barrier_model(256));}
    if(!fmadd)for(unsigned mode=0;mode<=20;++mode)direct(b,mode);
    actual(b,fmadd,fmadds,rsqrt,mfocrf,cror,pad_info,vrefp,lbzx_replay);
    std::cout<<"idle barrier checks="<<checks<<"\n";
}
