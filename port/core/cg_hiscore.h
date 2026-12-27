/* The hall of fame (ListScore, DoHiScore, GetName of game.s): state and rules, port of the former
 * port/rust/crack-core/src/hiscore.rs (from port/web/hiscore/index.html), shared by all platforms; drawn by
 * cg_hiscore_render.c (desktop, iOS, web) or the custom chips (port/amiga/game/hiscore.c).
 * Modes: browse (Esc or v2 the left button closes, up / down scroll; v2: closes after CG_HI_IDLE without input), attract (idle menu: any key or button ends it; v2 item 13: the list
 * waits at the top, scrolls down to the last entry by itself, waits there, then closes), new score (the original:
 * Herby walks in, the name is typed into the sign while he chisels, he jumps away; v2, René 2026-12-25: the name is
 * typed into the sign first (no Herby; iOS shows its own keyboard), Enter, then Herby walks in, hammers the name into
 * the new list row, one letter per stroke (`row_n`), and jumps away; the list stays at the new row; v2: CG_HI_IDLE
 * without input while the name is typed drops the entry and goes back to the menu, the list after it closes the same way).
 * v2: closing fades the screen to black (CG_HI_FADE_OUT frames, `wipe`; the original / the menu's DelScrLine wipe
 * until 2026-12-18), the rest stands still meanwhile; opening fades it in from black (CG_HI_FADE_IN frames, `appear`),
 * the logic runs from the start. cg_fade_comp (cg_game.h) gives the colour components every platform shows (+1 / -1 per frame).
 * The list is a text page of 22 x 1700 bytes (font bytes); the platform builds it (cg_hiscore_build_text) whenever
 * `text_gen` changes and shows the 176 x 160 window at (144, 13) scrolled by cg_hiscore_scroll_rows (CopyToPic).
 * Data (anim, big-endian words, the Amiga block's layout from make_gamedata.py): seq1, seq2, seq3 (count, words),
 * coord1, coord3 (count, then 3 words per entry). */
#ifndef CG_HISCORE_H
#define CG_HISCORE_H
#include "cg_game.h"

enum { CG_HI_BROWSE, CG_HI_ATTRACT, CG_HI_NEW };                                 /* modes */
enum { CG_HR_NONE, CG_HR_CLOSED, CG_HR_TIMEOUT, CG_HR_NOENTRY };                 /* results */
/* new score phases (v2 order: NAME, WALK, HAMMER, WAIT, JUMP, LIST) */
enum { CG_HN_WALK, CG_HN_NAME, CG_HN_WAIT, CG_HN_JUMP, CG_HN_LIST, CG_HN_HAMMER };
#define CG_HI_HAMMER_DELAY 2     /* v2: frames per picture of Herby's hammering (the original's chisel while typing: 4) */
#define CG_HI_HAMMER_HIT 18      /* v2: the picture where the hammer strikes: the next letter appears in the row */
#define CG_HI_CURSOR_BLINK 16    /* v2: the sign's cursor while the name is typed: on / off frames */
enum { CG_HK_CHAR, CG_HK_BACKSPACE, CG_HK_ENTER, CG_HK_ESC, CG_HK_UP, CG_HK_DOWN, CG_HK_PGUP, CG_HK_PGDOWN, CG_HK_HOME,
       CG_HK_END, CG_HK_HELP, CG_HK_OTHER };                                    /* keys */
/* attract (v2 item 13; the original: 750 frames at the top): wait, scroll CG_HI_AUTO_SPEED rows per frame down to
 * CG_HI_AUTO_END (the last entry at the window's bottom), wait, close */
#define CG_HI_AUTO_TOP 300       /* frames at the top (6 s, the first 1 s the opening) */
#define CG_HI_AUTO_SPEED 1       /* text rows per frame */
#define CG_HI_AUTO_END 1164      /* the scroll rows at the end: as far as browse goes (End key, $6408 / 22) */
#define CG_HI_AUTO_BOTTOM 200    /* frames at the end (4 s) */
#define CG_HI_ATTRACT_FRAMES (CG_HI_AUTO_TOP + CG_HI_AUTO_END / CG_HI_AUTO_SPEED + CG_HI_AUTO_BOTTOM)
/* v2: after this many frames without input (key, scroll, button) back to the menu (96 s, as the menu's MenuCnt and the
 * pages): browse, the name entry (the entry is dropped, René 2026-12-27) and the list after it */
#define CG_HI_IDLE 4800
#define CG_HI_FADE_IN 16         /* v2: frames of the fade in (the opening; one brightness step per frame) */
#define CG_HI_FADE_OUT 16        /* v2: frames of the fade out (the closing; 1 per frame until the brightest component is 0) */
#define CG_HI_FADE_MAX 16        /* full brightness */
#define CG_HI_TW 22      /* text page: 22 bytes (176 px) x 1700 rows */
#define CG_HI_TH 1700

typedef struct { char name[8]; cg_s32 score; } CgHiEntry;   /* score / 10, as the original file keeps it */

typedef struct {
    cg_s16 x, y, frame, delay, cnt, idx, seq, coord, cidx, rate, rcnt;
    cg_s16 dx, dy, df;   /* as drawn (DrawBobs): position and frame */
    cg_u8 drawn;
} CgHiBob;

#if CG_VIEW
typedef struct {   /* what the picture shows (compose, at the end of a step) */
    cg_s16 sr, dx, dy, df;
    cg_u8 overlay, bob, eye;
    char sign[8];
    cg_u32 text_gen;
    cg_s16 blank_pos;
    cg_s16 wipe, appear;
    cg_s16 row_n;   /* v2: the letters of the sign copied into the new row (the overlay: 0..8) */
    cg_s16 cursor;  /* v2: the sign's cell with the blinking cursor (a bar under it, rows 8..9), -1 = none */
} CgHiView;
#endif

typedef struct {
    const cg_u8 *anim;
    CgHiEntry entries[100];    /* the list shown */
    CgHiEntry defaults[100];   /* the stored list (saveHi writes into it) */
    cg_s16 mode, img_x, eye2, nphase, pos, ptr, cnt, fixed_scroll, result;
    cg_u8 extended, closed, active, cheat, saved, blink;
    cg_u32 frame, rnd;
    cg_s32 score;
    char buf[8];               /* the name being typed */
    char sign[8];              /* the name on the sign (PrintName) */
    CgHiBob b;
    cg_u32 text_gen;           /* + 1 whenever the text page is to be built anew */
    cg_s16 blank_pos;          /* the list row whose name is blank (1..99), 0 = none */
    cg_s16 wipe;               /* v2: the fade out's frame, -1 = none */
    cg_s16 appear;             /* v2: the fade in's frame, 0..CG_HI_FADE_IN (= full) */
    cg_s16 idle;               /* v2: frames without input (CG_HI_IDLE; not in attract, not while Herby works) */
    cg_s16 row_n, name_len;    /* v2: the letters hammered into the new row so far, the name's length (no trailing spaces) */
    cg_s16 hit_frame;          /* v2: Herby's picture at the last step (a stroke = the change to CG_HI_HAMMER_HIT) */
    cg_u8 wipe_done;
#if CG_VIEW
    CgHiView view;
#endif
} CgHiscore;

int cg_hiscore_position(const CgHiEntry *list, cg_s32 score);   /* GetPosition: 1..100, 0 = below the list */
int cg_hiscore_qualifies(const CgHiEntry *list, cg_s32 shown);  /* a score (game score x 10) makes the list */
void cg_hiscore_init(CgHiscore *h, const cg_u8 *anim, const CgHiEntry *stored, int mode, cg_s32 shown, cg_u32 seed);
void cg_hiscore_step(CgHiscore *h);                 /* one 50 Hz frame (HiscoreInt) */
/* a key; for CG_HK_CHAR ch is the character for the name (A-Z, 0-9, '-', ' ', '.'; v2: any other character is
 * ignored, the font has no glyph for it; 'H' also toggles the
 * hidden credits while the list is shown); the platform maps its keys (no auto repeat) */
void cg_hiscore_key(CgHiscore *h, int key, int ch);
/* a mouse button pressed: attract: any button ends it; v2: the left button closes the list as Esc does (browse, the
 * list after a name entry; not while Herby walks in or the name is typed) */
void cg_hiscore_mouse_down(CgHiscore *h, int left);
void cg_hiscore_scroll(CgHiscore *h, int counts);   /* the vertical mouse counter (1 count = 3 rows) */
int cg_hiscore_scroll_rows(const CgHiscore *h);     /* the first text page row in the window */
int cg_hiscore_can_close(const CgHiscore *h);       /* Esc closes it now */
int cg_hiscore_entering_name(const CgHiscore *h);
/* v2: resume a name entry (iOS, the app ended during it): cg_hiscore_entry gives the score as shown (x 10) and the 8
 * letters typed so far while the name is typed (before Enter), 1, else 0; cg_hiscore_set_name puts such letters back
 * into a new entry for that score (the cursor after the last letter) */
int cg_hiscore_entry(const CgHiscore *h, cg_s32 *shown, char *name);
void cg_hiscore_set_name(CgHiscore *h, const char *name);
int cg_hiscore_cursor(const CgHiscore *h);   /* v2: the sign's cell with the cursor shown now, -1 = none */
/* v2: the fade works on the 4-bit colour components (cg_fade_comp: up = appear, down = wipe) */
/* the fade: cg_fade_comp(c, appear, wipe) of cg_game.h */
/* the text page (22 x 1700 bytes: font bytes, 1 plane) from the list, with row blank_pos blank (ClearPic + WritePic +
 * OverWrite); font = 8 x 10 glyphs from ' ' (590 bytes) */
void cg_hiscore_build_text(const CgHiscore *h, const cg_u8 *font, cg_u8 *t);

#endif
