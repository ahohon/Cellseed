/* Original Cellseed fixture. No runtime, SDK, library, or Linux/PS3 syscalls. */
        .ifdef CELLSEED_ELF_V1
        .abiversion 1
        .section ".opd","aw",@progbits
        .p2align 3
        .globl _start
        .type _start,@function
_start:
        .quad .Lcode, .TOC.@tocbase, 0
        .size _start,.-_start
        .else
        .abiversion 2
        .endif

        .text
        .p2align 2
        .ifndef CELLSEED_ELF_V1
        .globl _start
        .type _start,@function
_start:
        .endif
.Lcode:
        .ifdef CELLSEED_UNSUPPORTED
        lwsync                  /* intentionally unsupported lightweight ordering */
        .endif
        .ifdef CELLSEED_SYNC
        sync                    /* canonical heavyweight barrier, in-order CPU */
        .endif
        lis     6, input@ha
        addi    6, 6, input@l
        lis     7, output@ha
        addi    7, 7, output@l
        ld      8, 0(7)
        cmpdi   8, 0
        bne     .Lfail          /* BSS must read as zero at entry */

        li      3, 0
        li      5, 4
        mtctr   5
.Lsum:
        lwz     4, 0(6)
        add     3, 3, 4
        addi    6, 6, 4
        bdnz    .Lsum

        std     3, 0(7)
        ld      3, 0(7)
        bl      .Ldouble
        cmpdi   3, 42
        bne     .Lfail
        sc                      /* in --elf / --elf-v1, only stops the raw test harness */
.Lfail:
        li      3, -1
        sc
.Ldouble:
        add     3, 3, 3
        blr
        .ifndef CELLSEED_ELF_V1
        .size _start,.-_start
        .endif

        .section .rodata,"a",@progbits
        .p2align 2
input:
        .long 1, 4, 7, 9

        .bss
        .p2align 3
output:
        .zero 8

        .section .note.GNU-stack,"",@progbits

