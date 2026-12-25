ENTRY(rta7_hook_entry)
SECTIONS {
    . = 0x1027D560;
    .text : {
        *(.text.entry)
        *(.text*)
        *(.rodata*)
    }
    /DISCARD/ : { *(.ARM.exidx*) *(.comment*) *(.note*) }
}
