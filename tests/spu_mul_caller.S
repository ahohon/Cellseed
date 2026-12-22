/* Standalone project-owned ELF caller. All six C results remain in local store. */
.text
.align 4
.globl _start
_start:
    lqa $3,args
    lqa $4,args+16
    brsl $0,mul_words
    stqa $3,results
    lqa $3,args
    lqa $4,args+16
    brsl $0,mul_u16
    stqa $3,results+16
    lqa $3,args
    lqa $4,args+16
    brsl $0,mul_i16
    stqa $3,results+32
    lqa $3,args
    brsl $0,mul_i16_m157
    stqa $3,results+48
    lqa $3,args
    brsl $0,mul_u16_immediate
    stqa $3,results+64
    lqa $3,args
    lqa $4,args+16
    lqa $5,args+32
    brsl $0,mul_i16_acc
    stqa $3,results+80
    lqa $3,results
    stop 0x2123
.data
.align 4
args:
    .long 0x1234ffff,0xdeadbeef,0x80000000,0x7fff8000
    .long 0xfffe0002,0xffff1234,0xffffffff,0x12348000
    .long 0xffffffff,0x7fffffff,0x80000000,0xbfffffff
results:
    .space 96,0x55
