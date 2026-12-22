/* Original standalone harness. Both library functions are separately assembled
   from the same unmodified newlib source; no external object is distributed. */
.text
.align 4
.globl _start
_start:
    lqa $1,initial_stack
    ila $3,0x2000
    brsl $0,setjmp
retpoint:
    brnz $3,resumed
    /* All 48 nonvolatile registers deliberately damaged before the longjmp. */
    .irp R,80,81,82,83,84,85,86,87,88,89,90,91,92,93,94,95,96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,112,113,114,115,116,117,118,119,120,121,122,123,124,125,126,127
    il $\R,-37
    .endr
    lqa $1,deeper_stack
    ila $3,0x2000
    lqa $4,requested
    brsl $0,longjmp
    stop 0x3bad
resumed:
    stop 0x2123
.align 4
.data
.align 4
requested:
    .long 37,0,-13,0x80000000
initial_stack:
    .long 0x3f000,0x21000,0x11223344,0xdedcba01
deeper_stack:
    .long 0x3ef80,0x20f80,0x87654321,0xeca99977
