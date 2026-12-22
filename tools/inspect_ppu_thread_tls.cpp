// Owned-fixture proof only: isolated from Lv2Process and its single-main TLS,
// locks and wait state. One joinable worker with actual bounded TLS data, no general scheduling,
// devices, host I/O or general-purpose guest syscall surface.
#include "cellseed/elf.hpp"
#include "cellseed/prx_import.hpp"
#include <charconv>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace cellseed;
using U=std::uint64_t;
struct Pair {
    Memory mem{32u<<20};
    PrxImports imports;
    Ppu main,worker;
    enum class Child { absent,runnable,exited,reaped } child=Child::absent;
    U stack=0,join_out=0,exit_value=0;
    bool main_wait=false,choose_worker=false,done=false;
    U total=0,parent_steps=0,worker_steps=0,creates=0,joins=0,blocked_joins=0,exits=0;
    static constexpr U stack_size=4096,id=0x1000002;
    std::array<std::uint8_t,8> image{};
    U worker_tls_before=0,worker_tls_after=0,worker_bss_before=0,worker_bss_after=0;
    std::string_view stop="budget";
    bool create(){
        const auto& g=main.gpr;
        const U out=g[3],desc=g[4],arg=g[5],prio=g[6],sz=g[7],flags=g[8],name=g[9];
        // This is a fixed owned TLS fixture contract, not the public
        // Linux/PS3 priority scheduler or full sysPrxForUser implementation.
        if(child!=Child::absent || prio!=1500 || sz!=stack_size || flags!=1 ||
            out!=0x23020 || desc!=0x23038 || name!=0x23040 || !mem.valid_output(out,8) || (desc&7) || !desc || mem.data_prefix(desc,8,false)!=8 ||
            !name || mem.data_prefix(name,7,false)!=7 || !mem.nul_within(name,7))return false;
        U pc=mem.read(desc,4),toc=mem.read(desc+4,4);
        if(!imports.callback_target(pc) || pc!=0x18180 || toc!=0x2468)return false;
        // Atomically allocate guarded stack and private TLS from the pristine
        // ELF image, not the current main thread's mutated TLS.
        if(!mem.map_worker_thread(image,16))return false;
        stack=Memory::worker_stack_begin;
        worker_tls_before=mem.read(Memory::worker_tls_data,8);worker_bss_before=mem.read(Memory::worker_tls_data+8,8);
        if(worker_tls_before!=0x1234 || worker_bss_before || mem.read(Memory::worker_tls_base,8))throw std::runtime_error("worker TLS initialization");
        worker=Ppu{};worker.pc=pc;worker.gpr[1]=stack+stack_size-0x70;
        worker.gpr[2]=toc;worker.gpr[3]=arg;worker.gpr[13]=Memory::worker_tls_tp;
        // No synthetic return address: worker must execute explicit raw exit.
        child=Child::runnable;mem.write(out,8,id);main.gpr[3]=0;++creates;
        choose_worker=true;return true;
    }
    bool join(){
        if(main.gpr[3]!=id || (child!=Child::runnable && child!=Child::exited) ||
           main.gpr[4]!=0x23028 || !mem.valid_output(main.gpr[4],8))return false;
        join_out=main.gpr[4];
        if(child==Child::runnable){main_wait=true;++blocked_joins;return true;}
        return complete_join();
    }
    bool complete_join(){
        if(child!=Child::exited || !mem.valid_output(join_out,8) || !mem.free_worker_thread())return false;
        mem.write(join_out,8,exit_value);child=Child::reaped;main_wait=false;main.gpr[3]=0;++joins;return true;
    }
    void run(U budget){
        while(!done && total<budget){
            const bool cw=child==Child::runnable&&(main_wait||choose_worker);
            if(main_wait&&!cw){stop="model-limit";done=true;break;}
            Ppu& p=cw?worker:main;
            if(cw&&(p.gpr[1]<stack || p.gpr[1]>stack+stack_size-16)){stop="worker-stack";done=true;break;}
            auto r=p.step(mem);total+=r.retired;(cw?worker_steps:parent_steps)+=r.retired;
            choose_worker=!cw;
            if(r.reason==Stop::running)continue;
            if(r.reason!=Stop::syscall){stop=cw?"worker-fault":"parent-fault";done=true;break;}
            if(auto imp=imports.at_trap(r.pc)){
                if(cw || imp->nid!=0x24a1ea07 || imp->library!="sysPrxForUser" || !create()){stop="model-limit";done=true;}
            }else if(cw && p.gpr[11]==41){
                exit_value=p.gpr[3];worker_tls_after=mem.read(Memory::worker_tls_data,8);worker_bss_after=mem.read(Memory::worker_tls_data+8,8);child=Child::exited;++exits;
                if(main_wait && !complete_join()){stop="model-limit";done=true;}
            }else if(!cw && p.gpr[11]==44){
                if(!join()){stop="model-limit";done=true;}
            }else if(!cw && p.gpr[11]==3 && child==Child::reaped){
                stop=p.gpr[3]==0?"guest-exit":"guest-exit-nonzero";done=true;
            }else{stop="model-limit";done=true;}
        }
    }
};
int main(int argc,char** argv) try {
    if(argc!=3&&argc!=4)throw std::runtime_error("usage: inspect_ppu_thread_tls OWN_FIXTURE budget [slice]");
    U budget=0;std::string_view b=argv[2];auto parsed=std::from_chars(b.data(),b.data()+b.size(),budget);
    if(parsed.ec!=std::errc{}||parsed.ptr!=b.data()+b.size()||!budget||budget>100000)throw std::runtime_error("unsupported budget");
    U slice=budget;
    if(argc==4){std::string_view x=argv[3];auto res=std::from_chars(x.data(),x.data()+x.size(),slice);if(res.ec!=std::errc{}||res.ptr!=x.data()+x.size()||!slice||slice>budget)throw std::runtime_error("unsupported slice");}
    std::ifstream in(argv[1],std::ios::binary|std::ios::ate);if(!in||in.tellg()!=0xc18)throw std::runtime_error("own fixture size");
    std::vector<std::uint8_t> bytes(0xc18);in.seekg(0);if(!in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size())))throw std::runtime_error("read failed");
    // Existing compact loader validates PT_TLS and its backing PT_LOAD.
    Pair pair;const auto elf=load_elf(bytes,pair.mem,{.cell_thread=true});
    if(!elf||elf.entry!=0x18000||elf.toc!=0x1354||!elf.tls || elf.tls->va!=0x23050 || elf.tls->filesz!=8 || elf.tls->memsz!=16 || !pair.imports.bind(bytes,pair.mem,true).empty()||pair.imports.count()!=3||!pair.mem.map_main_stack())throw std::runtime_error("own compact TLS fixture load/import");
    for(std::size_t i=0;i<pair.image.size();++i)pair.image[i]=static_cast<std::uint8_t>(pair.mem.read(elf.tls->va+i,1));
    pair.mem.clear(CellTls::data-0x30,0x30);
    if(!pair.mem.copy_from(CellTls::data,pair.mem,elf.tls->va,8))throw std::runtime_error("main TLS image");
    pair.mem.clear(CellTls::data+8,8);
    pair.main.pc=elf.entry;pair.main.gpr[2]=elf.toc;pair.main.gpr[1]=Memory::initial_sp;pair.main.gpr[13]=CellTls::tp;
    if(pair.mem.read(CellTls::data,8)!=0x1234 || pair.mem.read(CellTls::data+8,8)||pair.mem.read(CellTls::data-0x30,8))throw std::runtime_error("main TLS initialization");
    while(!pair.done && pair.total<budget){
        const auto before=pair.total;
        pair.run(std::min(budget,before+slice));
        if(pair.total==before && !pair.done)throw std::runtime_error("no progress");
    }
    std::cout<<"stop="<<pair.stop<<" retired="<<pair.total<<" parent="<<pair.parent_steps<<" worker="<<pair.worker_steps<<" creates="<<pair.creates<<" joins="<<pair.joins<<" blocked_joins="<<pair.blocked_joins<<" exits="<<pair.exits<<"\n";
    std::cout<<"id=0x"<<std::hex<<pair.mem.read(0x23020,8)<<" join=0x"<<pair.mem.read(0x23028,8)<<" shared=0x"<<pair.mem.read(0x23030,8)<<" worker_stack=0x"<<pair.stack<<std::dec<<" stack_live="<<(pair.stack&&pair.mem.covers(pair.stack,1))<<"\n";
    std::uint32_t op=0;
    const auto stack_live=pair.stack&&pair.mem.covers(pair.stack,1);
    const bool guards=!pair.mem.covers(Memory::worker_stack_begin-1,1)&&!pair.mem.covers(Memory::worker_stack_end,1)&&!pair.mem.fetch32(Memory::worker_stack_begin,op)&&(!stack_live || !pair.mem.covers(Memory::worker_stack_end-4,8));
    std::cout<<"tls main=0x"<<std::hex<<pair.mem.read(CellTls::data,8)<<" main_bss=0x"<<pair.mem.read(CellTls::data+8,8)<<" worker_init=0x"<<pair.worker_tls_before<<" worker_init_bss=0x"<<pair.worker_bss_before<<" worker_final=0x"<<pair.worker_tls_after<<" worker_final_bss=0x"<<pair.worker_bss_after<<std::dec<<" worker_tls_live="<<pair.mem.covers(Memory::worker_tls_base,1)<<" guards="<<guards<<"\n";
    return pair.stop=="guest-exit"&&guards&&pair.worker_tls_after==0x2222&&pair.worker_bss_after==0x4444?0:1;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 2;}
