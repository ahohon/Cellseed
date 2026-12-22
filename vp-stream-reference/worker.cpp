#include "files.hpp"
#include "renderer.hpp"
#include <iostream>
#include <map>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#include <cstdio>
#endif
namespace {
std::string rgba(const vp_stream::Image& image){
    static constexpr char hex[]="0123456789abcdef";std::string s;
    for(const auto& px:image)for(auto x:{px.r,px.g,px.b,px.a}){s+=hex[x>>4];s+=hex[x&15];}
    return s;
}
}
int main(int argc,char** argv){
#ifdef _WIN32
    _setmode(_fileno(stdout),_O_BINARY);
    _setmode(_fileno(stdin),_O_BINARY);
#endif
    const bool cpu=argc==6 && std::string_view(argv[5])=="--require-cpu";
    if(argc!=(cpu?6:5))return 2;
    try{
        using namespace vp_stream;
        const auto fifo=stream_file::read(argv[1],fifo_cap),verts=stream_file::read(argv[2],vertex_cap),texture=stream_file::read(argv[3],texture_cap);
        const auto plan=prepare(fifo,verts,texture); // no compile, draw or partial user output before complete validation
        const std::filesystem::path root=argv[4];std::map<Bytes,unsigned> compiled;
        unsigned i=0;
        for(const auto& d:plan.draws){
            auto [entry,fresh]=compiled.try_emplace(d.program->raw,static_cast<unsigned>(compiled.size()));
            const auto id=entry->second;
            if(fresh){
                const auto& s=d.program->source;
                std::cout<<"COMPILE "<<id<<' '<<s.size()<<'\n'<<s<<std::flush;
                std::string reply;if(!std::getline(std::cin,reply) || reply!="OK "+std::to_string(id))
                    throw std::runtime_error("runtime shader compilation not confirmed");
            }
            const auto vs=(root/("p"+std::to_string(id)+".spv")).string();
            const auto fs=(root/"fixture-fragment.spv").string();
            const auto& g=d.input;
            vulkan_seed::TextureFixture t{g.texture.width(),g.texture.height(),g.texture.texels(),{}};
            for(unsigned k=0;k<3;k++)t.uv_q8[k]={g.uv[k].a,g.uv[k].b};
            const auto result=vulkan_seed::render_textured_triangle({g.positions,g.scissor},t,cpu,vs.c_str(),fs.c_str());
            if(result.pixels!=d.software)throw std::runtime_error("GPU differs from bound CPU program on draw "+std::to_string(i));
            if(!i)std::cerr<<"Vulkan device: "<<result.device<<'\n';
            std::cout<<"FRAME "<<i++<<' '<<d.start_slot<<' '<<id<<' '<<rgba(result.pixels)<<'\n'<<std::flush;
        }
        std::cout<<"DONE "<<plan.uploads<<' '<<plan.draws.size()<<' '<<compiled.size()<<'\n';
    }catch(const std::exception& e){std::cerr<<"stream replay: "<<e.what()<<'\n';return 1;}
}
