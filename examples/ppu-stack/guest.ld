OUTPUT_FORMAT("elf64-powerpc")
ENTRY(_start)
PHDRS { code PT_LOAD FLAGS(5); ro PT_LOAD FLAGS(4); rw PT_LOAD FLAGS(6); }
SECTIONS {
    . = 0x10000;
    .text : { *(.text .text.*) } :code
    . = 0x20000;
    .rodata : { *(.rodata .rodata.*) } :ro
    . = 0x30000;
    .data : { *(.data .data.*) *(.toc .toc.*) *(.got .got.*) } :rw
    /DISCARD/ : { *(.comment) *(.note.GNU-stack) }
}
