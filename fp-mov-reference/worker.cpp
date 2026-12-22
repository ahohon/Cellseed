#include "../vp-mov-reference/vp.hpp"
#include "renderer.hpp"
#include "../texture-reference/texture.hpp"
#include <array>
#include <bit>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using RGBA=raster_seed::Rgba8;
using Vec=std::array<float,4>;
constexpr std::array<raster_seed::Vertex,3> verts={{{-256,256,{}},{768,256,{}},{-256,-768,{}}}};
constexpr std::array<std::array<std::int32_t,2>,3> attr={{{0,0},{512,0},{0,512}}};

texture_ref::Bytes snapshot(const char* path, std::size_t limit) {
    std::ifstream input(path,std::ios::binary);
    if(!input) throw std::runtime_error("cannot open texture capture");
    texture_ref::Bytes bytes(limit+1);
    input.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
    auto n=static_cast<std::size_t>(input.gcount());
    if(input.bad()||n==0||n>limit) throw std::runtime_error("texture capture size");
    bytes.resize(n);
    return bytes;
}

vp_mov::Program load(const std::filesystem::path& f){
    std::ifstream s(f,std::ios::binary);
    if(!s)throw std::runtime_error("cannot open guest VP");
    std::array<std::uint8_t,145> bytes{};
    s.read(reinterpret_cast<char*>(bytes.data()),bytes.size());
    const auto n=s.gcount();
    if(s.bad()||n<32||n>144)throw std::runtime_error("guest VP prefix size");
    return vp_mov::Program::upload({bytes.data(),static_cast<std::size_t>(n)});
}
std::string vertex(const vp_mov::Program& vp,bool color){
    std::string source=R"(#version 450
layout(push_constant) uniform Attributes { vec4 p01; vec4 p2a0; vec4 a12; } f;
layout(location=0) out vec4 varying0;
void main(){
    vec2 p=gl_VertexIndex==0?f.p01.xy:(gl_VertexIndex==1?f.p01.zw:f.p2a0.xy);
    vec2 a=gl_VertexIndex==0?f.p2a0.zw:(gl_VertexIndex==1?f.a12.xy:f.a12.zw);
    vec4 i0=vec4(p,0,1),i1=vec4(a,0,1),o0,o1,o7;
)";
    unsigned masks[8]{};
    constexpr char lane[]="xyzw";
    for(const auto&m:vp.moves()){
        if(m.binary()||m.src_temp||m.dst_temp||m.src_negative||m.src>1||
           (m.dst!=0&&m.dst!=1&&m.dst!=7))throw std::runtime_error("VP link: unsupported producer");
        for(unsigned j=0;j<4;++j)if(m.lane_mask&(1u<<j)){
            source+="    o"+std::to_string(m.dst)+"."+lane[j]+"=i"+std::to_string(m.src)+"."+lane[m.read_lane[j]]+";\n";
        }
        masks[m.dst]|=m.lane_mask;
    }
    const unsigned varying=color?1:7;
    if(masks[0]!=15||masks[varying]!=15)throw std::runtime_error("VP link: undefined POSITION or selected varying");
    return source+"    gl_Position=vec4(o0.x,-o0.y,o0.zw); varying0=o"+std::to_string(varying)+";\n}\n";
}
vp_mov::Register reg(Vec v){
    vp_mov::Register r{};r.defined=15;
    for(unsigned i=0;i<4;i++)r.bits[i]=std::bit_cast<std::uint32_t>(v[i]);
    return r;
}
void inputs(const vp_mov::Program& vp,bool color){
    std::array<Vec,3> values{};
    for(unsigned i=0;i<3;i++){
        vp_mov::Bank bank{};
        const auto pos=reg({verts[i].x/256.f,verts[i].y/256.f,0,1});
        bank[0]=pos;bank[1]=reg({attr[i][0]/256.f,attr[i][1]/256.f,0,1});
        auto result=vp.evaluate(bank);auto v=result[color?1:7];
        if(result[0].defined!=15||result[0].bits!=pos.bits||v.defined!=15)
            throw std::runtime_error("CPU interpolator requires unchanged full-viewport geometry and full varying");
        for(unsigned j=0;j<4;j++)values[i][j]=std::bit_cast<float>(v.bits[j]);
    }
    for(unsigned y=0;y<4;y++)for(unsigned x=0;x<4;x++){
        // Geometry spans screen coordinates (0,0),(8,0),(0,8), w=1. All 16 centers are inside.
        const float u=(2*x+1)/16.f,v=(2*y+1)/16.f;
        for(unsigned j=0;j<4;j++)
            std::cout<<values[0][j]*(1-u-v)+values[1][j]*u+values[2][j]*v<<' ';
        std::cout<<'\n';
    }
}
}
int main(int argc,char** argv){
    try{
        const std::string_view mode=argc>1?argv[1]:"";
        if((mode=="vertex"||mode=="inputs")&&argc==4){
            const std::string_view semantic=argv[3];const bool color=semantic=="col0";
            if(!color&&semantic!="tex0")throw std::runtime_error("unsupported varying link");
            const auto vp=load(argv[2]);auto generated=vertex(vp,color);
            if(mode=="vertex")std::cout<<generated;else inputs(vp,color);
        }else if(mode=="render"||mode=="render-texture"){
            const int count=mode=="render"?4:6;
            const bool cpu=argc==count+1&&std::string_view(argv[count])=="--require-cpu";
            if(argc!=count&&!cpu) throw std::runtime_error("invalid render arguments");
            // Only MOV uses the inert descriptor. TEX reads the guest linear
            // texture through the independent C++ FIFO and memory decoder.
            const std::array<RGBA,1> dummy={{{17,19,23,29}}};
            vulkan_seed::TextureFixture data{1,1,dummy,attr};
            std::optional<texture_ref::Texture> texture;
            if(mode=="render-texture"){
                const auto fifo=snapshot(argv[4],60), memory=snapshot(argv[5],4096);
                texture=texture_ref::Texture::decode(fifo,memory);
                data={texture->width(),texture->height(),texture->texels(),attr};
            }
            auto frame=vulkan_seed::render_textured_triangle({verts,{0,0,4,4}},data,cpu,argv[2],argv[3]);
            std::cerr<<"Vulkan device: "<<frame.device<<'\n';
            std::cout<<std::hex<<std::setfill('0');
            for(auto p:frame.pixels)for(auto x:{p.r,p.g,p.b,p.a})std::cout<<std::setw(2)<<static_cast<unsigned>(x);
            std::cout<<'\n';
        }else throw std::runtime_error("worker usage: vertex|inputs VP-prefix col0|tex0 / render vertex.spv fragment.spv [--require-cpu] / render-texture vertex.spv fragment.spv fifo memory [--require-cpu]");
    }catch(const std::exception& e){std::cerr<<"fragment reference: "<<e.what()<<'\n';return 1;}
}
