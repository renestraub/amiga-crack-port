/* Memory map of the Amiga version: every region of the program in one place (included by hw.h).
 *
 * All of it is chip memory (A500, 512 KB: $0..$7FFFF is all a program can count on). The OS is gone since the bootblock
 * (boot/boot.s): everything above the exception vectors ($0..$3FF) is ours. Fixed by the hardware and the boot code: the
 * vectors, the loading screen, the stack, the program at $1000 and the counters at $7FF00. The rest is placed by the
 * build (v2, 2026-12-27; before, every region had a fixed address here):
 *   $1000       code, data, then the BSS (one link: port/amiga/link.ld; start.s clears the BSS)
 *   __end       the regions of phase `all` (the disk loader's track buffers)
 *   __arena     each screen (phase) from here on, its regions one after the other in the order of this file, up to
 *               LOAD_TOP: the screens overlay each other (a phase loads or draws everything it needs again); a region of
 *               several phases (the music) has the same address in each of them, so it stays from one to the next.
 * port/tools/amiga/make_memmap.py (port/scripts/amiga.sh, before the link) reads this file and the sizes of the built
 * blocks and writes the link script (the template port/amiga/link.ld with the regions: `_mem_m_cop = __arena + 0x...;`),
 * so the regions are constants of the link: the code addresses them as absolute addresses, as fixed ones.
 * v2: at the start all memory from the end of the BSS up is set to 0 (hw.c mem_clear, before the first load).
 * Packed files are read just below LOAD_TOP and unpacked in place downwards (hw.c read_packed), so a load overwrites
 * the memory below LOAD_TOP for the packed size; the regions that must survive a load are listed in its "load" line.
 *
 * port/tools/amiga/check_memmap.py (after the link) checks the result: no overlaps within a phase, the regions inside
 * __arena..LOAD_TOP, a shared region at one address, the kept regions clear of the read area of each load. It writes
 * the map to memmap.txt in the build's work folder. Format of the lines:
 *   #define NAME (...0x<address>...)   / * map <phases> <size>: text * /     a fixed region
 *   extern <type> sym[]; #define NAME sym   / * map <phases> <size>: text * /     a region the build places
 *     phases: comma-separated (all = every phase); size: a number, a product (5*8000), or a built file (game.bin)
 *   / * load <phase> <packed file> -> <region> keep <region> ... * /    (a * in the file name: every match)
 */
#ifndef MEMMAP_H
#define MEMMAP_H

/* ---------------------------------------------------------------- every phase */
#define MEM_LOW 0x400                   /* the first byte after the exception vectors */
#define MEM_BOOT_END 0x400              /* map all 12: the boot code's end loop, main's return address (boot.s STACKLO) */
#define MEM_BOOTSCR ((cg_u8 *)0x410)    /* map all 496: v2, the loading screen of the bootblock (boot.s scr: the bar's row of 20 bytes
                                           at the start, its copper list at BOOT_COP), on until intro 2 (hw.c boot_screen) */
#define BOOT_COP 180                    /* the offset of its copper list (boot.s checks it; 20 + 20 + 140 bytes before it) */
#define BOOT_BAR_PX 120                 /* the bar's end after the bootblock's reads (of 160 pixels; the program fills the rest) */
#define MEM_STACK 0x600                 /* map all 2560: the stack, down from $1000 (make_adf.py, boot.s; filled with $A5; at most
                                           1022 bytes used, the menu, 2026-12-28: docs/CODE_REVIEW_GUIDE.md A10) */
#define MEM_CODE 0x1000                 /* map all code: code + data (link.ld; the size from the link; until 2026-12-20 $11000) */
                                        /* map all bss: the BSS follows (link.ld; check_memmap.py takes it from the link) */
extern cg_u8 mem_tracks[];
#define MEM_TRACKS mem_tracks           /* map all 25600: the own disk loader's two track buffers (rawdisk.c, RD_BUFS_SIZE; v2 since 2026-12-22, before one buffer per screen) */
#define LOAD_TOP 0x7ff00                /* the screens' memory ends here; packed loads are read below it (until 2026-12-27 $78000, the BSS above) */
#define TIMING ((Timing *)0x7ff00)      /* map all 24: time measurement of the intros, [0] unused (was intro 1), [1] intro 2 */
#define LOADLOG ((LoadLog *)0x7ff18)    /* map all 132: time of the blocking disk loads (hw.h LoadLog) */
#define MEM_TOP 0x80000                 /* the end of the chip memory of a 512 KB machine */

/* ---------------------------------------------------------------- the music (intro 2, menu, hall of fame) */
/* the original file, unpacked; its pointers are for MUSIC_BASE = $20000 (disk.h): the C player reads them as offsets
 * (cg_music.c, value - base), so the file runs at any address unchanged. First in its phases: one address in all. */
extern cg_u8 mem_music[];
#define MUSIC mem_music                 /* map intro2,menu,hiscore music.bin: the music file */

/* v2: no intro 1 (René 2026-12-25): the bootblock's loading screen stays while the music and intro 2's block load */

/* ---------------------------------------------------------------- intro 2 */
extern cg_u16 mem_i2_cop[];
#define MEM_I2_COP mem_i2_cop           /* map intro2 2*300: copper list (COP2_N words), after the music */
extern cg_u16 mem_i2_vine[];
#define MEM_I2_VINE mem_i2_vine         /* map intro2 2*244: vine sprite (2 + 2 x 120 + 2 words) */
extern cg_u8 mem_i2_data[];
#define MEM_I2_DATA mem_i2_data         /* map intro2 intro2.bin: the intro 2 block */
extern cg_u8 mem_i2_scroll[];
#define MEM_I2_SCROLL mem_i2_scroll     /* map intro2 5*20*20: scroller (160 x 20, 5 planes of 20-byte rows) */
extern cg_u8 mem_i2_pages[];
#define MEM_I2_PAGES mem_i2_pages       /* map intro2 2*5*40*207: two pages (5 planes x 40 x 207, what is shown) */
extern cg_u16 mem_i2_chip[];
#define MEM_I2_CHIP mem_i2_chip         /* map intro2 2*200: v2: sprite 5 (colours 25-27 like the vine): the chips and sparks, CHIP_WORDS words */
/* load intro2 music.pk -> MUSIC keep */
/* load intro2 intro2.pk -> MEM_I2_DATA keep MUSIC */

/* ---------------------------------------------------------------- menu */
extern cg_u8 mem_m_data[];
#define MEM_M_DATA mem_m_data           /* map menu menu.bin: the menu block (its picture is the screen) */
extern cg_u16 mem_m_cop[];
#define MEM_M_COP mem_m_cop             /* map menu 2*520: copper list (MCOP_N words) */
extern cg_u16 mem_m_ptr[];
#define MEM_M_PTR mem_m_ptr             /* map menu 2*2*34: v2, sprites 6 + 7: the mouse pointer (menu.c PTR_WORDS each: control words, 15 rows, end) */
extern cg_u16 mem_m_copb[];
#define MEM_M_COPB mem_m_copb           /* map menu 2*520: v2, the copper list at full brightness (menu.c: the fade in / out scales its colours from it) */
extern cg_u8 mem_m_clean[];
#define MEM_M_CLEAN mem_m_clean         /* map menu 5*8000: the empty picture (menu.c: values drawn again from it) */
extern cg_u8 mem_m_page0[];
#define MEM_M_PAGE0 mem_m_page0         /* map menu 5*8000: v2 (2026-12-27), the pages' screens (ABOUT / HOW TO PLAY, info.c): a page */
extern cg_u8 mem_m_page1[];
#define MEM_M_PAGE1 mem_m_page1         /* map menu 5*8000: is drawn into the one not shown, then shown (the menu's picture stays) */
extern cg_u16 mem_m_pcop[];
#define MEM_M_PCOP mem_m_pcop           /* map menu 2*520: v2, the pages' copper list (info.c, rebuilt below the picture) */
/* load menu music.pk -> MUSIC keep */
/* load menu menu.pk -> MEM_M_DATA keep MUSIC */

/* ---------------------------------------------------------------- hall of fame */
extern cg_u8 mem_h_data[];
#define MEM_H_DATA mem_h_data           /* map hiscore hisc.bin: the hall of fame block */
extern cg_u8 mem_h_screen[];
#define MEM_H_SCREEN mem_h_screen       /* map hiscore 5*8000: screen (5 planes x 200 rows x 40 bytes) */
extern cg_u8 mem_h_text[];
#define MEM_H_TEXT mem_h_text           /* map hiscore 22*1700: text page (22 bytes x 1700 rows) */
extern cg_u16 mem_h_copb[];
#define MEM_H_COPB mem_h_copb           /* map hiscore 2*1300: v2, the copper list at full brightness (hiscore.c: the fade in / out scales its colours from it) */
extern cg_u16 mem_h_cop[];
#define MEM_H_COP mem_h_cop             /* map hiscore 2*1300: copper list (HCOP_N words) */
/* load hiscore music.pk -> MUSIC keep */
/* load hiscore hisc.pk -> MEM_H_DATA keep MUSIC */

/* ---------------------------------------------------------------- game */
extern cg_u8 mem_g_screen[];
#define SCREEN mem_g_screen             /* map game 6*8000: game screen (interleaved: 200 rows x 6 planes x 40 bytes; covers the music; rubble.s uses it too) */
extern cg_u8 mem_g_data[];
#define GDATA mem_g_data                /* map game game.bin: the game block (with the samples) */
extern cg_u8 mem_g_stage[];
#define MEM_G_STAGE mem_g_stage         /* map game 6144: the chosen stage file (STAGEBUF) */
extern cg_u8 mem_g_pic[];
#define MEM_G_PIC mem_g_pic             /* map game 6*26*194: the current background picture (PICBUF; interleaved as the screen, plane 6 empty; rubble.s uses it too) */
extern cg_u8 mem_g_tmp[];
#define MEM_G_TMP mem_g_tmp             /* map game 5*8000: a picture / the frame unpacked, planar as on disk (game.c interleave) */
extern cg_u8 mem_g_next[];
#define MEM_G_NEXT mem_g_next           /* map game 24576: the next level's packed picture, loaded in the background (bg_start; hw.c BG_MAX) */
extern cg_u8 mem_g_rub[];
#define MEM_G_RUB mem_g_rub             /* map game 1536: v2 item 39, the work arrays of the falling rubble (rubble.h RubWork) */
extern cg_u8 mem_g_bob[];
#define MEM_G_BOB mem_g_bob             /* map game 20480: paddles, explosion, tiles and masks with 6 plane rows per row (game.c BobData) */
/* load game game.pk -> GDATA keep */
/* load game stage*.pk -> MEM_G_STAGE keep GDATA */
/* load game pic*.pk -> MEM_G_TMP keep GDATA MEM_G_STAGE SCREEN MEM_G_RUB MEM_G_PIC */
/* (the picture's blocking load also runs during a game, when the background load failed: the screen stays) */
/* (v2: no coconut game; it overwrote the game's memory and had its bonus screen band at $76000) */

#endif
