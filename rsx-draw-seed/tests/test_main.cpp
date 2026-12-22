#include "rsx_draw_seed/draw.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <initializer_list>
#include <iostream>

namespace {
using namespace rsx_draw_seed;
using Bytes = std::vector<std::uint8_t>;

void check(bool good, const char* text) {
    if (!good) { std::cerr << "FAIL: " << text << '\n'; std::exit(1); }
}
#define CHECK(expression) check((expression), #expression)

void put(Bytes& result, std::size_t offset, std::uint32_t word) {
    for (unsigned i = 0; i < 4; ++i)
        result.at(offset+i) = static_cast<std::uint8_t>(word >> (24u - 8u*i));
}
Bytes encode(std::initializer_list<std::uint32_t> words) {
    Bytes out(words.size()*4);
    std::size_t i = 0;
    for (auto v : words) { put(out, i, v); i += 4; }
    return out;
}
constexpr auto pos = 0x3f800000u, neg = 0xbf800000u;
constexpr std::array<std::array<std::uint32_t,2>,6> verts{{
    {neg,pos},{pos,pos},{neg,neg},{pos,pos},{pos,neg},{neg,neg},
}};
Bytes memory() {
    // Deliberately use nonzero offset, padded stride, and skip index 0.
    Bytes out(152, 0xee);
    for (std::size_t i = 0; i < verts.size(); ++i) {
        const auto row = 16 + (i+1)*20;
        put(out, row, verts[i][0]);
        put(out, row+4, verts[i][1]);
        put(out, row+8, 0x80000000u); // negative zero is valid z
        put(out, row+12, pos);
    }
    return out;
}
Bytes one() {
    return encode({0x00041740,0x00001442, 0x00041680,16,
                   0x400c1714,0,0,0, 0x00041808,5,
                   0x00041814,0x02000001, 0x00041808,0});
}

void gold() {
    const Options opt;
    const auto r = experiment(one(), memory(), opt);
    CHECK(r && r.fifo.words_read == 14 && r.fifo.methods_written == 8);
    CHECK(r.primitives == 1 && r.vertices == 3 && r.samples_covered == 6 && r.samples_examined == 16);
    const auto p = opt.ink, o = opt.background;
    const std::vector<raster_seed::Rgba8> pixels{
        p,p,p,o,
        p,p,o,o,
        p,o,o,o,
        o,o,o,o,
    };
    CHECK(r.pixels == pixels);

    auto right = memory();
    put(right, 36, pos); // deform one vertex to duplicate the next; no covered pixels
    const auto d = experiment(one(), right, opt);
    CHECK(d && d.samples_covered == 0);
    CHECK(std::count(d.pixels.begin(),d.pixels.end(),o) == 16);

    auto q8 = memory();
    put(q8,36,0xbf000000u); // -0.5 is exact Q8; shift the left edge one pixel right.
    put(q8,76,0xbf000000u);
    const auto shifted = experiment(one(), q8, opt);
    CHECK(shifted && shifted.samples_covered == 6);
    const std::vector<raster_seed::Rgba8> q8_pixels{
        o,p,p,p,
        o,p,p,o,
        o,p,o,o,
        o,o,o,o,
    };
    CHECK(shifted.pixels == q8_pixels);
}

void consecutive_batches_and_divided_triangle() {
    const auto stream = encode({
        0x00041740,0x1442, 0x00041680,16, 0x00041808,5,
        0x400c1814,0x01000001,0x00000003,0x02000004, // 2+1+3 vertices in three batch method writes
        0x00041808,0
    });
    const auto r = experiment(stream, memory());
    CHECK(r && r.vertices == 6 && r.samples_covered == 16 && r.samples_examined == 32);
    CHECK(std::count(r.pixels.begin(), r.pixels.end(), Options{}.ink) == 16);
    auto opt = Options{};
    opt.scissor = {1,1,2,2};
    const auto clipped = experiment(stream, memory(), opt);
    CHECK(clipped && clipped.samples_covered == 4 && clipped.samples_examined == 8);
    for (std::size_t i = 0; i < 16; ++i)
        CHECK(clipped.pixels[i] == ((i == 5 || i == 6 || i == 9 || i == 10) ? opt.ink : opt.background));
    opt = Options{};
    opt.sample_budget = 20;
    const auto fail = experiment(stream, memory(), opt);
    CHECK(!fail && fail.pixels.empty() && fail.error.find("budget") != std::string::npos);
}

void documented_scissor() {
    const auto mem=memory();
    const auto p=Options{}.ink, o=Options{}.background;
    // Two batches cover the entire 4x4 target. Same geometry in each scope.
    const auto bindings=encode({0x00041740,0x1442, 0x00041680,16});
    const auto quad=encode({0x00041808,5,0x00041814,0x05000001,0x00041808,0});
    auto append=[](Bytes& target,const Bytes& packet) {
        target.insert(target.end(),packet.begin(),packet.end());
    };
    Bytes stream=bindings;
    // SDK packet: x=1,y=2,w=2,h=1; asymmetric to detect swapped fields.
    append(stream,encode({0x000808c0,0x00020001,0x00010002}));
    append(stream,quad);
    auto r=experiment(stream,mem);
    CHECK(r && r.pixels==std::vector<raster_seed::Rgba8>({o,o,o,o,o,o,o,o,o,p,p,o,o,o,o,o}));
    CHECK(r.samples_examined==4 && r.samples_covered==2);
    // Next scope updates only y/h: x/w must persist; earlier pixels survive.
    append(stream,encode({0x000408c4,0x00010000}));
    append(stream,quad);
    r=experiment(stream,mem);
    CHECK(r && r.primitives==2 && r.samples_examined==8 && r.samples_covered==4);
    CHECK(r.pixels==std::vector<raster_seed::Rgba8>({o,p,p,o,o,o,o,o,o,p,p,o,o,o,o,o}));

    // Guard clipping and arithmetic at u16 limits: none, none, whole target.
    for (auto [horizontal,vertical,covered] : std::array<std::array<std::uint32_t,3>,4>{{
             {0xffffffffu,0xffff0000u,0u}, {0x00000002u,0xffff0000u,0u},
             {0xffff0000u,0xffff0000u,16u}, {0xffff0003u,0xffff0002u,2u}}}) {
        auto edge=bindings;
        append(edge,encode({0x000808c0,horizontal,vertical})); append(edge,quad);
        const auto t=experiment(edge,mem);
        CHECK(t && t.samples_covered==covered);
        CHECK(static_cast<std::uint32_t>(std::count(t.pixels.begin(),t.pixels.end(),p))==covered);
    }
    // A clipped second scope may still exceed the *global* budget.
    auto opt=Options{}; opt.sample_budget=7;
    r=experiment(stream,mem,opt);
    CHECK(!r && r.pixels.empty() && r.decoded_vertices.empty());
    // Changing state within a single BEGIN/END and a truncated pair both fail atomically.
    auto inside=stream;
    append(inside,encode({0x00041808,5,0x000408c0,0x10000}));
    r=experiment(inside,mem);
    CHECK(!r && r.error.find("inside BEGIN/END")!=std::string::npos && r.pixels.empty());
    append(stream,encode({0x000808c0,0xffff0000}));
    r=experiment(stream,mem);
    CHECK(!r && r.fifo.fault==rsxseed::Fault::short_packet && r.pixels.empty());
}

void rejects_bad_method_lifecycle() {
    const auto mem = memory();
    for (const auto& words : {
        encode({}), encode({0x00041814,0x02000001}), encode({0x00041808,0}),
        encode({0x00041808,5}), encode({0x00041808,6}),
        encode({0x00041740,0x1442, 0x00041680,16, 0x00041808,5, 0x00041808,5}),
        encode({0x00041740,0x1442, 0x00041680,16, 0x00041808,5, 0x00041740,0x1442}),
        encode({0x00041740,0x1442, 0x00041680,16, 0x00041808,5, 0x00041814,1, 0x00041808,0}),
        encode({0x00041740,0x1442, 0x00041680,16, 0x00041808,5, 0x00041814,0x02000001}),
        encode({0x00041818,0}) // Inline VERTEX_DATA is not this experiment.
    }) {
        const auto r = experiment(words, mem);
        CHECK(!r && r.pixels.empty());
    }
}

void rejects_bad_positions_snapshot_and_budgets() {
    for (const auto word : {0x7f800000u,0x7fc00000u,0x3f8ccccdu,0x40000001u,0x41880000u,0x00000001u}) {
        auto wrong = memory();
        put(wrong,36,word);
        const auto r = experiment(one(),wrong);
        CHECK(!r && r.pixels.empty() && r.error.find("Q8") != std::string::npos);
    }
    for (std::size_t offset : {44u,48u}) {
        auto wrong = memory();
        put(wrong,offset,0x40000000u);
        CHECK(!experiment(one(),wrong));
    }
    auto tiny = memory();
    tiny.resize(88);
    auto truncated = experiment(one(), tiny);
    CHECK(!truncated && truncated.error.find("outside") != std::string::npos);
    auto opt = Options{};
    opt.vertex_budget = 2;
    CHECK(!experiment(one(),memory(),opt));
    opt = Options{};
    opt.fifo.word_budget = 1;
    CHECK(experiment(one(),memory(),opt).fifo.fault == rsxseed::Fault::word_budget);
    opt = Options{};
    opt.width = 2049;
    CHECK(!experiment(one(),memory(),opt));
}

void rejects_stride_type_frequency_and_high_location() {
    for (const auto f : {0x00001443u,0x00001432u,0x00010f42u,0x00000c42u,0x00001142u}) {
        auto wrong = one();
        put(wrong,4,f);
        CHECK(!experiment(wrong,memory()));
    }
    for (const auto v : {0x80000010u,0x10000010u,0x00000011u}) {
        auto wrong = one();
        put(wrong,12,v);
        CHECK(!experiment(wrong,memory()));
    }
    auto overflow = one();
    put(overflow,44,0x02ffffff);
    CHECK(experiment(overflow,memory()).error.find("24-bit") != std::string::npos);
    auto subchannel = one();
    put(subchannel,0,0x00043740);
    CHECK(experiment(subchannel,memory()).fifo.fault == rsxseed::Fault::unsupported_method);
}
} // namespace

int main() {
    gold(); documented_scissor(); consecutive_batches_and_divided_triangle(); rejects_bad_method_lifecycle();
    rejects_bad_positions_snapshot_and_budgets(); rejects_stride_type_frequency_and_high_location();
    std::cout << "6 RSXDrawSeed test groups passed\n";
}
