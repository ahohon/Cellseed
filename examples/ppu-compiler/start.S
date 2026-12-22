/* Self-checking original PPC64 ELFv2 fixture. The leaf compiled from slot.c
 * has no TOC or frame; preserve the loop state only in non-volatile registers. */
.abiversion 2
.text
.globl _start
.type _start,@function
_start:
        lis 14,vectors@ha
        addi 14,14,vectors@l
        li 15,0
next_case:
        ld 3,0(14)
        ld 4,8(14)
        ld 5,16(14)
        ld 6,24(14)
        ld 7,32(14)
        bl slot
        ld 8,40(14)
        xor. 9,3,8
        bne failed
        addi 14,14,48
        addi 15,15,1
        cmpdi 15,CASE_COUNT
        blt next_case
        li 3,0
        b done
failed:
        addi 3,15,1       /* one-based index, fits in a Linux exit status */
done:
        li 0,1            /* Linux exit for optional qemu-ppc64; raw Cellseed stops at sc */
        sc
.size _start,.-_start
.section .rodata,"a",@progbits
.p2align 3
vectors:
        .include "vectors.inc"
.section .note.GNU-stack,"",@progbits
