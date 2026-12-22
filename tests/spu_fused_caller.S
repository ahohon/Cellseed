/* Standalone original caller; save all five SIMD kernel results. */
.text
.align 4
.globl _start
_start:
    lqa $3,args
    lqa $4,args+16
    brsl $0,add_float
    stqa $3,results
    lqa $3,args
    lqa $4,args+16
    brsl $0,sub_float
    stqa $3,results+16
    lqa $3,args
    lqa $4,args+16
    lqa $5,args+32
    brsl $0,fused_add
    stqa $3,results+32
    lqa $3,args
    lqa $4,args+16
    lqa $5,args+32
    brsl $0,fused_sub
    stqa $3,results+48
    lqa $3,args
    lqa $4,args+16
    lqa $5,args+32
    brsl $0,reverse_fused
    stqa $3,results+64
    lqa $3,results+32
    stop 0x2123
.data
.align 4
args:
    .long 0x3f800000,0x7fffffff,0x3f800001,0x00800000
    .long 0x00800000,0x40000000,0x3f800001,0x3f000000
    .long 0xbf800000,0xffffffff,0xbf800002,0x00800000
results:
    .space 80,0x55
