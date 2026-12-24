/* Independent ideal-only mathematical raster of authenticated open homebrew data.
   GMP exact integer arithmetic: no RSX physical precision, no live rendering. */
#include <gmpxx.h>
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
#include <string>
#include <limits>
#include <iterator>
#include <algorithm>
using Z=mpz_class; using U=std::uint32_t;
constexpr unsigned W=1280,H=720,CS=65,AS=71;
const Z Q=Z(1)<<CS,AQ=Z(1)<<AS;
void require(bool v,const char* why){if(!v)throw std::runtime_error(why);}
std::vector<uint8_t> read(const std::string& p,size_t exact){
 std::ifstream f(p,std::ios::binary); require(bool(f),"open input");std::vector<uint8_t>d((std::istreambuf_iterator<char>(f)),{});require(d.size()==exact,"input size");return d;
}
U be(const std::vector<uint8_t>& b,size_t at){return U(b.at(at))<<24|U(b.at(at+1))<<16|U(b.at(at+2))<<8|b.at(at+3);}
void out(std::ostream& f,U x){for(int s=24;s>=0;s-=8)f.put(char((x>>s)&255));}
Z scaled(U b,unsigned q){
 const auto e=(b>>23)&255u,m=b&0x7fffffu; if(!e){require(!m,"subnormal input");return 0;}
 require(e!=255,"nonfinite input");int shift=int(q)+int(e)-150;require(shift>=0&&shift<100,"input scale bound");
 Z z=Z(0x800000u|m)<<unsigned(shift);if(b>>31)z=-z;return z;
}
Z floor_div(const Z& n,const Z& d){require(d>0,"positive divisor");Z q;mpz_fdiv_q(q.get_mpz_t(),n.get_mpz_t(),d.get_mpz_t());return q;}
Z ceil_div(const Z& n,const Z& d){return -floor_div(-n,d);}
Z rn(const Z& n,const Z& d){require(n>=0&&d>0,"round domain");Z q,r;mpz_fdiv_qr(q.get_mpz_t(),r.get_mpz_t(),n.get_mpz_t(),d.get_mpz_t());if(2*r>d||(2*r==d&&mpz_odd_p(q.get_mpz_t())))++q;return q;}
U round32(Z n,Z d){
 require(d>0,"round positive denominator");if(!n)return 0;
 U sign=0;if(n<0){sign=0x80000000u;n=-n;}
 int e=int(mpz_sizeinbase(n.get_mpz_t(),2))-int(mpz_sizeinbase(d.get_mpz_t(),2));
 if(e>=0 ? n<(d<<unsigned(e)) : (n<<unsigned(-e))<d) --e;
 require(e<=127&&e>=-126,"interpolant normal domain");int shift=23-e;
 if(shift>=0)n<<=unsigned(shift);else d<<=unsigned(-shift);
 Z m=rn(n,d);if(m==0x1000000u){m>>=1;++e;}require(m>=0x800000u&&m<0x1000000u&&e<=127,"interpolant rounding");return sign|(U(e+127)<<23)|(U(m.get_ui())&0x7fffffu);
}
struct V {Z x,y,z,w;std::array<Z,9> a;};
struct Edge{Z a,b,c;bool top; Z eval(unsigned x,unsigned y)const{return a*(2*x+1)+b*(2*y+1)+c;}};
Edge edge(const V& b,const V& c){
 Z dy=c.y*b.w-b.y*c.w,dx=c.x*b.w-b.x*c.w;
 return {b.y*c.w-b.w*c.y,b.w*c.x-b.x*c.w,2*(b.x*c.y-b.y*c.x),dy<0||(dy==0&&dx>0)};
}
struct Tri{std::array<unsigned,3> i;std::array<Edge,3> e;Z d;unsigned mesh,id;};
struct Pixel{U tri=0xffffffffu,depth=0xffffffu;};
std::array<Z,3> weights(const Tri& t,unsigned x,unsigned y){return {t.e[0].eval(x,y),t.e[1].eval(x,y),t.e[2].eval(x,y)};}
bool inside(const Tri& t,const std::array<Z,3>& e){for(unsigned j=0;j<3;++j)if(e[j]<0||(e[j]==0&&!t.e[j].top))return false;return true;}
std::pair<unsigned,unsigned> interval(const std::array<const V*,3>& v,bool y){
 auto num=[&](const V* q)->const Z&{return y?q->y:q->x;};const V *lo=v[0],*hi=v[0];
 for(auto q:v){if(num(q)*lo->w<num(lo)*q->w)lo=q;if(num(q)*hi->w>num(hi)*q->w)hi=q;}
 Z a=ceil_div(2*num(lo)-lo->w,2*lo->w),b=floor_div(2*num(hi)-hi->w,2*hi->w);
 if(a<0)a=0;
 const unsigned lim=y?H:W;
 if(b>=lim)b=lim-1;
 if(a>b||b<0||a>=lim)return {1,0};
 return {unsigned(a.get_ui()),unsigned(b.get_ui())};
}
int main(int argc,char**argv){
 try{
 require(argc==5,"usage VP sphere-index donut-index output-prefix");
 auto vp=read(argv[1],2147*101);std::vector<V> vertices;vertices.reserve(2147);
 for(unsigned i=0;i<2147;++i){size_t at=i*101;require(vp[at]==1,"vertex valid");auto q=[&](unsigned j){return be(vp,at+1+j*4);};
 require(q(5)==15&&q(10)==15&&q(15)==7&&q(20)==3,"defined masks");Z x=scaled(q(6),CS),y=scaled(q(7),CS),z=scaled(q(8),CS),w=scaled(q(9),CS);
 require(w>0&&x>=-w&&x<=w&&y>=-w&&y<=w&&z>=-w&&z<=w,"clip excluded");V a{640*(w+x),360*(w-y),z,w,{}};
 unsigned k=0;for(unsigned r:{11u,12u,13u,14u,16u,17u,18u,21u,22u})a.a[k++]=scaled(q(r),AS);vertices.push_back(std::move(a));
 }
 std::vector<Tri> tris;tris.reserve(4096);
 for(unsigned mesh=0;mesh<2;++mesh){auto raw=read(argv[2+mesh],12288);const unsigned n=mesh?1089:1058,off=mesh?1058:0;
 for(unsigned i=0;i<2048;++i){Tri t{};for(unsigned j=0;j<3;++j){unsigned k=unsigned(raw[i*6+j*2])*256u+raw[i*6+j*2+1];require(k<n,"index");t.i[j]=off+k;}
 auto setup=[&](){auto& a=vertices[t.i[0]];auto& b=vertices[t.i[1]];auto& c=vertices[t.i[2]];t.e={edge(b,c),edge(c,a),edge(a,b)};
 // D = (E coefficients applied to homogeneous a), with E constant /2
 t.d=t.e[0].a*a.x+t.e[0].b*a.y+t.e[0].c/2*a.w;};
 setup();require(t.d!=0,"degenerate");if(t.d<0){std::swap(t.i[1],t.i[2]);setup();}require(t.d>0,"orientation");
 t.mesh=mesh;t.id=unsigned(tris.size());tris.push_back(std::move(t));
 }}
 std::vector<Pixel> fb(W*H);
 uint64_t bbox=0,covered=0,edges=0,pass=0,tie=0,behind=0;
 for(const auto& t:tris){std::array<const V*,3> v{&vertices[t.i[0]],&vertices[t.i[1]],&vertices[t.i[2]]};auto [xs,xe]=interval(v,false);auto [ys,ye]=interval(v,true);
 if(xs>xe||ys>ye)continue;
 for(unsigned y=ys;y<=ye;++y)for(unsigned x=xs;x<=xe;++x){
  require(++bbox<=1000000,"candidate bound");auto e=weights(t,x,y);if(!inside(t,e))continue;++covered;if(e[0]==0||e[1]==0||e[2]==0)++edges;
  Z sumw=0,zn=0;for(unsigned j=0;j<3;++j){sumw+=e[j]*v[j]->w;zn+=e[j]*(v[j]->z+v[j]->w);}require(sumw==2*t.d&&zn>=0&&zn<=4*t.d,"bary/depth domain");
  Z zd=rn(zn*0xffffffu,4*t.d);const U depth=U(zd.get_ui());auto& p=fb[y*W+x];
  if(depth<p.depth){p={t.id,depth};++pass;}else if(depth==p.depth)++tie;else ++behind;
 }}
 std::ofstream z(std::string(argv[4])+".depth.bin",std::ios::binary),own(std::string(argv[4])+".owner.bin",std::ios::binary),in(std::string(argv[4])+".inputs.bin",std::ios::binary);
 require(z&&own&&in,"open output");uint64_t winners=0,byMesh[2]{};
 for(unsigned id=0;id<fb.size();++id){auto p=fb[id];out(z,p.depth<<8);out(own,p.tri);if(p.tri==0xffffffffu)continue;
 ++winners;const auto& t=tris.at(p.tri);++byMesh[t.mesh];std::array<const V*,3> v{&vertices[t.i[0]],&vertices[t.i[1]],&vertices[t.i[2]]};auto e=weights(t,id%W,id/W);require(inside(t,e),"winner coverage");
 Z sum=e[0]+e[1]+e[2];require(sum>0,"perspective divisor");out(in,id);out(in,p.tri);out(in,p.depth);
 for(unsigned k=0;k<9;++k){Z n=0;for(unsigned j=0;j<3;++j)n+=e[j]*v[j]->a[k];
 U bits=(k>=4&&k<=6)?round32(n*Q,2*t.d*AQ):round32(n,sum*AQ);out(in,bits);}
 }
 require(z&&own&&in,"write failure");
 std::cout<<"ideal exact half-integer top-left raster; cull off EXPLICIT reference; Z24 RN-even LESS\n"
 <<"triangles "<<tris.size()<<" bbox "<<bbox<<" coverage "<<covered<<" shared_edge_inclusions "<<edges<<" depth_pass "<<pass<<" depth_tie "<<tie<<" depth_behind "<<behind<<" unique "<<winners<<" sphere "<<byMesh[0]<<" donut "<<byMesh[1]<<"\n";
 }catch(const std::exception& e){std::cerr<<"REFUSE "<<e.what()<<"\n";return 1;}
}
