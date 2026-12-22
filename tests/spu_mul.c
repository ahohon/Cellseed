/* Freestanding project-owned kernels: compile with GCC SPU as shown in docs. */
#include <spu_intrinsics.h>
typedef unsigned int u32x4 __attribute__((vector_size(16)));
__attribute__((noinline)) u32x4 mul_words(u32x4 a, u32x4 b) { return a * b; }
__attribute__((noinline)) unsigned mul_u16(unsigned short a, unsigned short b) { return (unsigned)a * b; }
__attribute__((noinline)) int mul_i16(short a, short b) { return (int)a * b; }
__attribute__((noinline)) int mul_i16_m157(short a) { return (int)a * -157; }
__attribute__((noinline)) qword mul_u16_immediate(qword a) { return si_mpyui(a, -511); }
__attribute__((noinline)) qword mul_i16_acc(qword a,qword b,qword c) { return si_mpya(a,b,c); }
