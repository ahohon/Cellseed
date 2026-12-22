/* Cellseed's own pointer/length caller and nonzero source data, not library code. */
.text
.align 4
.globl _start
_start:
    lqa $3,args
    lqa $4,args+16
    lqa $5,args+32
    brsl $0,memmove
    stop 0x2123
.align 4
.data
.align 4
args:
    .long 0x3049,0xaabbccdd,0x81,0
    .long 0x3043,0x82135592,0xa4a4,0xba
    .long 173,92,17,80
    .space 16
table:
    .set i,0
    .rept 256
    .byte (0x39+37*i+(i>>2))&255
    .set i,i+1
    .endr
