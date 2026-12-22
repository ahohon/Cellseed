#include "raster_seed/raster.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

namespace {
using namespace raster_seed;
constexpr Rgba8 ink{255,0,0,255}, bg{11,22,33,44}, blue{0,0,255,255}, pad{3,5,7,9};
constexpr Vertex a{-256,256,ink}, b{256,256,ink}, c{-256,-256,ink}, d{256,-256,ink};
constexpr RasterOptions square{{0,0,4,4},{0,0,4,4}};

void check(bool good, const char* text) {
    if (!good) { std::cerr << "FAIL: " << text << '\n'; std::exit(1); }
}
#define CHECK(expression) check((expression), #expression)

template<class F> void rejects(F&& fn) {
    try { fn(); CHECK(false); } catch (const std::invalid_argument&) {}
}

void golden_color_winding_and_padding() {
    std::array<Rgba8, 24> p;
    constexpr Vertex va{-256,256,{255,0,0,0}}, vb{256,256,{0,255,0,128}}, vc{-256,-256,{0,0,255,255}};
    const std::array<Rgba8, 16> exact{{
         {191,32,32,48}, {128,96,32,80}, {64,159,32,112}, bg,
         {128,32,96,112}, {64,96,96,144}, bg, bg,
         {64,32,159,175}, bg, bg, bg,
         bg,bg,bg,bg
    }};
    const std::array<Vertex, 3> verts{va,vb,vc};
    std::array<unsigned, 3> indices{0,1,2};
    do {
        p.fill(pad);
        for (std::size_t y = 0; y < 4; ++y) std::fill_n(p.begin() + y*6, 4, bg);
        const auto result = triangle({p,4,4,6}, verts[indices[0]], verts[indices[1]], verts[indices[2]], square);
        CHECK(result.candidates == 16 && result.covered == 6);
        for (std::size_t y = 0; y < 4; ++y) {
            for (std::size_t x = 0; x < 4; ++x) CHECK(p[y*6 + x] == exact[y*4 + x]);
            CHECK(p[y*6 + 4] == pad && p[y*6 + 5] == pad);
        }
    } while (std::next_permutation(indices.begin(), indices.end()));
}

void no_cracks_and_no_cross_draw_at_shared_edge() {
    for (unsigned w = 1; w <= 13; ++w) {
        for (unsigned h = 1; h <= 13; ++h) {
            const Rect view{0, 0, w,h};
            const RasterOptions o{view,view};
            for (bool slash : {true,false}) {
                std::vector<Rgba8> f(w*h,bg), s(w*h,bg);
                const Target tf{f,w,h,w}, ts{s,w,h,w};
                if (slash) {
                    const auto p = triangle(tf,a,b,c,o);
                    const auto q = triangle(ts,b,d,c,o);
                    CHECK(p.covered + q.covered == w*h);
                } else {
                    const auto p = triangle(tf,a,b,d,o);
                    const auto q = triangle(ts,a,d,c,o);
                    CHECK(p.covered + q.covered == w*h);
                }
                for (std::size_t i = 0; i < f.size(); ++i)
                    CHECK((f[i] == ink) != (s[i] == ink));
            }
        }
    }
}

void offscreen_viewport_ndc_and_scissor() {
    std::array<Rgba8, 20> dst;
    dst.fill(bg);
    const auto r = triangle({dst,5,4,5}, {-1000,1000,blue}, {2000,1000,blue}, {-1000,-2000,blue},
                            {{-1,1,5,5},{1,0,10,3}});
    CHECK(r.candidates == 6 && r.covered == 6);
    for (unsigned y = 0; y < 4; ++y)
        for (unsigned x = 0; x < 5; ++x)
            CHECK(dst[y*5+x] == (x >= 1 && x < 4 && y >= 1 && y < 3 ? blue : bg));

    dst.fill(bg);
    // Triangle to the left of the NDC lower bound must not leak into pixels
    // left of the viewport, even if those pixels are within target/scissor.
    const auto outside = triangle({dst,5,4,5}, {-768,256,blue}, {-300,256,blue}, {-768,-256,blue},
                                  {{2,0,3,4},{0,0,5,4}});
    CHECK(!outside.candidates && !outside.covered);
    CHECK(std::count(dst.begin(), dst.end(), bg) == 20);
}

void degenerate_empty_and_budget_are_no_write() {
    std::array<Rgba8, 16> dst;
    dst.fill(bg);
    const Target t{dst,4,4,4};
    CHECK(triangle(t,a,b,a,square).candidates == 0);
    CHECK(triangle(t,a,b,c,{{0,0,4,4},{0,0,0,4}}).candidates == 0);
    CHECK(triangle(t,a,b,c,{{-5,-5,2,2},{0,0,4,4}}).candidates == 0);
    rejects([&] { (void)triangle(t,a,b,c,{{0,0,4,4},{0,0,4,4},15}); });
    CHECK(std::count(dst.begin(), dst.end(), bg) == 16);
    CHECK(triangle(t,a,b,c,{{0,0,4,4},{0,0,4,4},16}).covered == 6);
}

void rejects_bad_storage_or_bounds_and_handles_maxima() {
    std::array<Rgba8, 16> dst;
    dst.fill(bg);
    rejects([&] { (void)triangle({dst,4,4,3},a,b,c,square); });
    rejects([&] { (void)triangle({dst,4,4,5},a,b,c,square); });
    rejects([&] { (void)triangle({dst,2,2,std::numeric_limits<std::size_t>::max()},a,b,c,square); });
    rejects([&] { (void)triangle({dst,0,4,4},a,b,c,square); });
    rejects([&] { (void)triangle({dst,4,4,4},{4097,0,ink},b,c,square); });
    rejects([&] { (void)triangle({dst,4,4,4},a,b,c,{{0,0,4097,4},{0,0,4,4}}); });
    rejects([&] { (void)triangle({dst,4,4,4},a,b,c,{{0,0,4,4},{-4097,0,4,4}}); });
    CHECK(std::count(dst.begin(), dst.end(), bg) == 16);
    const auto huge = triangle({dst,4,4,4}, {-4096,4096,ink},{4096,4096,ink},{4096,-4096,ink},
                               {{-2048,-2048,4096,4096},{0,0,4,4}});
    CHECK(huge.candidates == 16 && huge.covered == 10);
}
} // namespace

int main() {
    golden_color_winding_and_padding();
    no_cracks_and_no_cross_draw_at_shared_edge();
    offscreen_viewport_ndc_and_scissor();
    degenerate_empty_and_budget_are_no_write();
    rejects_bad_storage_or_bounds_and_handles_maxima();
    std::cout << "5 RasterSeed test groups passed\n";
}
