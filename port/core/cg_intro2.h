/* Intro 2, Herby Stone carves the logo (intro2.S): state and rules, port of the former port/rust/crack-core/src/intro2.rs
 * (from port/web/intro2/index.html), shared by all platforms; drawn by cg_intro2_render.c (desktop, iOS, web) or the
 * custom chips (port/amiga/game/intro2.c).
 * Phases: 40 black frames, the picture faded in (16 frames; the original revealed it in two interlaced rows per frame
 * from the top and the bottom, v2 2026-12-18: fade), the main animation (Herby 1..3 carve the stone, then Herby 4 on the
 * vine; v2: the logo is chipped out tile by tile at the Herbies' hammer strikes, counter ~260..510; the scroller from
 * counter 900), a click or counter 10420 (v2: 5000, 1 min 40 s) starts the
 * fade out (16 frames, the picture without bobs and scroller fades to black, the music faded; the original cleared the
 * rows as revealed). cg_intro2_fade_up / _down give the fade every platform applies to the colours.
 * Each step also reports what changed for a platform that draws into its own pages (the Amiga): tile_new,
 * scrolled / letter, the music events.
 * Data (big-endian words, the Amiga block's layout from make_gamedata.py): anim = per Herby 1..3 the animation sequence
 * (count, words), per Herby 1..4 the move list (count, words); scroll = count, the scroller text (-1 n = pause, 0 = end). */
#ifndef CG_INTRO2_H
#define CG_INTRO2_H
#include "cg_game.h"

enum { CG_I2_BOOT, CG_I2_REVEAL, CG_I2_MAIN, CG_I2_FADE, CG_I2_DONE };
enum { CG_I2_PLAY, CG_I2_VOLUME, CG_I2_STOP };   /* music events: play song arg (0 = A, 1 = B), volume arg / 16384 */
#define CG_I2_MAXMUSIC 8
#define CG_I2_TILES 36
#define CG_I2_MAXTILE_NEW 6
#define CG_I2_MAXCHIP 24   /* 3 Herbies, a strike every ~10 frames, 5 chips + a spark living up to 17 frames */
#define CG_I2_MAXSND 8     /* v2: the hammer strikes of one step wait here until cg_intro2_take_sounds */
/* v2 (René 2026-12-27): CRACK² - a superscript 2 right of the logo's K, dissolved in pixel by pixel from counter
 * CG_I2_TWO_START (song B; Tarzan has left the picture at ~904): a 19 x 23 grid (cg_intro2.c TWO_GRID) with its top
 * left at picture x CG_I2_TWO_X, row CG_I2_TWO_Y; colours 20 (outline and drop shadow), 28 (bevel) and 31 (the face:
 * yellow CG_I2_YELLOW from line CG_I2_YELLOW_LINE on, below the scroller, which has colour 31 from line $76) */
#define CG_I2_TWO_MAX 360
#define CG_I2_TWO_X 224
#define CG_I2_TWO_Y 119   /* René 2026-12-27: 4 rows above the K's top (first 123) */
#define CG_I2_TWO_START 1051
#define CG_I2_YELLOW 0xfc0
#define CG_I2_YELLOW_LINE 0x9c   /* picture row 100 (line = 56 + row) */

typedef struct { cg_s16 x, y, img; } CgI2Snap;   /* a bob as drawn */
typedef struct { cg_s16 x, y, vx, vy, life; cg_u8 col, w, h; } CgI2Chip;   /* v2: x, y = top-left in 1/16 px */

typedef struct {
    cg_s16 x, y, img, speed, sc, ao, pi, pause, mc, slow, more, tail, vao, vimg;
    cg_s16 nseq, nmv;
    const cg_u8 *seq, *mv;   /* words */
} CgI2Bob;

typedef struct {
    const cg_u8 *anim, *scroll, *font;
    cg_s16 phase, pf, counter, timer, tcnt, tp;
    CgI2Bob list[3], bob4;
    cg_s16 nlist;
    cg_u8 bob4_in_list, vine_on;
    cg_s16 vine_col, vine_stop;              /* the vine sprite (Liane): its left column - 2, the last line */
    CgI2Snap snap[3];                        /* the bobs as drawn this frame (before they move) */
    cg_s16 nsnap;
    /* what this step changed (for the Amiga's pages) */
    cg_s16 letter;
    cg_u8 scrolled;
    cg_s16 music[CG_I2_MAXMUSIC][2];         /* events since cg_intro2_take_music */
    cg_s16 nmusic;
    CgSound snd[CG_I2_MAXSND];               /* v2: sound events (the hammer) since cg_intro2_take_sounds */
    cg_s16 nsnd;
    /* v2 (René 2026-12-19): the logo is chipped out. 9 x 4 tiles of 16 x 9 px (tile = column * 4 + row; the stone
     * picture's x 16 * column, row 9 * row, drawn at x 80 + .., row 123 + ..); every Herbie chisels its own third (columns
     * 6..8 Herby 1, 3..5 Herby 2, 0..2 Herby 3) and reveals 1..2 tiles at a strike; every strike throws 5 chips (2 x 2 px)
     * and a spark (7 x 3 px, 2 frames). (A flat light flash of the new tile, as in the first proposal, cost the Amiga too
     * much: a Herbie has to be drawn again over every tile operation.) */
    cg_s16 tile_t[CG_I2_TILES];              /* the counter after the step that revealed the tile, 0 = not yet */
    cg_u8 tile_new[CG_I2_MAXTILE_NEW], ntile_new;   /* the tiles revealed in this step */
    cg_u8 tiles_done[3], strikes_done[3];
    cg_u16 rng;
    CgI2Chip chip[CG_I2_MAXCHIP];
    cg_s16 nchip;
    /* v2: CRACK²: the 2's pixels in the order they appear (colour << 10 | grid row << 5 | grid column); two_shown of
     * the two_n are in the picture, two_from of them were before this step (the new ones: two_from..two_shown - 1) */
    cg_u16 two_px[CG_I2_TWO_MAX];
    cg_s16 two_n, two_shown, two_from;
#if CG_VIEW
    cg_u8 sbuf[160 * 20];                    /* the scroller buffer (colour indices), for the software renderer */
#endif
} CgIntro2;

void cg_intro2_init(CgIntro2 *s, const cg_u8 *anim, const cg_u8 *scroll, const cg_u8 *font);
void cg_intro2_reset(CgIntro2 *s);
void cg_intro2_step(CgIntro2 *s);   /* one 50 Hz frame */
#define CG_I2_FADE_IN 16    /* v2: frames of the fade in (every colour component rises by 1 per frame) */
#define CG_I2_FADE_OUT 16   /* v2: frames of the fade out (every component falls by 1 per frame) */
/* v2: the fade of the 4-bit colour components (cg_fade_comp of cg_game.h: min(c, up), then minus down) */
int cg_intro2_fade_up(const CgIntro2 *s);
int cg_intro2_fade_down(const CgIntro2 *s);
void cg_intro2_click(CgIntro2 *s);  /* left mouse button: ends the intro (fade) in the main phase */
int cg_intro2_take_music(CgIntro2 *s, cg_s16 (*out)[2], int max);
/* v2 (René 2026-12-19): the three Herbies hammer the stones: a short stone sound (CG_SND_BRICK, 4 frames, a channel and
 * a pitch of its own per Herbie) each time one of them brings its hammer down (the low point of its swing) */
int cg_intro2_take_sounds(CgIntro2 *s, CgSound *out, int max);

#endif
