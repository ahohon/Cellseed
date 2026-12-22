#include "fixtures.hpp"
#include "../depth-reference/fixtures.hpp" // isolated PPU-copy fixture only
#include <algorithm>
#include <limits>
#include <stdexcept>
namespace {
using namespace texture_fixture;
void put(Bytes& b,unsigned i,std::uint32_t v) {
    Bytes word; be(word,v); std::copy(word.begin(),word.end(),b.begin()+4*i);
}
void rejects(const Bytes& fifo,const Bytes& mem) {
    bool rejected=false; try {(void)Texture::decode(fifo,mem);} catch(const std::invalid_argument&) {rejected=true;}
    CHECK(rejected);
}
}
int main() {
    using namespace texture_fixture;
    const auto packet=depth_fixture::via_ppu(parameters());
    auto mem=memory();
    const auto t=Texture::decode(packet,mem);
    CHECK(t.width()==2 && t.height()==2 && std::equal(t.texels().begin(),t.texels().end(),golden.begin()));
    for(unsigned y=0;y<4;++y) for(unsigned x=0;x<4;++x) {
        CHECK(t.nearest(x*16384+8192,y*16384+8192)==golden[(y/2)*2+x/2]);
        CHECK(t.nearest(int(x)*32768-16384,int(y)*32768-16384)==golden[(y/2)*2+x/2]);
    }
    CHECK(t.nearest(32767,32768)==golden[2] && t.nearest(32768,32767)==golden[1]);
    CHECK(t.nearest(std::numeric_limits<std::int32_t>::min(),std::numeric_limits<std::int32_t>::max())==golden[2]);
    // row guard and initial prefix must not influence the picture.
    mem[0]^=255; mem[12]^=255;
    const auto padded=Texture::decode(packet,mem);
    CHECK(std::equal(padded.texels().begin(),padded.texels().end(),golden.begin()));
    // Zero offset is valid when explicitly written; non-square 1x2 catches confusing dimensions.
    auto narrow=packet; put(narrow,1,0);put(narrow,6,0x00010002);put(narrow,8,0x00100004);
    auto n=Texture::decode(narrow,mem);
    CHECK(n.width()==1 && n.height()==2 && n.nearest(65536,65536)==golden[0]);
    for (auto [i,v] : std::array<std::array<unsigned,2>,17>{{{0,0x00081a20},{0,0x00083a00},
            {1,0xfffffffcu},{1,1},{2,0x00018529},{2,0x0001a52a},{2,0x0002a529},
            {4,0},{6,0x20000},{6,0x01010002},{8,0x0020000c},{8,0x0011000c},
            {8,0x00100004},{8,0x00100009},{10,0},{12,0x02022000},{14,0x010101}}}) {
        auto wrong=packet; put(wrong,i,v); rejects(wrong,mem);
    }
    auto shortmem=mem; shortmem.pop_back(); rejects(packet,shortmem);
    auto missing=packet; missing.resize(missing.size()-8); rejects(missing,mem);
    missing=packet; missing.pop_back(); rejects(missing,mem);
    std::cout<<"texture reference: PPU FIFO, ARGB bytes to RGBA, nearest/clamp 2x2 -> 4x4; padded pitch, probes and rejection PASS\n";
}
