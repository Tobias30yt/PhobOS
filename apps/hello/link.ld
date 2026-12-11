ENTRY(ph_entry)
PHDRS { image PT_LOAD FLAGS(7); }
SECTIONS { . = 0; .text : { *(.text*) } :image .rodata : { *(.rodata*) } :image .data : { *(.data*) } :image .bss : { *(.bss*) *(COMMON) } :image /DISCARD/ : { *(.eh_frame*) *(.comment*) *(.note*) } }
