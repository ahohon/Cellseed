#include "font_draw.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <iterator>
#include <vector>
#include <string>
using namespace cellseed::rsx_ideal_font;
void ck(bool b,const char* why){if(!b)throw std::runtime_error(why);}
std::vector<uint8_t> read(const std::string& p,size_t exact){std::ifstream f(p,std::ios::binary);ck(bool(f),"open");std::vector<uint8_t>b((std::istreambuf_iterator<char>(f)),{});ck(b.size()==exact,"length");return b;}
int main(int argc,char**argv){
 try{
 ck(argc==5,"witness-dir prior-rgb prior-z24s8 output-prefix");const std::string dir=argv[1],prefix=argv[4];
 auto vp=read(dir+"/font-vp-queued.bin",48),fp=read(dir+"/font-fragment-guest.bin",80),pos=read(dir+"/font-position-guest.bin",192),uv=read(dir+"/font-uv-guest.bin",128),col=read(dir+"/font-color-guest.bin",256),tex=read(dir+"/font-texture-guest.bin",16384);
 constexpr unsigned W=1280,H=720,CP=5152,DP=5136;
 auto oldrgb=read(argv[2],W*H*3),oldz=read(argv[3],W*H*4);
 std::vector<uint8_t> color(H*CP,0xbc),depth(H*DP,0x4d);
 for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){auto ca=y*CP+x*4,za=y*DP+x*4,pa=(y*W+x);color[ca]=0xa5;for(unsigned k=0;k<3;++k)color[ca+1+k]=oldrgb[pa*3+k];for(unsigned k=0;k<4;++k)depth[za+k]=oldz[pa*4+k];}
 const auto pristine_c=color,pristine_z=depth;
 const Draw d{Model::ideal_rne_zero_temps_linear_magnify_binary_alpha,16,vp,fp,pos,col,uv,tex,{0,0,W,H},{0,0,W,H}};
 Attachment a{color,depth,W,H,CP,DP};
 auto r=render(d,a);std::cout<<"result "<<r.success<<" "<<r.reason<<" "<<r.quads<<" "<<r.covered<<" "<<r.foreground<<" "<<r.transparent<<"\n";ck(r.success&&r.uncalibrated&&r.quads==4&&r.covered==288&&r.probes.size()==r.covered&&r.transparent+r.foreground==r.covered,"font render");
 ck(depth==pristine_z,"depth all unchanged");std::ofstream rgb(prefix+".rgb.bin",std::ios::binary),p(prefix+".probe.txt");ck(bool(rgb)&&bool(p),"outputs");
 for(unsigned y=0;y<H;++y){
 for(unsigned x=0;x<W;++x){const auto ca=y*CP+x*4;ck(color[ca]==0xa5,"preserve X");rgb.write(reinterpret_cast<const char*>(color.data()+ca+1),3);}
 for(unsigned x=W*4;x<CP;++x)ck(color[y*CP+x]==0xbc,"preserve padding");
 }
 for(auto& q:r.probes){p<<q.quad<<" "<<q.x<<" "<<q.y<<" "<<q.u<<" "<<q.v<<" "<<q.sample<<" "<<q.mask;for(auto u:q.rgba)p<<" "<<u;p<<" "<<q.foreground;for(auto u:q.rgb)p<<" "<<unsigned(u);p<<"\n";}
 ck(rgb&&p,"write output");std::cout<<"PASS font 4 quads, covered "<<r.covered<<" transparent "<<r.transparent<<" foreground "<<r.foreground<<" changed "<<r.changed<<" no depth write\n";
 unsigned refused=0;auto bad=[&](Draw b,Attachment target){std::copy(pristine_c.begin(),pristine_c.end(),color.begin());std::copy(pristine_z.begin(),pristine_z.end(),depth.begin());auto rr=render(b,target);ck(!rr.success&&rr.probes.empty()&&color==pristine_c&&depth==pristine_z,"refusal strong guarantee");++refused;return rr.covered;};
 auto b=d;b.model=Model::disabled;bad(b,a);b=d;b.count=15;bad(b,a);b=d;b.atlas_b8=Bytes(tex).first(16383);bad(b,a);
 b=d;b.fp=Bytes(fp).first(79);bad(b,a);auto badfp=fp;badfp[37]^=1;b=d;b.fp=badfp;bad(b,a);
 auto badvp=vp;badvp[3]^=1;b=d;b.vp=badvp;bad(b,a);b=d;b.viewport.width=W+1;bad(b,a);
 auto badpos=pos;badpos[15*12]=0x7f;badpos[15*12+1]=0x80;badpos[15*12+2]=0;badpos[15*12+3]=0;b=d;b.position_f32be=badpos;ck(bad(b,a)==216,"late quad partial staging");
 auto badcol=col;badcol[15*16+15]^=1;b=d;b.color_f32be=badcol;ck(bad(b,a)==216,"late invalid RGBA");
 auto baduv=uv;baduv[15*8+7]^=1;b=d;b.uv_f32be=baduv;ck(bad(b,a)==216,"late invalid UV");
 b=d;b.atlas_b8=Bytes(color).first(16384);bad(b,a);
 auto aliased=a;aliased.z24s8_be=MutableBytes(color).first(depth.size());bad(d,aliased);
 std::cout<<"PASS "<<refused<<" atomic refusals, including 3 late after216 staged fragments, "<<color.size()+depth.size()<<" bytes each unchanged\n";
 }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}
}
