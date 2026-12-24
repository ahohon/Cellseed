#include "indexed_draw_snapshot.hpp"
#include <algorithm>
namespace cellseed::rsx_ideal_draw {
namespace {
bool attr_ok(const Attribute& a,unsigned n,unsigned k){
 return a.components==k&&a.stride>=k*4&&a.stride<=256&&a.stride%4==0&&
  a.bytes.size()>=std::size_t(n-1)*a.stride+k*4&&a.bytes.size()<=std::size_t(n)*a.stride;
}
bool rect_ok(Rect r){return r.width&&r.height&&r.x<1280&&r.y<720&&r.width<=1280-r.x&&r.height<=720-r.y;}
bool state_ok(const StateWords& s){
 using T=Toggle;
 return s.attachment==AttachmentFormat::linear_xrgb8_z24s8&&s.cull==T::off&&s.blend==T::off&&s.alpha_test==T::off&&s.logic==T::off&&s.stencil_test==T::off&&s.depth_test==T::on&&s.depth_write==T::on&&
  s.color_mask==0x01010101u&&s.shade==0x1d01u&&s.depth_func==0x201u&&s.front_face==0x901u&&s.depth_control==0x10u&&s.user_clip==0&&s.index_format==0x10u&&
  s.texture_format==0x1a529u&&s.texture_remap==0xaae4u&&s.texture_control==0x80060000u&&s.texture_filter==0x02022000u&&s.texture_wrap==0x10030303u;
}
}
OwnedDrawSnapshot::OwnedDrawSnapshot(const Draw& d):shape_(d){
 const std::array<Bytes,7> in{d.position.bytes,d.normal.bytes,d.uv.bytes,d.indices_be_u16,d.vertex_program,d.fragment_program,d.texture_argb8};
 for(unsigned i=0;i<in.size();++i)bytes_[i].assign(in[i].begin(),in[i].end());
 shape_.position.bytes={};shape_.normal.bytes={};shape_.uv.bytes={};shape_.indices_be_u16={};shape_.vertex_program={};shape_.fragment_program={};shape_.texture_argb8={};
 shape_.state=State::smooth_cull_off_less_write_no_blend_alpha_logic_stencil;
 shape_.texture_state=TextureState::argb8_linear_clamp_edge_normalized_single_mip_identity;
}
std::optional<OwnedDrawSnapshot> OwnedDrawSnapshot::capture(const Draw& d,const StateWords& s) noexcept {
 try{
 if(!state_ok(s)||!rect_ok(d.viewport)||!rect_ok(d.scissor)||(d.probe_stride&&d.probe_stride<32)||d.model==Model::disabled||!d.vertex_count||d.vertex_count>4096||
  !attr_ok(d.position,d.vertex_count,3)||!attr_ok(d.normal,d.vertex_count,3)||!attr_ok(d.uv,d.vertex_count,2)||
  d.indices_be_u16.size()<6||d.indices_be_u16.size()%6||d.indices_be_u16.size()/6>8192||d.vertex_program.size()!=192||d.fragment_program.size()!=640||
  d.texture_width!=128||d.texture_height!=128||d.texture_pitch!=512||d.texture_argb8.size()!=65536)return std::nullopt;
 if(d.model!=Model::separate_rne_ieee_tiny&&d.model!=Model::fused_rne_ieee_tiny)return std::nullopt;
 // No arbitrary address reads, only caller-owned bounded spans.
 for(std::size_t i=0;i<d.indices_be_u16.size();i+=2)
  if(unsigned(d.indices_be_u16[i])*256+d.indices_be_u16[i+1]>=d.vertex_count)return std::nullopt;
 return OwnedDrawSnapshot(d);
 }catch(...){return std::nullopt;}
}
Draw OwnedDrawSnapshot::view() const noexcept {
 auto d=shape_;d.position.bytes=bytes_[0];d.normal.bytes=bytes_[1];d.uv.bytes=bytes_[2];d.indices_be_u16=bytes_[3];d.vertex_program=bytes_[4];d.fragment_program=bytes_[5];d.texture_argb8=bytes_[6];return d;
}
}
