/* Cellseed's own caller. Only the external memset routine is compiler-generated. */
.text
.align 4
.globl _start
_start:
    lqa $3,arguments
    lqa $4,arguments+16
    lqa $5,arguments+32
    brsl $0,memset
    stop 0x2123
.align 4
.data
.align 4
arguments:
    .long 0x5005,0xaabbccdd,0x81,0
    .long 0x1af,0x1234,0x8080,0xbad
    .long 173,92,17,80
