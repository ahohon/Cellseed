#include "../vp-mov-reference/vp.hpp"
#include "../vp-mov-reference/dp4_constants.hpp"
#include "../vp-mov-reference/io.hpp"
#include <array>
#include <bit>
#include <iomanip>
#include <iostream>
#include <string_view>
namespace {
using U=std::uint32_t;
U word(vp_mov::Bytes b,unsigned p){if(p+4>b.size())throw std::invalid_argument("short input word");
    return (U(b[p])<<24)|(U(b[p+1])<<16)|(U(b[p+2])<<8)|b[p+3];}
struct Input {std::array<U,4> p,c,t;};
using Inputs=std::array<Input,6>;
Inputs inputs(vp_mov::Bytes b){
    if(b.size()!=144)throw std::invalid_argument("actual six stride24 vertices only");
    Inputs out{};
    for(unsigned i=0;i<6;++i){
        auto& v=out[i];const auto p=i*24;
        v.p={word(b,p),word(b,p+4),word(b,p+8),0x3f800000};
        v.t={word(b,p+16),word(b,p+20),0,0x3f800000};
        for(unsigned j=0;j<4;++j){
            if(b[p+12+j]!=255)throw std::invalid_argument("only actual white UB4 color proven");
            v.c[j]=0x3f800000;
        }
        for(unsigned j=0;j<3;++j)if(v.p[j]!=0x3f800000&&v.p[j]!=0xbf800000)throw std::invalid_argument("actual signed-unit positions only");
        for(unsigned j=0;j<2;++j)if(v.t[j]!=0&&v.t[j]!=0x3f800000)throw std::invalid_argument("actual unit texture endpoints only");
    }
    return out;
}
std::string replace(std::string s,std::string_view a,std::string_view b){
    auto i=s.find(a);if(i==s.npos||s.find(a,i+1)!=s.npos)throw std::runtime_error("unexpected reference VP ABI");
    s.replace(i,a.size(),b);return s;
}
}
int main(int argc,char**argv){
    try{
        if(argc!=5)throw std::invalid_argument("usage: worker cpu|vertex VP96 MATRIX_PACKET72 VERTICES144");
        const auto vp=vp_test_io::read(argv[2]),constants=vp_test_io::read(argv[3]),raw=vp_test_io::read(argv[4]);
        const auto program=vp_mov::Program::microcode(vp,vp_mov::Profile::direct_dp4_constants);
        const auto matrix=vp_mov::MatrixConstants::decode(constants);
        const auto data=inputs(raw);
        if(matrix.first!=256||vp.size()!=96)throw std::invalid_argument("actual static1 shader/matrix shape");
        std::array<vp_mov::Bank,6> out{};
        const auto bank=matrix.bank();
        for(unsigned i=0;i<6;++i){
            vp_mov::Bank in{};in[0]={data[i].p,15};in[1]={data[i].c,15};in[2]={data[i].t,15};
            out[i]=program.evaluate(in,bank);
            for(auto slot:{0u,1u,7u})if(out[i][slot].defined!=15)throw std::runtime_error("undefined output");
            if(out[i][0].bits[3]!=0x3f800000||out[i][0].bits[2]!=0xbf800000)throw std::runtime_error("actual z=-w geometry required");
        }
        const std::string_view mode=argv[1];
        if(mode=="cpu"){
            std::cout<<std::hex<<std::setfill('0');
            for(auto& row:out){for(auto slot:{0u,1u,7u})for(auto v:row[slot].bits)std::cout<<std::setw(8)<<v<<' ';std::cout<<'\n';}
        }else if(mode=="vertex"){
            // Reuse exact original instruction translation. Replace only the
            // authored three-vertex fixture ABI with actual six input vectors.
            auto s=program.fixture_matrix_tex_color_glsl(matrix.first);
            s=replace(s,"vec4 p01; vec4 p2a0; vec4 a12; vec4 c[4]; uint colors[3];","vec4 c[4];");
            s=replace(s,"layout(location=0) out vec4 varying0;","layout(location=0) in vec4 in0;\nlayout(location=1) in vec4 in1;\nlayout(location=2) in vec4 in2;\nlayout(location=0) out vec4 varying0;");
            s=replace(s,"    vec2 p=gl_VertexIndex==0?f.p01.xy:(gl_VertexIndex==1?f.p01.zw:f.p2a0.xy);\n    vec2 a=gl_VertexIndex==0?f.p2a0.zw:(gl_VertexIndex==1?f.a12.xy:f.a12.zw);\n    uint packedColor=f.colors[gl_VertexIndex];\n    vec4 in0=vec4(p,0,1),in1=vec4(packedColor&255u,(packedColor>>8)&255u,(packedColor>>16)&255u,packedColor>>24)/256.0,in2=vec4(a,0,1);\n","");
            s=replace(s,"gl_Position=vec4(out0.x,-out0.y,out0.zw);","gl_Position=vec4(out0.x,-out0.y,(out0.z+out0.w)*0.5,out0.w);");
            std::cout<<s;
        }else throw std::invalid_argument("unknown mode");
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
