/* SPDX-License-Identifier: MIT
   Independent C compiler ABI witness, not a PS3 system call. */
typedef unsigned long long u64;
volatile struct __attribute__((aligned(16))) slot {u64 value; u64 guard;} captured[4];
void capture(u64 a,u64 b,u64 c,u64 d){
    captured[0].value=a; captured[1].value=b; captured[2].value=c; captured[3].value=d;
}
