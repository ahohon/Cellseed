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
    Harness(const std::vector<std::uint8_t>& b,bool enable,bool actual,bool stack_stat,bool availability)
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
bool same_metadata(const VirtualVideoState& a,const VirtualVideoState& b){
    return a.resolution==b.resolution&&a.scan==b.scan&&a.conversion==b.conversion&&a.aspect==b.aspect&&
        a.format==b.format&&a.refresh==b.refresh&&a.pitch==b.pitch&&a.state_queries==b.state_queries&&
        a.configurations==b.configurations&&a.config_queries==b.config_queries;
}
void direct(const std::vector<std::uint8_t>& b){
    constexpr auto marker=Memory::initial_sp-0x80;
    constexpr std::array<unsigned,8> ids{1,2,4,5,10,11,12,13};
    Harness h(b,false,false,false,true);
    CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget && !h.proc.enable_virtual_video_availability());
    for(unsigned i=0;i<32;++i)h.m.write(marker+i,1,0x52+i);
    unsigned accepted=0;
    for(unsigned state=0;state<2;++state){
        if(state){
            const auto conf=marker+0x40;h.m.clear(conf,16);h.m.write(conf,1,1);h.m.write(conf+2,1,1);h.m.write(conf+12,4,7680);
            h.trap(0x0bae8772);h.p.gpr[3]=0;h.p.gpr[4]=conf;h.p.gpr[5]=0;h.p.gpr[6]=0;
            CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget && h.p.gpr[3]==0);
        }
        const auto before=*h.proc.virtual_video();
        CHECK(before.resolution==(state?1:2) && before.aspect==(state?1:2));
        for(unsigned output=0;output<2;++output)for(unsigned id:ids)for(unsigned aspect=0;aspect<3;++aspect){
            h.trap(0xa322db75);h.p.gpr[3]=output;h.p.gpr[4]=id;h.p.gpr[5]=aspect;h.p.gpr[6]=0;
            CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget &&
                h.p.gpr[3]==unsigned(output==0&&id==(state?1:2)&&(aspect==0||aspect==(state?1:2))));
            ++accepted;CHECK(same_metadata(*h.proc.virtual_video(),before) && h.proc.virtual_video()->availability_queries==accepted);
            for(unsigned k=0;k<32;++k)CHECK(h.m.read(marker+k,1)==0x52+k);
        }
    }
    for(unsigned i=0;i<8;++i){
        Harness bad(b,false,false,false,i!=0);
        CHECK(bad.proc.run(bad.p,bad.m,1).cpu.reason==Stop::budget);
        const auto before=*bad.proc.virtual_video();bad.trap(0xa322db75);
        bad.p.gpr[3]=0;bad.p.gpr[4]=2;bad.p.gpr[5]=0;bad.p.gpr[6]=0;
        if(i==1)bad.p.gpr[3]=2;
        if(i==2)bad.p.gpr[4]=0x81;
        if(i==3)bad.p.gpr[5]=3;
        if(i==4)bad.p.gpr[6]=1;
        if(i==5)bad.p.gpr[4]=0x100000002ull;
        if(i==6)bad.p.gpr[4]=3;
        Lv2Result stop{};
        if(i==7){auto foreign=bad.p;stop=bad.proc.run(foreign,bad.m,1);}
        else stop=bad.proc.run(bad.p,bad.m,1);
        CHECK(stop.cpu.reason==(i?Stop::model_limit:Stop::unhandled_import) &&
              same_metadata(*bad.proc.virtual_video(),before) && !bad.proc.virtual_video()->availability_queries);
    }
    std::cout<<"bounded virtual availability: "<<accepted<<" defined query combinations, 8 refusals\n";
}
void actual(const std::vector<std::uint8_t>& b,const char* capture){
    Harness h(b,true,true,true,true);std::uint64_t retired=0;Lv2Result r{};unsigned queries=0;
    std::array<std::uint32_t,4> label_before{};bool saw_put=false;
    for(unsigned i=0;i<100000;++i){
        auto imp=h.proc.imports().at_trap(h.p.pc);auto output=h.p.gpr[3],res=h.p.gpr[4],aspect=h.p.gpr[5],option=h.p.gpr[6];
        bool query=imp&&imp->nid==0xa322db75;
        if(h.p.pc==0x1afb8){
            CHECK(!saw_put && h.m.read(Memory::rsx_context_base+0x40,4)==0x1000);
            std::uint32_t opcode=0;CHECK(h.m.fetch32(h.p.pc,opcode)&&opcode==0x913f0000);
            for(unsigned j=0;j<4;++j)label_before[j]=static_cast<std::uint32_t>(h.m.read(0x60300ff0+4*j,4));
            saw_put=true;
        }
        r=h.proc.run(h.p,h.m,1);retired+=r.cpu.retired;
        if(query){
            CHECK(output==0&&aspect==0&&option==0&&r.cpu.reason==Stop::budget &&
                  ((queries==0&&res==13&&h.p.gpr[3]==0&&retired==7296)||
                   (queries==1&&res==2&&h.p.gpr[3]==1&&retired==7339)));
            ++queries;
        }
        if(query)std::cout<<"actual availability retired="<<retired<<" output="<<output<<" id="<<res<<" aspect="<<aspect<<" option="<<option<<" rc="<<h.p.gpr[3]<<" reason="<<int(r.cpu.reason)<<"\n";
        if(r.cpu.reason!=Stop::budget)break;
    }
    std::cout<<"actual retired="<<retired<<" imports="<<h.proc.import_calls()<<" reason="<<int(r.cpu.reason)<<" pc="<<std::hex<<r.cpu.pc<<" opcode="<<r.cpu.opcode<<" detail="<<r.cpu.detail<<std::dec<<" syscall="<<r.syscall<<"\n";
    if(auto imp=h.proc.imports().at_trap(r.cpu.pc))std::cout<<imp->library<<" nid="<<std::hex<<imp->nid<<std::dec<<"\n";
    for(unsigned i=3;i<13;++i)std::cout<<"r"<<std::dec<<i<<"="<<std::hex<<h.p.gpr[i]<<" ";
    std::cout<<std::dec<<"\n";
    constexpr auto control=Memory::rsx_context_base+0x40;
    const auto put=h.m.read(control,4),get=h.m.read(control+4,4),ref=h.m.read(control+8,4);
    std::cout<<"PUT=0x"<<std::hex<<put<<" GET=0x"<<get<<" REF=0x"<<ref<<std::dec<<" pubs="<<h.proc.rsx_fifo_stats().publishes<<"\n";
    if(h.proc.rsx_state_reject()){
        const auto st=*h.proc.rsx_state_reject();
        std::cout<<"reject io="<<std::hex<<st.io<<" method="<<st.method<<" value="<<st.value<<" header="<<st.header<<std::dec<<"\n";
    }
    CHECK(queries==2&&h.proc.virtual_video()->availability_queries==2&&h.proc.virtual_video()->resolution==2 &&
          h.proc.virtual_video()->pitch==5120&&h.proc.virtual_video()->configurations==1 &&
          h.proc.gcm_first_segment()&&retired==7673&&h.proc.import_calls()==59 &&
          r.cpu.reason==Stop::model_limit&&r.cpu.pc==0x1afb8&&r.cpu.opcode==0x913f0000 &&
          put==0x1030&&get==0x1000&&ref==UINT32_MAX&&!h.proc.rsx_fifo_stats().publishes);
    CHECK(h.proc.rsx_state_reject()&&h.proc.rsx_state_reject()->method==0x1d6c &&
          h.proc.rsx_state_reject()->value==0xff0&&h.proc.rsx_state_reject()->io==0x1000);
    constexpr std::array<std::uint32_t,12> expected{0x00041d6c,0xff0,0x00041d70,0x10000,
        0x00040064,0xff0,0x00040068,1,0x00041d6c,0xff0,0x00041d70,0x20000};
    std::ofstream out(capture,std::ios::binary);CHECK(out);
    for(auto at=get;at<put;at+=4){
        auto w=h.m.read_rsx_io_word(at);CHECK(w&&*w==expected[(at-get)/4]);
        for(unsigned shift:{24u,16u,8u,0u})out.put(static_cast<char>(*w>>shift));
        std::cout<<std::hex<<at<<":"<<*w<<"\n";
    }std::cout<<std::dec;
    CHECK(saw_put);
    std::cout<<"label255 unchanged words="<<std::hex;
    for(unsigned j=0;j<4;++j){
        CHECK(h.m.read(0x60300ff0+4*j,4)==label_before[j]);
        std::cout<<label_before[j]<<" ";
    }
    std::cout<<std::dec<<"\n";
    CHECK(out.good());
}
int main(int argc,char**argv){
    CHECK(argc==3);std::ifstream in(argv[1],std::ios::binary);CHECK(in);
    std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};
    direct(b);actual(b,argv[2]);
    std::cout<<"actual video availability checks="<<checks<<"\n";
}
