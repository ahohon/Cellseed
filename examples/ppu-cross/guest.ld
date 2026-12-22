OUTPUT_FORMAT("elf64-powerpc")
ENTRY(_start)
PHDRS
{
    code PT_LOAD FLAGS(5);
    data PT_LOAD FLAGS(6);
}
SECTIONS
{
    . = 0x1000;
    .text : { *(.text .text.*) } :code

    /* Force a nonzero @ha and a negative signed @l in the address loads. */
    . = 0x1f000;
    .rodata : { *(.rodata .rodata.*) } :data
    .opd ALIGN(8) : { *(.opd) } :data
    .data ALIGN(8) : { *(.data .data.*) *(.toc .toc.*) *(.got .got.*) } :data
    .bss ALIGN(8) (NOLOAD) : { *(.bss .bss.*) *(COMMON) } :data
    /DISCARD/ : { *(.note.GNU-stack) *(.comment) }
}

