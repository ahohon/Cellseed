/* Original Cellseed caller. Link with the separately supplied, unmodified Newlib
   SPU setjmp object. Neither the upstream source nor linked test ELF is shipped. */
.text
.align 4
.globl _start
_start:
    ila $1,0x3f000
    ila $80,0x1abcd
    ila $3,0x2000
    ila $0,first_return
    br setjmp
first_return:
    brnz $3,failed
    ila $3,0x2400
    brsl $0,setjmp
second_return:
    brnz $3,failed
    ila $4,0x2400
    lqd $3,0($4)
    stop 0x2123
failed:
    stop 0x3bad
.align 4
