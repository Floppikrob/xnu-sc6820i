SECTIONS {
  . = 0x1000;
  .text : { *(.text .text.*) }
  .plt : { *(.plt) *(.iplt) }
  .rodata : { *(.rodata .rodata.*) }
  .ARM.exidx : { *(.ARM.exidx*) }
  .dynsym : { *(.dynsym) } .dynstr : { *(.dynstr) } .hash : { *(.hash) } .gnu.hash : { *(.gnu.hash) }
  .rel.dyn : { *(.rel.dyn) } .rel.plt : { *(.rel.plt) }
  . = ALIGN(0x1000);
  .init_array : { KEEP(*(.init_array*)) }
  .data : { *(.data .data.*) }
  .dynamic : { *(.dynamic) } .got : { *(.got) } .got.plt : { *(.got.plt) }
  .bss : { *(.bss .bss.*) *(COMMON) }
}
