/* Standalone original caller; save all eight SIMD conversion results. */
.text
.align 4
.globl _start
_start:
    lqa $3,args
    brsl $0,signed_to_float
    stqa $3,results
    lqa $3,args
    brsl $0,signed_scaled
    stqa $3,results+16
    lqa $3,args
    brsl $0,unsigned_to_float
    stqa $3,results+32
    lqa $3,args
    brsl $0,unsigned_scaled
    stqa $3,results+48
    lqa $3,args+16
    brsl $0,float_to_signed
    stqa $3,results+64
    lqa $3,args+16
    brsl $0,float_signed_scaled
    stqa $3,results+80
    lqa $3,args+16
    brsl $0,float_to_unsigned
    stqa $3,results+96
    lqa $3,args+16
    brsl $0,float_unsigned_scaled
    stqa $3,results+112
    lqa $3,results+16
    stop 0x2123
.data
.align 4
args:
    .long 1,0xffffffff,0x80000000,0x01000001
    .long 0x4f000000,0xcf000001,0x7f800001,0x3fc00000
results:
    .space 128,0x55
