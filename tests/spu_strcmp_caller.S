/* Own caller. Common 51 nonzero bytes, a high-bit first difference, then an opposite later difference. */
.text
.align 4
.globl _start
_start:
    lqa $3,args
    lqa $4,args+16
    brsl $0,strcmp
    stop 0x2123
.align 4
.data
.align 4
args:
    .long 0x3043,0xaabbccdd,0x81,0
    .long 0x30a9,0x5577aacc,0x10,0x172
    .space 32
    .byte 0,0x80,0
    .set i,0
    .rept 51
    .byte 1+((0x94+57*i)%255)
    .set i,i+1
    .endr
    .byte 0x80,1,0,0x97
    .org 0xa9
    .set i,0
    .rept 51
    .byte 1+((0x94+57*i)%255)
    .set i,i+1
    .endr
    .byte 0x7f,0xff,0,0xfb
    .align 4
