/* Standalone project-owned SPU SIMD expressions. */
#include <spu_intrinsics.h>
typedef vector float v4f;
__attribute__((noinline)) v4f add_float(v4f a,v4f b) { return a+b; }
__attribute__((noinline)) v4f sub_float(v4f a,v4f b) { return a-b; }
__attribute__((noinline)) v4f fused_add(v4f a,v4f b,v4f c) { return spu_madd(a,b,c); }
__attribute__((noinline)) v4f fused_sub(v4f a,v4f b,v4f c) { return spu_msub(a,b,c); }
__attribute__((noinline)) qword reverse_fused(qword a,qword b,qword c) { return si_fnms(a,b,c); }
