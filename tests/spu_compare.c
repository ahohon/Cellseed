/* Project-owned SIMD masks and selection kernels. */
#include <spu_intrinsics.h>
typedef vector unsigned int v4u;
typedef vector float v4f;
__attribute__((noinline)) v4f select_greater(v4f a, v4f b) { return spu_sel(b, a, spu_cmpgt(a,b)); }
__attribute__((noinline)) qword equal_mask(qword a,qword b) { return si_fceq(a,b); }
__attribute__((noinline)) qword mag_equal_mask(qword a,qword b) { return si_fcmeq(a,b); }
__attribute__((noinline)) qword greater_mask(qword a,qword b) { return si_fcgt(a,b); }
__attribute__((noinline)) qword mag_greater_mask(qword a,qword b) { return si_fcmgt(a,b); }
/* The vector extension lowers ordinary C multiplication to FM. */
__attribute__((noinline)) v4f multiply_float(v4f a,v4f b) { return a*b; }
