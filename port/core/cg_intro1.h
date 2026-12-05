/* Intro 1, the Linel logo (intro1.S): state and rules, port of the former port/rust/crack-core/src/intro1.rs (from
 * port/web/intro1/index.html), shared by all platforms; drawn by cg_intro1_render.c (desktop, iOS, web) or the custom
 * chips (port/amiga/game/intro1.c). Phases: the picture fades in, Herby pushes the logo in (stars sparkle), PRESENTS
 * fades in, a wait, the fade-out. A click ends the animation or the wait.
 * Tables (`tab`, big-endian words, the Amiga block's layout from make_gamedata.py): o1 15 x 8 colours (fade-in), c5
 * 10 x 3 (PRESENTS), the star count n and n x (frame, x, y), the star patterns 8 x 25 words. */
#ifndef CG_INTRO1_H
#define CG_INTRO1_H
#include "cg_game.h"

enum { CG_I1_FADE, CG_I1_MAIN, CG_I1_PRESENTS, CG_I1_DELAY, CG_I1_WAIT, CG_I1_FADEOUT, CG_I1_DONE };
#define CG_I1_YPOS 10

typedef struct { cg_s16 x, y, img, anim_idx, anim_cnt, anim, mv, pause_cnt; } CgI1Bob;

typedef struct {
    const cg_u8 *tab;
    cg_u16 pal[32];
    CgI1Bob herby, logo;
    cg_s16 phase, f, cnt, star_next, faded;
    cg_u8 star_on, pressed, clicked;
    cg_s16 star_x, star_y, star_str, star_cnt, star_cur;   /* star_cur: the pattern shown (0 = none) */
} CgIntro1;

void cg_intro1_init(CgIntro1 *s, const cg_u8 *tab);
void cg_intro1_step(CgIntro1 *s);              /* one 50 Hz frame */
void cg_intro1_button(CgIntro1 *s, int down);  /* mouse button */
void cg_intro1_click(CgIntro1 *s);             /* a key as a click (Esc, Space, Return; not in the original) */
const cg_u8 *cg_intro1_star(const CgIntro1 *s);   /* the star pattern shown (25 words), 0 = none */

#endif
