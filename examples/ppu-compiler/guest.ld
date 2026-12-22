OUTPUT_FORMAT("elf64-powerpc")
ENTRY(_start)
PHDRS { code PT_LOAD FLAGS(5); data PT_LOAD FLAGS(4); }
SECTIONS {
    . = 0x10000;
    .text : { *(.text .text.*) } :code
    . = 0x20000;
    .rodata : { *(.rodata .rodata.*) } :data
    /DISCARD/ : { *(.comment) *(.note.GNU-stack) }
}
