/* Own caller: four input words, result QW stored between two sentinels. */
.text
.align 4
.globl _start
_start:
    lqa $3,args
.ifdef CELLSEED_CAST
    brsl $0,widen
.else
    brsl $0,__float_unssidf
.endif
    stqa $3,result
    stop 0x2123
.data
.align 4
args:
    .long 0xffffffff,0x80000001,0x01234567,0xdeadbeef
    .long 0x12345678,0x87654321,0x1decaf01,0xfed14675
result:
    .long 0x53ad6718,0x74815f90,0xa7c3ff11,0x1d28fa9c
    .long 0x26499225,0xf1a5d322,0xdeadbeef,0x11111111
