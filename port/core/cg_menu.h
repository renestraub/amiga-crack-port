/* The main menu, shared by all platforms: state and rules. The platform feeds the input and draws from the state: the
 * software renderer cg_menu_render.c (desktop, iOS, web) or the custom chips (port/amiga/game/menu.c).
 * v2 menu (René 2026-12-12; the original MainMenu of game.s: EDITOR, ONE PLAYER, TWO PLAYER, BATTLE MODE, the
 * controls, STAGE): the empty stone picture with all texts drawn by the menu in the menu font (art/menu_stone.png,
 * art/menu_font.png + .json, packed by tools/assets/make_menu.py). Items, top to bottom:
 *   START (the game), HISCORE (the hall of fame), an empty line, STAGE: A..G, DIFFICULTY: EASY / NORMAL / HARD (the
 *   game's paddle size, ball speed, auto launch and enemies: cg_game.h CG_DIFF_*), MUSIC: ON / OFF, EFFECTS: ON / OFF.
 * The labels in CG_MENU_LABEL_COL, the values in a column of their own in CG_MENU_VALUE_COL; the item under the
 * pointer in white (the copper, per line, as the original highlight). Choosing: by pointer position (cg_menu_pointer)
 * or directly (cg_menu_select: the Amiga's mouse counter zones); the left button / Enter chooses: START and HISCORE end
 * the menu, DIFFICULTY / MUSIC / EFFECTS change their value (the right button / key left: DIFFICULTY backwards); on
 * STAGE (v2, René 2026-12-21) a press steps the letter at once, the left button on, the right one back, going round;
 * held, it counts on after 20 frames, faster and faster, stopping at A / G (the original: left down, right up, only
 * while held); the keys left / right step it.
 * After 4800 frames without input: demo or hall of fame (MenuCnt). Leaving: the original's DelScrLine wipe (50 frames),
 * then the result. v2 (René 2026-12-18): no wipe, no opening of rows: the whole picture fades in from black (16 frames)
 * and out to black when leaving (16 frames, the music's fade; cg_fade_comp with cg_menu_fade_up / _down, which every target
 * applies to the colours, so no second screen buffer is needed); the menu works meanwhile. */
#ifndef CG_MENU_H_INCLUDED
#define CG_MENU_H_INCLUDED
#include "cg_game.h"

#define CG_MENU_W 320
#define CG_MENU_FADE_IN 16       /* v2: frames of the fade in (every colour component rises by 1 per frame) */
#define CG_MENU_FADE_OUT 16      /* v2: frames of the fade out (every component falls by 1 per frame; the music fades with it) */
#define CG_MENU_H 200            /* v2: the picture's top 200 of 256 rows (only ground below; better ratio on iOS) */
#define CG_MENU_IDLE 4800        /* MenuCnt limit: 96 s */
#define CG_MENU_HITEST_X 288     /* name entry test area (bottom right corner): x >= 288, y >= 184 */
#define CG_MENU_HITEST_Y 184

/* the items and where they are drawn (art/README.md: the slab x 60..271) */
enum { CG_MI_START, CG_MI_HISCORE, CG_MI_STAGE, CG_MI_DIFFICULTY, CG_MI_MUSIC, CG_MI_EFFECTS, CG_MENU_ITEMS };
#define CG_MENU_LABEL_X 74       /* the labels' left edge (pen position) */
#define CG_MENU_VALUE_X 186      /* the values' column */
#define CG_MENU_TEXT_Y 44        /* the letters' top row of line 0 */
#define CG_MENU_LINE_H 20        /* rows per line (René 2026-12-21: 16 -> 20, a larger band to hit; the slab has the room) */
#define CG_MENU_GAP 10           /* rows between HISCORE's line and STAGE's (René 2026-12-21: half a line, was a whole one) */
#define CG_MENU_BAND_UP 5        /* a line's band starts this many rows above its letters (10 rows high): centred */
#define CG_MENU_SLAB_X0 60       /* the pointer selects an item between these columns */
#define CG_MENU_SLAB_X1 272
#define CG_MENU_LABEL_COL 26     /* colour slots only the texts use (the copper sets them per line) */
#define CG_MENU_VALUE_COL 29
struct CgMenu;
int cg_menu_item_y(int item);                    /* the letters' top row */
int cg_menu_item_at(int x, int y);               /* the item at a menu pixel, -1 = none */
const char *cg_menu_label(int item);
const char *cg_menu_value(const struct CgMenu *m, int item);   /* the value text ("A", "NORMAL", "ON"), 0 = none */

enum { CG_M_START, CG_M_HISC, CG_M_DEMO, CG_M_HITEST };                     /* choices */
enum { CG_MB_LEFT, CG_MB_MIDDLE, CG_MB_RIGHT };                              /* buttons */
enum { CG_MK_UP, CG_MK_DOWN, CG_MK_HISC, CG_MK_ENTER, CG_MK_HITEST, CG_MK_LEFT, CG_MK_RIGHT };   /* keys */

typedef struct {
    char stage;          /* 'A'..CG_STAGE_LAST */
    cg_u8 difficulty;    /* CG_DIFF_* (cg_game.h): passed to the game (CgOptions.difficulty) */
    cg_u8 music;         /* 1 = on: the menu's and the hall of fame's music (intro 2 always plays) */
    cg_u8 effects;       /* 1 = on: the game's sound effects */
    cg_u8 idle_next;     /* CG_M_DEMO or CG_M_HISC: what the idle timer starts (FromMenu toggle) */
    cg_s32 idle_frames;  /* 0 = off */
} CgMenuOpt;

typedef struct CgMenu {
    CgMenuOpt opt;               /* the settings shown (stage, difficulty, music, effects) */
    cg_s16 mouse_pos, sel_pos;   /* the shown item; the one under the pointer */
    cg_u8 ended, wipe_done, lmb, rmb, stage_active, toggle_lock;
    cg_s16 wipe;                 /* v2: the fade out's frame (the original's DelScrLine), -1 = not leaving */
    cg_s16 appear;               /* v2: the fade in's frame, 0..CG_MENU_FADE_IN (stops when the fade out starts) */
    cg_s16 stage_timer, verz;
    cg_s32 menu_cnt;
    cg_u8 has_result, choice, idle;   /* the result, taken when the menu ends */
    CgMenuOpt res;                    /* the settings when the menu ended */
} CgMenu;

void cg_menu_init(CgMenu *m, const CgMenuOpt *o);
void cg_menu_step(CgMenu *m);                          /* one 50 Hz frame */
void cg_menu_pointer(CgMenu *m, int x, int y);         /* pointer moved (menu pixels) */
void cg_menu_select(CgMenu *m, int item);              /* choose an item directly (Amiga mouse zones) */
void cg_menu_down(CgMenu *m, int button, int x, int y);   /* x < 0: no position (the item stays) */
void cg_menu_up(CgMenu *m, int button);
void cg_menu_key(CgMenu *m, int key);
void cg_menu_set_stage(CgMenu *m, char letter);        /* touch front end: the stage letter directly */
/* 1 once the fade out has ended: the choice and the settings */
int cg_menu_result(const CgMenu *m, int *choice, CgMenuOpt *settings, int *idle);
/* v2: the music's master volume during the wipe into the game or the demo (128 = full, 0 at its end), else -1
 * (no fade: no wipe, or into the hall of fame, where the music plays on) */
int cg_menu_music_volume(const CgMenu *m);
/* v2: the fade of the picture's 4-bit colour components (cg_fade_comp of cg_game.h: min(c, up), then minus down) */
int cg_menu_fade_up(const CgMenu *m);     /* the fade in's frame */
int cg_menu_fade_down(const CgMenu *m);   /* the fade out's frame, 0 before it */

/* ---------------------------------------------------------------- the menu font (art/menu_font.png, make_menu.py) */
#define CG_MENU_FONT_MAXPAIRS 64
typedef struct {
    const cg_u8 *rows;           /* per char cell_h rows of (letter, shadow) big-endian longs, bit 31 = cell column 0 */
    const cg_s8 *adv, *before;   /* per char: pen step after it; extra step before it */
    const cg_u8 *pairs; int npairs;   /* (a, b, delta, pad) bytes: kerning */
    int nchars, cell_w, cell_h, ox, oy, space;
    cg_u16 col_label, col_value, col_hover;   /* $RGB */
} CgMenuFont;
int cg_menu_font_init(CgMenuFont *ft, const cg_u8 *data, cg_u32 len);   /* 0 = not readable */
/* a text laid out from pen position x: per glyph its char index and the x of its cell's left edge (the origin is
 * drawn at the pen); returns the number of glyphs (spaces only move the pen) */
int cg_menu_font_layout(const CgMenuFont *ft, const char *text, int x, int *chr, int *cx, int max);
/* the glyph rows: letter / shadow bits of row r of char c (bit 31 = cell column 0) */
cg_u32 cg_menu_font_letter(const CgMenuFont *ft, int c, int r);
cg_u32 cg_menu_font_shadow(const CgMenuFont *ft, int c, int r);

#endif
