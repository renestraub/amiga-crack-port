/* Game data block of the new Amiga version (port/tools/amiga/make_gamedata.py): a table of (offset, length) pairs,
 * then the entries. Keep the order in step with NAMES in make_gamedata.py. */
#ifndef GAMEDATA_H
#define GAMEDATA_H

enum {
    GD_FRAME,    /* 5 planes x 8000: the game screen without picture (320 x 200) */
    GD_PICS,     /* 8 pictures x 5 planes x 26 x 194 (208 x 194) */
    GD_PIC_PAL,  /* 8 x 32 colours */
    GD_INIT,     /* 32 colours: base palette of the game screen */
    GD_EVENTS,   /* count, then (line, register, kind, value) words: copper colour changes */
    GD_CYCLE,    /* len1, end1, len2, end2, list1+list2 (len1 words), list2 (len2 words) */
    GD_TILES,    /* 10 brick tiles x 5 planes x 8 words */
    GD_FLASH,    /* 7 + 7 brick flash frames, same layout */
    GD_PADDLE,   /* 6 sizes x (5 colour planes + mask + shadow) x 8 rows x 3 words */
    GD_FONT,     /* 8 x 10 font from ' ', 10 bytes per character */
    GD_STAGES,   /* Stage_A..O, 6144 bytes each */
    GD_BAHN,
    GD_ENEMY,
    GD_HISCORE,  /* 100 scores (score / 10) */
    GD_BONUS,    /* 11 frames x 13 rows x 2 words (falling bonus sprite) */
    GD_ICON,     /* life icon: 5 planes x 8 words, mask 8 words */
    GD_COUNT
};

#endif
