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
    GD_TILES,    /* 50 brick tiles (10 + 3 cracks + 9 bonus symbols + 4 x 7 crack stages) x 5 planes x 8 words */
    GD_FLASH,    /* 7 + 7 brick flash frames, same layout */
    GD_PADDLE,   /* 6 sizes x (5 colour planes + mask + shadow) x 8 rows x 3 words */
    GD_FONT,     /* 8 x 10 font from ' ', 10 bytes per character */
    GD_SOUND,    /* the samples of SoundFX (game.s BallStein.. Harve, v2: + ClockTick), 8 bit signed, see SMP in game.c */
    GD_BAHN,
    GD_ENEMY,
    GD_HISCORE,  /* 100 scores (score / 10) */
    GD_BONUS,    /* v2: the falling bonus, 48 pictures (cg_fall_pic) x 2 attached sprites x 16 rows x 2 words */
    GD_ICON,     /* life icon (v2): 5 planes, mask, shadow, each 9 rows x 2 words (32x9) */
    GD_EXPL,     /* 18 explosion frames, each its used rows only (table of 18 x (first row, rows, data offset) words, then 5 colour planes + mask x rows x 3 words) */
    GD_HOLE,     /* 11 enemy hole frames x 5 planes x 7 rows x 3 words */
    GD_PADMAG,   /* v2: 6 magnet paddles (blue / red ends) x 5 colour planes x 8 rows x 3 words */
    GD_DEMO,     /* v2: the demo's level, 190 bytes as in a stage file (art/demo_level.json) */
    GD_COUNT
};

enum {           /* intro 1 block */
    I1_PAGE,     /* 5 planes x 44 x 207: the page as shown (bytes 20..63 of the 512 x 230 picture's rows, rows 0..206) */
    I1_HERBY,    /* 16 frames x (5 planes + mask) x 53 rows (9..61) x 5 words */
    I1_LOGO,     /* (5 planes + mask) x 42 rows (4..45) x 10 words */
    I1_TEXT,     /* 100 x 20 bytes: hires bitmap of the copyright line */
    I1_TABLES,   /* o1 (15 x 8 colours), c5 (10 x 3), stars (n, n x (frame, x, y)), stern (8 x 25 words) */
    I1_LOADING,  /* v2: 40 x 10 bytes: lores bitmap of LOADING. PLEASE WAIT in the game font, centred */
    I1_COUNT
};

enum {           /* intro 2 block */
    I2_BG,       /* 5 planes x 40 x 207: the background (the rows shown) */
    I2_STONE,    /* 5 planes x 18 x 36: the CRACK stone writing */
    I2_BOBS,     /* 25 x (first word, words, first row, rows; offset), then per frame 5 planes + mask of its box */
    I2_TEXT,     /* 80 x 20 bytes: hires bitmap of the copyright line */
    I2_PAL,      /* 32 colours */
    I2_MASK,     /* 18 x 20 bytes: the oval scroller mask */
    I2_FONT,     /* 8 x 10 font */
    I2_SCROLL,   /* n, the scroller text (characters, -1 n = pause, 0 = end) */
    I2_ANIM,     /* n, AnimSeq of bobs 1..3; n, move list of bobs 1..4 */
    I2_SKY,      /* v2: n, n x (raster line, colour 29, colour 30) */
    I2_HAMMER,   /* v2: the first 1600 bytes of BallStein (signed 8 bit): the Herbies' hammering (4 frames at most) */
    I2_COUNT
};

enum {           /* menu block */
    MD_PIC,      /* 5 planes x 8000: the menu picture (320 x 200; v2: the empty stone), shown directly */
    MD_PAL,      /* 32 colours */
    MD_COPPER,   /* count, then (line, register, colour) words, by line: the v2 gradient + colour 13 at the ground
                  * (make_menu.py) */
    MD_FONT,     /* v2: the menu font (art/menu_font.png, make_menu.py; port/core/cg_menu.c cg_menu_font_init) */
    MD_COUNT
};

enum {           /* hall of fame block */
    HD_PIC,      /* 5 planes x 8000: the picture (320 x 200) */
    HD_INIT,     /* 32 colours */
    HD_EVENTS,   /* count, then (line, register, value) words */
    HD_MASK,     /* 22 bytes x 160 rows: the list window */
    HD_FONT,
    HD_BOBS,     /* Herby: 23 frames as their used box (table of 23 x (first word, words, first row, rows, offset), then 5 planes + mask each) */
    HD_ANIM,     /* n, AnimSeq1 (n words); n, AnimSeq2; n, AnimSeq3; n, AnimCoord1 (n x 3 words); n, AnimCoord3 */
    HD_COUNT
};

#endif
