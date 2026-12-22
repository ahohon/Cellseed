OUTPUT_FORMAT("elf64-powerpc")
ENTRY(_start)
PHDRS { code PT_LOAD FLAGS(5); data PT_LOAD FLAGS(6); }
SECTIONS {
 . = 0x10000;
 .text : { *(.text.start) *(.text .text.*) } :code
 .rodata : { *(.rodata .rodata.*) } :code
 . = 0x20000;
 .toc : ALIGN(8) { PROVIDE(.TOC. = . + 0x8000); *(.toc .toc.* .got .got.*) } :data
 .data : { *(.data .data.*) } :data
 .bss : ALIGN(16) { *(.bss .bss.*) *(COMMON) } :data
 /DISCARD/ : { *(.eh_frame*) *(.note*) *(.comment) }
}
