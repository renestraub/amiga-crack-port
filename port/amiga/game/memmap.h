/* Memory map of the Amiga version: every fixed address of the program in one place (included by hw.h).
 *
 * All of it is chip memory (A500, 512 KB: $0..$7FFFF is all a program can count on). The OS is gone since the bootblock
 * (boot/boot.s): everything above the exception vectors ($0..$3FF) is ours. Code + data are linked to $1000 (limit
 * MEM_CODE_TOP, then the loader's track buffers up to $24000), the BSS to $78000 (port/amiga/link.ld). Each screen
 * (phase) uses the memory between $24000 and the BSS as it likes:
 * the regions of one phase must not overlap, the regions of different phases may (a phase loads or draws everything
 * it needs again). Packed files are read just below MEM_LOAD_TOP and unpacked in place downwards (hw.c read_packed),
 * so a load overwrites the memory below MEM_LOAD_TOP for the packed size; the regions that must survive a load are
 * listed in its "load" line below.
 *
 * port/tools/amiga/check_memmap.py (called by port/scripts/amiga.sh) reads this file and checks it against the
 * built files: no overlaps within a phase, every region inside MEM_LOW..MEM_TOP, the kept regions clear of the read
 * area of each load. It writes the map to memmap.txt in the build's work folder. Its format:
 *   #define NAME (...0x<address>...)   / * map <phases> <size>: text * /
 *     phases: comma-separated (all = every phase); size: a number, a product (5*8000), or a built file (game.bin)
 *   / * load <phase> <packed file> -> <region> keep <region> ... * /    (a * in the file name: every match)
 */
#ifndef MEMMAP_H
#define MEMMAP_H

/* ---------------------------------------------------------------- every phase */
#define MEM_LOW 0x400                   /* the first byte after the exception vectors */
#define MEM_BOOT_END 0x400              /* map all 12: the boot code's end loop, main's return address (boot.s STACKLO) */
#define MEM_BOOTSCR ((cg_u8 *)0x410)    /* map all 496: v2, the loading screen of the bootblock (boot.s scr: the bar's row of 20 bytes
                                           at the start, its copper list at BOOT_COP), on until intro 1 (hw.c boot_screen) */
#define BOOT_COP 240                    /* the offset of its copper list (boot.s checks it) */
#define BOOT_BAR_PX 120                 /* the bar's end after the bootblock's reads (of 160 pixels; the program fills the rest) */
#define MEM_STACK 0x600                 /* map all 2560: the stack, down from $1000 (make_adf.py, boot.s; filled with $A5; at most
                                           752 bytes used, 2026-12-20) */
#define MEM_CODE 0x1000                 /* map all code: code + data (link.ld; the size from the link; until 2026-12-20 $11000) */
#define MEM_CODE_TOP 0x1dc00            /* code + data must end below (until 2026-12-22 $24000) */
#define MEM_TRACKS ((cg_u8 *)0x1dc00)   /* map all 25600: the own disk loader's two track buffers (rawdisk.c, RD_BUFS_SIZE; v2 since 2026-12-22, before one buffer per screen) */
#define MEM_BSS 0x78000                 /* map all bss: the BSS (link.ld; the size from the link) */
#define MEM_BSS_TOP 0x7e000             /* the BSS must end below (link.ld; until 2026-12-21 $7BF00) */
#define LOAD_TOP 0x78000                /* packed loads are read below this (the BSS lies above) */
#define TIMING ((Timing *)0x7ff00)      /* map all 24: time measurement of the intros, [0] intro 1, [1] intro 2 */
#define LOADLOG ((LoadLog *)0x7ff18)    /* map all 132: time of the blocking disk loads (hw.h LoadLog) */
#define MEM_TOP 0x80000                 /* the end of the chip memory of a 512 KB machine */

/* ---------------------------------------------------------------- the music (intro 2, menu, hall of fame) */
/* the original file, unpacked; its pointers are for MUSIC_BASE = $20000 (disk.h) */
#define MUSIC ((cg_u8 *)MUSIC_ADDR)     /* map intro2,menu,hiscore music.bin: the music file (MUSIC_ADDR = $24000) */

/* ---------------------------------------------------------------- intro 1 */
#define DATA ((cg_u8 *)0x24000)         /* map intro1 intro1.bin: the intro 1 block */
#define MEM_I1_PAGES ((cg_u8 *)0x3e000) /* map intro1 2*5*44*207: two pages (5 planes x 44 x 207, what is shown) */
#define MEM_I1_COP ((cg_u16 *)0x77400)  /* map intro1 2*260: copper list (COP1_N words) */
#define MEM_I1_STAR ((cg_u16 *)0x77620) /* map intro1 2*54: star sprite (2 + 2 x 25 + 2 words) */
#define MEM_PRE_BUF ((cg_u8 *)0x57600)  /* map intro1 94208: the packed music file (music.pk) read while intro 1 plays */
#define MEM_PRE_SIZE 94208L             /* 184 blocks: music.pk is 92,914 bytes */
#define MEM_I1_LOAD ((cg_u8 *)0x6e600)  /* map intro1 1024: v2, after intro 1 while the music is still read: the text (400 bytes) and its copper list (from +512), outside the music's memory */
/* load intro1 intro1.pk -> DATA keep */

/* ---------------------------------------------------------------- intro 2 */
#define MEM_I2_COP ((cg_u16 *)0x3f800)  /* map intro2 2*300: copper list (COP2_N words), after the music */
#define MEM_I2_VINE ((cg_u16 *)0x3fa80) /* map intro2 2*244: vine sprite (2 + 2 x 120 + 2 words) */
#define MEM_I2_DATA ((cg_u8 *)0x3fc80)  /* map intro2 intro2.bin: the intro 2 block */
#define MEM_I2_SCROLL ((cg_u8 *)0x58e00)/* map intro2 5*20*20: scroller (160 x 20, 5 planes of 20-byte rows) */
#define MEM_I2_PAGES ((cg_u8 *)0x59600) /* map intro2 2*5*40*207: two pages (5 planes x 40 x 207, what is shown) */
#define MEM_I2_CHIP ((cg_u16 *)0x6e000) /* map intro2 2*200: v2: sprite 5 (colours 25-27 like the vine): the chips and sparks, CHIP_WORDS words */
/* load intro2 music.pk -> MUSIC keep */
/* load intro2 intro2.pk -> MEM_I2_DATA keep MUSIC */

/* ---------------------------------------------------------------- menu */
#define MEM_M_DATA ((cg_u8 *)0x40000)   /* map menu menu.bin: the menu block (its picture is the screen) */
#define MEM_M_COP ((cg_u16 *)0x4e000)   /* map menu 2*520: copper list (MCOP_N words; v2 after the larger block) */
#define MEM_M_PTR ((cg_u16 *)0x4e410)   /* map menu 2*2*34: v2, sprites 6 + 7: the mouse pointer (menu.c PTR_WORDS each: control words, 15 rows, end) */
#define MEM_M_COPB ((cg_u16 *)0x4e800)  /* map menu 2*520: v2, the copper list at full brightness (menu.c: the fade in / out scales its colours from it) */
#define MEM_M_CLEAN ((cg_u8 *)0x4f000)  /* map menu 5*8000: the empty picture (menu.c: values drawn again from it) */
/* load menu music.pk -> MUSIC keep */
/* load menu menu.pk -> MEM_M_DATA keep MUSIC */

/* ---------------------------------------------------------------- hall of fame */
#define MEM_H_DATA ((cg_u8 *)0x3fc00)   /* map hiscore hisc.bin: the hall of fame block */
#define MEM_H_SCREEN ((cg_u8 *)0x56800) /* map hiscore 5*8000: screen (5 planes x 200 rows x 40 bytes; v2 after the sky and water) */
#define MEM_H_TEXT ((cg_u8 *)0x60800)   /* map hiscore 22*1700: text page (22 bytes x 1700 rows) */
#define MEM_H_COPB ((cg_u16 *)0x6a000)  /* map hiscore 2*1300: v2, the copper list at full brightness (hiscore.c: the fade in / out scales its colours from it) */
#define MEM_H_COP ((cg_u16 *)0x76b00)   /* map hiscore 2*1300: copper list (HCOP_N words) */
/* load hiscore music.pk -> MUSIC keep */
/* load hiscore hisc.pk -> MEM_H_DATA keep MUSIC */

/* ---------------------------------------------------------------- game */
#define SCREEN ((cg_u8 *)0x24000)       /* map game 6*8000: game screen (6 planes x 8000 bytes; covers the music) */
#define GDATA ((cg_u8 *)0x30000)        /* map game game.bin: the game block (with the samples) */
#define MEM_G_STAGE ((cg_u8 *)0x6c400)  /* map game 6144: the chosen stage file (STAGEBUF) */
#define MEM_G_PIC ((cg_u8 *)0x6e000)    /* map game 5*26*194: the current background picture (PICBUF) */
#define MEM_G_NEXT ((cg_u8 *)0x58000)   /* map game 21504: the next level's packed picture, loaded in the background (bg_start) */
#define MEM_G_RUB 0x7e000               /* map game 1536: v2 item 39, the work arrays of the falling rubble (rubble.h RubWork) */
/* load game game.pk -> GDATA keep */
/* load game stage*.pk -> MEM_G_STAGE keep GDATA */
/* load game pic*.pk -> MEM_G_PIC keep GDATA MEM_G_STAGE */
/* (v2: no coconut game; it overwrote the game's memory and had its bonus screen band at $76000) */

#endif
