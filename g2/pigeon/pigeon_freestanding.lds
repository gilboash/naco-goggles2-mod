ENTRY(_start)
PHDRS { all PT_LOAD FILEHDR PHDRS FLAGS(7); }
SECTIONS {
  . = 0x10000 + SIZEOF_HEADERS;
  .text : { *(.text.entry) *(.text*) *(.rodata*) } :all
  .data : { *(.data*) } :all
  .bss  : { *(.bss*) *(COMMON) } :all
  /DISCARD/ : { *(.ARM.exidx*) *(.comment) *(.note*) }
}
