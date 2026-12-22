#include "fixtures.hpp"
#include "renderer.hpp"
#include <string_view>

namespace {
using namespace depth_fixture;
void verify(const char* label, const std::vector<Step>& steps, unsigned redmask,unsigned greenmask,
            bool cpu,const char* vs,const char* fs) {
    const auto reference=run(steps);
    CHECK(reference && !reference.draws.empty());
    // Depth state fixed for one Vulkan pipeline; do not silently flatten changes
    // of state or discard a mid-frame clear from the software command stream.
    if (reference.clears!=1) throw std::invalid_argument("Vulkan reference requires one initial clear");
    const auto opt=reference.draws.front().settings;
    std::vector<vulkan_seed::Triangle> tris;
    for (const auto& submission : reference.draws) {
        const auto cfg=submission.settings;
        if (cfg.test!=opt.test || cfg.write!=opt.write || cfg.compare!=opt.compare)
            throw std::invalid_argument("Vulkan reference requires homogeneous depth pipeline state");
        const auto& d=submission.triangle;
        tris.push_back({d.vertices,d.scissor,d.reference_z});
    }
    const auto frame=vulkan_seed::render_depth_draws(tris,{opt.test,opt.write,static_cast<unsigned>(opt.compare)},cpu,vs,fs);
    for (unsigned i=0;i<16;++i) {
        const unsigned bit=1u<<i;
        const auto expected=(bit&redmask)?red:((bit&greenmask)?green:Pixel{});
        CHECK((*reference.color)[i]==expected && frame.pixels[i]==expected);
    }
    std::cout << "depth-reference " << label << " verified=16/16 rgba8; " << frame.device << '\n';
}
}
int main(int argc,char** argv) {
    const bool cpu=argc==4 && std::string_view(argv[1])=="--require-cpu";
    if (argc!=(cpu?4:3)) return 2;
    const auto vs=argv[cpu?2:1],fs=argv[cpu?3:2];
    using namespace depth_fixture;
    try {
        constexpr unsigned a=0x137,b=0x26e;
        const auto far=triangle(false,red,49152), near=triangle(true,green,16384);
        const auto c=clear(), f=settings(Compare::less), eq=settings(Compare::lequal);
        verify("far-then-near",{{c,{}},{f,far},{{},near}},a&~b,b,cpu,vs,fs);
        verify("near-then-far",{{c,{}},{f,near},{{},far}},a&~b,b,cpu,vs,fs);
        verify("mask-off",{{c,{}},{settings(Compare::less,false,true),near},{{},far}},a,b&~a,cpu,vs,fs);
        verify("test-off",{{c,{}},{settings(Compare::never,true,false),near},{{},far}},a,b&~a,cpu,vs,fs);
        const auto same=triangle(true,green,49152);
        verify("less-equal-depth",{{c,{}},{f,far},{{},same}},a,b&~a,cpu,vs,fs);
        verify("lequal-equal-depth",{{c,{}},{eq,far},{{},same}},a&~b,b,cpu,vs,fs);
        for (auto steps : {std::vector<Step>{{c,{}},{f,far},{c,{}},{{},near}},
                           std::vector<Step>{{c,{}},{f,far},{eq,near}}}) {
            bool refused=false;
            try { verify("must-not-submit",steps,0,0,cpu,vs,fs); }
            catch (const std::invalid_argument&) { refused=true; }
            CHECK(refused);
        }
    } catch (const std::exception& e) {std::cerr << "depth reference: " << e.what() << '\n';return 1;}
}
