#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <stdexcept>
namespace texture_reference {
using U=std::uint32_t;using U64=std::uint64_t;
struct Error:std::runtime_error{using std::runtime_error::runtime_error;};
constexpr U64 scale=U64(1)<<24;
struct Axis {unsigned a,b;U64 frac;};
Axis axis(U bits){
 const U mag=bits&0x7fffffffu;
 if(mag>=0x7f800000u)throw Error("nonfinite coordinate");
 // Exact normalized clamp-to-edge for N=128: [1/256,255/256].
 // Positive subnormals clamp as a mathematical representative; negatives too.
 if((bits>>31)||mag<=0x3b800000u)return {0,0,0};
 if(mag>=0x3f7f0000u)return {127,127,0};
 const int shift=int((mag>>23)&255)-150+7+24;
 if(shift<0||shift>7)throw Error("coordinate scale");
 U64 scaled=(U64(0x800000u|(mag&0x7fffffu))<<unsigned(shift))-(scale/2);
 const auto i=unsigned(scaled/scale);if(i>=127)throw Error("coordinate extent");
 return {i,i+1,scaled%scale};
}
U unit_rne(U64 n,U64 d){
 if(!n)return 0;
 if(n>d||d>UINT64_MAX/2)throw Error("normalization range");
 int e=0;
 while(n<d){n<<=1;--e;if(e<-126)throw Error("normalization subnormal");}
 U q=1;U64 rem=n-d;
 for(unsigned i=0;i<23;++i){q<<=1;rem<<=1;if(rem>=d){rem-=d;q|=1;}}
 const U64 twice=rem*2;
 if(twice>d||(twice==d&&(q&1)))++q;
 if(q==0x1000000u){q>>=1;++e;}
 return (U(e+127)<<23)|(q&0x7fffffu);
}
struct Sample {std::array<U,4> rgba;const bool uncalibrated;};
// Narrow ideal 128x128 ARGB8 linear, one level, identity remap, normalized
// clamp-to-edge UV. Mathematical single-round normalized bilinear weights;
// not the unknown physical RSX interpolation/color coefficient implementation.
Sample sample(std::span<const std::uint8_t> tex,U s,U t){
 if(tex.size()!=65536)throw Error("owned texture footprint");
 const auto x=axis(s),y=axis(t);
 const std::array<U64,4> w{{(scale-x.frac)*(scale-y.frac),x.frac*(scale-y.frac),(scale-x.frac)*y.frac,x.frac*y.frac}};
 const std::array<unsigned,4> at{{(y.a*128+x.a)*4,(y.a*128+x.b)*4,(y.b*128+x.a)*4,(y.b*128+x.b)*4}};
 std::array<U,4> out{};
 for(unsigned k=0;k<4;++k){const auto chan=(k+1)%4;U64 n=0;
  for(unsigned j=0;j<4;++j)n+=w[j]*tex[at[j]+chan];
  out[k]=unit_rne(n,255u*scale*scale);
 }
 return {out,true};
}
}
