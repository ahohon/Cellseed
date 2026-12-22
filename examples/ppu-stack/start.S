/* Closed ELFv2 test: two C functions in independent translation units.
 * Supply an aligned caller frame inside a normal writable ELF PT_LOAD. */
.abiversion 2
.text
.globl _start
.type _start,@function
_start:
        lis 1,caller@ha
        addi 1,1,caller@l
        mr 16,1
        lis 14,vectors@ha
        addi 14,14,vectors@l
        li 15,0
        lis 20,0x1122
        ori 20,20,0x3344
again:
        ld 3,0(14)
        ld 4,8(14)
        ld 5,16(14)
        bl frame
        nop
        xor. 9,1,16
        bne bad_stack
        ld 8,-272(16)
        xor. 9,8,20
        bne bad_stack
        ld 8,32(16)
        xor. 9,8,20
        bne bad_stack
        ld 8,24(14)
        xor. 9,3,8
        bne bad_result
        addi 14,14,32
        addi 15,15,1
        cmpdi 15,CASE_COUNT
        blt again
        li 3,0
        b done
bad_stack:
        li 3,250
        b done
bad_result:
        addi 3,15,1
done:
        li 0,1
        sc
.size _start,.-_start
.section .rodata,"a",@progbits
.p2align 3
vectors: .include "vectors.inc"
.section .data,"aw",@progbits
.p2align 4
        .quad 0x11223344,0x11223344
        .space 256              /* scratch room below caller's SP */
caller: .space 32               /* ABI linkage area for the called function */
        .ifdef BAD_GUARD
        .quad 0x11223345         /* negative control: first call must detect this */
        .else
        .quad 0x11223344
        .endif
.section .note.GNU-stack,"",@progbits
