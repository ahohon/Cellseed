#include "io.hpp"
#include <algorithm>
#include <functional>
#include <iostream>
using namespace vp_mov;
namespace {
void require(bool b,const char* why){if(!b)throw std::runtime_error(why);}
void bad(auto&& f){try{f();}catch(const std::invalid_argument&){return;}throw std::runtime_error("invalid input unexpectedly accepted");}
void put(std::vector<Byte>& b,unsigned off,std::uint32_t v){
    for(unsigned j=0;j<4;++j)b.at(off+j)=static_cast<Byte>(v>>(24-8*j));
}
void exercise(const char* plain,const char* swap) {
    auto a=vp_test_io::read(plain),b=vp_test_io::read(swap);
    const auto p=Program::upload(a),q=Program::upload(b);
    require(p.moves().size()==2 && q.moves().size()==2,"program length");
    Bank in{};
    in[0]={{0x3f800000,0x80000000,0x7fc01234,0x00000001},15};
    in[1]={{0x40800000,0x40400000,0x40000000,0x3f800000},15};
    auto ref=p.evaluate(in),rev=q.evaluate(in);
    require(ref[0].bits==in[0].bits && ref[7].bits==in[1].bits,"identity output");
    for(unsigned r:{0u,7u}){
        auto v=in[r?1:0].bits;std::swap(v[0],v[1]);
        require(rev[r].defined==15 && rev[r].bits==v,"permuted output");
    }
    require(ref[1].defined==0,"undefined spare output");
    require(p.fixture_vertex_glsl()!=q.fixture_vertex_glsl(),"different shader strings");
    Bank missing=in;missing[1].defined=3;bad([&]{(void)p.evaluate(missing);});
    // One authored input->output capture. Sweep every swizzle and every nonempty
    // write mask, including repeated source channels. Expected lanes are computed
    // from the enumeration, not the decoder's intermediate representation.
    std::vector<Byte> one(a.begin()+16,a.begin()+32);one[15]|=1;
    for(unsigned ix=0;ix<256;++ix)for(unsigned mask=1;mask<16;++mask){
        auto v=one;
        v[7]=static_cast<Byte>(ix>>1);
        v[8]=static_cast<Byte>(1|((ix&1)<<7));
        const auto hw=((mask&1)<<3)|((mask&2)<<1)|((mask&4)>>1)|((mask&8)>>3);
        put(v,12,0x60401f81u|(hw<<13));
        const auto got=Program::microcode(v).evaluate(in);
        require(got[0].defined==mask,"mask orientation");
        for(unsigned j=0;j<4;++j)if(mask&(1u<<j))
            require(got[0].bits[j]==in[0].bits[(ix>>(6-2*j))%4],"swizzle selection");
    }
    // Register limits, sequential partial writes and only reading needed channels.
    auto slice=one;
    put(slice,4,0x00400f0d);put(slice,12,0x60411fbd); // o[15].x = v[15].x; LAST
    auto g=Program::microcode(slice);Bank one_lane{};one_lane[15]={{99,0,0,0},1};
    const auto partial=g.evaluate(one_lane);
    require(partial[15].defined==1 && partial[15].bits[0]==99,"single lane input/slot 15");
    bad([&]{(void)g.fixture_vertex_glsl();});
    auto both=std::vector<Byte>(a.begin()+16,a.end());
    put(both,28,0x60411f81); // second MOV overrides only position.x with attr1.x
    auto merged=Program::microcode(both).evaluate(in);
    require(merged[0].defined==15 && merged[0].bits[0]==in[1].bits[0] && merged[0].bits[1]==in[0].bits[1],"sequential partial overwrite");
    bad([&]{(void)Program::microcode(both).fixture_vertex_glsl();});
    auto mutation=[&](unsigned byte,Byte bit){auto v=a;v.at(byte)^=bit;bad([&]{(void)Program::upload(v);});};
    mutation(0,1); mutation(7,1); mutation(11,1); mutation(13,4); // packet, slots, count
    mutation(16,4); mutation(17,0x20); mutation(17,1); mutation(18,0x20); // SAT, abs, temp id, predicate
    mutation(20,8); mutation(21,0xc0); mutation(21,1);mutation(23,0x80); // scalar, non-MOV, const selector, negate
    mutation(24,1); mutation(25,1);mutation(29,2);mutation(31,2); // source type, idle bits, scalar mask, index
    mutation(31,1);mutation(47,1); // LAST early / missing
    auto no_mask=one; put(no_mask,12,0x60401f81);bad([&]{(void)Program::microcode(no_mask);});
    auto high=one;put(high,12,0x6041ffc1);bad([&]{(void)Program::microcode(high);});
    for(unsigned n:{0u,1u,15u,17u,129u,144u})bad([&]{(void)Program::microcode(std::vector<Byte>(n));});
    auto shortp=a;shortp.pop_back();bad([&]{(void)Program::upload(shortp);});
    auto little=a;for(std::size_t k=16;k<little.size();k+=4)std::reverse(little.begin()+k,little.begin()+k+4);
    bad([&]{(void)Program::upload(little);});
    std::vector<Byte> max;
    for(unsigned n=0;n<8;++n){max.insert(max.end(),one.begin(),one.end());max.back()&=0xfe;}
    max.back()|=1;require(Program::microcode(max).moves().size()==8,"upper limit");
}
}
int main(int argc,char** argv){
    if(argc!=3)return 2;
    try{exercise(argv[1],argv[2]);std::cout<<"VP MOV reference: 3840 swizzle/mask pairs; bit routing, undefined lanes, boundaries, and unsupported controls passed\n";}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
