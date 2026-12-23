#define main idle_barrier_observer_main
#include "psl1ght_rsxtest_idle_barrier.cpp"
#undef main

int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);
    const std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    {Lv2Process p;CHECK(!p.enable_rsx_shade_model_metadata());CHECK(p.enable_rsx_clear_state());CHECK(p.enable_rsx_shade_model_metadata());CHECK(!p.enable_rsx_shade_model_metadata());}
    for(unsigned mode=0;mode<9;++mode){
        Harness h(b,true,true,true,true,true);
        if(mode)CHECK(h.proc.enable_rsx_shade_model_metadata());
        std::uint64_t retired=0;
        for(unsigned i=0;i<100000&&h.p.pc!=0x1afb8;++i){auto r=h.proc.run(h.p,h.m,1);retired+=r.cpu.retired;CHECK(r.cpu.reason==Stop::budget);}
        CHECK(retired==7672&&h.p.pc==0x1afb8);
        CHECK(h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget);
        CHECK(h.proc.rsx_fifo_stats().publishes==1&&h.m.read(put+4,4)==0x1030);
        CHECK(!h.proc.enable_rsx_shade_model_metadata());
        CHECK(!h.proc.rsx_raster_state()->shade_model);
        const auto before=labels(h.m);
        const std::uint32_t val=mode==1?0x1d00u:mode==3?0x1d02u:mode==4?0xffffffffu:0x1d01u;
        std::vector<std::uint32_t> words{0x00040368,val};
        if(mode==5)words[0]=0x40040368; // nonincrement
        if(mode==6)words={0x00080368,val,0}; // mixed/multiword
        if(mode==7)words={0x00040368,val,0x0004036c,0}; // unsupported late
        if(mode==8)words.resize(1); // truncated
        for(std::size_t j=0;j<words.size();++j)h.m.write(ea+0x1030+4*j,4,words[j]);
        auto end=0x1030u+static_cast<std::uint32_t>(4*words.size());
        h.m.write(Memory::rsx_device_base+8,4,ea+end);h.p.gpr[9]=end;h.p.pc=0x1afb8;
        const auto r=h.proc.run(h.p,h.m,1);
        const auto& s=*h.proc.rsx_raster_state();
        if(mode==1||mode==2){CHECK(r.cpu.reason==Stop::budget&&s.shade_model==val&&s.packets==1&&s.writes==1&&
            h.proc.rsx_fifo_stats().publishes==2&&h.m.read(put+4,4)==end);}
        else{CHECK(r.cpu.reason==Stop::model_limit&&!s.shade_model&&!s.packets&&!s.writes&&
            h.proc.rsx_fifo_stats().publishes==1&&h.m.read(put+4,4)==0x1030&&h.proc.rsx_state_reject());}
        CHECK(labels(h.m)==before&&h.m.read(put+8,4)==UINT32_MAX);
    }
    std::cout<<"shade metadata direct checks="<<checks<<" modes=9\n";
}
