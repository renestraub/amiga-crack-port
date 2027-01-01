/* The menu's pages ABOUT and HOW TO PLAY (v2, René 2026-12-27), shared by all platforms: state, rules and the layout.
 * The menu's HOW TO PLAY / ABOUT items open them (cg_menu.h CG_M_HOWTO / CG_M_ABOUT): at once, without a fade, on the
 * same picture (the stone slab; no other picture to load), with a gradient of their own (make_menu.py: ABOUT a night
 * blue, HOW TO PLAY an earth brown), the texts in the menu font and the small font (art/menu_small_font.png) and
 * pictures (the bonus bricks, the enemies, the paddle, the ball; menu.bin section 8).
 *   ABOUT: the version (VERSION X.Y.Z, a pre-release as BETA N / RC N in a second line), the credits of the original
 *   (the intro 2 scroller) and of the pictures, "AMIGA ORIGINAL (C) 1988-95", BACK.
 *   HOW TO PLAY: three pages (PADDLE AND BALL, BONUSES, ENEMIES), turned with the previous / next buttons beside BACK
 *   (going round) or the keys left / right.
 * Leaving: BACK (the left button) or Esc (René 2026-12-27: not the right button); after CG_INFO_IDLE frames without
 * input, also back to the menu (whose idle timer then starts the demo). The menu comes back at once, the item that
 * opened the page selected (cg_menu_init_back).
 * The layout is one table of draw items per page (cg_info_items, from menu.bin: tools/assets/make_menu.py has the texts
 * and places): the software renderer (cg_info_render.c) and the Amiga (port/amiga/game/info.c) both draw it, so they
 * show the same. */
#ifndef CG_INFO_H_INCLUDED
#define CG_INFO_H_INCLUDED
#include "cg_menu.h"

enum { CG_PAGE_ABOUT, CG_PAGE_HOWTO1, CG_PAGE_HOWTO2, CG_PAGE_HOWTO3, CG_PAGES };
enum { CG_IH_NONE = -1, CG_IH_BACK, CG_IH_PREV, CG_IH_NEXT };   /* the hit areas */
enum { CG_IK_ESC, CG_IK_LEFT, CG_IK_RIGHT, CG_IK_ENTER };        /* keys */
#define CG_INFO_IDLE 4800        /* frames without input, then back to the menu (as the menu's MenuCnt: 96 s) */

/* the layout (art/README.md "menu pages"): the text area x 62..270 of the slab, its middle */
#define CG_INFO_CX 167
#define CG_INFO_L 68             /* the left edge of the texts */
#define CG_INFO_R 264            /* the right edge (texts aligned right) */
#define CG_INFO_TITLE_Y 35       /* the title's letters' top row (menu font) */
#define CG_INFO_BACK_Y 163       /* BACK's letters' top row (menu font), the bottom line */
#define CG_INFO_BACK_W 41        /* BACK's width in the menu font (flow_test checks it against menu_font.png) */
#define CG_INFO_BTN_PREV_X (CG_INFO_CX - 46)   /* the previous / next squares beside BACK (HOW TO PLAY) */
#define CG_INFO_BTN_NEXT_X (CG_INFO_CX + 34)
#define CG_INFO_BTN_Y (CG_INFO_BACK_Y - CG_MENU_BTN_UP)
#define CG_INFO_LINE 11          /* rows per line of the small font (René 2026-12-27) */
/* the Amiga's colours on the pages (make_menu.py): the menu picture uses colours 14..18 only in the ground (rows 176..);
 * from row CG_INFO_COL_Y to CG_INFO_COL_END - 1 the copper sets 17 = $DDD (CG_INFO_BRIGHT), 18 = $FFF, and 14..16 per
 * enemy row the enemy's own three colours (from its picture's first row); colours 20, 30, 31 are the pointer's */
#define CG_INFO_BRIGHT 0xDDD
#define CG_INFO_COL_Y 36
#define CG_INFO_COL_END 175

/* the pictures of menu.bin section 8 (make_menu.py) */
enum { CG_PP_BONUS = 0,          /* + 0..9: the bonus bricks 9..18 (18: the slow ball, v2 2027-01-01) */
       CG_PP_BAT = 10, CG_PP_WISP, CG_PP_BOULDER, CG_PP_HAWK, CG_PP_BEETLE,
       CG_PP_PADDLE, CG_PP_BALL, CG_PP_COUNT };

/* a draw item. Texts: x is the pen position (align LEFT), the middle (CENTRE), the right end of the letters (RIGHT),
 * or the gap after the item before's letters (AFTER); y the letters' top row. Pictures: x, y the top left corner, or
 * with CENTRE the middle; a black shadow 2 px right / down. PATH: a ball's way from (x, y) to (x1, y1), 2 px wide
 * with a black shadow 1 px right / down (cg_info_path). ARROW: a horizontal arrow at x, y, arg 1 to the right, 0 to
 * the left (cg_info_arrow). BUTTON: a carved square (cg_menu_carve) at x, y with the triangle of cg_menu_arrow_row
 * (arg 1 next, 0 previous). hit: the hit area the item belongs to (drawn white while the pointer is on it), or
 * CG_IH_NONE. */
enum { CG_II_BIG, CG_II_SMALL, CG_II_PIC, CG_II_PATH, CG_II_ARROW, CG_II_BUTTON };
enum { CG_IC_LABEL, CG_IC_VALUE, CG_IC_BRIGHT };   /* colours: the menu's label / value colour (slots 26 / 29), CG_INFO_BRIGHT */
enum { CG_IA_LEFT, CG_IA_CENTRE, CG_IA_RIGHT, CG_IA_AFTER };
typedef struct {
    cg_u8 kind, col, align, arg;
    cg_s8 hit;
    cg_s16 x, y, x1, y1;
    const char *text;
} CgInfoItem;
#define CG_INFO_MAXITEMS 64

typedef struct {
    cg_u8 page, ended, lmb;
    cg_s8 hover;                 /* CG_IH_*: the hit area under the pointer */
    cg_u8 drawn;                 /* for the Amiga: the page shown is drawn (cleared when the page turns) */
    cg_s32 idle;
    char title[24], beta[16];    /* "VERSION X.Y.Z", "BETA N" / "RC N" / "" */
} CgInfo;

/* version: the build's version text (port/scripts/version.sh: 2.0.0, 2.0.0-beta.1, 2.0.0+5.gabc1234, ...) */
void cg_info_init(CgInfo *in, int page, const char *version);
void cg_info_step(CgInfo *in);                        /* one 50 Hz frame */
void cg_info_pointer(CgInfo *in, int x, int y);       /* the pointer moved (menu pixels) */
void cg_info_down(CgInfo *in, int left, int x, int y);   /* a button pressed (left: 1 = the left one) */
void cg_info_up(CgInfo *in, int left);
void cg_info_key(CgInfo *in, int key);
int cg_info_hit_at(const CgInfo *in, int x, int y);   /* the hit area at a menu pixel, CG_IH_NONE = none */
/* the menu item to come back to once the page is left (CG_MI_HOWTO / CG_MI_ABOUT), else -1 */
int cg_info_result(const CgInfo *in);
/* the page's draw items (at most CG_INFO_MAXITEMS) from the layout (menu.bin section 9, make_menu.py layout_block; v2
 * 2026-12-27: data, not code: the Amiga's program has no room for it); texts point into the layout or into in */
int cg_info_items(const CgInfo *in, const cg_u8 *layout, CgInfoItem *out);
/* the version text cut into the title ("VERSION 2.0.0") and the pre-release line ("BETA 1", "RC 2" or "") */
void cg_info_version(const char *version, char *title, int tmax, char *beta, int bmax);
/* the pixels of a PATH (2 px wide: x and x + 1) and of an ARROW, at most max; their number */
int cg_info_path(const CgInfoItem *it, cg_s16 *xs, cg_s16 *ys, int max);
int cg_info_arrow(const CgInfoItem *it, cg_s16 *xs, cg_s16 *ys, int max);

/* ---------------------------------------------------------------- the pictures (menu.bin section 8) */
typedef struct {
    int w, h, ncol;
    const cg_u8 *rgb;            /* ncol big-endian $RGB words */
    const cg_u8 *amiga;          /* ncol bytes: the Amiga's colour number (a fixed colour of the menu picture, 17 /
                                  * 18; an enemy 14..16, which the copper sets per enemy row) */
    const cg_u8 *pix;            /* w x h bytes: 0 = transparent, k = colour k */
} CgInfoPic;
int cg_info_pic(const cg_u8 *sec, int id, CgInfoPic *p);   /* 0 = not readable */

#endif
