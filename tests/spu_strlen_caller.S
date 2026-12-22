/* Cellseed: supply an unaligned 81-byte string; zeros before and after the valid interval. */
.text
.align 4
.globl _start
_start:
    lqa $3,args
    brsl $0,strlen
    stop 0x2123
.align 4
.data
.align 4
args:
    .long 0x3047,0xaabbccdd,0x81,0
    .space 48
    .byte 0,0x11,0,0x4a,0xff,0,0
    .set i,0
    .rept 81
    .byte 1+((0x94+57*i)%255)
    .set i,i+1
    .endr
    .byte 0,0,0x81,0xff
    .align 4
