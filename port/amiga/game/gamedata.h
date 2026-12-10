/* Data blocks of the new Amiga version (port/tools/amiga/make_gamedata.py): a table of (offset, length) pairs, then
 * the entries. One block per screen (game, menu, hall of fame), loaded when the screen starts. Keep the order in step
 * with GAME, MENU and HISC in make_gamedata.py. */
#ifndef GAMEDATA_H
#define GAMEDATA_H

enum {
    GD_FRAME,    /* LZ-packed 5 planes x 8000: the game screen without picture (320 x 200) */
    GD_PIC_PAL,  /* 8 x 32 colours */
    GD_INIT,     /* 32 colours: base palette of the game screen */
    GD_EVENTS,   /* count, then (line, register, kind, value) words: copper colour changes */
    GD_CYCLE,    /* len1, end1, len2, end2, list1+list2 (len1 words), list2 (len2 words) */
    GD_TILES,    /* 10 brick tiles x 5 planes x 8 words */
    GD_FLASH,    /* 7 + 7 brick flash frames, same layout */
    GD_PADDLE,   /* 6 sizes x (5 colour planes + mask + shadow) x 8 rows x 3 words */
    GD_FONT,     /* 8 x 10 font from ' ', 10 bytes per character */
    GD_SOUND,    /* the samples of SoundFX (game.s BallStein.. Harve), 8 bit signed, see SMP in game.c */
    GD_BAHN,
    GD_ENEMY,
    GD_HISCORE,  /* 100 scores (score / 10) */
    GD_BONUS,    /* 11 frames x 13 rows x 2 words (falling bonus sprite) */
    GD_ICON,     /* life icon: 5 planes x 8 words, mask 8 words */
    GD_STAGE_MAP,/* 15 bytes: stage A..O -> stage file on the disk (STAGE_DISK in disk.h, 6144 bytes, packed) */
    GD_EXPL,     /* 18 explosion frames x (5 colour planes + mask) x 16 rows x 3 words */
    GD_DROP,     /* drop masks right (15 words) and left (14), textures right and left (5 planes x 47 words) */
    GD_HOLE,     /* 11 enemy hole frames x 5 planes x 7 rows x 3 words */
    GD_COUNT
};

enum {           /* intro 1 block */
    I1_PAGE,     /* 5 planes x 64 x 230: the page with the L (512 x 230) */
    I1_HERBY,    /* 16 frames x (5 planes + mask) x 72 rows x 6 words */
    I1_LOGO,     /* (5 planes + mask) x 50 rows x 11 words */
    I1_TEXT,     /* 100 x 20 bytes: hires bitmap of the copyright line */
    I1_TABLES,   /* o1 (15 x 8 colours), c5 (10 x 3), stars (n, n x (frame, x, y)), stern (8 x 25 words) */
    I1_COUNT
};

enum {           /* intro 2 block */
    I2_BG,       /* 5 planes x 40 x 230: the background */
    I2_STONE,    /* 5 planes x 18 x 36: the CRACK stone writing */
    I2_BOBS,     /* 25 x (first word, words, first row, rows; offset), then per frame 5 planes + mask of its box */
    I2_TEXT,     /* 80 x 20 bytes: hires bitmap of the copyright line */
    I2_PAL,      /* 32 colours */
    I2_MASK,     /* 18 x 20 bytes: the oval scroller mask */
    I2_FONT,     /* 8 x 10 font */
    I2_SCROLL,   /* n, the scroller text (characters, -1 n = pause, 0 = end) */
    I2_ANIM,     /* n, AnimSeq of bobs 1..3; n, move list of bobs 1..4 */
    I2_COUNT
};

enum {           /* coconut game block (coconut.c) */
    CD_BG,       /* 5 planes x 10880 (320 x 256 + 16 empty rows): the background, layout of the pages */
    CD_HERBY,    /* 26 frames x (5 planes + mask) x 57 rows x 7 words */
    CD_WORM,     /* 7 frames x (5 planes + mask) x 28 rows x 5 words */
    CD_NUT,      /* (5 planes + mask) x 16 rows x 2 words */
    CD_DIGITS,   /* 256 lines x 1 word: the digit strip of the sprites (digit d = lines 16 + 16 d ..) */
    CD_PAL,      /* 32 colours (ColorMap2) */
    CD_HUPF,     /* HupfTab2: (dx, y) pairs, -1 */
    CD_ANIM,     /* AnimSeq22, -1 */
    CD_MOVE,     /* MovePrg22: (frames, direction bits) pairs, -1 */
    CD_COUNT
};

enum {           /* menu block */
    MD_PIC,      /* 5 planes x 10240: the menu picture (320 x 256), shown directly */
    MD_PAL,      /* 32 colours */
    MD_COPPER,   /* count, then (line, register, colour, label) words; line < 0: the initial block; label 255 = none
                  * (0..5 much..much5, 6 stagecol, 7 mouse, 8 Joystick, 9 CCNon, 10 CCNoff, 11 rightcol) */
    MD_STAGE,    /* v2: the stage letters A..O in the menu font (cg_menu.h CG_MENU_STAGE_*; was MD_FONT, the 8 x 10
                  * game font for the letter sprite) */
    MD_COUNT
};

enum {           /* hall of fame block */
    HD_PIC,      /* 5 planes x 8000: the picture (320 x 200) */
    HD_INIT,     /* 32 colours */
    HD_EVENTS,   /* count, then (line, register, value) words */
    HD_MASK,     /* 22 bytes x 160 rows: the list window */
    HD_FONT,
    HD_BOBS,     /* Herby: 23 frames x (5 planes + mask) x 72 rows x 4 words */
    HD_ANIM,     /* n, AnimSeq1 (n words); n, AnimSeq2; n, AnimSeq3; n, AnimCoord1 (n x 3 words); n, AnimCoord3 */
    HD_COUNT
};

#endif
