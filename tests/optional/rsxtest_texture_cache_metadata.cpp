#define main idle_barrier_observer_main
#include "psl1ght_rsxtest_idle_barrier.cpp"
#undef main

int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);
    const std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};
    {Lv2Process p;CHECK(!p.enable_rsx_texture_cache_metadata());CHECK(p.enable_rsx_clear_state());CHECK(p.enable_rsx_texture_cache_metadata());CHECK(!p.enable_rsx_texture_cache_metadata());}
    {Lv2Process p;CHECK(p.enable_rsx_xrgb_clear_probe());CHECK(!p.enable_rsx_texture_cache_metadata());}
    {Lv2Process p;CHECK(p.enable_rsx_point_bridge());CHECK(!p.enable_rsx_texture_cache_metadata());}
    constexpr std::uint32_t method=0x00041fd8;
    for(unsigned mode=0;mode<15;++mode){
        Harness h(b,true,true,true,true,true);
        if(mode)CHECK(h.proc.enable_rsx_texture_cache_metadata());
        std::uint64_t retired=0;
        for(unsigned j=0;j<100000&&h.p.pc!=0x1afb8;++j){auto r=h.proc.run(h.p,h.m,1);retired+=r.cpu.retired;CHECK(r.cpu.reason==Stop::budget);}
        CHECK(retired==7672&&h.p.pc==0x1afb8&&h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget);
        CHECK(h.proc.rsx_fifo_stats().publishes==1&&h.m.read(put+4,4)==0x1030);
        CHECK(!h.proc.enable_rsx_texture_cache_metadata());
        const auto& s=*h.proc.rsx_raster_state();
        CHECK(!s.fragment_texture_invalidation_generation&&!s.vertex_texture_invalidation_generation);
        const auto before=labels(h.m);
        constexpr std::uint64_t tex=Memory::rsx_local_base+0x20000;
        CHECK(h.m.data_prefix(tex-16,96,true)==96&&h.m.data_prefix(tex-16,96,false)==96);
        for(unsigned j=0;j<12;++j)h.m.write(tex-16+8*j,8,0xdeadbeef12345678ull^j);
        std::vector<std::uint32_t> words{method,1};
        if(mode==2)words[1]=2;
        if(mode==3)words[1]=0;
        if(mode==4)words[1]=3;
        if(mode==5)words[1]=0x10000001;
        if(mode==6)words[0]=0x40041fd8; // nonincrement
        if(mode==7)words={0x00081fd8,1,2}; // not two separate commands
        if(mode==8)words.resize(1);
        if(mode==9)words={method,1,0x00040104,0};
        if(mode==10||mode==11||mode==14)words={method,1,method,2,method,1};
        if(mode==12)words={method,2,method,3};
        if(mode==13)words={method,1,0x00041808,5};
        const auto submit=[&](std::uint32_t begin,const std::vector<std::uint32_t>& input){
            for(std::size_t j=0;j<input.size();++j)h.m.write(ea+begin+4*j,4,input[j]);
            const auto end=begin+static_cast<std::uint32_t>(4*input.size());h.m.write(Memory::rsx_device_base+8,4,ea+end);h.p.gpr[9]=end;h.p.pc=0x1afb8;return std::pair{h.proc.run(h.p,h.m,1),end};};
        const auto [r,end]=submit(0x1030,words);
        if(mode==1||mode==2||mode==10||mode==11||mode==14){
            const bool multi=mode>=10;const auto expected_f=multi?2u:mode==1?1u:0u,expected_v=multi?1u:mode==2?1u:0u;
            CHECK(r.cpu.reason==Stop::budget&&s.fragment_texture_invalidation_generation==expected_f&&s.vertex_texture_invalidation_generation==expected_v&&s.packets==(multi?3u:1u)&&s.writes==s.packets&&h.proc.rsx_fifo_stats().publishes==2&&h.m.read(put+4,4)==end);
            if(mode==11){const auto [later,last]=submit(end,{method,2,method,1,0x00040104,0});const auto& reject=h.proc.rsx_state_reject();CHECK(later.cpu.reason==Stop::model_limit&&h.m.read(put,4)==last&&h.m.read(put+4,4)==end&&h.proc.rsx_fifo_stats().publishes==2&&s.fragment_texture_invalidation_generation==2&&s.vertex_texture_invalidation_generation==1&&reject&&reject->staged_fragment_texture_generation==3&&reject->staged_vertex_texture_generation==2);}
            if(mode==14){const auto [later,last]=submit(end,{method,2,method,1});CHECK(later.cpu.reason==Stop::budget&&h.m.read(put+4,4)==last&&h.proc.rsx_fifo_stats().publishes==3&&s.fragment_texture_invalidation_generation==3&&s.vertex_texture_invalidation_generation==2&&s.packets==5&&s.writes==5);}
        }else{
            CHECK(r.cpu.reason==Stop::model_limit&&!s.fragment_texture_invalidation_generation&&!s.vertex_texture_invalidation_generation&&!s.packets&&!s.writes&&h.proc.rsx_fifo_stats().publishes==1&&h.m.read(put+4,4)==0x1030&&h.proc.rsx_state_reject());
            const auto& reject=*h.proc.rsx_state_reject();CHECK(reject.staged_fragment_texture_generation==((mode==9||mode==13)?1u:0u)&&reject.staged_vertex_texture_generation==(mode==12?1u:0u));
        }
        CHECK(labels(h.m)==before&&h.m.read(put+8,4)==UINT32_MAX);
        for(unsigned j=0;j<12;++j)CHECK(h.m.read(tex-16+8*j,8)==(0xdeadbeef12345678ull^j));
    }
    std::cout<<"texture cache metadata direct checks="<<checks<<" modes=15; generation events only; no texture read, sampling or cache contents\n";
}
