ENTRY(apploader_entry)
SECTIONS {
    . = 0x81200000;
    .text : { *(.entry) *(.text*) *(.rodata*) }
    .data : { *(.data*) *(.sdata*) }
    .bss (NOLOAD) : { *(.bss*) *(.sbss*) *(COMMON) }
}
