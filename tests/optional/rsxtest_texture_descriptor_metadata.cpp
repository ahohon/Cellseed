#define main idle_barrier_observer_main
#include "psl1ght_rsxtest_idle_barrier.cpp"
#undef main

std::vector<std::uint32_t> texture_words(unsigned slot,std::uint32_t offset,std::uint32_t width,std::uint32_t height,std::uint32_t pitch,bool alternate){
    const auto base=0x1a00u+32u*slot;
    return {0x00080000u|base,offset,0x0001a529u,
        0x00040000u|(base+16u),alternate?0xaae1u:0xaae4u,
        0x00040000u|(base+24u),(width<<16)|height,
        0x00040000u|(0x1840u+4u*slot),0x100000u|pitch,
        0x00040000u|(base+12u),alternate?0x80000000u:0x80060000u,
        0x00040000u|(base+20u),alternate?0x01012000u:0x02022000u,
        0x00040000u|(base+8u),alternate?0x10030201u:0x10030303u};
}
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);const std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};
    {Lv2Process p;CHECK(!p.enable_rsx_texture_descriptor_metadata());CHECK(p.enable_rsx_clear_state());CHECK(p.enable_rsx_texture_descriptor_metadata());CHECK(!p.enable_rsx_texture_descriptor_metadata());}
    {Lv2Process p;CHECK(p.enable_rsx_xrgb_clear_probe());CHECK(!p.enable_rsx_texture_descriptor_metadata());}
    {Lv2Process p;CHECK(p.enable_rsx_point_bridge());CHECK(!p.enable_rsx_texture_descriptor_metadata());}
    for(unsigned mode=0;mode<22;++mode){
        Harness h(b,true,true,true,true,true);if(mode)CHECK(h.proc.enable_rsx_texture_descriptor_metadata());
        std::uint64_t retired=0;for(unsigned j=0;j<100000&&h.p.pc!=0x1afb8;++j){auto r=h.proc.run(h.p,h.m,1);retired+=r.cpu.retired;CHECK(r.cpu.reason==Stop::budget);}
        CHECK(retired==7672&&h.p.pc==0x1afb8&&h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget);
        CHECK(h.proc.rsx_fifo_stats().publishes==1&&h.m.read(put+4,4)==0x1030);
        CHECK(!h.proc.enable_rsx_texture_descriptor_metadata());
        const bool alt=mode==2;const unsigned slot=alt?15u:0u;
        constexpr std::uint32_t offset=0x30000,second_offset=0x50000;
        const std::uint32_t width=alt?7u:128u,height=alt?5u:128u,pitch=alt?32u:512u,span=pitch*(height-1)+width*4;
        auto words=texture_words(slot,offset,width,height,pitch,alt);
        CHECK(words.size()==15);
        if(mode==3)words[2]=0x1a52a; // main DMA
        if(mode==4)words[2]=0x1a629; // DXT1
        if(mode==5)words[1]=offset+1; // misalignment
        if(mode==6)words[1]=h.m.rsx_local_size()-4; // full footprint overrun
        if(mode==7)words[8]=0x100100; // pitch too short
        if(mode==8)words[8]=0x200200; // depth2
        if(mode==9)words[6]=0x80; // width0
        if(mode==10)words[4]=0xabe4; // reserved remap output3
        if(mode==11)words[10]=0x80060001; // reserved control bit
        if(mode==12)words[12]=0x02032000; // mip filter with single level
        if(mode==13)words[14]=0x10030304; // unsupported border wrap
        if(mode==14)words.pop_back(); // truncated final payload
        if(mode==15){words.push_back(0x00040104);words.push_back(0);}
        if(mode==16){words.push_back(0x00041808);words.push_back(5);}
        if(mode==18){const auto other=texture_words(15,second_offset,7,5,32,true);words.insert(words.end(),other.begin(),other.end());}
        if(mode==19)words[0]=0x00041a00; // offset alone not this ABI block
        if(mode==20)words[0]=0x00081c00; // no slot16
        if(mode==21)words[0]=0x40081a00; // nonincrement
        const auto before=labels(h.m);
        constexpr std::uint64_t local=Memory::rsx_local_base,guard=16;
        const auto snapshot=[&](std::uint64_t at,std::uint32_t bytes,bool initialize){at-=guard;const auto n=bytes+2*guard;CHECK(h.m.data_prefix(at,n,false)==n&&h.m.data_prefix(at,n,true)==n);for(std::uint64_t i=0;i<n;i+=4){const auto v=0x80ff1122u^static_cast<std::uint32_t>(i);if(initialize)h.m.write(at+i,4,v);else CHECK(h.m.read(at+i,4)==v);}};
        snapshot(local+offset,span,true);if(mode==18)snapshot(local+second_offset,156,true);
        const auto submit=[&](std::uint32_t begin,const std::vector<std::uint32_t>& input){for(std::size_t j=0;j<input.size();++j)h.m.write(ea+begin+4*j,4,input[j]);const auto end=begin+static_cast<std::uint32_t>(4*input.size());h.m.write(Memory::rsx_device_base+8,4,ea+end);h.p.gpr[9]=end;h.p.pc=0x1afb8;return std::pair{h.proc.run(h.p,h.m,1),end};};
        const auto [r,end]=submit(0x1030,words);
        const bool success=mode==1||mode==2||mode==17||mode==18;
        if(success){
            CHECK(r.cpu.reason==Stop::budget&&h.proc.rsx_texture_metadata()&&h.proc.rsx_fifo_stats().publishes==2&&h.m.read(put+4,4)==end);
            const auto& state=*h.proc.rsx_texture_metadata();const auto& t=state.slots[slot];
            CHECK(t.complete&&t.offset==offset&&t.format==0x1a529&&t.width==width&&t.height==height&&t.pitch==pitch&&t.read_span==span&&t.remap==(alt?0xaae1u:0xaae4u)&&t.filter==(alt?0x01012000u:0x02022000u)&&t.wrap==(alt?0x10030201u:0x10030303u));
            CHECK(state.packets==(mode==18?14u:7u)&&state.writes==(mode==18?16u:8u));
            if(mode==18){const auto& u=state.slots[15];CHECK(u.complete&&u.offset==second_offset&&u.width==7&&u.height==5&&u.pitch==32&&u.read_span==156);}
            if(mode==17){const auto [later,last]=submit(end,{0x00041a10,0xaae1,0x00040104,0});const auto& reject=h.proc.rsx_state_reject();CHECK(later.cpu.reason==Stop::model_limit&&h.m.read(put,4)==last&&h.m.read(put+4,4)==end&&h.proc.rsx_fifo_stats().publishes==2&&t.complete&&t.remap==0xaae4&&state.packets==7&&state.writes==8&&reject&&reject->staged_texture_packets==1&&reject->staged_complete_textures==1);}
        }else{
            CHECK(r.cpu.reason==Stop::model_limit&&h.proc.rsx_fifo_stats().publishes==1&&h.m.read(put+4,4)==0x1030&&h.proc.rsx_state_reject());
            if(mode){const auto& state=*h.proc.rsx_texture_metadata();CHECK(!state.packets&&!state.writes);for(const auto& t:state.slots)CHECK(!t.complete&&!t.offset);}
            if(mode==15||mode==16)CHECK(h.proc.rsx_state_reject()->staged_complete_textures==1&&h.proc.rsx_state_reject()->staged_texture_packets==7);
        }
        snapshot(local+offset,span,false);if(mode==18)snapshot(local+second_offset,156,false);CHECK(labels(h.m)==before&&h.m.read(put+8,4)==UINT32_MAX);
    }
    std::cout<<"texture descriptor metadata checks="<<checks<<" modes=22; bounded read footprint declared only; no texture sampling\n";
}
