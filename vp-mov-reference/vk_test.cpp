#include "io.hpp"
#include "../textured-triangle-reference/fixtures.hpp"
#include "renderer.hpp"
#include <bit>
#include <string_view>
namespace {
using namespace textured_fixture;
vp_mov::Register slot(std::int32_t a,std::int32_t b){
    return {{std::bit_cast<std::uint32_t>(a/256.f),std::bit_cast<std::uint32_t>(b/256.f),0,0x3f800000},15};
}
enum class Scene { identity, swapped, product, signedsw, self, chain, sum, difference, add_chain, offset, minimum, maximum, bounds, bound_pos, mixed_bound };
void run(bool cpu,Scene mode,const char* cmd,const char* shader,const char* frag){
    const bool mm=mode>=Scene::minimum;
    const bool add=mode>=Scene::sum && !mm, mul=mode>=Scene::product && mode<Scene::sum;
    const auto profile=mm?vp_mov::Profile::finite_minmax:(add?vp_mov::Profile::mov_mul_add:
                       (mul?vp_mov::Profile::mov_mul:vp_mov::Profile::mov_only));
    // A real emulated PPU copy is included in this synthetic upload capture.
    const auto prefix=ppu_copy(vp_test_io::read(cmd));const auto vp=vp_mov::Program::upload(prefix,profile);
    const auto [fifo,vdata,tdata]=inputs((mul || (add && mode!=Scene::offset) || (mm && mode!=Scene::bound_pos))?Variant::clamp:Variant::original);
    const auto d=decode(fifo,vdata,tdata);
    auto transformed=d;
    for(unsigned i=0;i<3;++i){
        vp_mov::Bank b{};b[0]=slot(d.positions[i].x,d.positions[i].y);b[1]=slot(d.uv[i].a,d.uv[i].b);
        const auto o=vp.evaluate(b);
        if(o[0].defined!=15 || (o[7].defined&3)!=3 || o[0].bits[2]!=0 || o[0].bits[3]!=0x3f800000)
            throw std::runtime_error("outside orthographic software comparison");
        const auto q=[](std::uint32_t bits){
            const auto v=std::bit_cast<float>(bits)*256.f;
            if(!(v>=-4096 && v<=4096) || static_cast<int>(v)!=v)throw std::runtime_error("non-Q8 component");
            return static_cast<std::int32_t>(v);
        };
        transformed.positions[i].x=q(o[0].bits[0]);transformed.positions[i].y=q(o[0].bits[1]);
        transformed.uv[i]={q(o[7].bits[0]),q(o[7].bits[1])};
    }
    // Hardware receives the ORIGINAL guest attributes, not CPU-transformed outputs.
    vulkan_seed::TextureFixture tex{d.texture.width(),d.texture.height(),d.texture.texels(),{}};
    for(unsigned i=0;i<3;++i)tex.uv_q8[i]={d.uv[i].a,d.uv[i].b};
    const auto result=vulkan_seed::render_textured_triangle({d.positions,d.scissor},tex,cpu,shader,frag);
    auto gold=expected(Variant::original);
    if(mode==Scene::swapped){
        // Fixed pixel oracle: opposite half of image, nearest texels reordered.
        constexpr std::array<int,16> ids={-1,-1,-1,2,-1,-1,2,2,-1,1,0,0,1,1,0,0};
        for(unsigned i=0;i<16;++i)gold[i]=ids[i]<0?Pixel{}:texture_fixture::golden[ids[i]];
    }
    if(mul){
        // Original right-angled triangle. At the three vertices the clamped-case
        // UVs before arithmetic are (-.5,-.5), (1.5,-.5), (-.5,1.5).
        constexpr std::array<int,16> product={1,1,1,-1,1,1,-1,-1,1,-1,-1,-1,-1,-1,-1,-1};
        constexpr std::array<int,16> signedsw={0,0,0,-1,0,1,-1,-1,1,-1,-1,-1,-1,-1,-1,-1};
        constexpr std::array<int,16> self={0,0,0,-1,0,0,-1,-1,0,-1,-1,-1,-1,-1,-1,-1};
        constexpr std::array<int,16> chain={0,1,1,-1,0,1,-1,-1,0,-1,-1,-1,-1,-1,-1,-1};
        const auto& ids=mode==Scene::product?product:(mode==Scene::signedsw?signedsw:(mode==Scene::chain?chain:self));
        for(unsigned i=0;i<16;++i)gold[i]=ids[i]<0?Pixel{}:texture_fixture::golden[ids[i]];
    }
    if(add){
        // Fixed independent pixel oracles. In the offset case the triangle spans
        // screen-space vertices (0,0), (6,0), (0,2), crossing the clip boundary.
        constexpr std::array<int,16> sum={2,2,3,-1,2,2,-1,-1,2,-1,-1,-1,-1,-1,-1,-1};
        constexpr std::array<int,16> diff={1,0,0,-1,1,1,-1,-1,1,-1,-1,-1,-1,-1,-1,-1};
        constexpr std::array<int,16> chain={2,0,1,-1,2,0,-1,-1,2,-1,-1,-1,-1,-1,-1,-1};
        constexpr std::array<int,16> offset={0,0,0,1,2,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1};
        const auto& ids=mode==Scene::sum?sum:(mode==Scene::difference?diff:(mode==Scene::add_chain?chain:offset));
        for(unsigned i=0;i<16;++i)gold[i]=ids[i]<0?Pixel{}:texture_fixture::golden[ids[i]];
    }
    if(mm){
        // Fixed oracles derived from the three transformed vertex values, not from either renderer.
        constexpr std::array<int,16> lo={0,0,0,-1,0,0,-1,-1,0,-1,-1,-1,-1,-1,-1,-1};
        constexpr std::array<int,16> hi={2,2,3,-1,2,2,-1,-1,2,-1,-1,-1,-1,-1,-1,-1};
        constexpr std::array<int,16> nested={0,0,3,-1,0,1,-1,-1,1,-1,-1,-1,-1,-1,-1,-1};
        constexpr std::array<int,16> pos={-1,-1,-1,-1,-1,-1,-1,-1,0,0,1,-1,2,-1,-1,-1};
        constexpr std::array<int,16> all={1,3,3,-1,3,3,-1,-1,3,-1,-1,-1,-1,-1,-1,-1};
        const auto& ids=mode==Scene::minimum?lo:(mode==Scene::maximum?hi:(mode==Scene::bounds?nested:(mode==Scene::bound_pos?pos:all)));
        for(unsigned i=0;i<16;++i)gold[i]=ids[i]<0?Pixel{}:texture_fixture::golden[ids[i]];
    }
    const auto sw=software(transformed);
    for(unsigned i=0;i<16;++i){
        if(sw[i]!=gold[i])throw std::runtime_error("software vs hand pixel "+std::to_string(i));
        if(result.pixels[i]!=gold[i])throw std::runtime_error("Vulkan vs hand pixel "+std::to_string(i));
    }
    constexpr const char* names[]={"identity","xy-swapped","MUL input*R0","MUL negated-swizzle*R0","MUL same-input/selectors","MUL chained via R0","ADD via R0","ADD negated slot 2","ADD chained via R0","ADD masked POSITION.xy","MIN via R0","MAX via R0","MIN/MAX chain","MIN masked POSITION.xy","ADD/MIN/MUL/MAX via R0"};
    std::cout<<names[static_cast<unsigned>(mode)]<<" RSX VP -> generated vertex SPIR-V: graphics+software+gold exact=16/16 RGBA "<<result.device<<'\n';
}
}
int main(int argc,char** argv) {
    const bool add=argc>=2 && std::string_view(argv[1])=="--add";
    const bool mm=argc>=2 && std::string_view(argv[1])=="--minmax";
    if(mm || add || (argc>=2 && std::string_view(argv[1])=="--mul")){
        const int count=mm?5:4;
        const bool cpu=argc==2*count+4 && std::string_view(argv[2])=="--require-cpu";
        if(argc!=2*count+(cpu?4:3))return 2;
        const auto k=cpu?3:2;
        try{
            const auto first=mm?Scene::minimum:(add?Scene::sum:Scene::product);
            for(int i=0;i<count;i++)run(cpu,static_cast<Scene>(static_cast<unsigned>(first)+i),
                                         argv[k+2*i],argv[k+2*i+1],argv[k+2*count]);
        }catch(const std::exception& e){std::cerr<<(mm?"vp-minmax: ":(add?"vp-add: ":"vp-mul: "))<<e.what()<<'\n';return 1;}
        return 0;
    }
    const bool cpu=argc==7 && std::string_view(argv[1])=="--require-cpu";
    if(argc!=(cpu?7:6))return 2;
    const auto k=cpu?2:1;
    try{run(cpu,Scene::identity,argv[k],argv[k+1],argv[k+4]);run(cpu,Scene::swapped,argv[k+2],argv[k+3],argv[k+4]);}
    catch(const std::exception& e){std::cerr<<"vp-mov: "<<e.what()<<'\n';return 1;}
}
