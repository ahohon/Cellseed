#include "io.hpp"
#include <bit>
#include <iostream>
#include <string_view>
using namespace vp_mov;
namespace {
void require(bool b,const char* why){if(!b)throw std::runtime_error(why);}
void invalid(auto&& call){try{call();}catch(const std::invalid_argument&){return;}throw std::runtime_error("invalid ADD case accepted");}
Register fp(std::array<float,4> v){return {std::bit_cast<std::array<std::uint32_t,4>>(v),15};}
Bank inputs(){
    Bank b{};b[0]=fp({-2,3,-.25,4});b[1]=fp({.5,-4,8,-2});return b;
}
Program decoded(const std::vector<Byte>& v){return Program::upload(v,Profile::mov_mul_add);}
Program load(const char* path){return decoded(vp_test_io::read(path));}
void patch(std::vector<Byte>& v,unsigned at,unsigned mask,unsigned value){
    std::uint32_t w=0;for(unsigned i=0;i<4;i++)w=(w<<8)|v.at(at+i);
    w=(w&~mask)|(value&mask);for(unsigned i=0;i<4;i++)v.at(at+i)=static_cast<Byte>(w>>(24-8*i));
}
void check(char** f){
    const auto in=inputs();const auto sum=load(f[0]),diff=load(f[1]),chain=load(f[2]),offset=load(f[3]);
    const auto sums=fp({-1.5,-1,7.75,2}),delta=fp({-2,-2.5,8.25,-6}),chained=fp({2.5,-1.5,-.25,4});
    for(const auto& [p,g]:std::array{std::pair{&sum,sums},std::pair{&diff,delta},std::pair{&chain,chained}}){
        const auto o=p->evaluate(in);
        require(o[7].defined==15 && o[7].bits==g.bits,"four-lane ADD result");
        require(o[0].defined==15 && o[0].bits==in[0].bits,"unchanged position");
    }
    const auto o=offset.evaluate(in);require(o[0].defined==15 && o[0].bits==fp({-1.5,-1,-.25,4}).bits &&
                         o[7].bits==in[1].bits,"POSITION.xy and complementary write mask");
    const auto bytes=vp_test_io::read(f[0]);
    invalid([&]{(void)Program::upload(bytes,Profile::mov_mul);});
    invalid([&]{(void)Program::upload(bytes);});
    // Mask on the first producer leaves R0.yzw undefined; active reads must fail.
    auto masked=bytes;patch(masked,28,0x1e000,0x10000);
    invalid([&]{(void)decoded(masked).evaluate(in);});invalid([&]{(void)decoded(masked).fixture_vertex_glsl();});
    patch(masked,44,0x1e000,0x10000);
    require(decoded(masked).evaluate(in)[7].defined==1,"only active result components read");
    invalid([&]{(void)decoded(masked).fixture_vertex_glsl();}); // missing TEX0.y
    for(unsigned mask=1;mask<16;mask++){
        auto v=bytes;
        const auto reverse=((mask&1)<<3)|((mask&2)<<1)|((mask&4)>>1)|((mask&8)>>3);
        patch(v,44,0x1e000,reverse<<13);
        const auto out=decoded(v).evaluate(in);
        require(out[7].defined==mask,"ADD mask orientation");
        for(unsigned j=0;j<4;j++)if(mask&(1u<<j))require(out[7].bits[j]==sums.bits[j],"masked ADD value");
    }
    auto bad=[&](unsigned pos,unsigned mask,unsigned val){auto v=bytes;patch(v,pos,mask,val);invalid([&]{(void)decoded(v);});};
    bad(40,1u<<6,1u<<6); // source 1 must remain canonical idle on ADD
    bad(44,3u<<21,3u<<21); // source 2 constant
    bad(44,1u<<23,1u<<23); // source 2 R1
    bad(32,1u<<23,1u<<23); // abs on slot 2
    bad(36,31u<<22,4u<<22); // MAD
    bad(36,31u<<27,1u<<27); // dual issue
    auto half=in;half[1].defined=3;invalid([&]{(void)sum.evaluate(half);});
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
        if(argc==3 && std::string_view(argv[1])=="--numbers"){
            const auto p=load(argv[2]);unsigned n=0;
            std::uint32_t a,b;while(std::cin>>std::hex>>a){
                if(!(std::cin>>b) || ++n>12000)throw std::invalid_argument("invalid numeric probe input");
                auto in=inputs();in[0].bits[0]=a;in[1].bits[0]=b;
                try{const auto o=p.evaluate(in);std::cout<<std::hex<<o[7].bits[0]<<'\n';}
                catch(const std::invalid_argument&){std::cout<<"reject\n";}
            }
            return std::cin.eof()?0:2;
        }
        if(argc!=5)return 2;
        check(argv+1);std::cout<<"ADD: numeric lanes, genuine masked position output, R0 initialization, slot 2 and rejects passed\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
