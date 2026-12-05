/* The coconut game (CCNut / CCNInt of game.s, 1987 Christian Haller, graphics Orlando): state and rules, port of the
 * former port/rust/crack-core/src/coconut.rs (from port/web/coconut/index.html), shared by all platforms; drawn by
 * cg_coconut_render.c (desktop, iOS, web) or the custom chips (port/amiga/game/coconut.c). Herby Stone catches
 * falling coconuts for 1583 frames; the snake crawls, the waterfall colours cycle, the time and the count are sprites.
 * Not in the original (as the HTML page): Esc ends it (0 coconuts), a pause (a click ends it).
 * Tables (big-endian words): hupf (HupfTab2: x offset, y; -1 = end), anim (AnimSeq22, -1 = again), move (MovePrg22:
 * count, direction bits; -1 = again), the palette (32), the digit strip (CCNDigits, 256 lines). */
#ifndef CG_COCONUT_H
#define CG_COCONUT_H
#include "cg_game.h"

enum { CG_CK_LEFT, CG_CK_RIGHT, CG_CK_JUMP };

typedef struct { cg_s16 x, y, img; } CgCcnPos;
typedef struct {   /* the picture of the last step: drawn before the snake and the colours move on */
    CgCcnPos b[3];         /* Herby (Bob12), the snake (Bob22), the coconut (Bob32) */
    cg_u16 spr[4][16];     /* sprites 2..5: the time (tens, units), the count (tens, units) */
    cg_u16 col[32];
} CgCcnSnap;

typedef struct {
    const cg_u8 *hupf, *anim, *move, *pal, *digits;
    CgCcnPos h, w, n;
    cg_s16 w_ac, w_ai, w_mi, w_rem, w_bits;
    cg_s16 anim_counter, wait_counter, wait_lock, hupf_off, x_off, nut_counter, timer, end_wait;
    cg_s16 nut22, y1, y2, flag1, cyc_cnt;
    cg_u8 jump_lock, stop_cnt, done, quit, paused, btn, clicked, key_l, key_r, key_j;
    cg_s32 dx;             /* mouse movement since the last step (only its sign counts: AskMouse) */
    cg_u16 spr2[16], spr3[16], cnt1[16], cnt2[16];
    cg_u16 colbuf[32];
    cg_u32 seed;
    CgCcnSnap cur;
} CgCoconut;

void cg_coconut_init(CgCoconut *c, const cg_u8 *hupf, const cg_u8 *anim, const cg_u8 *move, const cg_u8 *pal,
                     const cg_u8 *digits, cg_u32 seed);
void cg_coconut_step(CgCoconut *c);                  /* one 50 Hz frame (one CCNInt call) */
int cg_coconut_result(const CgCoconut *c);           /* -1 = running, else the coconuts (0 after Esc) */
void cg_coconut_quit(CgCoconut *c);                  /* Esc */
void cg_coconut_toggle_pause(CgCoconut *c);
void cg_coconut_mouse(CgCoconut *c, cg_s32 dx);      /* horizontal mouse movement */
void cg_coconut_button(CgCoconut *c, int down);      /* mouse button / tap: jump (a press ends a pause) */
void cg_coconut_key(CgCoconut *c, int key, int down);

#endif
