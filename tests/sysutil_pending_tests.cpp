#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;
unsigned checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);
    std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    // Producer seam is unavailable with older profiles.
    Lv2Process disabled;CHECK(disabled.enable_sysutil_registry());CHECK(!disabled.enqueue_sysutil_command({0x121,0}));
    // A test producer explicitly supplies commands. CLI never does this.
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);CHECK(proc.enable_sysutil_pending_queue());
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    // Run the real guest until its CheckCallback stub executes.
    unsigned steps=0;
    while(++steps<1000){
        const auto* imp=proc.imports().at_trap(p.pc);
        if(imp && imp->nid==0x189a74da)break;
        CHECK(proc.run(p,m,1).cpu.reason==Stop::budget);
    }
    CHECK(steps<1000 && p.gpr[3]==0x1234);
    CHECK(proc.sysutil_registry()->slots[0] && proc.sysutil_registry()->slots[0]->userdata==0x9999);
    CHECK(proc.sysutil_pending()->queued().empty());
    for(unsigned i=0;i<SysutilPendingQueue::capacity;++i)CHECK(proc.enqueue_sysutil_command({0x121,i}));
    CHECK(!proc.enqueue_sysutil_command({0x122,100}));
    const auto old=p.gpr;
    auto r=proc.run(p,m,1);CHECK(r.cpu.reason==Stop::model_limit);
    CHECK(p.gpr==old && proc.sysutil_pending()->pending==SysutilPendingQueue::capacity);
    CHECK(proc.sysutil_pending()->empty_polls==0 && proc.sysutil_pending()->blocked_polls==1);
    unsigned i=0;
    for(const auto& command:proc.sysutil_pending()->queued()){CHECK(command.status==0x121 && command.param==i);++i;}
    CHECK(proc.sysutil_registry()->slots[0] && proc.sysutil_registry()->slots[0]->userdata==0x9999);
    CHECK(!proc.enqueue_sysutil_command({0x123,1}));
    CHECK(proc.run(p,m,10).cpu.retired==0);
    std::cout<<"sysutil pending nonempty/full queue checks="<<checks<<" preserved="<<i<<" dispatched=0\n";
}
