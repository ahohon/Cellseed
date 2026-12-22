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
    // Actual packed RGB565 layout, 3x2 odd width with explicit padding and offset.
    auto rgb=packet;put(rgb,2,0x0001a429);put(rgb,6,0x00030002);put(rgb,8,0x00100008);
    const Bytes packed{0xde,0xad,0xbe,0xef,0xf8,0x00,0x07,0xe0,0x00,0x1f,0x91,0x24,
                       0xff,0xff,0x00,0x00,0xe0,0xe7};
    const std::array<Pixel,6> expected{{{255,0,0,255},{0,255,0,255},{0,0,255,255},
                                       {255,255,255,255},{0,0,0,255},{231,28,57,255}}};
    const auto t565=Texture::decode(rgb,packed);
    CHECK(t565.width()==3 && t565.height()==2);
    CHECK(std::equal(t565.texels().begin(),t565.texels().end(),expected.begin()));
    CHECK(t565.nearest(-1,-1)==expected[0] && t565.nearest(65536,65536)==expected[5]);
    CHECK(t565.nearest(32768,32768)==expected[4]);
    auto padding=packed;padding[0]^=255;padding[10]^=255;
    const auto padded565=Texture::decode(rgb,padding);
    CHECK(std::equal(padded565.texels().begin(),padded565.texels().end(),expected.begin()));
    auto changed=packed;changed[17]^=1;
    const auto mut=Texture::decode(rgb,changed);
    CHECK(mut.texels()[5]==Pixel(231,28,49,255));
    CHECK(std::equal(mut.texels().begin(),mut.texels().begin()+5,expected.begin()));
    for (auto [i,v] : std::array<std::array<unsigned,2>,17>{{{0,0x00081a20},{1,2},
           {1,0xfffffffcu},{2,0x00018429},{2,0x0002a429},{2,0x0001a329},
           {2,0x0001a42a},{2,0x0001a469},{4,0},{6,0x00000102},{6,0x01010002},
           {8,0x00100004},{8,0x00100006},{8,0x00200008},{10,0},{12,0x02022000},
           {14,0x010101}}}) {auto wrong=rgb;put(wrong,i,v);rejects(wrong,packed);}
    auto truncated=packed;truncated.pop_back();rejects(rgb,truncated);
    auto absent=rgb;absent.resize(rgb.size()-8);rejects(absent,packed);
    std::cout<<"RGB565: 3x2 padded BE packed pixels, mutation, 19 negative states PASS\n";
    auto dummy=rgb;put(dummy,2,0x0001bd29);
    const Bytes packed555{0xde,0xad,0xbe,0xef,0x70,0xe7,0x03,0xe0,0x00,0x1f,0x91,0x24,
                          0xff,0xff,0x80,0x00,0xf0,0xe7};
    const std::array<Pixel,6> expected555{{{231,57,57,255},{0,255,0,255},{0,0,255,255},
                                          {255,255,255,255},{0,0,0,255},{231,57,57,255}}};
    const auto t555=Texture::decode(dummy,packed555);
    CHECK(t555.width()==3 && t555.height()==2);
    CHECK(std::equal(t555.texels().begin(),t555.texels().end(),expected555.begin()));
    CHECK(t555.nearest(-1,-1)==expected555[0] && t555.nearest(65536,65536)==expected555[5]);
    auto flip=packed555;
    for(unsigned i:{4u,6u,8u,12u,14u,16u})flip[i]^=128;
    const auto flipped=Texture::decode(dummy,flip);
    CHECK(std::equal(flipped.texels().begin(),flipped.texels().end(),expected555.begin()));
    auto changed555=packed555;changed555[17]^=1;
    const auto mutated555=Texture::decode(dummy,changed555);
    CHECK(mutated555.texels()[5]==Pixel(231,57,49,255));
    CHECK(std::equal(mutated555.texels().begin(),mutated555.texels().begin()+5,expected555.begin()));
    for (auto [i,v] : std::array<std::array<unsigned,2>,17>{{{0,0x00081a20},{1,2},
           {1,0xfffffffcu},{2,0x00019d29},{2,0x0002bd29},{2,0x0001a229},
           {2,0x0001bd2a},{2,0x0001bd69},{4,0},{6,0x00000102},{6,0x01010002},
           {8,0x00100004},{8,0x00100006},{8,0x00200008},{10,0},{12,0x02022000},
           {14,0x010101}}}) {auto wrong=dummy;put(wrong,i,v);rejects(wrong,packed555);}
    auto trunc555=packed555;trunc555.pop_back();rejects(dummy,trunc555);
    auto absent555=dummy;absent555.resize(dummy.size()-8);rejects(absent555,packed555);
    std::cout<<"D1RGB555: 3x2 padded BE packed pixels, high dummy-bit invariance, payload mutation, 19 negative states PASS\n";
    auto dummy888=packet;put(dummy888,2,0x0001be29);
    auto packed888=memory();
    const std::array<Pixel,4> expected888{{{0xc0,0x14,0xef,255},{0xf2,0x81,0x07,255},
                                         {0x65,0xee,0x3e,255},{0x28,0x47,0x99,255}}};
    const auto t888=Texture::decode(dummy888,packed888);
    CHECK(t888.width()==2 && t888.height()==2);
    CHECK(std::equal(t888.texels().begin(),t888.texels().end(),expected888.begin()));
    CHECK(t888.nearest(-1,-1)==expected888[0] && t888.nearest(65536,65536)==expected888[3]);
    auto flip888=packed888;
    for(unsigned i:{4u,8u,16u,20u})flip888[i]^=255;
    flip888[0]^=255;flip888[12]^=255;
    const auto flipped888=Texture::decode(dummy888,flip888);
    CHECK(std::equal(flipped888.texels().begin(),flipped888.texels().end(),expected888.begin()));
    auto changed888=packed888;changed888[23]^=1;
    const auto mutated888=Texture::decode(dummy888,changed888);
    CHECK(mutated888.texels()[3]==Pixel(0x28,0x47,0x98,255));
    CHECK(std::equal(mutated888.texels().begin(),mutated888.texels().begin()+3,expected888.begin()));
    for (auto [i,v] : std::array<std::array<unsigned,2>,17>{{{0,0x00081a20},{1,2},
           {1,0xfffffffcu},{2,0x00019e29},{2,0x0002be29},{2,0x0001bf29},
           {2,0x0001be2a},{2,0x0001be69},{4,0},{6,0x00000102},{6,0x01010002},
           {8,0x00100004},{8,0x00100006},{8,0x00200008},{10,0},{12,0x02022000},
           {14,0x010101}}}) {auto wrong=dummy888;put(wrong,i,v);rejects(wrong,packed888);}
    auto trunc888=packed888;trunc888.pop_back();rejects(dummy888,trunc888);
    auto absent888=dummy888;absent888.resize(dummy888.size()-8);rejects(absent888,packed888);
    std::cout<<"D8RGB888: 2x2 padded BE packed pixels, dummy-byte/padding invariance, payload mutation, 19 negatives PASS\n";
    std::cout<<"texture reference: PPU FIFO, ARGB bytes to RGBA, nearest/clamp 2x2 -> 4x4; padded pitch, probes and rejection PASS\n";
}
