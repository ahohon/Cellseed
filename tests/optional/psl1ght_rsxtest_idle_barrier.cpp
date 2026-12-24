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
unsigned two_preflight_calls=0;
bool two_preflight_refuse(const RsxIndexedDraw&,std::span<std::uint8_t>,std::span<std::uint8_t>,RsxIndexedRenderOutcome&) noexcept {++two_preflight_calls;return false;}
void actual(const std::vector<std::uint8_t>& b,bool fmadd,bool fmadds,bool rsqrt,bool mfocrf,bool cror,bool pad_info,bool vrefp,bool lbzx_replay,bool shade=false,bool front=false,bool descriptor=false,bool cache=false,bool texdesc=false,bool generic_clear=false,bool depth_control=false,bool viewport_clips=false,bool inline_transfer=false,bool bind64=false,bool indexed=false,bool two_preflight=false,bool font_preflight=false,bool reference_init=false){
    Harness h(b,true,true,true,true,true,255,pad_info);if(shade)CHECK(h.proc.enable_rsx_shade_model_metadata());if(front)CHECK(h.proc.enable_rsx_front_face_metadata());if(descriptor)CHECK(h.proc.enable_rsx_xrgb_descriptor_metadata());if(cache)CHECK(h.proc.enable_rsx_texture_cache_metadata());if(texdesc)CHECK(h.proc.enable_rsx_texture_descriptor_metadata());if(generic_clear)CHECK(h.proc.enable_generic_xrgb_preserve_clear());if(depth_control)CHECK(h.proc.enable_rsx_depth_control_metadata());if(viewport_clips)CHECK(h.proc.enable_rsx_viewport_clip_metadata());if(inline_transfer)CHECK(h.proc.enable_rsx_inline_literal_transfer());if(bind64)CHECK(h.proc.enable_rsx_fragment_bind64_metadata());if(indexed)CHECK(h.proc.enable_rsx_indexed_metadata());if(two_preflight)CHECK(h.proc.enable_rsx_indexed_renderer(two_preflight_refuse,2));if(font_preflight)CHECK(h.proc.enable_rsx_font_metadata());if(reference_init)CHECK(h.proc.enable_rsx_reference_init_ideal_rne());if(rsqrt)CHECK(h.p.enable_analytical_vrsqrte()&&!h.p.uncalibrated_vrsqrte_used());if(mfocrf)CHECK(h.p.enable_mfocrf_defined_mask()&&!h.p.mfocrf_undefined_representative_used());if(vrefp)CHECK(h.p.enable_analytical_vrefp()&&!h.p.uncalibrated_vrefp_used());std::uint64_t retired=0;Lv2Result r{};
    std::array<std::uint32_t,1024> before{};bool saw_put=false,commit=false,saw_poll=false,pre_fmadd=false,pre_fmadds=false;unsigned fmadd_count=0,fmadds_count=0,rsqrt_count=0,mfocrf_count=0,consumer_count=0,cror_count=0;bool pre_cror=false;unsigned pad_init_count=0,pad_info_count=0,vrefp_count=0,import_witnesses=0;bool pre_lbzx=false;unsigned lbzx_count=0;std::array<std::uint32_t,815> second_before{};std::array<std::uint32_t,1024> second_labels{};bool saw_second=false;
    // Actual source descriptor covers 1280*720 pixels at pitch5120.
    // Compare every eight-byte word in both active spans and 16-byte guards.
    constexpr std::array<std::uint64_t,2> actual_bases{Memory::rsx_local_base+0xf57afc0ull,Memory::rsx_local_base+0xee72f40ull};
    constexpr std::uint64_t actual_span=1280ull*720*4,guard=16;
    std::array<std::vector<std::uint64_t>,2> actual_backing;
    constexpr std::uint64_t texture_base=Memory::rsx_local_base+0xee62c00ull,texture_span=128ull*128*4;
    std::vector<std::uint64_t> texture_backing;
    constexpr std::uint64_t fp_base=Memory::rsx_local_base+0xee72c80ull,fp_span=640;
    std::array<std::uint32_t,(fp_span+2*guard)/4> fp_backing{};
    constexpr std::array<std::uint64_t,2> sphere_bases{Memory::rsx_local_base+0xee46280ull,Memory::rsx_local_base+0xee49300ull};
    constexpr std::array<std::uint64_t,2> sphere_spans{6144ull*2,1058ull*48};
    std::array<std::vector<std::uint64_t>,2> sphere_backing;
    constexpr std::array<std::uint64_t,2> torus_bases{Memory::rsx_local_base+0xee36580ull,Memory::rsx_local_base+0xee39600ull};
    constexpr std::array<std::uint64_t,2> torus_spans{6144ull*2,1089ull*48};
    std::array<std::vector<std::uint64_t>,2> torus_backing;
    constexpr std::array<std::uint64_t,5> font_bases{Memory::rsx_local_base+0xee62b80ull,Memory::rsx_local_base+0xee5eb00ull,Memory::rsx_local_base+0xee5ba80ull,Memory::rsx_local_base+0xee59a00ull,Memory::rsx_local_base+0xee55980ull};
    constexpr std::array<std::uint64_t,5> font_spans{80,16384,192,128,256};
    std::array<std::vector<std::uint64_t>,5> font_backing;
    for(unsigned i=0;i<10000000;++i){
        std::uint32_t opcode=0;bool fetch=h.m.fetch32(h.p.pc,opcode);
        const auto pc=h.p.pc;
        const bool actual_put=pc==0x1afb8 && !saw_put;
        const bool second_put=lbzx_replay&&pc==0x1afb8&&saw_put;
        if(second_put){
            CHECK(!saw_second&&fetch&&opcode==0x913f0000&&h.p.gpr[9]==0x1cec&&h.p.gpr[31]==put&&h.m.read(put,4)==0x1030&&h.m.read(put+4,4)==0x1030&&h.proc.rsx_fifo_stats().publishes==1);
            for(unsigned k=0;k<second_before.size();++k)second_before[k]=static_cast<std::uint32_t>(h.m.read(ea+0x1030+4*k,4));
            if(descriptor){
                // FIFO source witness, not a guessed target location.
                CHECK(second_before[(0x10f8-0x1030)/4]==0x00180208 && second_before[(0x10fc-0x1030)/4]==0x090a0145 &&
                    second_before[(0x1104-0x1030)/4]==0xf57afc0 && second_before[(0x1108-0x1030)/4]==0xee72f40);
                for(unsigned j=0;j<2;++j){const auto at=actual_bases[j]-guard,n=actual_span+2*guard;
                    CHECK(h.m.data_prefix(at,n,false)==n&&h.m.data_prefix(at,n,true)==n);
                    actual_backing[j].reserve(static_cast<std::size_t>(n/8));
                    for(std::uint64_t off=0;off<n;off+=8)actual_backing[j].push_back(h.m.read(at+off,8));
                }
            }
            if(texdesc){
                CHECK(second_before[(0x1200-0x1030)/4]==0x00081a00&&second_before[(0x1204-0x1030)/4]==0xee62c00&&
                      second_before[(0x1208-0x1030)/4]==0x1a529&&second_before[(0x1218-0x1030)/4]==0x800080&&
                      second_before[(0x1220-0x1030)/4]==0x100200);
                CHECK(h.m.data_prefix(texture_base-guard,texture_span+2*guard,false)==texture_span+2*guard);
                texture_backing.reserve(static_cast<std::size_t>((texture_span+2*guard)/8));
                for(std::uint64_t off=0;off<texture_span+2*guard;off+=8)texture_backing.push_back(h.m.read(texture_base-guard+off,8));
            }
            if(inline_transfer){
                CHECK(second_before[(0x1670-0x1030)/4]==0x000408e4&&second_before[(0x1674-0x1030)/4]==0xee72c81);
                CHECK(h.m.data_prefix(fp_base-guard,fp_span+2*guard,false)==fp_span+2*guard&&h.m.data_prefix(fp_base-guard,fp_span+2*guard,true)==fp_span+2*guard);
                for(std::size_t k=0;k<fp_backing.size();++k){fp_backing[k]=static_cast<std::uint32_t>(h.m.read(fp_base-guard+4*k,4));std::cout<<"FP_WORD "<<std::hex<<fp_base-guard+4*k<<" "<<fp_backing[k]<<std::dec<<"\n";}
            }
            if(indexed){
                CHECK(second_before[(0x16a8-0x1030)/4]==0x0008181c&&second_before[(0x16ac-0x1030)/4]==0xee46280&&second_before[(0x16b0-0x1030)/4]==0x10);
                for(unsigned z=0;z<2;++z){const auto at=sphere_bases[z]-guard,n=sphere_spans[z]+2*guard;
                    CHECK(h.m.data_prefix(at,n,false)==n);sphere_backing[z].reserve(n/8);
                    for(std::uint64_t off=0;off<n;off+=8)sphere_backing[z].push_back(h.m.read(at+off,8));}
            }
            if(two_preflight)for(unsigned z=0;z<2;++z){const auto at=torus_bases[z]-guard,n=torus_spans[z]+2*guard;
                CHECK(h.m.data_prefix(at,n,false)==n);for(std::uint64_t off=0;off<n;off+=8)torus_backing[z].push_back(h.m.read(at+off,8));}
            if(font_preflight)for(unsigned z=0;z<font_bases.size();++z){const auto at=font_bases[z]-guard,n=font_spans[z]+2*guard;
                CHECK(h.m.data_prefix(at,n,false)==n);for(std::uint64_t off=0;off<n;off+=8)font_backing[z].push_back(h.m.read(at+off,8));}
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
            const auto& reject=h.proc.rsx_state_reject();CHECK(reject);
            if(two_preflight){
                std::cout<<"actual two-scope preflight refusal io="<<std::hex<<reject->io<<" method="<<reject->method<<" value="<<reject->value<<std::dec<<"\n";
                if(font_preflight){CHECK(reject->io==0x1ca4&&reject->method==0x1808&&reject->value==8&&reject->staged_font_metadata);
                    const auto& f=*reject->staged_font_metadata;
                    CHECK(f.blend_src==0x03020302u&&f.blend_dst==0x03030303u&&f.blend_equation==0x80068006u&&f.blend==1u&&f.logic==0u&&f.depth==0u&&f.vertices==16&&f.quads==4&&f.validated_stage==4);
                    for(unsigned z=0;z<font_bases.size();++z)for(std::size_t k=0;k<font_backing[z].size();++k)CHECK(h.m.read(font_bases[z]-guard+8*k,8)==font_backing[z][k]);
                    std::cout<<"actual original font blend/B8/VP/FP/arrays metadata staged; true QUADS refused, font backing unchanged\n";
                }else CHECK(reject->io==0x1b8c&&reject->method==0x314&&!two_preflight_calls&&!h.proc.rsx_indexed_bridge_stats()->committed_draws);
                if(font_preflight)CHECK(!two_preflight_calls&&!h.proc.rsx_indexed_bridge_stats()->committed_draws);
                CHECK(second_before[(0x1b8c-0x1030)/4]==0x00080314&&second_before[(0x1b90-0x1030)/4]==0x03020302&&second_before[(0x1b94-0x1030)/4]==0x03030303);
                std::cout<<"actual untouched font packet head=80314 source=3020302 destination=3030303 (reject value not decoded)\n";
                CHECK(reject->staged_inline_literal_transfers==14&&reject->staged_inline_literal_words==38&&!h.proc.rsx_inline_literal_model()->committed_transfers);
                CHECK(reject->staged_indexed_metadata);const auto& ix=*reject->staged_indexed_metadata;
                CHECK(ix.candidate_count==6144&&ix.candidate_ranges==24&&ix.candidate_min==0&&ix.candidate_max==1088&&ix.attribute_mask==0x105&&ix.index_offset==0xee36580);
                // No reset defaults invented: real guest has not explicitly written six disabled toggles.
                if(reference_init){
                    CHECK(ix.reference_init && h.proc.rsx_indexed_metadata()->reference_init);
                    const auto& q=*ix.reference_init;const auto& committed=*h.proc.rsx_indexed_metadata()->reference_init;
                    CHECK(q.context_id==committed.context_id&&q.raw[6]==1&&q.raw[7]==0&&q.uncalibrated_reference_init&&q.uncalibrated_dither_quantization);
                    CHECK(q.raw[1]==1&&q.raw[3]==0&&q.origin[1]==RsxToggleOrigin::guest_packet&&q.origin[3]==RsxToggleOrigin::guest_packet);
                    CHECK(!committed.uncalibrated_reference_init&&!committed.uncalibrated_dither_quantization&&committed.raw[6]==1u);
                    for(unsigned k=0;k<8;++k)CHECK(committed.origin[k]==RsxToggleOrigin::reference_init);
                    for(unsigned k=0;k<6;++k)CHECK(ix.disable_toggles[k]==(k==1u?1u:0u)&&h.proc.rsx_indexed_metadata()->disable_toggles[k]==0u);
                    CHECK(!h.proc.rsx_indexed_metadata()->packets&&!h.proc.rsx_indexed_metadata()->writes);
                    const auto tail=[&](unsigned io){return second_before[(io-0x1030)/4];};
                    CHECK(tail(0x1cbc)==0x00041710u&&tail(0x1cc0)==0u);
                    for(unsigned io:{0x1cc4u,0x1cccu,0x1cd4u})CHECK(tail(io)==0x00041714u&&tail(io+4)==0u);
                    CHECK(tail(0x1cdc)==0x00041d6cu&&tail(0x1ce0)==0xfe0u&&tail(0x1ce4)==0x00041d70u&&tail(0x1ce8)==0x10000u);
                    const auto value=tail(0x1ce8);const auto decoded=(value&0xff00ff00u)|((value>>16)&0xffu)|((value&0xffu)<<16);
                    CHECK(tail(0x1ce0)/16u==254u&&decoded==1u&&second_labels[254u*4u]!=1u);
                    CHECK(labels(h.m)[254u*4u]==second_labels[254u*4u]);
                    std::cout<<"actual queued tail: slot254 release1 after font/invalidation, not yet committed or a display flip\n";
                    std::cout<<"staged reference init/ideal-RNE uncertainty, raw dither=1, explicit font transitions, committed metadata untouched; no synthetic packets or live draw\n";
                }else for(const auto& toggle:ix.disable_toggles)CHECK(!toggle);
                for(unsigned z=0;z<2;++z){for(std::size_t k=0;k<actual_backing[z].size();++k)CHECK(h.m.read(actual_bases[z]-guard+8*k,8)==actual_backing[z][k]);
                    for(std::size_t k=0;k<sphere_backing[z].size();++k)CHECK(h.m.read(sphere_bases[z]-guard+8*k,8)==sphere_backing[z][k]);
                    for(std::size_t k=0;k<torus_backing[z].size();++k)CHECK(h.m.read(torus_bases[z]-guard+8*k,8)==torus_backing[z][k]);}
                for(std::size_t k=0;k<texture_backing.size();++k)CHECK(h.m.read(texture_base-guard+8*k,8)==texture_backing[k]);
                for(std::size_t k=0;k<fp_backing.size();++k)CHECK(h.m.read(fp_base-guard+4*k,4)==fp_backing[k]);
                CHECK(!h.proc.rsx_indexed_metadata()->candidate_count&&!h.proc.rsx_fragment_binding()->metadata_complete);
                std::cout<<"original complete PUT refused at "<<(font_preflight?"actual font QUADS":"actual font blend")<<"; two preflight scopes only, 14 transfers38 words staged; no draw callback, no pixel or literal commit; "<<(reference_init?"reference policy staged only":"original toggles unknown")<<"\n";
                return;
            }
            if(!shade)CHECK(reject->io==0x10bc&&reject->method==0x368&&reject->value==0x1d01);else if(!front)CHECK(reject->io==0x10cc&&reject->method==0x1834&&reject->value==0x901&&reject->staged_packets==9&&reject->staged_writes==25&&!reject->staged_color_pixels&&!reject->staged_depth_pixels&&!h.proc.rsx_raster_state()->shade_model);else if(!descriptor)CHECK(reject->io==0x10f8&&reject->method==0x208&&reject->value==0x90a0145&&reject->staged_packets==10&&reject->staged_writes==26&&reject->staged_surface_packets==4&&!reject->staged_color_pixels&&!reject->staged_depth_pixels&&!h.proc.rsx_raster_state()->front_face&&!h.proc.rsx_raster_state()->shade_model);
            else {
                if(!cache)CHECK(reject->io==0x11f8&&reject->method==0x1fd8&&reject->value==1&&reject->staged_packets==20&&reject->staged_writes==52);
                else if(!texdesc)CHECK(reject->io==0x1200&&reject->method==0x1a00&&reject->value==0xee62c00&&reject->staged_packets==21&&reject->staged_writes==53&&reject->staged_fragment_texture_generation==1&&!reject->staged_vertex_texture_generation&&
                           !h.proc.rsx_raster_state()->fragment_texture_invalidation_generation&&!h.proc.rsx_raster_state()->vertex_texture_invalidation_generation);
                else {
                    if(!generic_clear)CHECK(reject->io==0x124c&&reject->method==0x1d94&&reject->value==0xf3);
                    else {
                        if(!depth_control)CHECK(reject->io==0x125c&&reject->method==0x1d78&&reject->value==0x10);
                        else {
                            CHECK(reject->staged_z_min_max_control==0x10&&!h.proc.rsx_raster_state()->z_min_max_control);
                            if(!viewport_clips)CHECK(reject->io==0x1264&&reject->method==0x2c0&&reject->value==0x04ff0000&&!reject->staged_viewport_clip_count);
                            else {
                                if(!inline_transfer)CHECK(reject->io==0x14b8&&reject->method==0x6188&&reject->value==0xfeed0000);
                                else {
                                    if(bind64){
                                        if(indexed){
                                            CHECK(reject->io==0x16b4&&reject->method==0x1808&&reject->value==5);
                                            CHECK(reject->staged_indexed_metadata);const auto& ix=*reject->staged_indexed_metadata;
                                            CHECK(ix.clip_planes==0&&ix.cache_generation==1&&ix.index_offset==0xee46280&&ix.index_dma==0x10&&ix.packets==3&&ix.writes==4);
                                            CHECK(ix.candidate_count==6144&&ix.candidate_ranges==24&&ix.candidate_min==0&&ix.candidate_max==1057&&ix.attribute_mask==0x105);
                                            for(unsigned z=0;z<2;++z)for(std::size_t k=0;k<sphere_backing[z].size();++k)CHECK(h.m.read(sphere_bases[z]-guard+8*k,8)==sphere_backing[z][k]);
                                            std::cout<<"actual sphere index+vertex backing guards unchanged bytes="<<sphere_spans[0]+sphere_spans[1]+4*guard<<"\n";
                                            const auto& c=*h.proc.rsx_indexed_metadata();CHECK(!c.clip_planes&&!c.cache_generation&&!c.index_offset&&!c.index_dma&&!c.packets&&!c.writes&&!c.candidate_count);
                                            std::cout<<"actual indexed metadata staged local U16 6144 indices range0..1057 mask0x105, BEGIN refused, committed0\n";
                                        }else CHECK(reject->io==0x1698&&reject->method==0x1478&&reject->value==0);
                                        CHECK(reject->staged_fragment_packets==5&&reject->staged_fragment_writes==5);
                                        CHECK(reject->staged_fragment_metadata);const auto& bound=*reject->staged_fragment_metadata;
                                        CHECK(bound.address==0xee72c81&&bound.local_offset==0xee72c80&&bound.control==0x04000440&&bound.program_bytes==640&&bound.required_temporaries==4&&bound.declared_temporaries==4&&bound.required_texcoords==7&&bound.metadata_complete);
                                        CHECK(bound.texcoord_controls[0]==0&&bound.texcoord_controls[1]==0&&bound.texcoord_controls[2]==1);
                                        for(unsigned k=3;k<8;++k)CHECK(!bound.texcoord_controls[k]);
                                        std::cout<<"actual local64 FP binding staged: 640B, required/declared full temps4, texcoords0/0/1 slots0..2; no shader execution\n";
                                    }else CHECK(reject->io==0x1670&&reject->method==0x8e4&&reject->value==0xee72c81&&reject->staged_inline_literal_transfers==7&&reject->staged_inline_literal_words==19);
                                    if(bind64)CHECK(reject->staged_inline_literal_transfers==7&&reject->staged_inline_literal_words==19);
                                    const std::array<std::uint32_t,7> destinations{0x40,0x1f0,0x20,0xe0,0x1c0,0x180,0x230};
                                    const std::array<std::uint32_t,7> data_ios{0x14e4,0x1524,0x1564,0x15a4,0x15e4,0x161c,0x165c};
                                    for(unsigned z=0;z<destinations.size();++z){const auto& w=reject->staged_inline_literals[z];const auto n=z==4?1u:3u;
                                        CHECK(w.program_offset==0xee72c80&&w.program_bytes==640&&w.destination==0xee72c80+destinations[z]&&w.word_count==n);
                                        for(unsigned k=0;k<n;++k)CHECK(w.data[k]==second_before[(data_ios[z]-0x1030)/4+1+k]);
                                        for(unsigned k=n;k<4;++k)CHECK(!w.data[k]);
                                        std::cout<<"INLINE_LITERAL "<<std::hex<<w.destination<<" words="<<std::dec<<w.word_count;for(unsigned k=0;k<n;++k)std::cout<<" "<<std::hex<<w.data[k];std::cout<<std::dec<<"\n";
                                    }
                                    const auto& model=*h.proc.rsx_inline_literal_model();CHECK(!model.committed_transfers&&!model.committed_words);
                                    const auto& f=*h.proc.rsx_fragment_binding();CHECK(!f.address&&!f.control&&!f.local_offset&&!f.packets&&!f.writes);
                                    for(std::size_t k=0;k<fp_backing.size();++k)CHECK(h.m.read(fp_base-guard+4*k,4)==fp_backing[k]);
                                    std::cout<<"actual original FP 640B + guards672B unchanged; seven staged transfers19 raw words, committed0, "<<(bind64?"binding staged metadata only":"old bind strict refusal")<<"\n";
                                }
                                CHECK(reject->staged_viewport_clip_count==8&&
                                      reject->staged_transform_packets==3&&reject->staged_transform_writes==50&&reject->staged_uploaded_vp_instructions==12&&
                                      reject->staged_parameter_packets==12&&reject->staged_parameter_writes==48&&reject->staged_uploaded_constant_vectors==9&&
                                      reject->staged_vertex_packets==6&&reject->staged_vertex_writes==6);
                                for(unsigned slot=0;slot<8;++slot){const auto j=(0x1264+12*slot-0x1030)/4;CHECK(second_before[j]==0x000802c0+8*slot&&second_before[j+1]==0x04ff0000&&second_before[j+2]==0x02cf0000&&!h.proc.rsx_raster_state()->viewport_clips[slot]);}
                                const auto& vp=*h.proc.rsx_transform_state();CHECK(!vp.packets&&!vp.writes&&!vp.uploaded_instructions&&!vp.load&&!vp.start);for(const auto& inst:vp.program)CHECK(!inst);
                                const auto& params=*h.proc.rsx_shader_parameters();CHECK(!params.packets&&!params.writes&&!params.uploaded_constants&&!params.input_mask&&!params.output_mask&&!params.constant_load);for(const auto& c:params.constants)CHECK(!c);
                                const auto& vertices=*h.proc.rsx_vertex_arrays();CHECK(!vertices.packets&&!vertices.writes);for(const auto& a:vertices.attributes)CHECK(!a.format&&!a.offset);
                                std::cout<<"viewport clips staged8 committed0; VP program staged12 instructions packets3 writes50; shader params staged9 vectors packets12 writes48; vertex bindings staged6 packets, all committed0\n";
                            }
                            std::cout<<"depth control staged=0x10 committed=absent\n";
                        }
                        CHECK(reject->staged_clear_operations==1&&
                              reject->staged_generic_xrgb_clears==1&&reject->staged_generic_xrgb_rgb_pixels==921600&&reject->staged_generic_xrgb_depth_pixels==921600&&reject->staged_generic_xrgb_uncalibrated);
                        const auto& policy=*h.proc.rsx_generic_xrgb_clear_model();CHECK(!policy.committed_clears&&!policy.committed_rgb_pixels&&!policy.committed_depth_pixels&&!policy.raw_x_uncalibrated);
                        CHECK(!h.proc.rsx_clear_state()->clears&&!h.proc.rsx_clear_state()->color_pixels&&!h.proc.rsx_clear_state()->depth_pixels);
                        std::cout<<"generic preserve-X staged clears=1 RGB=921600 depth=921600 X=uncalibrated; committed clears=0 RGB=0 depth=0 no committed X taint\n";
                    }
                    CHECK(reject->staged_packets==(viewport_clips?31u:depth_control?23u:22u)&&reject->staged_writes==(viewport_clips?71u:depth_control?55u:54u)&&reject->staged_fragment_texture_generation==1&&!reject->staged_vertex_texture_generation&&
                          reject->staged_texture_packets==7&&reject->staged_texture_writes==8&&reject->staged_complete_textures==1);
                    const auto& tm=*h.proc.rsx_texture_metadata();CHECK(!tm.packets&&!tm.writes);
                    for(const auto& t:tm.slots)CHECK(!t.complete&&!t.offset);
                    for(std::size_t j=0;j<texture_backing.size();++j)CHECK(h.m.read(texture_base-guard+8*j,8)==texture_backing[j]);
                    std::cout<<"actual texture footprint plus guards unchanged bytes="<<texture_span+2*guard<<" staged_texture_packets="<<reject->staged_texture_packets<<" writes="<<reject->staged_texture_writes<<" complete="<<reject->staged_complete_textures<<" committed=0\n";
                }
                CHECK(reject->staged_surface_packets==11&&reject->staged_surface_writes==21&&reject->staged_surface_complete&&reject->staged_color_pixels==(generic_clear?921600u:0u)&&reject->staged_depth_pixels==(generic_clear?921600u:0u)&&!h.proc.rsx_surface_state()->complete && !h.proc.rsx_surface_state()->metadata_only_xrgb && !h.proc.rsx_surface_state()->format);
                for(unsigned j=0;j<2;++j){const auto at=actual_bases[j]-guard;
                    for(std::size_t k=0;k<actual_backing[j].size();++k)CHECK(h.m.read(at+8*k,8)==actual_backing[j][k]);
                }
                std::cout<<"actual local active color/depth and guards unchanged bytes="<<2*(actual_span+2*guard)<<"\n";
                if(cache)std::cout<<"cache metadata staged fragment="<<reject->staged_fragment_texture_generation<<" vertex="<<reject->staged_vertex_texture_generation<<" committed fragment=0 vertex=0\n";
            }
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
    CHECK(argc==2||argc==3);const bool reference_init=argc==3&&std::string_view(argv[2])=="--reference-init-font-preflight";const bool font_preflight=reference_init||(argc==3&&std::string_view(argv[2])=="--font-metadata");const bool two_preflight=font_preflight||(argc==3&&std::string_view(argv[2])=="--two-indexed-preflight");const bool indexed=two_preflight||(argc==3&&std::string_view(argv[2])=="--indexed-metadata");const bool bind64=indexed||(argc==3&&std::string_view(argv[2])=="--fragment-bind64-metadata");const bool inline_transfer=bind64||(argc==3&&std::string_view(argv[2])=="--inline-literal-transfer");const bool viewport_clips=inline_transfer||(argc==3&&std::string_view(argv[2])=="--viewport-clip-metadata");const bool depth_control=viewport_clips||(argc==3&&std::string_view(argv[2])=="--depth-control-metadata");const bool generic_clear=depth_control||(argc==3&&std::string_view(argv[2])=="--generic-xrgb-clear");const bool texdesc=generic_clear||(argc==3&&std::string_view(argv[2])=="--texture-descriptor-metadata");const bool cache=texdesc||(argc==3&&std::string_view(argv[2])=="--texture-cache-metadata");const bool descriptor=cache||(argc==3&&std::string_view(argv[2])=="--xrgb-descriptor-metadata");const bool front=descriptor||(argc==3&&std::string_view(argv[2])=="--front-face-metadata");const bool shade=front||(argc==3&&std::string_view(argv[2])=="--shade-metadata");const bool lbzx_replay=shade||(argc==3&&std::string_view(argv[2])=="--lbzx-replay");const bool vrefp=lbzx_replay||(argc==3&&std::string_view(argv[2])=="--vrefp-analytical");const bool pad_info=vrefp||(argc==3&&std::string_view(argv[2])=="--pad-info");const bool cror=pad_info||(argc==3&&std::string_view(argv[2])=="--cror");const bool mfocrf=cror||(argc==3&&std::string_view(argv[2])=="--mfocrf-defined-mask");const bool rsqrt=mfocrf||(argc==3&&std::string_view(argv[2])=="--rsqrt-analytical");const bool fmadds=rsqrt||(argc==3&&std::string_view(argv[2])=="--fmadds");const bool fmadd=fmadds||(argc==3&&std::string_view(argv[2])=="--fmadd");CHECK(argc==2||fmadd);std::ifstream in(argv[1],std::ios::binary);CHECK(in);
    std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};
    {Lv2Process p;CHECK(!p.enable_rsx_idle_barrier_model(255));CHECK(p.enable_rsx_clear_state());CHECK(!p.enable_rsx_idle_barrier_model(1)&&!p.enable_rsx_idle_barrier_model(256));}
    if(!fmadd)for(unsigned mode=0;mode<=20;++mode)direct(b,mode);
    actual(b,fmadd,fmadds,rsqrt,mfocrf,cror,pad_info,vrefp,lbzx_replay,shade,front,descriptor,cache,texdesc,generic_clear,depth_control,viewport_clips,inline_transfer,bind64,indexed,two_preflight,font_preflight,reference_init);
    std::cout<<"idle barrier checks="<<checks<<"\n";return 0;
}
