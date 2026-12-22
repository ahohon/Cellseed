#include "fixtures.hpp"
#include "renderer.hpp"
#include <string_view>
int main(int argc,char** argv){
    using namespace combined_fixture;
    const bool cpu=argc==4 && std::string_view(argv[1])=="--require-cpu";
    if(argc!=(cpu?4:3))return 2;
    try{
        for(auto c:cases){
            const auto in=inputs(c);const auto r=decode(in.fifo,in.vertices,in.texture,in.z);
            const auto gold=expected(c);
            CHECK(r.software_depth==gold.depth);
            std::array<vulkan_seed::CombinedDraw,2> batches{};
            for(unsigned i=0;i<2;++i){
                const auto& d=r.triangles[i];const auto state=r.state[i];
                auto& b=batches[i];b.geometry={d.positions,d.scissor,r.fixture_z[i]};
                b.depth={state.test,state.write,static_cast<unsigned>(state.compare)};
                for(unsigned j=0;j<3;++j)b.uv_q8[j]={d.uv[j].a,d.uv[j].b};
            }
            const auto& tex=r.triangles[0].texture;
            auto gpu=vulkan_seed::render_combined_pair(batches,tex.width(),tex.height(),tex.texels(),cpu,argv[cpu?2:1],argv[cpu?3:2]);
            for(unsigned i=0;i<16;++i)if(gpu.pixels[i]!=gold.color[i] || gpu.pixels[i]!=r.software_rgba[i])
                throw std::runtime_error(std::string(names[int(c)])+" pixel "+std::to_string(i)+" mismatch");
            std::cout<<"combined-pass "<<names[int(c)]<<" 2 draws/1 pass 16/16 RGBA "<<gpu.device<<"\n";
        }
    }catch(const std::exception& e){std::cerr<<"combined pass: "<<e.what()<<'\n';return 1;}
}
