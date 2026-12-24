SECTIONS { . = 0x80000000; .text : { *(.text*) } /DISCARD/ : { *(.ARM.*) *(.comment) *(.note*) } }
