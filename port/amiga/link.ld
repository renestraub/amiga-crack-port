/* vlink script of the new Amiga version (rawbin1): code and data at $12000 (they must end below the music player of
 * intro 2 at $20000), the BSS at $78000..$7C000 (above every screen's memory; packed loads use $78000 as their top).
 * start.s clears __bsslen bytes from __bss. */
SECTIONS {
  . = 0x12000;
  .text: { *(.text CODE text) *(seg*) *(.rodata*) }
  .data: { *(.data DATA data) PROVIDE(__edata=.); }
  .bss 0x78000 : { *(.bss BSS bss) *(COMMON) PROVIDE(__end=.); }
  .comment 0 : { *(.comment) }
  PROVIDE(__bss=ADDR(.bss));
  PROVIDE(__bsslen=SIZEOF(.bss));
}
