#include "dp4_constants.hpp"
#include "io.hpp"
#ifndef DP4_CPU_ONLY
#include "renderer.hpp"
#endif
#include <array>
#include <bit>
#include <iomanip>
#include <iostream>
#include <string_view>
namespace {
using Pair2=std::array<std::array<std::int32_t,2>,3>;
constexpr Pair2 geometry={{{-256,256},{768,256},{-256,-768}}};
constexpr Pair2 tex_regular={{{0,0},{512,0},{0,512}}};
constexpr Pair2 tex_swap={{{0,0},{0,512},{512,0}}};
struct Inputs {Pair2 pos,tex;std::array<std::uint32_t,3> colors;};
std::uint32_t be(vp_mov::Bytes b,unsigned p){
    const auto i=p*4;
    return (std::uint32_t(b[i])<<24)|(std::uint32_t(b[i+1])<<16)|
           (std::uint32_t(b[i+2])<<8)|b[i+3];
}
Inputs decode_input(vp_mov::Bytes b){
    if(b.size()!=60)throw std::invalid_argument("expected 15-word pair input");
    Inputs out{};unsigned i=0;
    for(auto& p:out.pos)for(auto& x:p)x=std::bit_cast<std::int32_t>(be(b,i++));
    for(auto& p:out.tex)for(auto& x:p)x=std::bit_cast<std::int32_t>(be(b,i++));
    for(auto& c:out.colors)c=be(b,i++);
    // Only the two exact texture-coordinate profiles and covered large
    // triangle geometry are proven on this authored fixture.
    if(out.pos!=geometry||(out.tex!=tex_regular&&out.tex!=tex_swap))
        throw std::invalid_argument("pair geometry/UV outside exact profile");
    return out;
}
void validate_matrix(const vp_mov::MatrixConstants& m){
    constexpr std::array<std::uint32_t,16> expected{
        0x3f800000,0,0,0, 0,0x3f800000,0,0, 0,0,0x3f800000,0, 0,0,0,0x3f800000};
    auto raw=m.words;
    if(raw[3]!=0 && raw[3]!=0x3f000000 && raw[3]!=0x3f800000)
        throw std::invalid_argument("pair matrix translation outside exact profile");
    raw[3]=0;
    if(raw!=expected)throw std::invalid_argument("pair matrix outside exact profile");
}
vp_mov::Register reg(std::int32_t x,std::int32_t y){
    return {{std::bit_cast<std::uint32_t>(x/256.f),std::bit_cast<std::uint32_t>(y/256.f),0,0x3f800000},15};
}
vp_mov::Register color(std::uint32_t packed){
    vp_mov::Register r{};r.defined=15;
    for(unsigned j=0;j<4;++j)r.bits[j]=std::bit_cast<std::uint32_t>(float((packed>>(j*8))&255u)/256.f);
    return r;
}
void cpu(const vp_mov::Program& vp,const vp_mov::MatrixConstants& matrix,const Inputs& inputs){
    std::array<vp_mov::Bank,3> outputs{};
    for(unsigned i=0;i<3;++i){
        vp_mov::Bank b{};b[0]=reg(inputs.pos[i][0],inputs.pos[i][1]); b[1]=color(inputs.colors[i]);b[2]=reg(inputs.tex[i][0],inputs.tex[i][1]);
        outputs[i]=vp.evaluate(b,matrix.bank());
        for(auto slot:{0u,1u,7u})if(outputs[i][slot].defined!=15)throw std::runtime_error("undefined pair output");
    }
    // Buffer all validation/evaluation before printing any results.
    std::cout<<std::hex<<std::setfill('0');
    for(const auto& out:outputs){
        for(auto slot:{0u,1u,7u})for(auto v:out[slot].bits)std::cout<<std::setw(8)<<v<<' ';
        std::cout<<'\n';
    }
}
}
int main(int argc,char** argv){
    try{
        const std::string_view mode=argc>1?argv[1]:"";
        if((mode=="vertex"||mode=="cpu")&&argc==5){
            const auto vbytes=vp_test_io::read(argv[2]),cbytes=vp_test_io::read(argv[3]),ibytes=vp_test_io::read(argv[4]);
            const auto p=vp_mov::Program::upload(vbytes,vp_mov::Profile::direct_dp4_constants);
            const auto m=vp_mov::MatrixConstants::decode(cbytes);validate_matrix(m);
            const auto input=decode_input(ibytes);
            const auto source=p.fixture_matrix_tex_color_glsl(m.first);
            if(mode=="vertex")std::cout<<source;else cpu(p,m,input);
#ifndef DP4_CPU_ONLY
        }else if(mode=="abi-reject"&&argc==2){
            const std::array<raster_seed::Vertex,3> verts={{{-256,256,{}},{768,256,{}},{-256,-768,{}}}};
            const std::array<raster_seed::Rgba8,1> dummy={{{17,19,23,29}}};
            const std::array<std::uint32_t,16> matrix{};
            const std::array<std::uint32_t,3> colors{};
            const auto bad=[&](const vulkan_seed::TextureFixture& fixture){
                try{(void)vulkan_seed::render_textured_triangle({verts,{0,0,4,4}},fixture,true,nullptr,nullptr);}
                catch(const std::invalid_argument& e){
                    if(std::string_view(e.what())=="vertex color fixture requires three packed Q8 words and four float4 rows")return;
                    throw;
                }
                throw std::runtime_error("invalid color ABI accepted");
            };
            bad({1,1,dummy,tex_regular,matrix,{colors.data(),1}});
            bad({1,1,dummy,tex_regular,{},colors});
            std::cout<<"two malformed color ABI captures atomically rejected before Vulkan setup\n";
        }else if(mode=="render"&&(argc==6||argc==7)){
            const bool software=argc==7&&std::string_view(argv[6])=="--require-cpu";
            if(argc==7&&!software)throw std::invalid_argument("unknown render flag");
            const auto cbytes=vp_test_io::read(argv[2]),ibytes=vp_test_io::read(argv[3]);
            const auto m=vp_mov::MatrixConstants::decode(cbytes);validate_matrix(m);
            const auto input=decode_input(ibytes);
            const std::array<raster_seed::Vertex,3> verts={{{input.pos[0][0],input.pos[0][1],{}},
                {input.pos[1][0],input.pos[1][1],{}},{input.pos[2][0],input.pos[2][1],{}}}};
            const std::array<raster_seed::Rgba8,1> dummy={{{17,19,23,29}}};
            const vulkan_seed::TextureFixture fixture{1,1,dummy,input.tex,m.words,input.colors};
            const auto f=vulkan_seed::render_textured_triangle({verts,{0,0,4,4}},fixture,software,argv[4],argv[5]);
            std::cerr<<"Vulkan device="<<f.device<<'\n';
            std::cout<<std::hex<<std::setfill('0');
            for(auto p:f.pixels)for(auto x:{p.r,p.g,p.b,p.a})std::cout<<std::setw(2)<<unsigned(x);
            std::cout<<'\n';
#endif
        }else throw std::invalid_argument("usage: vertex|cpu VP-prefix constants input / render constants input vertex.spv fragment.spv [--require-cpu]");
        return 0;
    }catch(const std::exception&e){std::cerr<<"static pair reference: "<<e.what()<<'\n';return 1;}
}
