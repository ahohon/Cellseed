#include "fixtures.hpp"
using namespace depth_fixture;
namespace {
void as_expected(const Result& r, unsigned redmask,unsigned greenmask,unsigned bluemask,
                 const Samples& depth) {
    CHECK(r && r.color && r.depth && *r.depth==depth);
    for (unsigned i=0;i<16;++i) {
        unsigned bit=1u<<i;
        const Pixel expected=bit&redmask ? red : (bit&greenmask ? green : (bit&bluemask ? blue : Pixel{}));
        CHECK((*r.color)[i]==expected);
    }
}
Samples depths(unsigned nearbits,unsigned farbits) {
    Samples s;
    for (unsigned i=0;i<16;++i)
        s[i]=((1u<<i)&nearbits) ? 16384 : (((1u<<i)&farbits) ? 49152 : 65535);
    return s;
}
}
int main() {
    const auto far=triangle(false,red,49152), near=triangle(true,green,16384);
    const auto f=settings(Compare::less), c=clear();
    constexpr unsigned a=0x137,b=0x26e;
    auto forward=run({{c,{}},{f,far},{{},near}});
    auto reversed=run({{c,{}},{f,near},{{},far}});
    as_expected(forward,a&~b,b,0,depths(b,a));
    as_expected(reversed,a&~b,b,0,depths(b,a));
    CHECK(forward.candidates==12 && forward.passed==12 && reversed.passed==9);
    // Vary comparator and equality; order A/B deliberately changes with depth mask off.
    const auto other=triangle(false,blue,49152);
    // Truth table bits correspond to incoming <, ==, > resident.
    constexpr unsigned truth[]{0,1,2,3,4,5,6,7};
    constexpr unsigned values[]{16384,49152,57344};
    for (unsigned op=0;op<8;++op) for (unsigned rel=0;rel<3;++rel) {
        auto tri=other; tri.reference_z=values[rel];
        const auto res=run({{c,{}},{f,far},{settings(static_cast<Compare>(op)),tri}});
        const bool pass=(truth[op] & (1u<<rel))!=0;
        auto depths_after=depths(0,a);
        if (pass) for (unsigned i=0;i<16;++i) if ((1u<<i)&a) depths_after[i]=values[rel];
        as_expected(res,pass?0:a,0,pass?a:0,depths_after);
    }
    for (auto cfg : {settings(Compare::always,false,true),settings(Compare::never,true,false)}) {
        auto res=run({{c,{}},{cfg,near},{f,far}});
        as_expected(res,a,b&~a,0,depths(0,a));
    }
    // Register write isn't a clear; a depth-only clear keeps the color.
    const auto latch_only=run({{c,{}},{f,near},{words({0x00041d8c,0xffffff00u}),{}},{{},far}});
    as_expected(latch_only,a&~b,b,0,depths(b,a));
    CHECK(latch_only.clears==1);
    const auto reset=run({{c,{}},{f,near},{words({0x00041d8c,0xffffff00u}),{}},
                          {c,{}},{{},far}});
    as_expected(reset,a,b&~a,0,depths(0,a));
    CHECK(reset.clears==2);
    for (const auto& bad : { words({0x00040a70,2}),words({0x00040a74,9}),words({0x00040a6c,0x208}),
        words({0x00041d94,3}), words({0x00041d8c,5,0x00041d94,1}), words({0x00042a6c,0x201}),
        words({0x00041d8c}), words({0x00041d90,0}), words({0x00040208,0}) }) {
        const auto reject=run({{c,{}},{f,far},{bad,{}}});
        CHECK(!reject && !reject.color && !reject.depth && reject.draws.empty());
    }
    CHECK(!run({{f,far}})); CHECK(!run({{c,far}}));
    std::cout<<"software depth reference: order, 8 comparisons x 3 relations, masks, clear, atomic rejection PASS; 4x4 synthetic only\n";
}
