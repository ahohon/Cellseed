#include "vp.hpp"
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>
namespace vp_mov {
namespace {
std::uint32_t word(Bytes b,std::size_t i) {
    return (std::uint32_t(b[i])<<24)|(std::uint32_t(b[i+1])<<16)|
           (std::uint32_t(b[i+2])<<8)|b[i+3];
}
[[noreturn]] void reject(std::size_t pc,const char* why) {
    throw std::invalid_argument("VP instruction "+std::to_string(pc)+": "+why);
}
Operand operand(unsigned packed,unsigned input,std::size_t pc,Profile profile,unsigned constant=0) {
    Operand o{};
    const auto kind=packed&3, index=(packed>>2)&63;
    o.negative=(packed&0x10000)!=0;
    if(kind==2 && !index)o.reg=input;
    else if(kind==3 && !index && profile==Profile::direct_dp4_constants && constant<468){o.constant=true;o.reg=constant;}
    else if(kind==1 && index==0 && profile!=Profile::mov_only && profile!=Profile::direct_dp4_constants)o.temp=true; // R0 only
    else reject(pc,"expected direct input or enabled R0 source");
    if(o.negative && (profile==Profile::mov_only || profile==Profile::direct_dp4_constants))reject(pc,"negate not accepted by MOV-only profile");
    for(unsigned j=0;j<4;++j)o.read_lane[j]=(packed>>(14-2*j))&3;
    return o;
}
std::uint32_t exact_mul(std::uint32_t a,std::uint32_t b) {
    static_assert(std::numeric_limits<float>::is_iec559 && std::numeric_limits<float>::digits==24);
    static_assert(std::numeric_limits<double>::is_iec559 && std::numeric_limits<double>::digits>=53);
    const auto supported=[](std::uint32_t x){
        const auto magnitude=x&0x7fffffffu;
        return magnitude==0 || (magnitude>=0x00800000u && magnitude<0x7f800000u);
    };
    if(!supported(a)||!supported(b))throw std::invalid_argument("MUL input outside finite-normal/zero reference domain");
    // All products of two normal binary32 operands fit exactly in binary64.
    const double d=double(std::bit_cast<float>(a))*double(std::bit_cast<float>(b));
    if(d==0)return (a^b)&0x80000000u; // software convention for signed zero
    if(std::abs(d)<std::numeric_limits<float>::min() || std::abs(d)>std::numeric_limits<float>::max())
        throw std::invalid_argument("MUL result outside normal binary32");
    const auto f=static_cast<float>(d);
    if(double(f)!=d)throw std::invalid_argument("inexact MUL outside reference domain");
    return std::bit_cast<std::uint32_t>(f);

}
std::uint32_t exact_add(std::uint32_t a,std::uint32_t b) {
    // Supporting only exact normal binary32 outputs eliminates unspecified RSX
    // rounding, NaN and denormal behaviour. Never first round the sum in double.
    const auto exponent=[](std::uint32_t x){return int((x>>23)&255);};
    const auto mag=[](std::uint32_t x){return x&0x7fffffffu;};
    const auto valid=[&](std::uint32_t x){const auto e=exponent(x);return !mag(x)||(e>0 && e<255);};
    if(!valid(a)||!valid(b))throw std::invalid_argument("ADD input outside finite-normal/zero domain");
    if(!mag(a) && !mag(b))return (a & b) & 0x80000000u;
    if(!mag(a))return b;
    if(!mag(b))return a;
    if(exponent(a)<exponent(b))std::swap(a,b);
    const int gap=exponent(a)-exponent(b);
    // At gap >=25, |b| is strictly smaller than even the narrower adjacent
    // normal spacing below a binade boundary. A nonzero b cannot yield an exact sum.
    if(gap>24)throw std::invalid_argument("inexact ADD outside reference domain");
    const auto sig=[](std::uint32_t x){return std::int64_t(0x800000u|(x&0x7fffffu));};
    const auto high=sig(a)<<gap,low=sig(b);
    const auto sum=((a>>31)?-high:high)+((b>>31)?-low:low);
    if(sum==0)return 0; // explicit CPU convention on exact cancellation
    const auto n=static_cast<std::uint64_t>(sum<0?-sum:sum);
    const auto width=static_cast<int>(std::bit_width(n)),shift=width-24;
    const int e=exponent(b)+shift;
    if(e<1 || e>254)throw std::invalid_argument("ADD result outside normal binary32");
    if(shift>0 && (n&((std::uint64_t(1)<<shift)-1)))throw std::invalid_argument("inexact ADD outside reference domain");
    const auto normal=shift>=0?n>>shift:n<<(-shift);
    return (sum<0?0x80000000u:0)|(static_cast<std::uint32_t>(e)<<23)|(static_cast<std::uint32_t>(normal)&0x7fffffu);

}
std::uint32_t extremum(std::uint32_t a,std::uint32_t b,Extreme op){
    const auto supported=[](std::uint32_t x){
        const auto m=x&0x7fffffffu;
        return m==0 || (m>=0x00800000u && m<0x7f800000u);
    };
    if(!supported(a)||!supported(b))throw std::invalid_argument("MIN/MAX input outside finite-normal/zero domain");
    if((a^b)==0x80000000u && (a&0x7fffffffu)==0)
        throw std::invalid_argument("mixed-sign zero tie outside MIN/MAX reference domain");
    // Monotonic ordering for supported binary32 bit patterns. No rounding,
    // NaN selection or assumption about how hardware breaks a signed-zero tie.
    const auto key=[](std::uint32_t v){return (v>>31)?~v:v^0x80000000u;};
    const bool less=key(a)<key(b);
    return op==Extreme::minimum?(less?a:b):(less?b:a);
}
}
Program::Program(std::vector<Move> moves):moves_(std::move(moves)) {}
Program Program::microcode(Bytes b,Profile profile) {
    if(b.empty() || b.size()%16 || b.size()>limit*16)
        throw std::invalid_argument("VP expects 1..8 complete 16-byte instructions");
    std::vector<Move> list;
    for(std::size_t i=0;i<b.size();i+=16) {
        const auto a=word(b,i),h=word(b,i+4),k=word(b,i+8),t=word(b,i+12);
        const auto pc=i/16;
        const auto op=(h>>22)&31;
        const bool selectors=profile==Profile::finite_minmax;
        const bool dp4=profile==Profile::direct_dp4_constants;
        const bool allowed=op==1 || (dp4 && op==7) || (op==2 && profile!=Profile::mov_only && !dp4) ||
            (op==3 && (profile==Profile::mov_mul_add||selectors)) || (selectors && (op==9||op==10));
        if((h>>27)!=0 || !allowed)
            reject(pc,dp4?"only direct MOV/DP4 with scalar NOP":(profile==Profile::mov_only?"only vector MOV with scalar NOP":
                      (profile==Profile::mov_mul?"only vector MOV/MUL with scalar NOP":
                       (selectors?"only vector MOV/MUL/ADD/MIN/MAX with scalar NOP":"only vector MOV/MUL/ADD with scalar NOP"))));
        if((a&~0x401f8000u)!=0x00001c6c)reject(pc,"noncanonical control or unsupported modifier");
        const auto constant=(h>>12)&1023;
        if(constant && !(dp4 && op==7))reject(pc,"constant selector not supported");
        if((t&0x001e1f82)!=0x1f80)
            reject(pc,"noncanonical inactive source, scalar destination, or indexing");
        const auto encoded_mask=(t>>13)&15,out=(t>>2)&31,tmp=(a>>15)&63;
        const bool to_output=(a&0x40000000)!=0;
        if(!(to_output && out<16 && tmp==63) && !(profile!=Profile::mov_only && !dp4 && !to_output && out==31 && tmp==0))
            reject(pc,"destination must be one output or enabled R0, not both");
        if(!encoded_mask)reject(pc,"empty mask");
        if(((t&1)!=0)!=(i+16==b.size())) reject(pc,"LAST not on exactly the final instruction");
        const auto input=(h>>8)&15,s1=(k>>6)&0x1ffff,s2=((k&63)<<11)|(t>>21);
        const auto left=operand(((h&255)<<9)|(k>>23),input,pc,profile,constant);
        Move m{left.reg,to_output?out:tmp,0,left.read_lane};
        m.multiply=op==2;m.add=op==3;m.dot4=op==7;m.src_constant=left.constant;m.extreme=op==9?Extreme::minimum:(op==10?Extreme::maximum:Extreme::none);
        m.src_temp=left.temp;m.src_negative=left.negative;m.dst_temp=!to_output;
        // Unlike MUL/MIN/MAX (source slot 1), ADD takes its second operand from slot 2.
        if(!m.slot1() && s1!=0x1b02)reject(pc,"inactive source slot 1 not canonical");
        if(!m.add && s2!=0x1b02)reject(pc,"inactive source slot 2 not canonical");
        if(m.binary())m.rhs=operand(m.slot1()?s1:s2,input,pc,profile,constant);
        if(dp4 && ((m.dot4 && (left.constant==m.rhs.constant || left.temp || m.rhs.temp)) ||
                   (!m.dot4 && left.constant)))reject(pc,"DP4 profile requires direct input and constant; MOV input only");
        if(left.temp && (!m.binary()||m.rhs.temp) && input!=0)reject(pc,"unused input selector not canonical");
        for(unsigned j=0;j<4;++j)m.lane_mask |= ((encoded_mask>>(3-j))&1)<<j;
        list.push_back(m);
    }
    return Program(std::move(list));
}
Program Program::upload(Bytes b,Profile profile) {
    if(b.size()<32 || b.size()>16+16*limit || (b.size()-16)%16)
        throw std::invalid_argument("invalid VP upload prefix size");
    const auto words=static_cast<std::uint32_t>((b.size()-16)/4);
    if(word(b,0)!=0x00081e9c || word(b,4)!=0 || word(b,8)!=0 ||
       word(b,12)!=((words<<18)|0x0b80))
        throw std::invalid_argument("not a contiguous slot-zero VP upload prefix");
    return microcode(b.subspan(16),profile);
}
Bank Program::evaluate(const Bank& in) const {
    static const ConstantBank undefined{};
    return evaluate(in,undefined);
}
Bank Program::evaluate(const Bank& in,const ConstantBank& constants) const {
    Bank out{};Register r0{};
    for(const auto& m:moves_){
        auto& dst=m.dst_temp?r0:out[m.dst];auto next=dst;
        const auto read=[&](const Operand& o,unsigned j){
            const auto& r=o.temp?r0:(o.constant?constants[o.reg]:in[o.reg]);const auto lane=o.read_lane[j];
            if(!(r.defined&(1u<<lane)))throw std::invalid_argument("undefined input/R0 component");
            return r.bits[lane]^(o.negative?0x80000000u:0);
        };
        std::uint32_t dot=0;
        if(m.dot4){
            // DP4 reads four operands even when writing only one result lane.
            // Restrict the numeric domain to products and running sums which
            // are exactly representable in finite normal binary32 (or zero).
            // No guessed RSX rounding, fused arithmetic or denorm behaviour.
            for(unsigned j=0;j<4;++j){
                const auto term=exact_mul(read(m.left(),j),read(m.rhs,j));
                dot=j?exact_add(dot,term):term;
            }
        }
        for(unsigned j=0;j<4;++j)if(m.lane_mask&(1u<<j)){
            if(m.dot4){next.bits[j]=dot;next.defined|=1u<<j;continue;}
            const auto lhs=read(m.left(),j);
            auto value=lhs;
            if(m.binary()){
                const auto rhs=read(m.rhs,j);
                if(m.extreme!=Extreme::none)value=extremum(lhs,rhs,m.extreme);
                else value=m.add?exact_add(lhs,rhs):exact_mul(lhs,rhs);
            }
            next.bits[j]=value;
            next.defined|=1u<<j;
        }
        dst=next; // all swizzled sources read before writing an overlapping destination
    }
    return out;
}
std::string Program::fixture_vertex_glsl() const {
    std::string s=R"(#version 450
layout(push_constant) uniform HostInput { vec4 p01; vec4 p2t0; vec4 t12; } f;
layout(location=0) out vec2 uv;
void main(){
    vec2 p=gl_VertexIndex==0?f.p01.xy:(gl_VertexIndex==1?f.p01.zw:f.p2t0.xy);
    vec2 t=gl_VertexIndex==0?f.p2t0.zw:(gl_VertexIndex==1?f.t12.xy:f.t12.zw);
    vec4 in0=vec4(p,0,1), in1=vec4(t,0,1);
    vec4 out0,out7,r0;
)";
    unsigned pos=0,tex=0,temp=0,serial=0;
    constexpr char comp[]="xyzw";
    for(const auto& m:moves_){
        if(m.dot4||m.src_constant||m.rhs.constant)throw std::invalid_argument("constant/DP4 requires matrix-color fixture ABI");
        if(!m.dst_temp && m.dst!=0 && m.dst!=7)throw std::invalid_argument("output outside textured fixture ABI");
        const auto var=m.dst_temp?std::string("r0"):"out"+std::to_string(m.dst);
        const auto src=[&](const Operand& o,unsigned j){
            const auto lane=o.read_lane[j];
            if(!o.temp && o.reg>1)throw std::invalid_argument("input outside textured fixture ABI");
            if(o.temp && !(temp&(1u<<lane)))throw std::invalid_argument("read of undefined R0 component");
            const auto ref=(o.temp?std::string("r0"):"in"+std::to_string(o.reg))+"."+comp[lane];
            return o.negative?"(-"+ref+")":ref;
        };
        // For a masked R0 write, compute every lane before committing any lane.
        std::string commit;
        for(unsigned j=0;j<4;++j)if(m.lane_mask&(1u<<j)){
            auto expr=src(m.left(),j);
            if(m.extreme!=Extreme::none)
                expr=(m.extreme==Extreme::minimum?"min(":"max(")+expr+","+src(m.rhs,j)+")";
            else if(m.binary())expr+=(m.add?"+":"*")+src(m.rhs,j);
            const auto target=var+"."+comp[j];
            if(m.dst_temp){
                const auto save="snapshot"+std::to_string(serial)+"_"+comp[j];
                s+="    float "+save+"="+expr+";\n";commit+="    "+target+"="+save+";\n";
            } else s+="    "+target+"="+expr+";\n";
        }
        s+=commit;
        (m.dst_temp?temp:(m.dst==0?pos:tex))|=m.lane_mask;++serial;
    }
    if(pos!=15 || (tex&3)!=3)throw std::invalid_argument("undefined POSITION or TEX0.xy used by fixture");
    return s+"    gl_Position=vec4(out0.x,-out0.y,out0.zw); uv=out7.xy;\n}\n";
}
std::string Program::fixture_matrix_color_glsl(unsigned first) const {
    if(first>464)throw std::invalid_argument("matrix constant block outside direct bank");
    std::string s=R"(#version 450
layout(push_constant) uniform HostInput { vec4 p01; vec4 p2a0; vec4 a12; vec4 c[4]; } f;
layout(location=0) out vec4 varying0;
void main(){
    vec2 p=gl_VertexIndex==0?f.p01.xy:(gl_VertexIndex==1?f.p01.zw:f.p2a0.xy);
    vec2 a=gl_VertexIndex==0?f.p2a0.zw:(gl_VertexIndex==1?f.a12.xy:f.a12.zw);
    vec4 in0=vec4(p,0,1), in3=vec4(a,0,1), out0,out1;
)";
    unsigned mask[2]{};
    constexpr char lanes[]="xyzw";
    const auto source=[&](const Operand& o){
        if(o.temp||o.negative)throw std::invalid_argument("unsupported matrix-color operand modifier");
        std::string v;
        if(o.constant){
            if(o.reg<first||o.reg>=first+4)throw std::invalid_argument("constant outside bound 4-row block");
            v="f.c["+std::to_string(o.reg-first)+"]";
        }else{
            if(o.reg!=0&&o.reg!=3)throw std::invalid_argument("unsupported matrix-color input slot");
            v="in"+std::to_string(o.reg);
        }
        v+='.';for(unsigned i:o.read_lane)v+=lanes[i];return v;
    };
    for(const auto&m:moves_){
        if(m.dst_temp||m.dst>1||(m.binary()&&!m.dot4))throw std::invalid_argument("unsupported matrix-color destination/op");
        const auto l=source(m.left());
        const auto expression=m.dot4?"dot("+l+","+source(m.rhs)+")":l;
        for(unsigned j=0;j<4;++j)if(m.lane_mask&(1u<<j)){
            s+="    out"+std::to_string(m.dst)+"."+lanes[j]+"="+expression;
            if(!m.dot4)s+="["+std::to_string(j)+"]";
            s+=";\n";
        }
        mask[m.dst]|=m.lane_mask;
    }
    if(mask[0]!=15||mask[1]!=15)throw std::invalid_argument("undefined POSITION or COL0");
    // Explicit harness convention; no general RSX/Vulkan clip-space mapping.
    return s+"    gl_Position=vec4(out0.x,-out0.y,out0.zw); varying0=out1;\n}\n";
}

std::string Program::fixture_matrix_tex_color_glsl(unsigned first) const {
    // Separate narrowly shaped six-instruction static1 pair fixture;
    // no change to the original matrix-color or texture profiles.
    if(first>464 || moves_.size()!=6)throw std::invalid_argument("expected six-instruction matrix TEX0/COL0 shape");
    std::string s=R"(#version 450
layout(push_constant) uniform HostInput { vec4 p01; vec4 p2a0; vec4 a12; vec4 c[4]; uint colors[3]; } f;
layout(location=0) out vec4 varying0;
layout(location=1) out vec4 varying1;
void main(){
    vec2 p=gl_VertexIndex==0?f.p01.xy:(gl_VertexIndex==1?f.p01.zw:f.p2a0.xy);
    vec2 a=gl_VertexIndex==0?f.p2a0.zw:(gl_VertexIndex==1?f.a12.xy:f.a12.zw);
    uint packedColor=f.colors[gl_VertexIndex];
    vec4 in0=vec4(p,0,1),in1=vec4(packedColor&255u,(packedColor>>8)&255u,(packedColor>>16)&255u,packedColor>>24)/256.0,in2=vec4(a,0,1);
    vec4 out0,out1,out7;
)";
    constexpr std::array<unsigned,4> ident{0,1,2,3};
    constexpr char lanes[]="xyzw";
    unsigned pos=0;bool color=false,tex=false;
    const auto direct=[&](const Operand& o){return !o.temp&&!o.negative&&o.read_lane==ident;};
    for(const auto&m:moves_){
        const auto lhs=m.left();
        if(m.dst_temp||!direct(lhs))throw std::invalid_argument("unsupported pair destination/source modifier");
        if(!m.binary()){
            if(lhs.constant || m.lane_mask!=15)throw std::invalid_argument("pair requires full direct attribute MOV");
            if(m.dst==1&&lhs.reg==1&&!color){s+="    out1=in1;\n";color=true;}
            else if(m.dst==7&&lhs.reg==2&&!tex){s+="    out7=in2;\n";tex=true;}
            else throw std::invalid_argument("pair attribute MOV outside COL0/TEX0");
            continue;
        }
        if(!m.dot4||m.dst!=0||!direct(m.rhs)||lhs.constant==m.rhs.constant||
           !m.lane_mask||(m.lane_mask&(m.lane_mask-1))||(pos&m.lane_mask))
            throw std::invalid_argument("pair requires one unique direct POSITION DP4 per lane");
        const auto j=static_cast<unsigned>(std::countr_zero(m.lane_mask));
        const auto& c=lhs.constant?lhs:m.rhs;
        const auto& input=lhs.constant?m.rhs:lhs;
        if(input.reg!=0||c.reg!=first+j)throw std::invalid_argument("pair DP4 constant row/input mismatch");
        const auto row="f.c["+std::to_string(j)+"]";
        s+="    out0."+std::string(1,lanes[j])+"=dot("+(lhs.constant?row:"in0")+","+(lhs.constant?"in0":row)+");\n";
        pos|=m.lane_mask;
    }
    if(!color || !tex || pos!=15)throw std::invalid_argument("undefined pair POSITION/COL0/TEX0");
    return s+"    gl_Position=vec4(out0.x,-out0.y,out0.zw); varying0=out7; varying1=out1;\n}\n";
}

}
