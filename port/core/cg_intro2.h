/* Intro 2, Herby Stone carves the logo (intro2.S): state and rules, port of the former port/rust/crack-core/src/intro2.rs
 * (from port/web/intro2/index.html), shared by all platforms; drawn by cg_intro2_render.c (desktop, iOS, web) or the
 * custom chips (port/amiga/game/intro2.c).
 * Phases: 40 black frames, the picture faded in (16 frames; the original revealed it in two interlaced rows per frame
 * from the top and the bottom, v2 2026-12-18: fade), the main animation (Herby 1..3 carve the stone, then Herby 4 on the
 * vine; the stone rows appear at counter 365..436; the scroller from counter 900), a click or counter 10420 starts the
 * fade out (16 frames, the picture without bobs and scroller fades to black, the music faded; the original cleared the
 * rows as revealed). cg_intro2_fade_up / _down give the fade every platform applies to the colours.
 * Each step also reports what changed for a platform that draws into its own pages (the Amiga): stone_row,
 * scrolled / letter, the music events.
 * Data (big-endian words, the Amiga block's layout from make_gamedata.py): anim = per Herby 1..3 the animation sequence
 * (count, words), per Herby 1..4 the move list (count, words); scroll = count, the scroller text (-1 n = pause, 0 = end). */
#ifndef CG_INTRO2_H
#define CG_INTRO2_H
#include "cg_game.h"

enum { CG_I2_BOOT, CG_I2_REVEAL, CG_I2_MAIN, CG_I2_FADE, CG_I2_DONE };
enum { CG_I2_PLAY, CG_I2_VOLUME, CG_I2_STOP };   /* music events: play song arg (0 = A, 1 = B), volume arg / 16384 */
#define CG_I2_MAXMUSIC 8

typedef struct {
    cg_s16 x, y, img, speed, sc, ao, pi, pause, mc;
    cg_s16 nseq, nmv;
    const cg_u8 *seq, *mv;   /* words */
} CgI2Bob;

typedef struct {
    const cg_u8 *anim, *scroll, *font;
    cg_s16 phase, pf, counter, stone_k, stone_n, timer, tcnt, tp;
    CgI2Bob list[3], bob4;
    cg_s16 nlist;
    cg_u8 bob4_in_list, vine_on;
    cg_s16 vine_col, vine_stop;              /* the vine sprite (Liane): its left column - 2, the last line */
    struct { cg_s16 x, y, img; } snap[3];    /* the bobs as drawn this frame (before they move) */
    cg_s16 nsnap;
    /* what this step changed (for the Amiga's pages) */
    cg_s16 stone_row, letter;
    cg_u8 scrolled;
    cg_s16 music[CG_I2_MAXMUSIC][2];         /* events since cg_intro2_take_music */
    cg_s16 nmusic;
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
/* the stone rows in the picture: S_ORDER[0 .. stone_n - 1] (rows 123 + a of the picture from row a of the stone) */
int cg_intro2_stone_order(int k);

#endif
