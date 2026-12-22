#include "io.hpp"
#include <bit>
#include <iostream>
#include <string_view>
using namespace vp_mov;
namespace {
void require(bool b,const char* why){if(!b)throw std::runtime_error(why);}
void invalid(auto&& call){try{call();}catch(const std::invalid_argument&){return;}throw std::runtime_error("invalid case accepted");}
Register floats(std::array<float,4> v){return {std::bit_cast<std::array<std::uint32_t,4>>(v),15};}
Bank inputs(){
    Bank b{};b[0]=floats({-2,3,-.25,4});b[1]=floats({.5,-4,8,-2});return b;
}
Program load(const char* file){return Program::upload(vp_test_io::read(file),Profile::mov_mul);}
void patch(std::vector<Byte>& v,unsigned at,unsigned mask,unsigned value){
    std::uint32_t bits=0;for(unsigned i=0;i<4;i++)bits=(bits<<8)|v.at(at+i);
    bits=(bits&~mask)|(value&mask);for(unsigned i=0;i<4;i++)v.at(at+i)=static_cast<Byte>(bits>>(24-8*i));
}
Program calc(const std::vector<Byte>& v){return Program::upload(v,Profile::mov_mul);}
void test(char** files){
    const auto input=inputs();const auto p=load(files[0]),s=load(files[1]),m=load(files[2]),c=load(files[3]);
    for(const auto& [program,expected]:std::array{
        std::pair{&p,floats({-1,-12,-2,-8})},std::pair{&s,floats({-8,-1.5,2,8})},
        std::pair{&m,floats({-2,-2,64,4})},std::pair{&c,floats({-.5,48,-16,16})}
    }){
        const auto o=program->evaluate(input);
        require(o[0].bits==input[0].bits && o[0].defined==15,"position did not pass through");
        require(o[7].bits==expected.bits && o[7].defined==15,"wrong numeric product");
        require(!program->fixture_vertex_glsl().empty(),"no GLSL");
    }
    const auto product=vp_test_io::read(files[0]),self=vp_test_io::read(files[2]);
    for(const auto& v:{product,self})invalid([&]{(void)Program::upload(v);});
    // Masked reads: first MOV defines only r0.x; next MUL may read exactly that lane.
    auto masked=product;
    patch(masked,28,0x1e000,0x10000);patch(masked,44,0x1e000,0x10000);
    auto g=calc(masked);require(g.evaluate(input)[7].defined==1,"masked destination");
    invalid([&]{(void)g.fixture_vertex_glsl();}); // TEX0.y not written
    patch(masked,44,0x1e000,0x1e000);g=calc(masked);
    invalid([&]{(void)g.evaluate(input);});invalid([&]{(void)g.fixture_vertex_glsl();});
    // Self-aliased R0: inject MOV R0.xy, R0.yxzw between real producer and MUL.
    // True vector semantics read both old components before either changes.
    auto aliased=product;
    aliased.insert(aliased.begin()+32,product.begin()+16,product.begin()+32);
    patch(aliased,12,~0u,0x00400b80);
    patch(aliased,36,255,0x25);patch(aliased,40,0xff800000,0x80800000); // src0 R0, yxzw
    patch(aliased,44,0x1e000,0x18000); // write only xy
    auto alias=calc(aliased);
    require(alias.evaluate(input)[7].bits==floats({1.5,8,-2,-8}).bits,"aliased temporary changed within instruction");
    require(alias.fixture_vertex_glsl().find("snapshot1_y=r0.x;")!=std::string::npos,"missing alias snapshot");
    // All write masks, two genuinely compiled arithmetic schedules.
    for(const auto& encoded:{self,product})for(unsigned mask=1;mask<16;mask++){
        auto v=encoded;const auto pc=encoded.size()==self.size()?0:1;
        const auto w=((mask&1)<<3)|((mask&2)<<1)|((mask&4)>>1)|((mask&8)>>3);
        patch(v,16+16*pc+12,0x1e000,w<<13);
        const auto gold=calc(encoded).evaluate(input),o=calc(v).evaluate(input);
        require(o[7].defined==mask,"arithmetic mask orientation");
        for(unsigned j=0;j<4;j++)if(mask&(1u<<j))require(o[7].bits[j]==gold[7].bits[j],"arithmetic masked result");
    }
    auto broken=[&](unsigned off,unsigned mask,unsigned value){auto v=product;patch(v,off,mask,value);invalid([&]{(void)calc(v);});};
    broken(16,0x001f8000,1u<<15); // destination R1 outside chosen scope
    broken(16,0x40000000,0x40000000); // dual or missing output
    broken(32,1u<<22,1u<<22); // absolute src1
    broken(36,31u<<22,3u<<22); // ADD
    broken(40,3u<<6,3u<<6); // source1 constant
    broken(40,63u<<8,1u<<8); // source1 R1
    broken(36,31u<<27,1u<<27); // dual issue
    for(auto raw:{0x7f800000u,0x7fc00100u,1u}){auto b=input;b[1].bits[0]=raw;invalid([&]{(void)p.evaluate(b);});}
    for(const auto& [a,b]:std::array{std::pair{0x00800000u,0x3f000000u},std::pair{0x7f7fffffu,0x40000000u},std::pair{0x3f800001u,0x3f800001u}}){
        auto v=input;v[0].bits[0]=a;v[1].bits[0]=b;invalid([&]{(void)p.evaluate(v);});
    }
    auto zeros=input;zeros[1].bits[0]=0;require(p.evaluate(zeros)[7].bits[0]==0x80000000u,"software signed zero convention");
}
}
int main(int argc,char** argv){
    try{
        if(argc==3 && std::string_view(argv[1])=="--probe"){
            const auto o=load(argv[2]).evaluate(inputs());
            require(o[7].defined==15 && o[0].bits==inputs()[0].bits,"oracle result shape");
            for(auto x:o[7].bits)std::cout<<std::hex<<x<<' ';
            std::cout<<'\n';return 0;
        }
        if(argc!=5)return 2;
        test(argv+1);std::cout<<"MUL reference: four compiled programs, signed numeric results, masks, R0 alias and undefined lanes, rejected opcodes/domain passed\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
