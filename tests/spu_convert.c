/* Standalone original fixed-point/vector conversion kernels. */
#include <spu_intrinsics.h>
typedef vector signed int v4i;
typedef vector unsigned int v4u;
typedef vector float v4f;
__attribute__((noinline)) v4f signed_to_float(v4i a) { return __builtin_convertvector(a,v4f); }
__attribute__((noinline)) v4f signed_scaled(v4i a) { return spu_convtf(a,127); }
__attribute__((noinline)) v4f unsigned_to_float(v4u a) { return __builtin_convertvector(a,v4f); }
__attribute__((noinline)) v4f unsigned_scaled(v4u a) { return spu_convtf(a,127); }
__attribute__((noinline)) v4i float_to_signed(v4f a) { return spu_convts(a,0); }
__attribute__((noinline)) v4i float_signed_scaled(v4f a) { return spu_convts(a,16); }
__attribute__((noinline)) v4u float_to_unsigned(v4f a) { return spu_convtu(a,0); }
__attribute__((noinline)) v4u float_unsigned_scaled(v4f a) { return spu_convtu(a,127); }
