#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <array>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <iterator>
#include <stdexcept>
using namespace cellseed;
using U=std::uint64_t;
namespace {
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
std::vector<std::uint8_t> read(const char* path){
    std::ifstream in(path,std::ios::binary|std::ios::ate);require(bool(in),"cannot open external ELF");
    require(in.tellg()==234344,"external ELF size mismatch");
    std::vector<std::uint8_t> b(234344);in.seekg(0);
    require(bool(in.read(reinterpret_cast<char*>(b.data()),static_cast<std::streamsize>(b.size()))),"short ELF");
    require(in.peek()==std::char_traits<char>::eof(),"ELF changed while reading");
    return b;
}
void capture(const Memory& m,const Lv2Process& proc){
    if(!proc.gcm_first_segment()){std::cout<<"GCM no first-segment context, FIFO bytes=0\n";return;}
    const auto& g=*proc.gcm_first_segment();
    require(m.data_prefix(g.context,16,false)==16,"unreadable context");
    const auto begin=m.read(g.context,4),end=m.read(g.context+4,4),cur=m.read(g.context+8,4);
    constexpr U control=0x60100040;
    require(m.data_prefix(control,8,false)==8,"unreadable FIFO control");
    const auto put=m.read(control,4),get=m.read(control+4,4);
    std::cout<<"GCM io=0x"<<std::hex<<g.io<<" context=0x"<<g.context
             <<" begin=0x"<<begin<<" current=0x"<<cur<<" end=0x"<<end
             <<" PUT=0x"<<put<<" GET=0x"<<get<<std::dec<<" accepted_publications="<<proc.rsx_fifo_stats().publishes<<"\n";
    // Capture only the current bounded first segment; never consume it,
    // modify GET/PUT, infer publication, or follow jumps.
    require(begin<=cur && cur<=end && (begin%4)==0 && (cur%4)==0 && cur-begin<=GcmFirstSegment::segment_bytes,
            "context outside first segment capture");
    if(cur==begin){std::cout<<"FIFO bytes=0\n";return;}
    const auto bi=m.rsx_io_offset(begin),last=m.rsx_io_offset(cur-1);
    require(bi&&last&&U(*last)-*bi==cur-begin-1&&m.data_prefix(begin,cur-begin,false)==cur-begin,
            "FIFO contiguous mapping/permissions not proven");
    std::cout<<"FIFO_CAPTURE io_begin=0x"<<std::hex<<*bi<<" io_end=0x"<<U(*last)+1<<std::dec
        <<" bytes="<<cur-begin<<" published_prefix=";
    if(put>=*bi&&put<=U(*last)+1&&put%4==0)std::cout<<put-*bi;else std::cout<<"unknown";
    std::cout<<" (read-only)\n";
    for(U at=begin;at<cur;at+=4)
        std::cout<<"FIFO_WORD io=0x"<<std::hex<<U(*bi)+at-begin<<" word=0x"<<m.read(at,4)<<std::dec<<"\n";
}
}
int main(int argc,char** argv){
    try{
        require(argc==2||((argc>=3&&argc<=7)&&std::string_view(argv[2])=="--large-arena"&&
                (argc==3||std::string_view(argv[3])=="--debug-output")&&
                (argc<5||std::string_view(argv[4])=="--tiled-pitch")&&
                (argc<6||std::string_view(argv[5])=="--tile-info")&&
                (argc<7||std::string_view(argv[6])=="--bind-tile")),
                "usage: static1_guest_trace PINNED-ELF [--large-arena [--debug-output [--tiled-pitch [--tile-info [--bind-tile]]]]]");
        const bool large=argc>=3,debug=argc>=4,pitch=argc>=5,tile=argc>=6,bind=argc==7;
        const auto b=read(argv[1]);
        Memory m(1u<<25);auto e=load_elf(b,m,{false,true,true});
        require(bool(e),e.error.c_str());require(e.tls.has_value()&&e.process_parameters.has_value(),"missing actual TLS/process record");
        if(large)require(m.enable_large_user_arena(),"bounded large arena unavailable");
        const auto& params=*e.process_parameters;
        Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[7]=CellTls::thread;
        p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;
        Lv2Process proc(e.tls);require(bind?proc.enable_gcm_bind_tile():tile?proc.enable_gcm_tile_info():pitch?proc.enable_gcm_tiled_pitch():debug?proc.enable_gcm_debug_output():proc.enable_flip_append(),"capture-only profile unavailable");
        const auto error=proc.imports().bind(b,m,true);require(error.empty(),error.c_str());
        require(m.map_main_stack(params.primary_stacksize),"explicit primary stack unavailable");
        p.gpr[1]=Memory::initial_sp;p.gpr[12]=params.malloc_pagesize;
        const std::array<std::string_view,1> args{"rsx_fp_static_test1.ppu.elf"};
        require(install_entry_arguments(p,m,args,{}),"cannot install actual guest argv");
        std::cout<<"PROCESS sdk=0x"<<std::hex<<params.sdk_version<<" version=0x"<<params.version
            <<" stack_begin=0x"<<m.main_stack_begin()<<" stack_top=0x"<<Memory::stack_end
            <<" page=0x"<<params.malloc_pagesize<<" entry=0x"<<e.entry<<" toc=0x"<<e.toc<<std::dec
            <<" stack_bytes="<<params.primary_stacksize<<" prio="<<params.primary_prio
            <<" (single-thread profile, no scheduler priority semantics) imports_bound="<<proc.imports().count()
            <<" arena_bytes="<<m.user_memory_size().total<<"\n";
        U retired=0;Lv2Result r{};
        unsigned events=0;
        constexpr U budget=100000;
        while(retired<budget){
            const auto* imp=proc.imports().at_trap(p.pc);
            std::uint32_t opcode=0;
            const bool syscall=!imp&&m.fetch32(p.pc,opcode)&&opcode==0x44000002;
            if(imp||syscall){
                require(events<1024,"bounded trace event limit");
                ++events;
                std::cout<<"NATURAL "<<(imp?"import ":"syscall ");
                if(imp)std::cout<<imp->library<<":0x"<<std::hex<<imp->nid;
                else std::cout<<std::hex<<p.gpr[11];
                std::cout<<" pc=0x"<<p.pc<<" r3=0x"<<p.gpr[3]<<" r4=0x"<<p.gpr[4]<<" r5=0x"<<p.gpr[5]<<" r6=0x"<<p.gpr[6]
                    <<std::dec<<" after="<<retired<<"\n";
            }
            if(tile&&imp&&imp->gcm_tile_info()){
                std::cout<<"GCM_TILE_ARGS"<<std::hex;
                for(unsigned i=3;i<=10;++i)std::cout<<" r"<<std::dec<<i<<"=0x"<<std::hex<<p.gpr[i];
                std::cout<<std::dec<<'\n';
            }
            const auto syscall_number=syscall?p.gpr[11]:0;
            const auto output_address=syscall_number==348?p.gpr[5]:0;
            r=proc.run(p,m,1);retired+=r.cpu.retired;
            if(imp||syscall)std::cout<<"NATURAL result r3=0x"<<std::hex<<p.gpr[3]<<std::dec
                <<" stop="<<name(r.cpu.reason)<<" after="<<retired<<'\n';
            if(syscall_number==348 && r.cpu.reason==Stop::budget && p.gpr[3]==0){
                require(m.data_prefix(output_address,4,false)==4,"allocation output no longer readable");
                std::cout<<"NATURAL allocated EA=0x"<<std::hex<<m.read(output_address,4)<<std::dec<<" after="<<retired<<'\n';
            }
            if(r.cpu.reason!=Stop::budget)break;
            require(r.cpu.retired==1,"unexpected step retirement");
        }
        const auto* blocked=proc.imports().at_trap(r.cpu.pc);
        std::cout<<"NATURAL stop="<<name(r.cpu.reason)<<" pc=0x"<<std::hex<<r.cpu.pc<<" opcode=0x"<<r.cpu.opcode<<std::dec
            <<" retired="<<retired<<" imports="<<proc.import_calls()<<" tty="<<proc.tty().size()<<"\n";
        const auto size=m.user_memory_size();
        std::cout<<"USER_ARENA total="<<size.total<<" available="<<size.available<<"\n";
        if(tile&&blocked&&blocked->library=="cellGcmSys"&&blocked->nid==0xbd100dbc){
            std::cout<<"GCM_TILE_ARGS"<<std::hex;
            for(unsigned i=3;i<=10;++i)std::cout<<" r"<<std::dec<<i<<"=0x"<<std::hex<<p.gpr[i];
            std::cout<<std::dec<<'\n';
        }
        if(blocked)std::cout<<"BLOCKED_IMPORT "<<blocked->library<<":0x"<<std::hex<<blocked->nid<<std::dec<<"\n";
        std::cout<<"TTY_HEX "<<std::hex<<std::setfill('0');
        for(const auto item:proc.tty())std::cout<<std::setw(2)<<unsigned(item.channel)<<std::setw(2)<<unsigned(item.value);
        std::cout<<std::dec<<'\n';
        if(const auto& state=proc.gcm_debug_output())
            std::cout<<"GCM_DEBUG wire="<<unsigned(state->wire_level)<<" named_level="<<unsigned(state->wire_level)-1
                <<" requests="<<state->requests<<" (metadata only)\n";
        if(const auto& state=proc.gcm_tile_info()){
            std::cout<<"GCM_TILE requests="<<state->requests<<(bind?" (descriptor metadata only)":" (unbound metadata only)")<<"\n";
            if(bind)std::cout<<"GCM_BIND_TILE requests="<<state->bind_requests<<" (bound-bit metadata only)\n";
            for(unsigned i=0;i<state->slots.size();++i)if(const auto& t=state->slots[i]){
                std::cout<<"GCM_TILE index="<<i<<" location="<<unsigned(t->location)<<" offset=0x"<<std::hex<<t->offset
                    <<" size=0x"<<t->size<<" pitch=0x"<<t->pitch<<std::dec<<" comp="<<unsigned(t->comp)
                    <<" base="<<t->base<<" bank="<<unsigned(t->bank)<<(state->bound[i]?" bound":" unbound")<<"\n";
            }
        }
        capture(m,proc);
        std::cout<<"No renderer invoked; no frame claim.\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"static1 trace: "<<e.what()<<'\n';return 2;}
}
