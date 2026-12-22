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
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);
    std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};CHECK(b.size()==196632);
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e && e.tls);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[7]=CellTls::thread;
    p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;
    Lv2Process proc(e.tls);CHECK(proc.enable_rsx_point_bridge());
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());
    p.gpr[1]=Memory::initial_sp;p.gpr[12]=0x100000;
    const std::array<std::string_view,1> args{"primitives.ppu.elf"};
    CHECK(install_entry_arguments(p,m,args,{}));
    constexpr U color=0xc0000000,depth=0xc0708000,words=1280*720;
    std::vector<std::uint32_t> before;U total=0;Lv2Result r{};
    while(total<100000){
        if(p.pc==0x13dc0 && proc.gcm_first_segment() && m.read(0x60100040,4)==0x1000){
            CHECK(before.empty() && m.read(0x60100044,4)==0x1000);
            CHECK(m.data_prefix(color,words*4,false)==words*4 && m.data_prefix(depth,words*4,false)==words*4);
            before.reserve(static_cast<std::size_t>(words*2));
            for(U base:{color,depth})for(U i=0;i<words;++i)before.push_back(static_cast<std::uint32_t>(m.read(base+4*i,4)));
        }
        r=proc.run(p,m,1);total+=r.cpu.retired;
        if(r.cpu.reason!=Stop::budget)break;
        CHECK(r.cpu.retired==1);
    }
    CHECK(r.cpu.reason==Stop::model_limit && r.cpu.opcode==0x901c0000 && r.cpu.pc==0x13dc0 &&
          total==18574 && proc.import_calls()==43 && before.size()==words*2);
    CHECK(m.read(0x60100040,4)==0x1554 && m.read(0x60100044,4)==0x1000);
    CHECK(proc.rsx_clear_state()->clears==0 && proc.rsx_fifo_stats().publishes==0);
    CHECK(proc.rsx_point_bridge()->renderer_missing && !proc.rsx_point_bridge()->renderer_calls && !proc.rsx_point_bridge()->committed_draws);
    const auto& reject=*proc.rsx_state_reject();
    CHECK(reject.method==0x1808 && reject.io==0x1220 && reject.value==1 &&
          reject.staged_clear_operations==1 && reject.staged_color_pixels==words && reject.staged_depth_pixels==words &&
          reject.staged_primitive_packets==2 && reject.staged_primitive_writes==4 && reject.staged_invalidations==3);
    CHECK(m.read(0x30101208,4)==0x00041ee0 && m.read(0x3010120c,4)==0x40a00000);
    // Observe the exact next packet and END in actual published guest memory.
    CHECK(m.read(0x30101220,4)==0x00041808 && m.read(0x30101224,4)==1);
    CHECK(m.read(0x30101228,4)==0x00041814 && m.read(0x3010122c,4)==0x03000000);
    CHECK(m.read(0x30101230,4)==0x00041808 && m.read(0x30101234,4)==0);
    std::cout<<"FIRST DRAW deferred BEGIN_END io=0x1220 mode=1 POINTS DRAW_ARRAYS io=0x1228 start=0 count=4 END io=0x1230 point_size=5\n";
    std::size_t j=0;
    for(U base:{color,depth})for(U i=0;i<words;++i)CHECK(m.read(base+4*i,4)==before[j++]);
    std::cout<<"public clear rollback exact color/depth words="<<j<<" unchanged_bytes="<<j*4
             <<" checks="<<checks<<" retired="<<total<<" committed=0\n";
}
