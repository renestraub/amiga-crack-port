/* Memory map of the Amiga version: every fixed address of the program in one place (included by hw.h).
 *
 * All of it is chip memory (A500, 512 KB). The bootblock reserves $11000..$7C000 for us (AllocAbs, like the original);
 * the OS keeps the rest and gets the machine back for each disk transfer. Code + data are linked to $12000 (limit
 * MEM_CODE_TOP), the BSS to $78000 (port/amiga/link.ld). Each screen (phase) uses the memory between them as it likes:
 * the regions of one phase must not overlap, the regions of different phases may (a phase loads or draws everything
 * it needs again). Packed files are read just below MEM_LOAD_TOP and unpacked in place downwards (hw.c read_packed),
 * so a load overwrites the memory below MEM_LOAD_TOP for the packed size; the regions that must survive a load are
 * listed in its "load" line below.
 *
 * port/tools/amiga/check_memmap.py (called by port/scripts/amiga.sh) reads this file and checks it against the
 * built files: no overlaps within a phase, every region inside $11000..$7C000, the kept regions clear of the read
 * area of each load. It writes the map to memmap.txt in the build's work folder. Its format:
 *   #define NAME (...0x<address>...)   / * map <phases> <size>: text * /
 *     phases: comma-separated (all = every phase); size: a number, a product (5*8000), or a built file (game.bin)
 *   / * load <phase> <packed file> -> <region> keep <region> ... * /    (a * in the file name: every match)
 */
#ifndef MEMMAP_H
#define MEMMAP_H

/* ---------------------------------------------------------------- every phase */
#define MEM_LOW 0x11000                 /* map all 4096: unused (the original's intro 1 loaded here) */
#define MEM_CODE 0x12000                /* map all code: code + data (link.ld; the size from the link) */
#define MEM_CODE_TOP 0x24000            /* the screens' memory starts here: code + data must end below */
#define MEM_BSS 0x78000                 /* map all bss: the BSS (link.ld; the size from the link) */
#define LOAD_TOP 0x78000                /* packed loads are read below this (the BSS lies above) */
#define TIMING ((Timing *)0x7bf00)      /* map all 24: time measurement of the intros, [0] intro 1, [1] intro 2 */
#define MEM_TOP 0x7c000                 /* the end of the memory the bootblock reserved */

/* ---------------------------------------------------------------- the music (intro 2, menu, hall of fame) */
/* the original file, unpacked; its pointers are for MUSIC_BASE = $20000 (disk.h) */
#define MUSIC ((cg_u8 *)MUSIC_ADDR)     /* map intro2,menu,hiscore music.bin: the music file (MUSIC_ADDR = $24000) */

/* ---------------------------------------------------------------- intro 1 */
#define DATA ((cg_u8 *)0x2a000)         /* map intro1 intro1.bin: the intro 1 block */
#define MEM_I1_PAGES ((cg_u8 *)0x53000) /* map intro1 2*5*64*232: two pages (5 planes x 64 x 232) */
#define MEM_I1_COP ((cg_u16 *)0x77400)  /* map intro1 2*260: copper list (COP1_N words) */
#define MEM_I1_STAR ((cg_u16 *)0x77620) /* map intro1 2*54: star sprite (2 + 2 x 25 + 2 words) */
/* load intro1 intro1.pk -> DATA keep */

/* ---------------------------------------------------------------- intro 2 */
#define MEM_I2_COP ((cg_u16 *)0x3f800)  /* map intro2 2*300: copper list (COP2_N words), after the music */
#define MEM_I2_VINE ((cg_u16 *)0x3fa80) /* map intro2 2*244: vine sprite (2 + 2 x 120 + 2 words) */
#define MEM_I2_DATA ((cg_u8 *)0x3fc80)  /* map intro2 intro2.bin: the intro 2 block */
#define MEM_I2_SCROLL ((cg_u8 *)0x5e800)/* map intro2 5*20*20: scroller (160 x 20, 5 planes of 20-byte rows) */
#define MEM_I2_PAGES ((cg_u8 *)0x5f000) /* map intro2 2*5*48*210: two pages (5 planes x 48 x 210) */
/* load intro2 music.pk -> MUSIC keep */
/* load intro2 intro2.pk -> MEM_I2_DATA keep MUSIC */

/* ---------------------------------------------------------------- menu */
#define MEM_M_DATA ((cg_u8 *)0x40000)   /* map menu menu.bin: the menu block (its picture is the screen) */
#define MEM_M_COP ((cg_u16 *)0x4d800)   /* map menu 2*520: copper list (MCOP_N words; v2 after the larger block) */
#define MEM_M_LETTER ((cg_u16 *)0x4dc80)/* map menu 2*5*11*3: the picture under the stage letter (menu.c letter_bg) */
/* load menu music.pk -> MUSIC keep */
/* load menu menu.pk -> MEM_M_DATA keep MUSIC */

/* ---------------------------------------------------------------- hall of fame */
#define MEM_H_DATA ((cg_u8 *)0x3fc00)   /* map hiscore hisc.bin: the hall of fame block */
#define MEM_H_SCREEN ((cg_u8 *)0x5e400) /* map hiscore 5*12000: screen (5 planes x 200 rows x 60 bytes) */
#define MEM_H_TEXT ((cg_u8 *)0x6d000)   /* map hiscore 22*1700: text page (22 bytes x 1700 rows) */
#define MEM_H_COP ((cg_u16 *)0x76300)   /* map hiscore 2*400: copper list (HCOP_N words) */
/* load hiscore music.pk -> MUSIC keep */
/* load hiscore hisc.pk -> MEM_H_DATA keep MUSIC */

/* ---------------------------------------------------------------- game */
#define SCREEN ((cg_u8 *)0x24000)       /* map game 6*8000: game screen (6 planes x 8000 bytes; covers the music) */
#define GDATA ((cg_u8 *)0x30000)        /* map game game.bin: the game block (with the samples) */
#define MEM_G_STAGE ((cg_u8 *)0x6c400)  /* map game 6144: the chosen stage file (STAGEBUF) */
#define MEM_G_PIC ((cg_u8 *)0x6e000)    /* map game 5*26*194: the current background picture (PICBUF) */
#define MEM_G_BAND ((cg_u8 *)0x76000)   /* map game 35*40: coconut bonus screen band (built after the loads) */
/* load game game.pk -> GDATA keep */
/* load game stage*.pk -> MEM_G_STAGE keep GDATA */
/* load game pic*.pk -> MEM_G_PIC keep GDATA MEM_G_STAGE */

/* ---------------------------------------------------------------- coconut game (inside the game: it overwrites the
 * game's memory; the game loads its block, the stage and the picture again and redraws the screen afterwards) */
#define MEM_C_PAGE0 ((cg_u8 *)0x24000)  /* map coconut 5*10880: page 0 (5 planes x 10880 bytes) */
#define MEM_C_PAGE1 ((cg_u8 *)0x31500)  /* map coconut 5*10880: page 1 */
#define MEM_C_DATA ((cg_u8 *)0x3ea00)   /* map coconut ccn.bin: the coconut block */
/* load coconut ccn.pk -> MEM_C_DATA keep */

#endif
