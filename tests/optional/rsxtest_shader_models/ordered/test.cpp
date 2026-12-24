#include "indexed_draw.hpp"
#include <iostream>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>
#include <string>
using namespace cellseed::rsx_ideal_draw;
using U=std::uint32_t;
void check(bool v,const char* m){if(!v)throw std::runtime_error(m);}
std::vector<uint8_t> read(const std::string& p,size_t exact){std::ifstream f(p,std::ios::binary);check(bool(f),"open");std::vector<uint8_t>b((std::istreambuf_iterator<char>(f)),{});check(b.size()==exact,"size");return b;}
U be(Bytes b,size_t at){return U(b[at])<<24|U(b[at+1])<<16|U(b[at+2])<<8|b[at+3];}
void log(const Result& r){std::cout<<"result "<<r.success<<" taint "<<r.uncalibrated<<" stage "<<int(r.stage)<<" op "<<r.operation<<" slot "<<r.slot<<" reason "<<r.reason<<" tri "<<r.triangles<<" bbox "<<r.candidate_samples<<" covered "<<r.covered_samples<<" pass "<<r.depth_passes<<" ties "<<r.depth_ties<<" fp "<<r.fp_calls<<" tiny "<<r.tiny_calls<<"\n";}
int main(int argc,char**argv){
 try{
 check(argc==9,"usage FIFO meshdir VP FPdir texture offline-dir separate|fused");
 auto fifo=read(argv[1],3260);auto vp=read(argv[3],192),tex=read(argv[5],65536);const std::string mode=argv[7];std::ofstream probes(argv[8]);check(bool(probes),"probe file");check(mode=="separate"||mode=="fused","model");
 constexpr unsigned W=1280,H=720,CP=5152,DP=5136;
 std::vector<uint8_t> color(H*CP,0xbc),depth(H*DP,0x4d);
 for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){const size_t c=y*CP+x*4,z=y*DP+x*4;color[c]=0xa5;color[c+1]=color[c+2]=color[c+3]=0;depth[z]=depth[z+1]=depth[z+2]=255;depth[z+3]=0x7e;}
 Attachment a{color,depth,W,H,CP,DP};
 uint64_t triangles=0,bbox=0,covered=0,pass=0,fp=0,tiny=0,ties=0;
 for(unsigned mesh=0;mesh<2;++mesh){
 const std::string name=mesh?"donut":"sphere";unsigned count=mesh?1089:1058;
 auto v=read(std::string(argv[2])+"/"+name+"-vertices.bin",count*48),idx=read(std::string(argv[2])+"/"+name+"-indices.bin",12288),f=read(std::string(argv[4])+"/"+name+"-fp.bin",640);
 Draw d{};d.model=mode=="separate"?Model::separate_rne_ieee_tiny:Model::fused_rne_ieee_tiny;d.state=State::smooth_cull_off_less_write_no_blend_alpha_logic_stencil;d.vertex_count=count;d.probe_stride=32;
 d.position={v,48,3};d.normal={Bytes(v).subspan(16),48,3};d.uv={Bytes(v).subspan(32),48,2};
 d.indices_be_u16=idx;d.vertex_program=vp;d.fragment_program=f;d.texture_argb8=tex;d.viewport=d.scissor={0,0,W,H};d.texture_state=TextureState::argb8_linear_clamp_edge_normalized_single_mip_identity;d.texture_width=d.texture_height=128;d.texture_pitch=512;
 const unsigned lo=mesh?0x1844:0x13e0,hi=mesh?0x1904:0x14a0;
 for(unsigned at=0;at<815;){auto h=be(fifo,at*4);unsigned n=(h>>18)&2047,io=0x1030+at*4;check(n&&at+n<815,"FIFO");if(io>=lo&&io<=hi){check((h&0x1ffc)==0x1efc&&n==5,"constant");unsigned i=be(fifo,(at+1)*4);check(i<9&&!d.constants[i].defined,"constant index");d.constants[i].defined=15;for(unsigned j=0;j<4;++j)d.constants[i].bits[j]=be(fifo,(at+2+j)*4);}at+=n+1;}
 for(unsigned i=0;i<9;++i)check(d.constants[i].defined==15,"constant coverage");
 auto r=render(d,a);log(r);check(r.success&&r.uncalibrated,"valid draw");for(auto& p:r.probes){probes<<mesh<<" "<<p.ordinal<<" "<<p.triangle<<" "<<p.x<<" "<<p.y<<" "<<p.z24;for(auto u:p.interpolants)probes<<" "<<u;for(auto u:p.rgba)probes<<" "<<u;probes<<" "<<int(p.tiny)<<"\n";}triangles+=r.triangles;bbox+=r.candidate_samples;covered+=r.covered_samples;pass+=r.depth_passes;fp+=r.fp_calls;tiny+=r.tiny_calls;ties+=r.depth_ties;
 if(!mesh){
 // Failed/late draw must not change any byte after already successful draw.
 const auto oldc=color,oldz=depth;
 auto unchanged=[&](Draw bad,Attachment target,Stage stage){auto q=render(bad,target);check(!q.success&&q.probes.empty()&&q.stage==stage,"expected refusal");check(color==oldc&&depth==oldz,"rollback all bytes");};
 auto bad=d;bad.model=Model::disabled;unchanged(bad,a,Stage::preflight);
 bad=d;bad.state=State::disabled;unchanged(bad,a,Stage::preflight);
 bad=d;bad.texture_state=TextureState::disabled;unchanged(bad,a,Stage::preflight);
 bad=d;bad.texture_argb8=Bytes(tex).first(65535);unchanged(bad,a,Stage::preflight);
 bad=d;bad.uv.bytes=Bytes(v).first(4);unchanged(bad,a,Stage::preflight);
 bad=d;bad.viewport={W,0,1,H};unchanged(bad,a,Stage::preflight);
 auto badtarget=a;badtarget.z24s8_be=MutableBytes(color).first(depth.size());unchanged(d,badtarget,Stage::preflight);
 bad=d;bad.texture_argb8=Bytes(color).first(65536);unchanged(bad,a,Stage::preflight);
 bad=d;bad.constants[0].defined=0;unchanged(bad,a,Stage::vertex);
 auto indices=idx;indices[indices.size()-2]=255;indices[indices.size()-1]=255;bad=d;bad.indices_be_u16=indices;unchanged(bad,a,Stage::geometry);
 indices=idx;indices[indices.size()-2]=indices[indices.size()-4];indices[indices.size()-1]=indices[indices.size()-3];bad.indices_be_u16=indices;unchanged(bad,a,Stage::geometry);
 // Scissor-only replay into isolated freshly cleared attachments; exact one-pixel touch.
 auto scissor_c=oldc,scissor_z=oldz;const unsigned sx=630,sy=389;const auto sca=sy*CP+sx*4,sza=sy*DP+sx*4;
 scissor_c[sca+1]=scissor_c[sca+2]=scissor_c[sca+3]=0;scissor_z[sza]=scissor_z[sza+1]=scissor_z[sza+2]=255;
 auto sc=d;sc.scissor={sx,sy,1,1};Attachment sa{scissor_c,scissor_z,W,H,CP,DP};auto sr=render(sc,sa);
 check(sr.success&&sr.depth_passes>0&&scissor_c==oldc&&scissor_z==oldz,"scissor exact");
 auto freshc=oldc,freshz=oldz;
 for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){const auto ca=y*CP+x*4,za=y*DP+x*4;freshc[ca+1]=freshc[ca+2]=freshc[ca+3]=0;freshz[za]=freshz[za+1]=freshz[za+2]=255;}
 const auto pristine_c=freshc,pristine_z=freshz;Attachment fresh{freshc,freshz,W,H,CP,DP};auto late=render(bad,fresh);
 check(!late.success&&late.stage==Stage::geometry&&late.probes.empty()&&late.fp_calls>0&&freshc==pristine_c&&freshz==pristine_z,"late refusal after actual staged shading must preserve attachments");
 std::cout<<"late refusal after "<<late.fp_calls<<" real staged FP evaluations preserved all bytes\n";
 std::cout<<"11 refused cases preserve "<<oldc.size()+oldz.size()<<" bytes each, scissor one pixel exact\n";
 }
 }
 check(triangles==4096&&bbox==651352&&covered==209634&&pass==116954&&fp==pass&&ties==0,"ordered counts");
 auto expected=read(std::string(argv[6])+"/"+mode+"-shaded.rgb.bin",W*H*3),ez=read(std::string(argv[6])+"/"+mode+".depth.bin",W*H*4);
 for(unsigned y=0;y<H;++y){for(unsigned x=0;x<W;++x){const auto c=y*CP+x*4,z=y*DP+x*4,p=y*W+x;check(color[c]==0xa5&&depth[z+3]==0x7e,"X/stencil");for(unsigned j=0;j<3;++j)check(color[c+1+j]==expected[p*3+j]&&depth[z+j]==ez[p*4+j],"RGB/Z24 exact");}
 for(unsigned x=W*4;x<CP;++x)check(color[y*CP+x]==0xbc,"color padding");
 for(unsigned x=W*4;x<DP;++x)check(depth[y*DP+x]==0x4d,"depth padding");}
 std::cout<<"PASS "<<mode<<" ordered "<<fp<<" FP calls, "<<tiny<<" tiny calls, full pitched "<<color.size()+depth.size()<<" bytes exact\n";
 }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}
}
