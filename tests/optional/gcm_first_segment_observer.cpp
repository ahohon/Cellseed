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
int main(int argc,char** argv){
    CHECK(argc==3);
    const std::string mode=argv[2];
    CHECK(mode=="--primitives-legacy" || mode=="--primitives-first" || mode=="--fixture" || mode=="--fixture-invalid");
    std::ifstream in(argv[1],std::ios::binary);
    CHECK(in);
    std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    if(mode.starts_with("--primitives"))CHECK(b.size()==196632);
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e && e.tls);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[7]=CellTls::thread;
    p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;
    Lv2Process proc(e.tls);
    if(mode!="--primitives-legacy")CHECK(proc.enable_gcm_first_segment());
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());
    p.gpr[1]=Memory::initial_sp;p.gpr[12]=0x100000;
    const std::array<std::string_view,1> args{mode.starts_with("--primitives")?"primitives.ppu.elf":"gcm-first.elf"};
    CHECK(install_entry_arguments(p,m,args,{}));
    U total=0;Lv2Result r{};
    bool gcm_seen=false,gcm_returned=false;
    U output=0,old_output=0;
    while(total<12000){
        // Read-only observation of the original guest execution. No modified
        // PC, register, memory, or import state after validated startup.
        const auto* imp=proc.imports().at_trap(p.pc);
        const bool initializing=imp && imp->library=="cellGcmSys" && imp->nid==0x15bae46b;
        if(initializing){
            CHECK(!gcm_seen);gcm_seen=true;
            output=p.gpr[3];old_output=m.valid_output(output,4)?m.read(output,4):0;
            std::cout<<"NATURAL before GCM sc pc=0x"<<std::hex<<p.pc<<" out=0x"<<output<<" output_before=0x"<<old_output
                     <<" cmd=0x"<<p.gpr[4]<<" size=0x"<<p.gpr[5]<<" ea=0x"<<p.gpr[6]<<std::dec<<" after="<<total<<'\n';
        }
        r=proc.run(p,m,1);total+=r.cpu.retired;
        if(initializing && proc.gcm_first_segment()) {
            const auto& g=*proc.gcm_first_segment();
            gcm_returned=true;
            CHECK(r.cpu.reason==Stop::budget && r.cpu.retired==1 && p.gpr[3]==0);
            CHECK(m.read(output,4)==g.context && m.read(g.context,4)==g.io+0x1000 && m.read(g.context+4,4)==g.io+0x7ffc);
            CHECK(m.read(g.context+8,4)==g.io+0x1000 && m.read(g.context+12,4)==g.callback);
            CHECK(m.read(g.callback,4)==g.callback+8 && m.read(g.callback+4,4)==0 && m.read(g.callback+8,4)==0x44000002);
            CHECK(m.rsx_local_size()==g.local_bytes && g.local_bytes==0x0f900000);
            CHECK(m.has_rsx_context() && m.has_rsx_device() && m.read(Memory::rsx_context_base+0x40,4)==0x1000);
            CHECK(m.read(Memory::rsx_context_base+0x44,4)==0x1000 && m.read(Memory::rsx_context_base+0x48,4)==0xffffffff);
            CHECK(m.rsx_io_offset(g.io)==0u && m.rsx_io_offset(g.io+g.io_bytes-1)==g.io_bytes-1);
            CHECK(m.read_rsx_io_word(0x1000)==m.read(g.io+0x1000,4));
            const auto first=g.io>>20,count=g.io_bytes>>20;
            for(unsigned i=0;i<3072;++i)CHECK(m.read(g.offset_table+2*i,2)==(i>=first && i<first+count?i-first:UINT16_MAX));
            for(unsigned i=0;i<512;++i)CHECK(m.read(g.offset_table+2*(3072+i),2)==(i<count?first+i:UINT16_MAX));
            std::uint32_t opcode=0;
            CHECK(!m.fetch32(g.context,opcode) && !m.fetch32(Memory::rsx_local_base,opcode));
            std::cout<<"NATURAL GCM first-segment return r3=0x"<<std::hex<<p.gpr[3]<<" output_after=0x"<<m.read(output,4)
                     <<" return_pc=0x"<<p.pc<<" local_bytes=0x"<<m.rsx_local_size()<<std::dec<<" after="<<total<<" no_irq=1 frame=0\n";
        }
        if(r.cpu.reason!=Stop::budget)break;
        CHECK(r.cpu.retired==1);
    }
    const auto* stop=proc.imports().at_trap(r.cpu.pc);
    std::cout<<"NATURAL stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<r.cpu.opcode<<std::dec
             <<" retired="<<total<<" imports="<<proc.import_calls()<<" publications="<<proc.rsx_fifo_stats().publishes;
    if(stop)std::cout<<" import="<<stop->library<<":0x"<<std::hex<<stop->nid<<std::dec;
    std::cout<<'\n';
    CHECK(gcm_seen);
    if(mode=="--primitives-legacy"){
        CHECK(!gcm_returned && r.cpu.reason==Stop::unhandled_import && stop && stop->nid==0x15bae46b);
        CHECK(m.read(output,4)==old_output && !m.rsx_local_size() && !m.has_rsx_context());
    }else if(mode=="--primitives-first"){
        CHECK(gcm_returned && r.cpu.reason==Stop::unhandled_import && stop &&
            stop->library=="cellSysutil" && stop->nid==0x887572d5);
        CHECK(proc.rsx_fifo_stats().publishes==0 && proc.tty().empty());
    }else if(mode=="--fixture"){
        CHECK(gcm_returned && r.cpu.reason==Stop::guest_exit && r.exit_status==0 && proc.rsx_fifo_stats().set_refs==1);
        CHECK(!m.rsx_local_size() && !m.has_rsx_context() && !m.has_rsx_device());
    }else{
        CHECK(!gcm_returned && r.cpu.reason==Stop::model_limit && stop && stop->nid==0x15bae46b);
        CHECK(m.read(output,4)==old_output && !m.rsx_local_size() && !m.has_rsx_context() && !m.has_rsx_device());
    }
    std::cout<<"checks="<<checks<<'\n';
}
