.abiversion 2
.section .text.start,"ax",@progbits
.globl _start
_start:
    lis 1,stack_top@ha
    addi 1,1,stack_top@l
    addi 1,1,-64
    lis 2,.TOC.@ha
    addi 2,2,.TOC.@l
    bl main
    nop
    li 11,3
    sc
    b .

# Original generic guest puts. No Hello World text, address test or output shortcut.
# All bytes and the trailing newline pass through the real LV2 sc instructions.
.section .text,"ax",@progbits
.globl puts
.type puts,@function
puts:
    stdu 1,-64(1)
    mr 4,3
    li 5,0
    mr 8,3
1:  lbz 7,0(8)
    cmpwi 7,0
    beq 2f
    addi 8,8,1
    addi 5,5,1
    b 1b
2:  stw 5,20(1)
    li 3,1
    addi 6,1,16
    li 11,403
    sc
    cmpwi 3,0
    bne 4f
    lwz 8,16(1)
    lwz 9,20(1)
    xor. 8,8,9
    bne 4f
    li 7,10
    stb 7,24(1)
    addi 4,1,24
    li 3,1
    li 5,1
    addi 6,1,16
    li 11,403
    sc
    cmpwi 3,0
    bne 4f
    lwz 8,16(1)
    cmpwi 8,1
    bne 4f
    li 3,0
    b 5f
4:  li 3,-1
5:  addi 1,1,64
    blr
.size puts,.-puts
.section .bss,"aw",@nobits
.balign 16
.space 4096
stack_top:
.section .note.GNU-stack,"",@progbits
