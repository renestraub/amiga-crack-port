/* The hall of fame (ListScore, DoHiScore, GetName of game.s): state and rules, port of the former
 * port/rust/crack-core/src/hiscore.rs (from port/web/hiscore/index.html), shared by all platforms; drawn by
 * cg_hiscore_render.c (desktop, iOS, web) or the custom chips (port/amiga/game/hiscore.c).
 * Modes: browse (Esc closes, up / down scroll), attract (idle menu: any key or button, or 750 frames), new score
 * (Herby walks in, the name is typed into the sign, he jumps away, the list stays at the new row).
 * The list is a text page of 22 x 1700 bytes (font bytes); the platform builds it (cg_hiscore_build_text) whenever
 * `text_gen` changes and shows the 176 x 160 window at (144, 13) scrolled by cg_hiscore_scroll_rows (CopyToPic).
 * Data (anim, big-endian words, the Amiga block's layout from make_gamedata.py): seq1, seq2, seq3 (count, words),
 * coord1, coord3 (count, then 3 words per entry). */
#ifndef CG_HISCORE_H
#define CG_HISCORE_H
#include "cg_game.h"

enum { CG_HI_BROWSE, CG_HI_ATTRACT, CG_HI_NEW };                                 /* modes */
enum { CG_HR_NONE, CG_HR_CLOSED, CG_HR_TIMEOUT, CG_HR_NOENTRY };                 /* results */
enum { CG_HN_WALK, CG_HN_NAME, CG_HN_WAIT, CG_HN_JUMP, CG_HN_LIST };             /* new score phases */
enum { CG_HK_CHAR, CG_HK_BACKSPACE, CG_HK_ENTER, CG_HK_ESC, CG_HK_UP, CG_HK_DOWN, CG_HK_PGUP, CG_HK_PGDOWN, CG_HK_HOME,
       CG_HK_END, CG_HK_HELP, CG_HK_OTHER };                                    /* keys */
#define CG_HI_ATTRACT_FRAMES 750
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
#if CG_VIEW
    CgHiView view;
#endif
} CgHiscore;

int cg_hiscore_position(const CgHiEntry *list, cg_s32 score);   /* GetPosition: 1..100, 0 = below the list */
int cg_hiscore_qualifies(const CgHiEntry *list, cg_s32 shown);  /* a score (game score x 10) makes the list */
void cg_hiscore_init(CgHiscore *h, const cg_u8 *anim, const CgHiEntry *stored, int mode, cg_s32 shown, cg_u32 seed);
void cg_hiscore_step(CgHiscore *h);                 /* one 50 Hz frame (HiscoreInt) */
/* a key; for CG_HK_CHAR ch is the character for the name (A-Z, 0-9, '-', '=', ' ', '?', '.'; 'H' also toggles the
 * hidden credits while the list is shown); the platform maps its keys (no auto repeat) */
void cg_hiscore_key(CgHiscore *h, int key, int ch);
void cg_hiscore_mouse_down(CgHiscore *h);           /* attract: ends it */
void cg_hiscore_scroll(CgHiscore *h, int counts);   /* the vertical mouse counter (1 count = 3 rows) */
int cg_hiscore_scroll_rows(const CgHiscore *h);     /* the first text page row in the window */
int cg_hiscore_can_close(const CgHiscore *h);       /* Esc closes it now */
int cg_hiscore_entering_name(const CgHiscore *h);
/* the text page (22 x 1700 bytes: font bytes, 1 plane) from the list, with row blank_pos blank (ClearPic + WritePic +
 * OverWrite); font = 8 x 10 glyphs from ' ' (590 bytes) */
void cg_hiscore_build_text(const CgHiscore *h, const cg_u8 *font, cg_u8 *t);

#endif
