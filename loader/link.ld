ENTRY(_start)
SECTIONS {
  . = 0xC4508000;
  .text : { *(.head) *(.text*) }
  .rodata : { *(.rodata*) }
  .data : { *(.data*) }
  .bss : { *(.bss*) *(COMMON) }
  /DISCARD/ : { *(.ARM.*) *(.comment) *(.note*) }
}
