MEMORY { FLASH (rx) : ORIGIN = 0x27000, LENGTH = 0x1000 }
SECTIONS {
  .text : { KEEP(*(.vectors)) *(.text*) *(.rodata*) } > FLASH
  /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment*) }
  .data : { *(.data*) *(.bss*) } > FLASH
  ASSERT(SIZEOF(.data)==0, "The loader must not use static RAM")
}
