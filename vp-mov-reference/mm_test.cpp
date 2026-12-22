#include "io.hpp"
#include <bit>
#include <iostream>
#include <string_view>
using namespace vp_mov;
namespace {
void require(bool b,const char* why){if(!b)throw std::runtime_error(why);}
void invalid(auto&& call){try{call();}catch(const std::invalid_argument&){return;}throw std::runtime_error("invalid MIN/MAX case accepted");}
Register fp(std::array<float,4> v){return {std::bit_cast<std::array<std::uint32_t,4>>(v),15};}
Bank inputs(){
    Bank b{};b[0]=fp({-2,3,-.25,4});b[1]=fp({.5,-4,8,-2});return b;
}
Program decoded(const std::vector<Byte>& v){return Program::upload(v,Profile::finite_minmax);}
Program load(const char* path){return decoded(vp_test_io::read(path));}
void patch(std::vector<Byte>& v,unsigned at,unsigned mask,unsigned value){
    std::uint32_t w=0;for(unsigned i=0;i<4;i++)w=(w<<8)|v.at(at+i);
    w=(w&~mask)|(value&mask);for(unsigned i=0;i<4;i++)v.at(at+i)=static_cast<Byte>(w>>(24-8*i));
}
void check(char** f){
    const auto in=inputs();const auto lo=load(f[0]),hi=load(f[1]),nested=load(f[2]),pos=load(f[3]),mixed=load(f[4]);
    const auto mins=fp({-2,-4,-.25,-2}),maxs=fp({.5,3,8,4}),mix=fp({-2,.5,8,-2});
    for(const auto& [p,g]:std::array{std::pair{&lo,mins},std::pair{&hi,maxs},std::pair{&nested,mix},std::pair{&mixed,fp({-.75,16,62,4})}}){
        const auto o=p->evaluate(in);
        require(o[7].defined==15 && o[7].bits==g.bits,"four-lane extremum result");
        require(o[0].defined==15 && o[0].bits==in[0].bits,"unchanged position");
    }
    const auto o=pos.evaluate(in);require(o[0].defined==15 && o[0].bits==fp({-2,-4,-.25,4}).bits &&
                         o[7].bits==in[1].bits,"min POSITION.xy, preserve zw");
    for(unsigned n:{0u,1u}){
        const auto bytes=vp_test_io::read(f[n]);
        for(auto old:{Profile::mov_only,Profile::mov_mul,Profile::mov_mul_add})
            invalid([&]{(void)Program::upload(bytes,old);});
        auto masked=bytes;patch(masked,28,0x1e000,0x10000); // make only R0.x defined
        invalid([&]{(void)decoded(masked).evaluate(in);});invalid([&]{(void)decoded(masked).fixture_vertex_glsl();});
        patch(masked,44,0x1e000,0x10000);
        auto inactive=in;inactive[0].bits[1]=0x7fc00100; // inactive MIN/MAX lane; final MOV is bit transport
        require(decoded(masked).evaluate(inactive)[7].defined==1,"unused lanes must not be evaluated");
        invalid([&]{(void)decoded(masked).fixture_vertex_glsl();}); // missing TEX0.y
        for(unsigned mask=1;mask<16;mask++){
            auto v=bytes;
            const auto rev=((mask&1)<<3)|((mask&2)<<1)|((mask&4)>>1)|((mask&8)>>3);
            patch(v,44,0x1e000,rev<<13);
            const auto out=decoded(v).evaluate(in);
            require(out[7].defined==mask,"mask orientation");
            const auto& g=n?maxs:mins;
            for(unsigned j=0;j<4;j++)if(mask&(1u<<j))require(out[7].bits[j]==g.bits[j],"masked min/max");
        }
        auto bad=[&](unsigned at,unsigned mask,unsigned val){auto v=bytes;patch(v,at,mask,val);invalid([&]{(void)decoded(v);});};
        bad(44,3u<<21,1u<<21); // inactive slot 2 changed
        bad(40,3u<<6,3u<<6); // source 1 constant
        bad(40,63u<<8,1u<<8); // source 1 unsupported temp
        bad(36,31u<<22,5u<<22); // DP3
        bad(36,31u<<27,1u<<27); // dual issue
    }
}
}
int main(int argc,char** argv){
    try{
        if(argc==3 && std::string_view(argv[1])=="--probe"){
            const auto o=load(argv[2]).evaluate(inputs());
            require(o[7].defined==15 && o[0].defined==15,"undefined oracle result");
            for(auto x:o[7].bits)std::cout<<std::hex<<x<<' ';
            std::cout<<'\n';return 0;
        }
        if(argc==4 && std::string_view(argv[1])=="--pairs"){
            const auto low=load(argv[2]),high=load(argv[3]); unsigned n=0;
            std::uint32_t a,b;while(std::cin>>std::hex>>a){
                if(!(std::cin>>b) || ++n>15000)throw std::invalid_argument("invalid extremum probe input");
                auto in=inputs();in[0].bits[0]=a;in[1].bits[0]=b;
                for(auto p:{&low,&high}){
                    try{const auto o=p->evaluate(in);std::cout<<std::hex<<o[7].bits[0];}
                    catch(const std::invalid_argument&){std::cout<<"reject";}
                    std::cout<<(p==&low?' ':'\n');
                }
            }
            return std::cin.eof()?0:2;
        }
        if(argc!=6)return 2;
        check(argv+1);std::cout<<"MIN/MAX: five genuine programs, masks, slots, R0 and strict rejections passed\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
