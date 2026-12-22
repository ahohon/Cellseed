// Verify the production profile's real memory and resumable scheduler rather
// than treating its summary as proof. Uses only generator-owned ELF inputs.
#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
using namespace cellseed;
using U=std::uint64_t;
std::size_t checks=0;
void check(bool v,const char* label){++checks;if(!v)throw std::runtime_error(label);}
struct Fixture {
    Memory mem{32u<<20};
    Ppu main{};
    std::vector<std::uint8_t> bytes;
    ElfResult elf;
    std::unique_ptr<Lv2Process> process;
    explicit Fixture(const char* path){
        std::ifstream in(path,std::ios::binary);
        bytes.assign(std::istreambuf_iterator<char>{in},{});
        elf=load_elf(bytes,mem,{.cell_thread=true});
        check(bool(elf) && bool(elf.tls),"load");
        process=std::make_unique<Lv2Process>(elf.tls);
        check(process->enable_thread_pair(),"enabled");
        check(!process->enable_thread_pair()&&!process->enable_event_flags(true,true,true)&&
            !process->enable_large_tty()&&!process->enable_ram_output()&&!process->enable_rsx_resources(),
            "cannot combine");
        check(process->imports().bind(bytes,mem,true).empty() && mem.map_main_stack(),"bind/map");
        main.pc=elf.entry;main.gpr[2]=elf.toc;main.gpr[1]=Memory::initial_sp;
        main.gpr[7]=CellTls::thread;main.gpr[8]=elf.tls->va;main.gpr[9]=elf.tls->filesz;main.gpr[10]=elf.tls->memsz;
        main.gpr[12]=0x100000;
    }
    void check_guards(bool live){
        std::uint32_t op=0;
        check(mem.covers(Memory::worker_stack_begin,1)==live && mem.covers(Memory::worker_tls_base,1)==live,"live maps");
        check(!mem.covers(Memory::worker_stack_begin-1,1)&&!mem.covers(Memory::worker_stack_end,1)&&
              !mem.fetch32(Memory::worker_stack_begin,op)&&!mem.fetch32(Memory::worker_tls_base,op),"worker guards/NX");
    }
    U drive(U slice,Stop expected,U want){
        auto r=process->run(main,mem,0);
        check(r.cpu.reason==Stop::budget && r.cpu.retired==0,"zero budget");
        U total=0;
        do{
            r=process->run(main,mem,slice);total+=r.cpu.retired;
            if(total>1000)throw std::runtime_error("budget");
            if(total && r.cpu.reason==Stop::budget){
                const auto snapshot=*process->thread_pair_stats();
                Ppu foreign{};
                check(process->run(foreign,mem,1).cpu.reason==Stop::model_limit,"foreign CPU");
                check(process->run(foreign,mem,0).cpu.reason==Stop::model_limit,"foreign zero budget");
                check(process->thread_pair_stats()->main_retired==snapshot.main_retired &&
                      process->thread_pair_stats()->worker_retired==snapshot.worker_retired,"foreign not retired");
            }
        }while(r.cpu.reason==Stop::budget);
        check(r.cpu.reason==expected && total==want,"stop/count");
        check(process->thread_pair_stats()->main_retired+process->thread_pair_stats()->worker_retired==want,"per-context counts");
        const auto repeated=process->run(main,mem,1);
        check(repeated.cpu.reason==expected && repeated.cpu.retired==0,"stable terminal");
        return total;
    }
};
int main(int argc,char** argv)try{
    if(argc!=5)return 2;
    for(U slice:{1,7,19,1000}){
        Fixture f(argv[1]);check(f.drive(slice,Stop::guest_exit,203)==203,"normal");
        auto stats=f.process->thread_pair_stats();
        check(stats->main_retired==117 && stats->worker_retired==86 && stats->identities==2 &&
              stats->creates==1 && stats->joins==1 && stats->blocked_joins==1 && stats->exits==1,"stats");
        check(f.mem.read(0x23020,8)==0x1000002 && f.mem.read(0x23028,8)==0x47 &&
              f.mem.read(0x23030,8)==0x2222 && f.mem.read(0x23060,8)==1 && f.mem.read(0x23068,8)==0x1000002,"actual guest outputs");
        check(f.mem.read(CellTls::data,8)==0x1111 && f.mem.read(CellTls::data+8,8)==0x3333 &&
              f.mem.read(0x23050,8)==0x1234 && f.mem.read(CellTls::data-0x30,8)==0,"private TLS/main/template");
        f.check_guards(false);check(!f.process->thread_pair_main_waiting(),"main unblocked");
    }
    for(int i=2;i<=3;++i){
        Fixture f(argv[i]);const auto r=f.drive(1,i==2?Stop::unsupported:Stop::unhandled_syscall,i==2?181:183);
        check(r!=0,"worker stopped");check(f.mem.read(0x23028,8)==0x8877665544332211,"no fabricated join output");
        check(f.process->thread_pair_main_waiting() && f.process->thread_pair_stats()->joins==0 &&
              f.process->thread_pair_stats()->exits==0,"wait not completed");
        check(f.mem.read(Memory::worker_tls_data,8)==0x2222 && f.mem.read(Memory::worker_tls_data+8,8)==0x4444 &&
              f.mem.read(CellTls::data,8)==0x1111 && f.mem.read(CellTls::data+8,8)==0x3333,"real worker TLS distinct");
        f.check_guards(true);
    }
    Fixture d(argv[4]);d.drive(1,Stop::model_limit,84);
    check(d.mem.read(0x23020,8)==0x1122334455667788 && d.mem.read(0x23028,8)==0x8877665544332211 &&
          d.process->thread_pair_stats()->creates==0,"rejected create no commit");
    d.check_guards(false);
    Fixture b(argv[1]);auto r=b.process->run(b.main,b.mem,140);
    check(r.cpu.reason==Stop::budget && r.cpu.retired==140 && b.process->thread_pair_main_waiting(),"budget while blocked");
    check(b.mem.read(0x23028,8)==0x8877665544332211 && b.process->thread_pair_stats()->joins==0,"no incomplete join");
    b.check_guards(true);
    auto end=b.process->run(b.main,b.mem,1000);
    check(end.cpu.reason==Stop::guest_exit && end.cpu.retired==63,"resume after partial budget");
    b.check_guards(false);
    std::cout<<"lv2 thread pair memory/schedule checks="<<checks<<" PASS\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
