#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <string_view>
using namespace cellseed;
using U=std::uint64_t;
std::uint64_t checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
constexpr U control=Memory::rsx_context_base+0x40;
constexpr U words=1280u*720;
constexpr std::array<U,3> surfaces{0xc0000000,0xc03c0000,0xc0780000};
std::vector<std::uint8_t> read(const char* path){
    std::ifstream in(path,std::ios::binary);CHECK(in);return {std::istreambuf_iterator<char>(in),{}};
}
std::uint32_t be32(std::span<const std::uint8_t> b,unsigned i){
    return (std::uint32_t(b[i])<<24)|(std::uint32_t(b[i+1])<<16)|(std::uint32_t(b[i+2])<<8)|b[i+3];
}
Static1CaptureSource sources(std::span<const std::uint8_t> b){
    CHECK(b.size()==234344);
    // Independently read the ORIGINAL Cg shader program payload from the
    // external ELF. Do not copy any bytes from the observed live FIFO.
    CHECK(be32(b,0x20524)==0x1b5c && be32(b,0x20524+24)==0x30 && be32(b,0x20524+28)==0x100);
    CHECK(be32(b,0x20654)==0x1b5b && be32(b,0x20654+24)==0x60 && be32(b,0x20654+28)==0x300);
    Static1CaptureSource s;
    for(unsigned i=0;i<24;++i)s.vp_words[i]=be32(b,0x20954+4*i);
    std::copy_n(b.begin()+0x20624,48,s.fp_bytes.begin());
    constexpr std::uint32_t n=0xbf800000,p=0x3f800000,w=0xffffffff;
    // Independent six interleaved vertices for the public quad, packed
    // as three float position lanes, packed white, and two float UV lanes.
    constexpr std::array<std::array<std::uint32_t,6>,6> verts{{
        {n,n,n,w,0,0},{p,n,n,w,p,0},{n,p,n,w,0,p},
        {p,n,n,w,p,0},{n,p,n,w,0,p},{p,p,n,w,p,p}
    }};
    unsigned i=0;for(auto v:verts)for(auto x:v)for(unsigned j=0;j<4;++j)
        s.vertex_bytes[i++]=static_cast<std::uint8_t>(x>>(24-8*j));
    CHECK(i==144);return s;
}
enum class Fault { none, no_profile, blend, tex_coord, header, vp, fp, vertex, draw, ref, descriptor };
void run(const std::vector<std::uint8_t>& b,const Static1CaptureSource& expected,Fault fault,bool state_prefix){
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true,true});CHECK(e && e.tls && e.process_parameters);
    CHECK(m.enable_large_user_arena());const auto& params=*e.process_parameters;
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[7]=CellTls::thread;
    p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;
    Lv2Process proc(e.tls);
    CHECK(fault==Fault::no_profile?proc.enable_gcm_flip_handler():state_prefix?proc.enable_static1_metadata_prefix(expected):proc.enable_static1_live_fifo_validation(expected));
    // The compressed metadata profile still excludes all raster paths,
    // before any guest executes. This is purely an observation.
    CHECK(!proc.enable_rsx_raster_state() && !proc.rsx_raster_state() && !proc.rsx_point_bridge());
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack(params.primary_stacksize));
    p.gpr[1]=Memory::initial_sp;p.gpr[12]=params.malloc_pagesize;
    const std::array<std::string_view,1> args{"rsx_fp_static_test1.ppu.elf"};CHECK(install_entry_arguments(p,m,args,{}));
    U retired=0;Lv2Result r{};
    bool changed=false,descriptor_changed=false,snapshotted=false;
    // Compare the entire actual local color/depth backing before and after
    // the rejected publication. These bytes are not interpreted as linear
    // pixels: depth tile compression is explicitly still unimplemented.
    std::vector<std::uint32_t> prior;prior.reserve(3*words);
    while(retired<100000){
        if(fault==Fault::descriptor && !descriptor_changed)if(const auto* imp=proc.imports().at_trap(p.pc);
            imp && imp->library=="cellGcmSys" && imp->nid==0xa53d12ae && p.gpr[3]==1){
            CHECK(p.gpr[4]==0x3c0000 && p.gpr[5]==5120 && p.gpr[6]==1280);p.gpr[6]=1279;descriptor_changed=true;
        }
        if(!snapshotted && proc.gcm_first_segment() && m.covers(control,12) &&
           m.read(control,4)==0x1000 && m.read(proc.gcm_first_segment()->context+8,4)==0x3010127c &&
           m.read(0x30101274,4)==0x00040050 && m.read(0x30101278,4)==1){
            CHECK(m.read(control+4,4)==0x1000 && m.read(control+8,4)==UINT32_MAX);
            CHECK(m.read(0x30101274,4)==0x00040050 && m.read(0x30101278,4)==1);
            for(const auto at:surfaces)for(U i=0;i<words;++i)prior.push_back(static_cast<std::uint32_t>(m.read(at+4*i,4)));
            snapshotted=true;
            auto edit=[&](U at,unsigned width,std::uint32_t before,std::uint32_t after){
                CHECK(m.read(at,width)==before);m.write(at,width,after);changed=true;
            };
            // Negative observer-only edit to THIS guest-memory instance,
            // not the pinned source ELF or normal execution of the guest.
            switch(fault){
                case Fault::blend:edit(0x30101108,4,0,1);break;
                case Fault::tex_coord:edit(0x30101210,4,1,0);break;
                case Fault::header:edit(0x30101188,4,0x00600b80,0x00600b81);break;
                case Fault::vp:edit(0x3010118c,4,expected.vp_words[0],expected.vp_words[0]^1u);break;
                case Fault::fp:edit(0xc0b43000,1,expected.fp_bytes[0],expected.fp_bytes[0]^1u);break;
                case Fault::vertex:edit(0xc0b40000,1,expected.vertex_bytes[0],expected.vertex_bytes[0]^1u);break;
                case Fault::draw:edit(0x30101268,4,0x05000000,0x06000000);break;
                case Fault::ref:edit(0x30101278,4,1,2);break;
                default:break;
            }
        }
        r=proc.run(p,m,1);retired+=r.cpu.retired;
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(snapshotted && prior.size()==3*words && retired==54125 && proc.import_calls()==133);
    CHECK(r.cpu.reason==Stop::model_limit && r.cpu.pc==0x136f4 && proc.rsx_fifo_stats().publishes==0);
    const bool accepted_state=state_prefix && fault==Fault::none;
    CHECK(m.read(control,4)==0x127c && m.read(control+4,4)==(accepted_state?0x1124u:0x1000u) &&
        m.read(control+8,4)==UINT32_MAX);
    const auto& meta=proc.static1_metadata_prefix();
    if(state_prefix && fault!=Fault::no_profile){
        CHECK(meta);
        if(accepted_state){
            CHECK(meta->commits==1 && meta->packets==23 && meta->writes==50 && meta->unique==42 &&
                meta->input_get==0x1000 && meta->output_get==0x1124 && meta->published_put==0x127c &&
                meta->guest_ref==UINT32_MAX && meta->blocker_io==0x1124 &&
                meta->blocker_method==0x1d94 && meta->blocker_value==0xf1);
            // Real register values, not clear/render actions. The external
            // Python check independently reconstructs all 42 register words
            // and repeated writes from the captured FIFO.
            CHECK(meta->value(0x194)==0xfeed0000 && meta->value(0x210)==0x3c0000 &&
                meta->value(0x214)==0x780000 && meta->value(0x310)==0 &&
                meta->value(0xa6c)==0x201 && meta->value(0xa74)==1 &&
                meta->value(0x1d90)==0x20202020 && meta->value(0x1d8c)==0xffffff00 &&
                !meta->value(0x1d94) && !meta->value(0x1808) && !meta->value(0x50));
            std::cout<<"STATE_PREFIX actual committed GET=1124 PUT=127c REF=ffffffff packets=23 writes=50 unique=42 first clear refused method=1d94 value=f1\n";
            for(unsigned i=0;i<meta->unique;++i){
                const auto& v=meta->registers[i];
                std::cout<<"STATE_REG "<<std::hex<<v.method<<" "<<v.value<<std::dec<<" "<<v.writes<<"\n";
            }
        }else{
            CHECK(!meta->commits && !meta->unique && !meta->packets && !meta->writes &&
                !meta->output_get && std::all_of(meta->registers.begin(),meta->registers.end(),
                    [](const auto& reg){return !reg.method && !reg.value && !reg.writes;}));
        }
    }else CHECK(!meta);
    CHECK(!proc.rsx_raster_state() && !proc.rsx_point_bridge() && !proc.rsx_draw_prefix() &&
        !proc.headless_flip() && proc.flip_append() && proc.flip_append()->commands==0);
    CHECK(proc.gcm_tile_info() && proc.gcm_tile_info()->bound[0] && proc.gcm_tile_info()->bound[1] &&
        proc.gcm_tile_info()->slots[1] && proc.gcm_tile_info()->slots[1]->comp==9);
    std::size_t k=0;
    for(const auto at:surfaces)for(U i=0;i<words;++i)CHECK(m.read(at+4*i,4)==prior[k++]);
    const auto& obs=proc.static1_live_fifo_observation();
    if(fault==Fault::no_profile){CHECK(!obs);std::cout<<"BASELINE no validator, same refusal GET1000 PUT127c\n";return;}
    CHECK(obs && obs->guest_get==0x1000 && obs->guest_put==0x127c && obs->guest_ref==UINT32_MAX);
    if(fault==Fault::none){
        CHECK(!changed && obs->validated() && obs->packets==45 && obs->draw_scopes==1 &&
            obs->draw_mode==5 && obs->draw_first==0 && obs->draw_count==6 &&
            obs->begin_io==0x125c && obs->end_io==0x1274 && obs->attempted_reference==1 &&
            obs->color_offset==0x3c0000 && obs->depth_offset==0x780000 &&
            obs->fp_offset==0xb43000 && obs->vertex_offset==0xb40000 &&
            obs->source.vp_words==expected.vp_words && obs->source.fp_bytes==expected.fp_bytes &&
            obs->source.vertex_bytes==expected.vertex_bytes);
        for(unsigned i=0;i<obs->fifo.size();++i)CHECK(obs->fifo[i]==m.read(0x30101000+4*i,4));
        std::cout<<"VALIDATED 45 packets 1 scope TRIANGLES count6, actual guest stop=54125 imports133 GET1000 PUT127c REFffffffff accepted=0 compressed gate remains\n";
        auto emit=[&](const char* name,const auto& values,int digits){
            std::cout<<name<<" "<<std::hex<<std::setfill('0');for(auto x:values)std::cout<<std::setw(digits)<<static_cast<U>(x);
            std::cout<<std::dec<<"\n";
        };
        emit("FIFO_HEX",obs->fifo,8);emit("VP_HEX",obs->source.vp_words,8);
        emit("FP_HEX",obs->source.fp_bytes,2);emit("VERTEX_HEX",obs->source.vertex_bytes,2);
    }else{
        CHECK(!obs->validated() && !obs->packets && !obs->draw_scopes &&
            std::all_of(obs->fifo.begin(),obs->fifo.end(),[](auto v){return v==0;}) &&
            std::all_of(obs->source.vp_words.begin(),obs->source.vp_words.end(),[](auto v){return v==0;}) &&
            std::all_of(obs->source.fp_bytes.begin(),obs->source.fp_bytes.end(),[](auto v){return v==0;}) &&
            std::all_of(obs->source.vertex_bytes.begin(),obs->source.vertex_bytes.end(),[](auto v){return v==0;}));
        CHECK(changed || descriptor_changed);
        std::uint32_t io=0;Static1CaptureFailure why=Static1CaptureFailure::payload;
        switch(fault){
            case Fault::blend:io=0x1108;break;
            case Fault::tex_coord:io=0x1210;break;
            case Fault::header:io=0x1188;why=Static1CaptureFailure::packet;break;
            case Fault::vp:io=0x118c;why=Static1CaptureFailure::source;break;
            case Fault::fp:io=0x11fc;why=Static1CaptureFailure::source;break;
            case Fault::vertex:io=0x1224;why=Static1CaptureFailure::source;break;
            case Fault::draw:io=0x1268;break;
            case Fault::ref:io=0x1278;break;
            case Fault::descriptor:io=0x1000;why=Static1CaptureFailure::metadata;break;
            default:CHECK(false);
        }
        CHECK(obs->failure==why && obs->reject_io==io);
        std::cout<<"REFUSED fault="<<unsigned(fault)<<" io="<<std::hex<<obs->reject_io<<std::dec<<" no partial capture or GPU change\n";
    }
}
int main(int argc,char** argv){
    CHECK(argc==2 || (argc==3 && std::string_view(argv[2])=="--state-prefix"));
    const bool state_prefix=argc==3;auto b=read(argv[1]);auto expected=sources(b);
    for(auto fault:{Fault::none,Fault::no_profile,Fault::blend,Fault::tex_coord,Fault::header,
                    Fault::vp,Fault::fp,Fault::vertex,Fault::draw,Fault::ref,Fault::descriptor})run(b,expected,fault,state_prefix);
    std::cout<<"static1 live read-only capture validation checks="<<checks<<" no renderer or frame\n";
}
