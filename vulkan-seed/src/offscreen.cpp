#include "renderer.hpp"
#include <iostream>
#include <stdexcept>
#include <string_view>
namespace {
constexpr unsigned width=4, height=4;
using Pixel=raster_seed::Rgba8;
using Bitmap=std::array<Pixel,16>;
constexpr Pixel ink{0x2d,0xc0,0xfa,0xff}, background{};
constexpr raster_seed::Vertex a{-256,256,ink}, b{256,256,ink}, c{-256,-256,ink};
int compare(const Bitmap& vk) {
    Bitmap sw{};
    const auto pass = raster_seed::triangle({sw,width,height,width},a,b,c,{{0,0,width,height},{0,0,width,height}});
    if (pass.covered != 6) throw std::runtime_error("software baseline changed");
    unsigned stable = 0, full = 0, ties = 0;
    for (std::size_t i=0; i<vk.size(); ++i) {
        const auto d = i % width + i / width;
        const bool on_edge = d == 3;
        const auto expected = d < 3 ? ink : background;
        if (sw[i] != expected) throw std::runtime_error("software baseline disagrees with exact golden pixel");
        if (!on_edge && vk[i] != expected) throw std::runtime_error("Vulkan stable readback mismatch at pixel " + std::to_string(i));
        if (on_edge && vk[i] != ink && vk[i] != background)
            throw std::runtime_error("Vulkan produced an invalid single-sample edge pixel");
        stable += !on_edge;
        full += vk[i] == sw[i];
        ties += on_edge && vk[i] != sw[i];
    }
    for (std::size_t i=0;i<vk.size();++i) {
        std::cout << (vk[i] == ink ? '#' : '.');
        if ((i+1) % width == 0) std::cout << '\n';
    }
    std::cout << "stable_exact=" << stable << "/12 full_exact=" << full << "/16 edge_disagreements=" << ties << '\n';
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    const bool require_cpu = argc == 4 && std::string_view(argv[1]) == "--require-cpu";
    if (argc != 3 && !require_cpu) {
        std::cerr << "usage: offscreen-vk [--require-cpu] triangle.vert.spv triangle.frag.spv\n";
        return 2;
    }
    try {
        const int offset = require_cpu ? 2 : 1;
        const auto vk = vulkan_seed::render({a,b,c},require_cpu,argv[offset],argv[offset+1]);
        std::cout << "VULKAN OFFSCREEN TRIANGLE, SYNTHETIC AND NOT FPS\n"
                  << "device=" << vk.device
                  << " class=" << (vk.software_cpu ? "CPU software" : "non-CPU")
                  << " readback=" << (vk.coherent ? "host-coherent" : "host-visible/invalidate")
                  << '\n';
        return compare(vk.pixels);
    } catch (const std::exception& e) {
        std::cerr << "offscreen-vk: " << e.what() << '\n';
        return 1;
    }
}
