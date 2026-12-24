struct Refusal {const char* reason;};
void require(bool v,const char* why){if(!v)throw Refusal{why};}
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
std::array<Z,3> weights(const Tri& t,unsigned x,unsigned y){return {t.e[0].eval(x,y),t.e[1].eval(x,y),t.e[2].eval(x,y)};}
bool inside(const Tri& t,const std::array<Z,3>& e){for(unsigned j=0;j<3;++j)if(e[j]<0||(e[j]==0&&!t.e[j].top))return false;return true;}
std::pair<unsigned,unsigned> interval(const std::array<const V*,3>& v,bool y,unsigned W,unsigned H){
 auto num=[&](const V* q)->const Z&{return y?q->y:q->x;};const V *lo=v[0],*hi=v[0];
 for(auto q:v){if(num(q)*lo->w<num(lo)*q->w)lo=q;if(num(q)*hi->w>num(hi)*q->w)hi=q;}
 Z a=ceil_div(2*num(lo)-lo->w,2*lo->w),b=floor_div(2*num(hi)-hi->w,2*hi->w);
 if(a<0)a=0;
 const unsigned lim=y?H:W;
 if(b>=lim)b=lim-1;
 if(a>b||b<0||a>=lim)return {1,0};
 return {unsigned(a.get_ui()),unsigned(b.get_ui())};
}
