#include "indexed_draw_snapshot.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <iterator>
#include <algorithm>
using namespace cellseed::rsx_ideal_draw;
using U=std::uint32_t;
void ck(bool b,const char* why){if(!b)throw std::runtime_error(why);}
std::vector<uint8_t> read(const std::string& p,size_t exact){std::ifstream f(p,std::ios::binary);ck(bool(f),"open");std::vector<uint8_t>b((std::istreambuf_iterator<char>(f)),{});ck(b.size()==exact,"length");return b;}
U be(Bytes b,size_t at){return U(b[at])<<24|U(b[at+1])<<16|U(b[at+2])<<8|b[at+3];}
int main(int argc,char**argv){
 try{
 ck(argc==6,"FIFO meshdir VP FPdir texture");
 auto fifo=read(argv[1],3260),v=read(std::string(argv[2])+"/sphere-vertices.bin",1058*48),idx=read(std::string(argv[2])+"/sphere-indices.bin",12288),vp=read(argv[3],192),f=read(std::string(argv[4])+"/sphere-fp.bin",640),tex=read(argv[5],65536);
 using T=Toggle;StateWords s{};s.attachment=AttachmentFormat::linear_xrgb8_z24s8;s.cull=s.blend=s.alpha_test=s.logic=s.stencil_test=T::off;s.depth_test=s.depth_write=T::on;
 s.color_mask=0x01010101;s.shade=0x1d01;s.depth_func=0x201;s.front_face=0x901;s.depth_control=0x10;s.user_clip=0;s.index_format=0x10;s.texture_format=0x1a529;s.texture_remap=0xaae4;s.texture_control=0x80060000;s.texture_filter=0x02022000;s.texture_wrap=0x10030303;
 Draw d{};d.model=Model::separate_rne_ieee_tiny;d.vertex_count=1058;d.position={v,48,3};d.normal={Bytes(v).subspan(16),48,3};d.uv={Bytes(v).subspan(32),48,2}; d.indices_be_u16=idx;d.vertex_program=vp;d.fragment_program=f;d.texture_argb8=tex;d.viewport={0,0,1280,720};d.scissor={630,389,1,1};d.texture_width=d.texture_height=128;d.texture_pitch=512;
 for(unsigned at=0;at<815;){auto h=be(fifo,at*4);unsigned n=(h>>18)&2047,io=0x1030+at*4;ck(n&&at+n<815,"FIFO");if(io>=0x13e0&&io<=0x14a0){ck((h&0x1ffc)==0x1efc&&n==5,"constant");unsigned i=be(fifo,(at+1)*4);ck(i<9&&!d.constants[i].defined,"constant index");d.constants[i].defined=15;for(unsigned j=0;j<4;++j)d.constants[i].bits[j]=be(fifo,(at+2+j)*4);}at+=n+1;}
 unsigned controls=0;
 for(auto field:{&StateWords::cull,&StateWords::blend,&StateWords::alpha_test,&StateWords::logic,&StateWords::stencil_test,&StateWords::depth_test,&StateWords::depth_write}){
 auto bad=s;bad.*field=T::unknown;ck(!OwnedDrawSnapshot::capture(d,bad),"missing toggle");++controls;
 bad=s;bad.*field=bad.*field==T::on?T::off:T::on;ck(!OwnedDrawSnapshot::capture(d,bad),"wrong toggle");++controls;}
 for(auto field:{&StateWords::color_mask,&StateWords::shade,&StateWords::depth_func,&StateWords::front_face,&StateWords::depth_control,&StateWords::user_clip,&StateWords::index_format,&StateWords::texture_format,&StateWords::texture_remap,&StateWords::texture_control,&StateWords::texture_filter,&StateWords::texture_wrap}){
 auto bad=s;(bad.*field).reset();ck(!OwnedDrawSnapshot::capture(d,bad),"missing state word");++controls;
 bad=s;bad.*field=*(bad.*field)^1;ck(!OwnedDrawSnapshot::capture(d,bad),"wrong state word");++controls;}
 auto bad=s;bad.attachment=AttachmentFormat::unknown;ck(!OwnedDrawSnapshot::capture(d,bad),"missing surface");++controls;
 auto malformed=d;malformed.vertex_count=0;ck(!OwnedDrawSnapshot::capture(malformed,s),"empty vertex count");++controls;
 malformed=d;malformed.uv.bytes=Bytes(v).first(4);ck(!OwnedDrawSnapshot::capture(malformed,s),"short UV");++controls;
 malformed=d;malformed.fragment_program=Bytes(f).first(639);ck(!OwnedDrawSnapshot::capture(malformed,s),"short FP");++controls;
 malformed=d;malformed.texture_argb8=Bytes(tex).first(65535);ck(!OwnedDrawSnapshot::capture(malformed,s),"short texture");++controls;
 malformed=d;malformed.viewport.width=1281;ck(!OwnedDrawSnapshot::capture(malformed,s),"viewport bounds");++controls;
 malformed=d;malformed.probe_stride=1;ck(!OwnedDrawSnapshot::capture(malformed,s),"probe bounds");++controls;
 auto invalid_idx=idx;invalid_idx.back()=255;invalid_idx[invalid_idx.size()-2]=255;malformed=d;malformed.indices_be_u16=invalid_idx;ck(!OwnedDrawSnapshot::capture(malformed,s),"bad last index");++controls;
 auto snap=OwnedDrawSnapshot::capture(d,s);ck(bool(snap),"valid capture");auto copy=*snap;auto moved=std::move(copy);
 auto pristine=snap->view();std::array<Bytes,7> in{d.position.bytes,d.normal.bytes,d.uv.bytes,d.indices_be_u16,d.vertex_program,d.fragment_program,d.texture_argb8},owned{pristine.position.bytes,pristine.normal.bytes,pristine.uv.bytes,pristine.indices_be_u16,pristine.vertex_program,pristine.fragment_program,pristine.texture_argb8};
 size_t ownedbytes=0;for(unsigned i=0;i<7;++i){ck(in[i].data()!=owned[i].data()&&std::equal(in[i].begin(),in[i].end(),owned[i].begin(),owned[i].end()),"private copies");ownedbytes+=owned[i].size();}
 constexpr unsigned W=1280,H=720,P=5120;std::vector<uint8_t> c(H*P,0),z(H*P,255),c2=c,z2=z;
 auto first=snap->evaluate({c,z,W,H,P,P});ck(first.success&&first.fp_calls>0,"first draw");
 std::fill(v.begin(),v.end(),0);std::fill(idx.begin(),idx.end(),0);std::fill(vp.begin(),vp.end(),0);std::fill(f.begin(),f.end(),0);std::fill(tex.begin(),tex.end(),0);d.constants={};
 auto second=moved.evaluate({c2,z2,W,H,P,P});
 ck(second.success&&second.fp_calls==first.fp_calls&&c==c2&&z==z2,"owned snapshot mutation/copy/move");
 std::cout<<"PASS "<<controls<<" strict invalid typed-state/extent controls, "<<ownedbytes<<" owned bytes, original input mutated, copy/move and "<<c.size()+z.size()<<" private attachment bytes unchanged between evaluations, "<<first.fp_calls<<" actual single-pixel FP passes\n";
 }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}
}
