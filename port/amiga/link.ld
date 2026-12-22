/* vlink script of the new Amiga version (rawbin1): code and data at $1000, above the vectors and the stack
 * (they must end below MEM_CODE_TOP, $1DC00: the disk loader's track buffers follow, then the screens' memory from $24000), the BSS at $78000..$7E000 (MEM_BSS_TOP; above every screen's
 * memory; packed loads use $78000 as their top). start.s clears __bsslen bytes from __bss. */
SECTIONS {
  . = 0x1000;
  .text: { *(.text CODE text) *(seg*) *(.rodata*) }
  .data: { *(.data DATA data) PROVIDE(__edata=.); }
  .bss 0x78000 : { *(.bss BSS bss) *(COMMON) PROVIDE(__end=.); }
  .comment 0 : { *(.comment) }
  PROVIDE(__bss=ADDR(.bss));
  PROVIDE(__bsslen=SIZEOF(.bss));
}
