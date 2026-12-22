#include "fixtures.hpp"
#include "renderer.hpp"
#include <string_view>
int main(int argc,char** argv){
    using namespace textured_fixture;
    const bool cpu=argc==4 && std::string_view(argv[1])=="--require-cpu";
    if(argc!=(cpu?4:3))return 2;
    try{
        for(auto mode : {Variant::original,Variant::reversed_uv,Variant::clipped,Variant::clamp,Variant::moved}){
            const auto [fifo,vdata,tdata]=inputs(mode);
            const auto d=decode(fifo,vdata,tdata);
            const vulkan_seed::Triangle triangle{d.positions,d.scissor};
            vulkan_seed::TextureFixture tex{d.texture.width(),d.texture.height(),d.texture.texels(),{}};
            for(unsigned i=0;i<3;++i)tex.uv_q8[i]={d.uv[i].a,d.uv[i].b};
            const auto frame=vulkan_seed::render_textured_triangle(triangle,tex,cpu,argv[cpu?2:1],argv[cpu?3:2]);
            const auto gold=expected(mode),sw=software(d);
            for(unsigned i=0;i<16;++i)if(frame.pixels[i]!=gold[i] || gold[i]!=sw[i])
                throw std::runtime_error("variant "+std::to_string(int(mode))+" pixel mismatch at "+std::to_string(i));
            constexpr const char* labels[]{"original","uv-reversed","scissored","clamp","position-moved"};
            std::cout<<"guest-textured-triangle "<<labels[int(mode)]<<" graphics+software exact=16/16 RGBA "<<frame.device<<"\n";
        }
    }catch(const std::exception& e){std::cerr<<"textured triangle: "<<e.what()<<'\n';return 1;}
}
