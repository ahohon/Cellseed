#include "dp4_constants.hpp"
#include "io.hpp"
#include <bit>
#include <iostream>
#include <stdexcept>
using namespace vp_mov;
namespace {
void req(bool b,const char* why){if(!b)throw std::runtime_error(why);}
void reject(auto&& f){try{f();}catch(const std::invalid_argument&){return;}throw std::runtime_error("invalid DP4 profile accepted");}
Register reg(float x,float y,float z,float w){return {{std::bit_cast<std::uint32_t>(x),std::bit_cast<std::uint32_t>(y),std::bit_cast<std::uint32_t>(z),std::bit_cast<std::uint32_t>(w)},15};}
void put(std::vector<Byte>& v,unsigned at,unsigned x){for(unsigned i=0;i<4;++i)v.at(at+i)=Byte(x>>(24-8*i));}
unsigned be(const std::vector<Byte>& v,unsigned at){unsigned r=0;for(unsigned i=0;i<4;++i)r=(r<<8)|v.at(at+i);return r;}
unsigned lane(unsigned swizzle,unsigned j){return (swizzle>>(6-2*j))&3u;}
unsigned hardware_mask(unsigned mask){return ((mask&1)<<3)|((mask&2)<<1)|((mask&4)>>1)|((mask&8)>>3);}
std::vector<Byte> one_dp4(const std::vector<Byte>& upload,unsigned left,unsigned right,unsigned mask,bool swapped=false,unsigned constant=0){
    std::vector<Byte> v(upload.begin()+16,upload.begin()+32);
    // Encode only the two source descriptors and destination mask of the
    // authored compiler instruction; direct constant/input file selections.
    const unsigned l=(left<<8)|(swapped?2u:3u),r=(right<<8)|(swapped?3u:2u);
    put(v,4,(be(v,4)&~0x003ff0ffu)|(constant<<12)|(l>>9));
    put(v,8,(be(v,8)&~((0x1ffu<<23)|(0x1ffffu<<6)))|((l&0x1ffu)<<23)|(r<<6));
    put(v,12,(be(v,12)&~(15u<<13))|(hardware_mask(mask)<<13)|1u);
    return v;
}
}
int main(int argc,char**argv){
    try{
        if(argc!=2)throw std::invalid_argument("DP4 test requires authored prefix");
        auto raw=vp_test_io::read(argv[1]);
        const auto vp=Program::upload(raw,Profile::direct_dp4_constants);
        reject([&]{(void)Program::upload(raw);});
        const auto mv=vp.moves();req(mv.size()==5,"expected compiler matrix program");
        for(unsigned n=0;n<4;++n)req(mv[n].dot4&&mv[n].src_constant&&mv[n].src==n&&mv[n].rhs.reg==0&&mv[n].lane_mask==(1u<<n),"real compiler DP4 source/mask");
        req(!mv[4].dot4&&mv[4].src==3&&mv[4].dst==1,"real compiler COLOR0 MOV");
        ConstantBank cb{};Bank in{};
        in[0]=reg(.5f,.25f,-.5f,1);in[3]=reg(.75f,.5f,.25f,1);
        unsigned count=0;
        // Independent exact integer oracle: 5^4 position vectors and fixed
        // row matrices with signed entries, all products exactly representable.
        for(int x=-2;x<=2;++x)for(int y=-2;y<=2;++y)for(int z=-2;z<=2;++z)for(int w=-2;w<=2;++w){
            in[0]=reg(float(x)/4,float(y)/4,float(z)/4,float(w)/4);
            cb[0]=reg(1,2,-1,.5f);cb[1]=reg(-2,1,1,0);cb[2]=reg(.5f,0,-1,2);cb[3]=reg(0,0,0,1);
            auto out=vp.evaluate(in,cb);
            const auto want=reg(float(2*x+4*y-2*z+w)/8,float(-2*x+y+z)/4,float(x-2*z+4*w)/8,float(w)/4);
            req(out[0].bits==want.bits&&out[0].defined==15&&out[1].bits==in[3].bits,"DP4 exact rational oracle");++count;
        }
        // Independently enumerate every source-swizzle pair in BOTH source
        // file orders. Expect a single replicated dot product regardless of
        // destination mask. All arithmetic here is exact in binary32.
        const std::array<int,4> cints={2,4,-2,1},iints={1,-2,3,4};
        cb[0]=reg(1,2,-1,.5f);in[0]=reg(.25f,-.5f,.75f,1);
        unsigned selectors=0;
        for(bool swap:{false,true})for(unsigned l=0;l<256;++l)for(unsigned r=0;r<256;++r){
            const auto one=Program::microcode(one_dp4(raw,l,r,15,swap),Profile::direct_dp4_constants);
            int expected=0;
            for(unsigned j=0;j<4;++j)expected+=swap?iints[lane(l,j)]*cints[lane(r,j)]:cints[lane(l,j)]*iints[lane(r,j)];
            const auto result=one.evaluate(in,cb)[0];
            const auto bits=std::bit_cast<std::uint32_t>(float(expected)/8);
            req(result.defined==15&&result.bits==std::array<std::uint32_t,4>{bits,bits,bits,bits},"DP4 independent swizzle pair");++selectors;
        }
        cb[467]=cb[0];
        for(unsigned mask=1;mask<16;++mask){
            const auto one=Program::microcode(one_dp4(raw,0x1b,0x1b,mask,false,467),Profile::direct_dp4_constants);
            const auto got=one.evaluate(in,cb)[0];req(got.defined==mask,"DP4 destination mask");
            for(unsigned j=0;j<4;++j)if(mask&(1u<<j))req(got.bits[j]==std::bit_cast<std::uint32_t>(-1.f),"DP4 replicated dot");
        }
        // Read all four lanes even if only one output lane is written.
        in[0].defined=7;reject([&]{(void)vp.evaluate(in,cb);});in[0].defined=15;
        cb[0].defined=7;reject([&]{(void)vp.evaluate(in,cb);});cb[0]=reg(1,0,0,0);
        reject([&]{(void)vp.evaluate(in);});
        // Arithmetic rejects inexact/overflow/undefined values, not silent rounding.
        in[0]=reg(1,1,0,0);cb[0]=reg(1,0x1p-24f,0,0);
        reject([&]{(void)vp.evaluate(in,cb);});
        cb[0]=reg(1,0,0,0);in[0]=reg(1,1,0,1);
        reject([&]{(void)vp.fixture_vertex_glsl();});
        req(vp.fixture_matrix_color_glsl(0).find("dot(f.c[0].xyzw,in0.xyzw)")!=std::string::npos,"matrix shader direct constant source");
        reject([&]{(void)vp.fixture_matrix_color_glsl(1);});
        // Nonzero constant selector in a MOV, invalid index 468, constant
        // indexed through address register, wrong file, scalar op, predicate.
        auto bad=raw;put(bad,20,0x01dd400d);reject([&]{(void)Program::upload(bad,Profile::direct_dp4_constants);});
        bad=raw;bad[31]^=2;reject([&]{(void)Program::upload(bad,Profile::direct_dp4_constants);});
        bad=raw;bad[20]^=8;reject([&]{(void)Program::upload(bad,Profile::direct_dp4_constants);});
        bad=raw;bad[18]^=0x20;reject([&]{(void)Program::upload(bad,Profile::direct_dp4_constants);});
        bad=raw;bad[85]^=0x10;reject([&]{(void)Program::upload(bad,Profile::direct_dp4_constants);});
        std::vector<Byte> block(72);put(block,0,(17u<<18)|0x1efcu);put(block,4,256);
        for(unsigned i=0;i<16;++i)put(block,8+i*4,std::bit_cast<std::uint32_t>(float(i)));
        auto m=MatrixConstants::decode(block);req(m.first==256&&m.words[15]==std::bit_cast<std::uint32_t>(15.f),"block words");
        const auto c=m.bank();req(c[255].defined==0&&c[256].defined==15&&c[259].bits[3]==m.words[15]&&c[260].defined==0,"only addressed words become defined");
        for(unsigned n=0;n<72;++n)reject([&]{(void)MatrixConstants::decode(Bytes(block).first(n));});
        for(unsigned first:{465u,468u,0xffffffffu}){auto d=block;put(d,4,first);reject([&]{(void)MatrixConstants::decode(d);});}
        auto wrong=block;wrong[0]^=0x40;reject([&]{(void)MatrixConstants::decode(wrong);});
        std::vector<Byte> rows(96);for(unsigned r=0;r<4;++r){put(rows,r*24,(5u<<18)|0x1efcu);put(rows,r*24+4,256+r);for(unsigned j=0;j<4;++j)put(rows,r*24+8+4*j,m.words[4*r+j]);}
        req(MatrixConstants::decode(rows).words==m.words,"row packets equivalent");
        put(rows,28,260);reject([&]{(void)MatrixConstants::decode(rows);});
        std::cout<<"DP4 exact rational CPU cases="<<count<<", "<<selectors<<" source/file-order pairs, all masks, rows, constants, definedness and negative cases pass\n";
    }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
}
