#define main idle_barrier_observer_main
#include "psl1ght_rsxtest_idle_barrier.cpp"
#undef main

constexpr std::uint32_t depth_word=0x00041d78;
std::vector<std::uint32_t> all_clips(){std::vector<std::uint32_t> out;for(unsigned i=0;i<8;++i){const auto w=1u+511u*i,h=4096u-509u*i;out.insert(out.end(),{0x000802c0u+8*i,(w-1u)<<16,(h-1u)<<16});}return out;}
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);const std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};
    {Lv2Process p;CHECK(!p.enable_rsx_depth_control_metadata()&&!p.enable_rsx_viewport_clip_metadata());CHECK(p.enable_rsx_clear_state());CHECK(p.enable_rsx_depth_control_metadata()&&p.enable_rsx_viewport_clip_metadata());CHECK(!p.enable_rsx_depth_control_metadata()&&!p.enable_rsx_viewport_clip_metadata());}
    {Lv2Process p;CHECK(p.enable_rsx_xrgb_clear_probe());CHECK(!p.enable_rsx_depth_control_metadata()&&!p.enable_rsx_viewport_clip_metadata());}
    {Lv2Process p;CHECK(p.enable_rsx_point_bridge());CHECK(!p.enable_rsx_depth_control_metadata()&&!p.enable_rsx_viewport_clip_metadata());}
    for(unsigned mode=0;mode<24;++mode){
        Harness h(b,true,true,true,true,true);if(mode)CHECK(h.proc.enable_rsx_depth_control_metadata());if(mode>=9)CHECK(h.proc.enable_rsx_viewport_clip_metadata());
        std::uint64_t retired=0;for(unsigned j=0;j<100000&&h.p.pc!=0x1afb8;++j){auto r=h.proc.run(h.p,h.m,1);retired+=r.cpu.retired;CHECK(r.cpu.reason==Stop::budget);}
        CHECK(retired==7672&&h.p.pc==0x1afb8&&h.proc.run(h.p,h.m,1).cpu.reason==Stop::budget);
        CHECK(h.proc.rsx_fifo_stats().publishes==1&&h.m.read(put+4,4)==0x1030);
        CHECK(!h.proc.enable_rsx_depth_control_metadata()&&!h.proc.enable_rsx_viewport_clip_metadata());
        const auto& s=*h.proc.rsx_raster_state();CHECK(!s.z_min_max_control);for(const auto& clip:s.viewport_clips)CHECK(!clip);
        const auto before=labels(h.m);
        constexpr std::uint64_t storage=Memory::rsx_local_base+0x20000;CHECK(h.m.data_prefix(storage-16,96,true)==96&&h.m.data_prefix(storage-16,96,false)==96);
        for(unsigned j=0;j<12;++j)h.m.write(storage-16+8*j,8,0xdeadbeef12345678ull^j);
        const auto submit=[&](std::uint32_t begin,const std::vector<std::uint32_t>& input){for(std::size_t j=0;j<input.size();++j)h.m.write(ea+begin+4*j,4,input[j]);const auto end=begin+static_cast<std::uint32_t>(4*input.size());h.m.write(Memory::rsx_device_base+8,4,ea+end);h.p.gpr[9]=end;h.p.pc=0x1afb8;return std::pair{h.proc.run(h.p,h.m,1),end};};
        if(mode==1){
            // Every documented SDK boolean bit combination, independent epochs.
            std::uint32_t begin=0x1030;for(unsigned i=0;i<8;++i){const auto value=(i&1u)|((i&2u)<<3)|((i&4u)<<6);const auto [r,end]=submit(begin,{depth_word,value});CHECK(r.cpu.reason==Stop::budget&&h.m.read(put+4,4)==end&&s.z_min_max_control==value&&s.packets==i+1&&s.writes==i+1&&h.proc.rsx_fifo_stats().publishes==i+2);begin=end;}
        }else{
            std::vector<std::uint32_t> words{depth_word,0x10};
            if(mode==2)words[1]=0x2;
            if(mode==3)words[1]=0x80000010;
            if(mode==4)words[0]=0x40041d78;
            if(mode==5)words={0x00081d78,0x10,0};
            if(mode==6)words.resize(1);
            if(mode==7)words={depth_word,0,0x00040104,0};
            if(mode>=8)words={0x000802c0,0x007f0000,0x003f0000};
            if(mode==9||mode==19||mode==21||mode==22)words=all_clips();
            if(mode==10)words={0x000802c0,0x007f0000,0x003f0000,0x000802c0,0x003f0000,0x003f0000};
            if(mode==11)words[0]=0x00080300; // slot8 not admitted
            if(mode==12)words={0x000402c4,0x003f0000}; // standalone vertical
            if(mode==13)words={0x000402c0,0x007f0000};
            if(mode==14)words={0x000c02c0,0x007f0000,0x003f0000,0};
            if(mode==15)words[1]=0x007f0001; // nonzero origin outside subset
            if(mode==16)words[1]=0x10000000; // width 4097
            if(mode==17)words[2]=0x10000000; // height 4097
            if(mode==18)words.pop_back();
            if(mode==19){words.push_back(0x00040104);words.push_back(0);}
            if(mode==21||mode==22)words.insert(words.begin(),{depth_word,0x111});
            if(mode==22){words.push_back(0x00041808);words.push_back(5);}
            const auto [r,end]=submit(0x1030,words);
            if(mode==9||mode==21){
                CHECK(r.cpu.reason==Stop::budget&&h.m.read(put+4,4)==end&&h.proc.rsx_fifo_stats().publishes==2&&s.packets==(mode==21?9u:8u)&&s.writes==(mode==21?17u:16u));
                CHECK(s.z_min_max_control==(mode==21?std::optional<std::uint32_t>{0x111u}:std::nullopt));
                for(unsigned i=0;i<8;++i){const auto w=1u+511u*i,hgt=4096u-509u*i;const std::array<std::uint32_t,2> pair{(w-1u)<<16,(hgt-1u)<<16};CHECK(s.viewport_clips[i]==pair);}
            }else if(mode==20||mode==23){
                const std::array<std::uint32_t,2> a{0x007f0000,0x003f0000},b2{0x00ff0000,0x007f0000};
                CHECK(r.cpu.reason==Stop::budget&&s.viewport_clips[0]==a&&s.packets==1&&s.writes==2&&h.proc.rsx_fifo_stats().publishes==2);
                std::vector<std::uint32_t> other{0x000802c0,b2[0],b2[1]};if(mode==20)other.insert(other.end(),{0x00040104,0});
                const auto [later,last]=submit(end,other);
                if(mode==20)CHECK(later.cpu.reason==Stop::model_limit&&h.m.read(put,4)==last&&h.m.read(put+4,4)==end&&s.viewport_clips[0]==a&&s.packets==1&&s.writes==2&&h.proc.rsx_fifo_stats().publishes==2&&h.proc.rsx_state_reject()->staged_viewport_clip_count==1);
                else CHECK(later.cpu.reason==Stop::budget&&h.m.read(put+4,4)==last&&s.viewport_clips[0]==b2&&s.packets==2&&s.writes==4&&h.proc.rsx_fifo_stats().publishes==3);
            }else{
                CHECK(r.cpu.reason==Stop::model_limit&&h.m.read(put+4,4)==0x1030&&h.proc.rsx_fifo_stats().publishes==1&&h.proc.rsx_state_reject()&&!s.packets&&!s.writes&&!s.z_min_max_control);for(const auto& clip:s.viewport_clips)CHECK(!clip);
                const auto& reject=*h.proc.rsx_state_reject();CHECK(reject.staged_viewport_clip_count==(mode==19||mode==22?8u:mode==10?1u:0u));
                if(mode==7)CHECK(reject.staged_z_min_max_control==0u);else if(mode==22)CHECK(reject.staged_z_min_max_control==0x111u);else CHECK(!reject.staged_z_min_max_control);
            }
        }
        CHECK(labels(h.m)==before&&h.m.read(put+8,4)==UINT32_MAX);
        for(unsigned j=0;j<12;++j)CHECK(h.m.read(storage-16+8*j,8)==(0xdeadbeef12345678ull^j));
    }
    std::cout<<"depth+viewport metadata checks="<<checks<<" modes=24; all8 boolean combinations and eight independent clip slots; no clipping/draw execution\n";
}
