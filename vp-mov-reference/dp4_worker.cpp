#include "dp4_constants.hpp"
#include "io.hpp"
#ifndef DP4_CPU_ONLY
#include "renderer.hpp"
#endif
#include <bit>
#include <array>
#include <iostream>
#include <iomanip>
#include <string_view>
namespace {
constexpr std::array<std::array<std::int32_t,2>,3> pos={{{-256,256},{768,256},{-256,-768}}};
constexpr std::array<std::array<std::int32_t,2>,3> attr={{{0,0},{512,0},{0,512}}};
vp_mov::Register reg(std::int32_t x,std::int32_t y){
    return {{std::bit_cast<std::uint32_t>(x/256.f),std::bit_cast<std::uint32_t>(y/256.f),0,0x3f800000},15};
}
void cpu(const vp_mov::Program& vp,const vp_mov::MatrixConstants& matrix){
    for(unsigned i=0;i<3;++i){
        vp_mov::Bank b{};b[0]=reg(pos[i][0],pos[i][1]);b[3]=reg(attr[i][0],attr[i][1]);
        const auto out=vp.evaluate(b,matrix.bank());
        if(out[0].defined!=15||out[1].defined!=15)throw std::runtime_error("undefined POSITION or COL0");
        std::cout<<std::hex<<std::setfill('0');
        for(auto slot:{0u,1u})for(auto v:out[slot].bits)std::cout<<std::setw(8)<<v<<' ';
        std::cout<<'\n';
    }
}
}
int main(int argc,char**argv){
    try{
        const std::string_view mode=argc>1?argv[1]:"";
        if((mode=="vertex"||mode=="cpu")&&argc==4){
            const auto vbytes=vp_test_io::read(argv[2]),cbytes=vp_test_io::read(argv[3]);
            const auto p=vp_mov::Program::upload(vbytes,vp_mov::Profile::direct_dp4_constants);
            const auto m=vp_mov::MatrixConstants::decode(cbytes);
            if(mode=="vertex")std::cout<<p.fixture_matrix_color_glsl(m.first);
            else cpu(p,m);
#ifndef DP4_CPU_ONLY
        }else if(mode=="render"&&(argc==5||argc==6)){
            const bool software=argc==6&&std::string_view(argv[5])=="--require-cpu";
            if(argc==6&&!software)throw std::invalid_argument("unknown render flag");
            const auto cbytes=vp_test_io::read(argv[2]);
            const auto m=vp_mov::MatrixConstants::decode(cbytes);
            const std::array<raster_seed::Vertex,3> verts={{{pos[0][0],pos[0][1],{}},{pos[1][0],pos[1][1],{}},{pos[2][0],pos[2][1],{}}}};
            const std::array<raster_seed::Rgba8,1> dummy={{{17,19,23,29}}};
            // Hardware gets source positions/attributes and raw guest constant
            // words, not transformed CPU positions or colors. Same SPIR-V can
            // rerun with a different constant packet.
            const vulkan_seed::TextureFixture data{1,1,dummy,attr,m.words};
            const auto f=vulkan_seed::render_textured_triangle({verts,{0,0,4,4}},data,software,argv[3],argv[4]);
            std::cerr<<"Vulkan device="<<f.device<<'\n';
            std::cout<<std::hex<<std::setfill('0');
            for(auto p:f.pixels)for(auto x:{p.r,p.g,p.b,p.a})std::cout<<std::setw(2)<<unsigned(x);
            std::cout<<'\n';
#endif
        }else throw std::invalid_argument("usage: vertex|cpu VP-prefix constants / render constants vertex.spv fragment.spv [--require-cpu]");
        return 0;
    }catch(const std::exception&e){std::cerr<<"DP4 reference: "<<e.what()<<'\n';return 1;}
}
