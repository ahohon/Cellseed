#include "font_draw.hpp"
#include <gmpxx.h>
#include <stdexcept>
#include <algorithm>
#include <limits>
#include <new>
namespace cellseed::rsx_ideal_font {
namespace {
using U=std::uint32_t;using Z=mpz_class;using Q=mpq_class;
struct Refuse{const char* why;};
void ck(bool b,const char* why){if(!b)throw Refuse{why};}
U be(Bytes b,size_t at){return U(b[at])<<24|U(b[at+1])<<16|U(b[at+2])<<8|b[at+3];}
U sw(U w){return (w>>16)|(w<<16);}
Q val(U w){
 const unsigned e=(w>>23)&255,m=w&0x7fffff;ck(e<255&&(e||!m),"nonfinite/subnormal input");
 if(!e)return 0;
 int shift=int(e)-150;Z num=0x800000u|m,den=1;if(shift>=0)num<<=unsigned(shift);else den<<=unsigned(-shift);
 if(w>>31)num=-num;
 Q q(num,den);q.canonicalize();return q;
}
Z floorq(Q q){Z f;mpz_fdiv_q(f.get_mpz_t(),q.get_num_mpz_t(),q.get_den_mpz_t());return f;}
Z ceilq(Q q){return -floorq(-q);}
Z rn(Q q){ck(q>=0,"round domain");q.canonicalize();Z f=floorq(q);Q frac=q-f;if(frac>Q(1,2)||(frac==Q(1,2)&&mpz_odd_p(f.get_mpz_t())))++f;return f;}
U rne32(Q q){
 ck(q>=0,"font nonnegative interpolation");
 if(!q)return 0;
 Z n=q.get_num(),d=q.get_den();int e=int(mpz_sizeinbase(n.get_mpz_t(),2))-int(mpz_sizeinbase(d.get_mpz_t(),2));
 if(e>=0?n<(d<<unsigned(e)):(n<<unsigned(-e))<d)--e;
 ck(e>=-126&&e<=127,"non-normal model interpolation");int shift=23-e;
 if(shift>=0)n<<=unsigned(shift);else d<<=unsigned(-shift);
 Q norm(n,d);norm.canonicalize();Z m=rn(norm);if(m==0x1000000u){m>>=1;++e;}ck(m>=0x800000u&&m<0x1000000u&&e<=127,"round domain");
 return (U(e+127)<<23)|(U(m.get_ui())&0x7fffffu);
}
bool overlap(Bytes a,Bytes b){if(a.empty()||b.empty())return false;auto x=reinterpret_cast<std::uintptr_t>(a.data()),y=reinterpret_cast<std::uintptr_t>(b.data());if(x>std::numeric_limits<std::uintptr_t>::max()-a.size()||y>std::numeric_limits<std::uintptr_t>::max()-b.size())return true;return x<y+b.size()&&y<x+a.size();}
bool rect(Rect r,unsigned w,unsigned h){return r.width&&r.height&&r.x<=w&&r.y<=h&&r.width<=w-r.x&&r.height<=h-r.y;}
constexpr std::array<U,12> vp_words{0x401f9c6c,0x0040000d,0x8106c083,0x6041ff80,0x401f9c6c,0x0040030d,0x8106c083,0x6041ff84,0x401f9c6c,0x0040080a,0x8106c083,0x60419f9d};
constexpr std::array<U,20> fp_words{0x17009002,0x1c9ca801,0x0001c800,0x3fe1c800,0x4c00037e,0x1c9dfe04,0x0000aa02,0x0001c800,0,0x3f000000,0,0,0x01002e00,0x00094801,0x0001c800,0x3fe1c800,0x01003001,0x0009fe01,0x0001c800,0x3fe1c800};
unsigned repeat(const Z& i){Z r;mpz_fdiv_r_ui(r.get_mpz_t(),i.get_mpz_t(),128);return unsigned(r.get_ui());}
U sample(Bytes atlas,U ub,U vb){
 Q u=val(ub)*128-Q(1,2),v=val(vb)*128-Q(1,2);Z x=floorq(u),y=floorq(v);Q s=u-x,t=v-y;
 auto at=[&](Z i,Z j){return Q(atlas[repeat(j)*128+repeat(i)],255);};
 return rne32(at(x,y)*(1-s)*(1-t)+at(x+1,y)*s*(1-t)+at(x,y+1)*(1-s)*t+at(x+1,y+1)*s*t);
}
struct V{Q x,y,u,v;std::array<U,4> color;};
}
Result render(const Draw& d,Attachment a) noexcept{
 Result r{};
 try{
 ck(d.model==Model::ideal_rne_zero_temps_linear_magnify_binary_alpha,"explicit font model");
 ck(a.width&&a.height&&a.width<=1280&&a.height<=720&&a.color_pitch>=4*a.width&&a.depth_pitch>=4*a.width&&a.color_pitch<=8192&&a.depth_pitch<=8192&&a.color_pitch%4==0&&a.depth_pitch%4==0,"attachment dimensions");
 ck(a.xrgb_be.size()==size_t(a.height)*a.color_pitch&&a.z24s8_be.size()==size_t(a.height)*a.depth_pitch&&!overlap(a.xrgb_be,a.z24s8_be),"attachment extent/alias");
 ck(rect(d.viewport,a.width,a.height)&&rect(d.scissor,a.width,a.height),"viewport/scissor bounds");
 ck(d.count&&d.count<=1024&&d.count%4==0&&d.vp.size()==48&&d.fp.size()==80&&d.position_f32be.size()==size_t(d.count)*12&&d.color_f32be.size()==size_t(d.count)*16&&d.uv_f32be.size()==size_t(d.count)*8&&d.atlas_b8.size()==16384,"span extent");
 for(auto b:{d.vp,d.fp,d.position_f32be,d.color_f32be,d.uv_f32be,d.atlas_b8})ck(!overlap(b,a.xrgb_be)&&!overlap(b,a.z24s8_be),"input attachment alias");
 ck(!overlap(Bytes(reinterpret_cast<const uint8_t*>(&d),sizeof d),a.xrgb_be)&&!overlap(Bytes(reinterpret_cast<const uint8_t*>(&d),sizeof d),a.z24s8_be),"draw/attachment alias");
 for(unsigned i=0;i<vp_words.size();++i)ck(be(d.vp,4*i)==vp_words[i],"unsupported VP opcode/operands");
 for(unsigned i=0;i<fp_words.size();++i)ck(sw(be(d.fp,4*i))==fp_words[i],"unsupported FP opcode/operands/literal");
 std::vector<uint8_t> color(a.xrgb_be.begin(),a.xrgb_be.end());
 for(unsigned q=0;q<d.count/4;++q){std::array<V,4> v{};
 for(unsigned j=0;j<4;++j){const auto i=q*4+j;const Q x=val(be(d.position_f32be,12*i)),y=val(be(d.position_f32be,12*i+4)),z=val(be(d.position_f32be,12*i+8));ck(x>=-1&&x<=1&&y>=-1&&y<=1&&z==0,"in-clip rect and implicit w=1");
 auto& a0=v[j];a0.x=d.viewport.x+d.viewport.width*(1+x)/2;a0.y=d.viewport.y+d.viewport.height*(1-y)/2;
 a0.u=val(be(d.uv_f32be,8*i));a0.v=val(be(d.uv_f32be,8*i+4));ck(a0.u>=0&&a0.u<=1&&a0.v>=0&&a0.v<=1,"normalized UV extent");
 for(unsigned k=0;k<4;++k){a0.color[k]=be(d.color_f32be,16*i+4*k);auto t=val(a0.color[k]);ck(t>=0&&t<=1,"normalized color");}
 ck(a0.color[3]==0||a0.color[3]==0x3f800000u,"binary source alpha only");
 }
 // Only affine axis-aligned rect quads, constant color, positive UV extents; diagonal irrelevant.
 ck(v[0].x==v[3].x&&v[1].x==v[2].x&&v[0].y==v[1].y&&v[2].y==v[3].y&&v[1].x>v[0].x&&v[2].y>v[0].y,"rectilinear quad");
 ck(v[0].u==v[3].u&&v[1].u==v[2].u&&v[0].v==v[1].v&&v[2].v==v[3].v&&v[1].u>v[0].u&&v[2].v>v[0].v,"affine UV");
 for(unsigned j=1;j<4;++j)ck(v[j].color==v[0].color,"constant vertex color");
 // GL2.1 §3.8.9 ideal switch c=.5 for LINEAR mag + NEAREST_MIPMAP_LINEAR min.
 // With axis-aligned affine UV, rho=max(|ds/dx|*128,|dt/dy|*128), lambda=log2(rho).
 // Compare rho^2 <= 2 exactly: near 1:1 original float coordinates can exceed 1.
 Q rx=(v[1].u-v[0].u)*128/(v[1].x-v[0].x),ry=(v[2].v-v[0].v)*128/(v[2].y-v[0].y);
 ck(rx*rx<=2&&ry*ry<=2,"magnification branch only");
 ++r.quads;
 // Pixel centers with half-open top-left rectangle. Exact affine interpolation.
 Z xl=ceilq(v[0].x-Q(1,2)),xr=ceilq(v[1].x-Q(1,2)),yt=ceilq(v[0].y-Q(1,2)),yb=ceilq(v[2].y-Q(1,2));
 xl=std::max(xl,Z(d.scissor.x));xr=std::min(xr,Z(d.scissor.x+d.scissor.width));yt=std::max(yt,Z(d.scissor.y));yb=std::min(yb,Z(d.scissor.y+d.scissor.height));
 if(xl>=xr||yt>=yb)continue;
 for(unsigned y=unsigned(yt.get_ui());y<unsigned(yb.get_ui());++y)for(unsigned x=unsigned(xl.get_ui());x<unsigned(xr.get_ui());++x){
 ck(++r.covered<=65536,"fragment quota");const auto u=rne32(v[0].u+(Q(2*x+1,2)-v[0].x)*(v[1].u-v[0].u)/(v[1].x-v[0].x));
 const auto vv=rne32(v[0].v+(Q(2*y+1,2)-v[0].y)*(v[2].v-v[0].v)/(v[2].y-v[0].y));const U alpha=sample(d.atlas_b8,u,vv);
 // Decode exact FP shape checked above: TEX R1.w (all-channel B remap),
 // SLE RC.x, R1.wwww, literal.y=.5 updates CC; EQ predicate MOV writes R0.xyz and R0.w.
 // Explicit ideal NV temporary initialization (zero), R0 color, no discard/depth output.
 const bool fg=alpha>0x3f000000u;std::array<U,4> rgba=fg?v[0].color:std::array<U,4>{};
 if(fg)++r.foreground;else ++r.transparent;
 const size_t off=size_t(y)*a.color_pitch+x*4;std::array<uint8_t,3> rgb{color[off+1],color[off+2],color[off+3]};
 if(rgba[3]==0x3f800000u){for(unsigned k=0;k<3;++k)rgb[k]=uint8_t(rn(val(rgba[k])*255).get_ui());if(rgb!=std::array<uint8_t,3>{color[off+1],color[off+2],color[off+3]})++r.changed;for(unsigned k=0;k<3;++k)color[off+k+1]=rgb[k];}
 // binary alpha exactly implements RGB SRC_ALPHA*src + (1-SRC_ALPHA)*dst; depth disabled, X/stencil/padding untouched.
 r.probes.push_back({q,x,y,u,vv,alpha,15,rgba,fg,rgb});
 }
 }
 std::copy(color.begin(),color.end(),a.xrgb_be.begin());r.success=true;r.uncalibrated=true;r.reason="ideal bounded font model only";return r;
 }catch(const Refuse& e){r.reason=e.why;}catch(const std::bad_alloc&){r.reason="allocation failure";}catch(...){r.reason="model refusal";}
 r.probes.clear();return r;
}
}
