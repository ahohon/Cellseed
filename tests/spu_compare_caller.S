/* Standalone project-owned SPU caller; all six full-vector outputs are saved. */
.text
.align 4
.globl _start
_start:
    lqa $3,args
    lqa $4,args+16
    brsl $0,select_greater
    stqa $3,results
    lqa $3,args
    lqa $4,args+16
    brsl $0,equal_mask
    stqa $3,results+16
    lqa $3,args
    lqa $4,args+16
    brsl $0,mag_equal_mask
    stqa $3,results+32
    lqa $3,args
    lqa $4,args+16
    brsl $0,greater_mask
    stqa $3,results+48
    lqa $3,args
    lqa $4,args+16
    brsl $0,mag_greater_mask
    stqa $3,results+64
    lqa $3,args
    lqa $4,args+16
    brsl $0,multiply_float
    stqa $3,results+80
    lqa $3,results
    stop 0x2123
.data
.align 4
args:
    .long 0x7f800001,0x80000001,0xff800000,0x3f800000
    .long 0x7f7fffff,0x007fffff,0xff800001,0xbf800000
results:
    .space 96,0x55
