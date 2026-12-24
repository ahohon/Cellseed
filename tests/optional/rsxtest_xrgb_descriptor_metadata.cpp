#define main idle_barrier_observer_main
#include "psl1ght_rsxtest_idle_barrier.cpp"
#undef main

int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);
    const std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};
    {Lv2Process p;CHECK(!p.enable_rsx_xrgb_descriptor_metadata());CHECK(p.enable_rsx_clear_state());CHECK(p.enable_rsx_xrgb_descriptor_metadata());CHECK(!p.enable_rsx_xrgb_descriptor_metadata());}
    {Lv2Process p;CHECK(p.enable_rsx_xrgb_clear_probe());CHECK(!p.enable_rsx_xrgb_descriptor_metadata());}
    {Lv2Process p;CHECK(p.enable_rsx_point_bridge());CHECK(!p.enable_rsx_xrgb_descriptor_metadata());}
    for(unsigned mode=0;mode<16;++mode){
        Harness h(b,true,true,true,true,true);
        if(mode)CHECK(h.proc.enable_rsx_xrgb_descriptor_metadata());
        std::uint64_t retired=0;
        for(unsigned j=0;j<100000&&h.p.pc!=0x1afb8;++j){auto r=h.proc.run(h.p,h.m,1);retired+=r.cpu.retired;CHECK(r.cpu.reason==Stop::budget);}
        CHECK(retired==7672&&h.p.pc==0x1afb8&&h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget);
        CHECK(h.proc.rsx_fifo_stats().publishes==1&&h.m.read(put+4,4)==0x1030);
        CHECK(!h.proc.enable_rsx_xrgb_descriptor_metadata());
        CHECK(!h.proc.rsx_surface_state()->complete&&!h.proc.rsx_surface_state()->metadata_only_xrgb);
        // Independent, authored local descriptors, never original progression.
        const bool padded=mode==2;
        const std::uint32_t width=padded?48:64,height=padded?33:64,pitch=256;
        const std::uint32_t format=padded?0x05050145u:0x06060145u;
        constexpr std::uint32_t color=0x10000,depth=0x20000;
        const std::uint32_t span=pitch*(height-1)+width*4;
        std::vector<std::uint32_t> words{
            0x00040194,0xfeed0000,0x0004018c,0xfeed0000,0x000801b4,0xfeed0000,0xfeed0000,0x00040198,0xfeed0000,
            0x00180208,format,pitch,color,depth,0,64,0x0004022c,pitch,
            0x00100280,64,64,0,0,0x00040220,1,0x000402b8,0,
            0x00080200,width<<16,height<<16,0x00041d88,0x1000|height};
        if(padded){words[14]=0x30000;words[15]=128;words[19]=128;words[20]=256;words[21]=0x40000;words[22]=0x50000;}
        CHECK(words.size()==32);
        if(mode==3)words[10]=0x06061145; // unsupported MSAA bits
        if(mode==4)words[1]=0xfeed0001; // nonlocal DMA
        if(mode==5)words[13]=color; // overlap
        if(mode==6)words[12]=h.m.rsx_local_size()-64; // overrun
        if(mode==7)words[11]=192; // insufficient pitch
        if(mode==8)words[10]=0x05060145; // exponent mismatch
        if(mode==9)words[24]=2; // unsupported target
        if(mode==10)words.pop_back(); // truncated final
        if(mode==11){words.push_back(0x00041d94);words.push_back(0xf3);}
        if(mode==12){words.push_back(0x00041808);words.push_back(5);}
        if(mode==13){words.push_back(0x00040104);words.push_back(0);}
        if(mode==14){words.push_back(0x0004feac);words.push_back(0);}
        constexpr std::uint64_t local=Memory::rsx_local_base,guard=16;
        std::array<std::vector<std::uint64_t>,2> expected;
        const auto snapshot=[&](bool initialize){for(unsigned n=0;n<2;++n){const auto at=local+(n?depth:color)-guard;
            const auto bytes=static_cast<std::uint64_t>(span)+2*guard;CHECK(h.m.data_prefix(at,bytes,true)==bytes&&h.m.data_prefix(at,bytes,false)==bytes);
            for(std::uint64_t off=0;off<bytes;off+=8){if(initialize){const auto val=0xa5123456789abc00ull^off^(n*0x12345678ull);h.m.write(at+off,8,val);expected[n].push_back(val);}else CHECK(h.m.read(at+off,8)==expected[n][static_cast<std::size_t>(off/8)]);}}};
        snapshot(true);const auto before=labels(h.m);
        // Inactive local placeholders and adjacent words are never written.
        const std::array<std::uint32_t,4> inactive_at{0,0x30000,0x40000,0x50000};
        std::array<std::uint64_t,4> inactive_before{};
        for(unsigned j=0;j<inactive_at.size();++j){CHECK(h.m.data_prefix(local+inactive_at[j],8,true)==8);inactive_before[j]=h.m.read(local+inactive_at[j],8);}
        const auto submit=[&](std::uint32_t begin,const std::vector<std::uint32_t>& input){
            for(std::size_t j=0;j<input.size();++j)h.m.write(ea+begin+4*j,4,input[j]);
            auto end=begin+static_cast<std::uint32_t>(4*input.size());h.m.write(Memory::rsx_device_base+8,4,ea+end);h.p.gpr[9]=end;h.p.pc=0x1afb8;return std::pair{h.proc.run(h.p,h.m,1),end};};
        const auto [r,end]=submit(0x1030,words);const auto& s=*h.proc.rsx_surface_state();
        if(mode==1||mode==2||mode==15){
            CHECK(r.cpu.reason==Stop::budget&&s.complete&&s.metadata_only_xrgb&&s.format==format&&s.width==width&&s.height==height&&s.color_span==span&&s.depth_span==span&&h.proc.rsx_fifo_stats().publishes==2&&h.m.read(put+4,4)==end);
            CHECK(s.packets==11&&s.writes==21);
            if(mode==15){const auto [later,last]=submit(end,{0x00041d94,1});CHECK(later.cpu.reason==Stop::model_limit&&h.m.read(put,4)==last&&h.m.read(put+4,4)==end&&h.proc.rsx_fifo_stats().publishes==2&&s.metadata_only_xrgb&&s.complete);}
        }else CHECK(r.cpu.reason==Stop::model_limit&&!s.complete&&!s.metadata_only_xrgb&&!s.format&&h.proc.rsx_fifo_stats().publishes==1&&h.m.read(put+4,4)==0x1030&&h.proc.rsx_state_reject());
        snapshot(false);for(unsigned j=0;j<inactive_at.size();++j)CHECK(h.m.read(local+inactive_at[j],8)==inactive_before[j]);CHECK(labels(h.m)==before&&h.m.read(put+8,4)==UINT32_MAX);
        CHECK(!h.proc.rsx_clear_state()->clears&&!h.proc.rsx_clear_state()->color_pixels&&!h.proc.rsx_clear_state()->depth_pixels);
    }
    std::cout<<"XRGB metadata direct checks="<<checks<<" modes=16; no color/depth/alpha/clear/flip interpretation\n";
}
