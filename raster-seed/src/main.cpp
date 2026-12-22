#include "raster_seed/raster.hpp"

#include <array>
#include <iostream>

int main() {
    using namespace raster_seed;
    constexpr Rgba8 ink{255,0,0,255};
    std::array<Rgba8, 36> pixels{};
    const auto d = triangle({pixels, 6, 6, 6}, {-256,256,ink}, {256,256,ink}, {-256,-256,ink},
                            {{0,0,6,6}, {1,1,4,4}});
    std::cout << "SYNTHETIC SOFTWARE COVERAGE, NOT GPU OR GAMEPLAY\n";
    for (std::size_t i = 0; i < pixels.size(); ++i) {
        std::cout << (pixels[i] == ink ? '#' : '.');
        if ((i + 1) % 6 == 0) std::cout << '\n';
    }
    std::cout << "candidates=" << d.candidates << " covered=" << d.covered << '\n';
    return std::cout ? 0 : 1;
}
