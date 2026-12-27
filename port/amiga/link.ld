/* vlink script of the new Amiga version (rawbin1): code, data and BSS in one piece at $1000, above the vectors and the
 * stack (v2, 2026-12-27; before, the BSS lay at $78000 and the code had a fixed limit). start.s clears __bsslen bytes
 * from __bss. This is the template: port/tools/amiga/make_memmap.py writes the build's link script from it, the line
 * "regions" replaced by the addresses of the regions of port/amiga/game/memmap.h (the track buffers from __end, then
 * every screen's regions from __arena). Without them (the boot test colours.adf) it links as it is. */
SECTIONS {
  . = 0x1000;
  .text: { *(.text CODE text) *(seg*) *(.rodata*) }
  .data: { *(.data DATA data) PROVIDE(__edata=.); }
  .bss ALIGN(8): { *(.bss BSS bss) *(COMMON) . = ALIGN(8); PROVIDE(__end=.); }
  .comment 0 : { *(.comment) }
  PROVIDE(__bss=ADDR(.bss));
  PROVIDE(__bsslen=SIZEOF(.bss));
  /* regions */
}
