#include "indexed_draw.hpp"
#include "fp_engine.generated.hpp"
#include <gmpxx.h>
#include <algorithm>
#include <stdexcept>
#include <new>
#include <limits>
#include <vector>
#include <array>
namespace cellseed::rsx_ideal_draw {
namespace {
using Z=mpz_class; using U=std::uint32_t;
constexpr unsigned CS=65,AS=71;
const Z Q=Z(1)<<CS,AQ=Z(1)<<AS;
#include "geometry.inc"
U be(Bytes b,size_t at){return U(b[at])<<24|U(b[at+1])<<16|U(b[at+2])<<8|b[at+3];}
void put(MutableBytes b,size_t at,U w){for(unsigned j=0;j<4;++j)b[at+j]=std::uint8_t(w>>(24-j*8));}
bool overlap(Bytes a,Bytes b){
 if(a.empty()||b.empty())return false;
 const auto x=reinterpret_cast<std::uintptr_t>(a.data()),y=reinterpret_cast<std::uintptr_t>(b.data());
 if(x>std::numeric_limits<std::uintptr_t>::max()-a.size()||y>std::numeric_limits<std::uintptr_t>::max()-b.size())return true;
 return x<y+b.size()&&y<x+a.size();
}
bool rect(Rect r,unsigned w,unsigned h){return r.width&&r.height&&r.x<=w&&r.y<=h&&r.width<=w-r.x&&r.height<=h-r.y;}
uint8_t rgb8(U x){
 const U e=(x>>23)&255u,m=x&0x7fffffu;require(e!=255,"nonfinite output");
 if(x>>31||!e)return 0;
 if(x>=0x3f800000u)return 255;
 const uint64_t n=uint64_t(0x800000u|m)*255u;const unsigned shift=150-e;
 if(shift>=64)return 0;
 uint64_t q=n>>shift,r=n&((uint64_t(1)<<shift)-1),half=uint64_t(1)<<(shift-1);
 if(r>half||(r==half&&(q&1)))++q;
 require(q<=255,"quantizer range");return uint8_t(q);
}
void validate_attr(const Attribute& a,unsigned count,unsigned components){
 require(a.components==components&&a.stride>=components*4&&a.stride<=256&&a.stride%4==0,"attribute shape");
 require(a.bytes.size()>=size_t(count-1)*a.stride+components*4&&a.bytes.size()<=size_t(count)*a.stride,"attribute extent");
}
rsxtest_vp_exact::Register attr(const Attribute& a,unsigned v){
 rsxtest_vp_exact::Register r{};r.defined=(1u<<a.components)-1;
 for(unsigned j=0;j<a.components;++j)r.bits[j]=be(a.bytes,size_t(v)*a.stride+j*4);
 return r;
}
}
Result render(const Draw& d,Attachment a) noexcept {
 Result result{};
 try{
 require(d.model==Model::separate_rne_ieee_tiny||d.model==Model::fused_rne_ieee_tiny,"explicit model required");
 require(!d.probe_stride||d.probe_stride>=32,"probe stride bound");
 require(d.state==State::smooth_cull_off_less_write_no_blend_alpha_logic_stencil,"explicit bounded raster state required");
 require(a.width&&a.height&&a.width<=1280&&a.height<=720&&a.color_pitch>=4*a.width&&a.depth_pitch>=4*a.width&&a.color_pitch<=8192&&a.depth_pitch<=8192&&a.color_pitch%4==0&&a.depth_pitch%4==0,"attachment dimensions/pitch");
 require(a.xrgb_be.size()==size_t(a.height)*a.color_pitch&&a.z24s8_be.size()==size_t(a.height)*a.depth_pitch&&!overlap(a.xrgb_be,a.z24s8_be),"attachment extent/alias");
 require(rect(d.viewport,a.width,a.height)&&rect(d.scissor,a.width,a.height),"viewport/scissor bounds");
 require(d.vertex_count&&d.vertex_count<=4096&&d.indices_be_u16.size()>=6&&d.indices_be_u16.size()%6==0&&d.indices_be_u16.size()/6<=8192,"index/count bounds");
 validate_attr(d.position,d.vertex_count,3);validate_attr(d.normal,d.vertex_count,3);validate_attr(d.uv,d.vertex_count,2);
 require(d.vertex_program.size()==192&&d.fragment_program.size()==640,"bounded shader extent");
 require(d.texture_state==TextureState::argb8_linear_clamp_edge_normalized_single_mip_identity&&d.texture_width==128&&d.texture_height==128&&d.texture_pitch==512&&d.texture_argb8.size()==65536,"texture shape (explicit linear ARGB8 2D clamp model)");
 for(auto b:{d.position.bytes,d.normal.bytes,d.uv.bytes,d.indices_be_u16,d.vertex_program,d.fragment_program,d.texture_argb8})
  require(!overlap(b,a.xrgb_be)&&!overlap(b,a.z24s8_be),"input attachment alias");
 require(!overlap(Bytes(reinterpret_cast<const std::uint8_t*>(&d),sizeof d),a.xrgb_be)&&!overlap(Bytes(reinterpret_cast<const std::uint8_t*>(&d),sizeof d),a.z24s8_be),"draw/attachment alias");
 const auto vmodel=d.model==Model::separate_rne_ieee_tiny?rsxtest_vp_exact::RoundModel::separate_rne:rsxtest_vp_exact::RoundModel::fused_dot_rne;
 const auto fmodel=d.model==Model::separate_rne_ieee_tiny?fp_prefix::Model::separate:fp_prefix::Model::fused;
 result.stage=Stage::vertex;const auto vp=rsxtest_vp_exact::Program::decode(d.vertex_program);
 std::vector<V> vertices;vertices.reserve(d.vertex_count);
 for(unsigned i=0;i<d.vertex_count;++i){result.operation=i;rsxtest_vp_exact::Bank input{};input[0]=attr(d.position,i);input[2]=attr(d.normal,i);input[8]=attr(d.uv,i);
 const auto ev=vp.evaluate_rounded(input,d.constants,vmodel);const auto& o=ev.result.out;require(ev.uncalibrated&&o[0].defined==15&&o[7].defined==15&&o[8].defined==7&&o[9].defined==3,"VP defined masks");
 Z x=scaled(o[0].bits[0],CS),y=scaled(o[0].bits[1],CS),z=scaled(o[0].bits[2],CS),w=scaled(o[0].bits[3],CS);
 require(w>0&&x>=-w&&x<=w&&y>=-w&&y<=w&&z>=-w&&z<=w,"clip excluded");
 // use doubled homogeneous X/Y/W, retaining rational half-width for odd viewport.
 V v{2*d.viewport.x*w+d.viewport.width*(w+x),2*d.viewport.y*w+d.viewport.height*(w-y),2*z,2*w,{}};
 unsigned k=0;for(unsigned r:{7u,8u,9u})for(unsigned j=0;j<(r==7?4u:r==8?3u:2u);++j)v.a[k++]=scaled(o[r].bits[j],AS);
 vertices.push_back(std::move(v));}
 result.stage=Stage::fragment;const auto fp=fp_prefix::decode(d.fragment_program);require(fp.ins.size()==29,"bounded complete FP");
 result.stage=Stage::geometry;std::vector<std::uint8_t> color(a.xrgb_be.begin(),a.xrgb_be.end()),depth(a.z24s8_be.begin(),a.z24s8_be.end());
 for(unsigned i=0;i<d.indices_be_u16.size()/6;++i){
  result.operation=i;result.stage=Stage::geometry;Tri t{};for(unsigned j=0;j<3;++j){const auto at=size_t(i)*6+j*2;t.i[j]=unsigned(d.indices_be_u16[at])*256+d.indices_be_u16[at+1];require(t.i[j]<d.vertex_count,"index extent");}
  auto setup=[&](){auto& p=vertices[t.i[0]];auto& q=vertices[t.i[1]];auto& r=vertices[t.i[2]];t.e={edge(q,r),edge(r,p),edge(p,q)};t.d=t.e[0].a*p.x+t.e[0].b*p.y+t.e[0].c/2*p.w;};
  setup();require(t.d!=0,"degenerate triangle");if(t.d<0){std::swap(t.i[1],t.i[2]);setup();}require(t.d>0,"orientation");++result.triangles;
  std::array<const V*,3> v{&vertices[t.i[0]],&vertices[t.i[1]],&vertices[t.i[2]]};auto [xs,xe]=interval(v,false,a.width,a.height);auto [ys,ye]=interval(v,true,a.width,a.height);
  xs=std::max(xs,d.scissor.x);xe=std::min(xe,d.scissor.x+d.scissor.width-1);ys=std::max(ys,d.scissor.y);ye=std::min(ye,d.scissor.y+d.scissor.height-1);
  if(xs>xe||ys>ye)continue;
  for(unsigned y=ys;y<=ye;++y)for(unsigned x=xs;x<=xe;++x){
   result.stage=Stage::quota;require(++result.candidate_samples<=1000000,"candidate work quota");
   result.stage=Stage::geometry;auto e=weights(t,x,y);if(!inside(t,e))continue;++result.covered_samples;
   Z sumw=0,zn=0;for(unsigned j=0;j<3;++j){sumw+=e[j]*v[j]->w;zn+=e[j]*(v[j]->z+v[j]->w);}require(sumw==2*t.d&&zn>=0&&zn<=4*t.d,"bary/depth domain");
   U zz=U(rn(zn*0xffffffu,4*t.d).get_ui());auto da=size_t(y)*a.depth_pitch+x*4;U old=be(depth,da);
   if(zz==(old>>8)){++result.depth_ties;continue;}if(zz>(old>>8))continue;
   ++result.depth_passes;Z sum=e[0]+e[1]+e[2];require(sum>0,"perspective divisor");
   fp_prefix::Reg pos{},normal{},uv{};pos.mask=15;normal.mask=7;uv.mask=3;
   // Homogeneous coordinates were doubled; original reciprocal W requires factor 2.
   for(unsigned k=0;k<9;++k){Z n=0;for(unsigned j=0;j<3;++j)n+=e[j]*v[j]->a[k];const U bits=(k>=4&&k<=6)?round32(n*2*Q,2*t.d*AQ):round32(n,sum*AQ);
    if(k<4)pos.bits[k]=bits;else if(k<7)normal.bits[k-4]=bits;else uv.bits[k-7]=bits;}
   result.stage=Stage::fragment;++result.fp_calls;auto ev=fp_prefix::evaluate(fp,pos,normal,uv,d.texture_argb8,fmodel,29,true,true);const auto& c=ev.bank[0];
   require(ev.uncalibrated&&ev.used_tex&&ev.boundary==40&&c.mask==15&&c.special==0&&c.bits[3]==0x3f800000u,"FP defined color");
   if(ev.used_tiny)++result.tiny_calls;
   if(d.probe_stride&&(result.fp_calls-1)%d.probe_stride==0){
    require(result.probes.size()<8192,"probe quota");
    Probe p{result.fp_calls,i,x,y,zz,{},c.bits,ev.used_tiny};
    for(unsigned j=0;j<4;++j)p.interpolants[j]=pos.bits[j];
    for(unsigned j=0;j<3;++j)p.interpolants[4+j]=normal.bits[j];
    for(unsigned j=0;j<2;++j)p.interpolants[7+j]=uv.bits[j];
    result.probes.push_back(p);
   }
   auto ca=size_t(y)*a.color_pitch+x*4;for(unsigned j=0;j<3;++j)color[ca+1+j]=rgb8(c.bits[j]);
   put(depth,da,(zz<<8)|(old&255));
  }
 }
 std::copy(color.begin(),color.end(),a.xrgb_be.begin());std::copy(depth.begin(),depth.end(),a.z24s8_be.begin());
 result.success=true;result.uncalibrated=true;result.stage=Stage::complete;result.reason="ideal mathematical model only";return result;
 }catch(const Refusal& e){result.reason=e.reason;}
 catch(const rsxtest_vp_exact::Error& e){result.slot=e.slot;result.reason="VP model refusal";}
 catch(const fp_prefix::Error& e){result.slot=e.slot;result.reason="FP model refusal";}
 catch(const std::bad_alloc&){result.stage=Stage::allocation;result.reason="allocation failure";}
 catch(...){result.reason="bounded model refusal";}
 result.probes.clear();
 return result;
}
}
