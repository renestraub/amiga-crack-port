/* The coconut game: see cg_coconut.h. Same functions and order as the former Rust coconut.rs. */
#include "cg_coconut.h"

#define TIMEOUT 1583   /* Timer: StopCnt after 1583 frames (31.7 s) */
#define END_WAIT 40    /* the last picture stays */

static cg_s16 rdw(const cg_u8 *p, int i) { return (cg_s16)(p[2 * i] << 8 | p[2 * i + 1]); }
static int rnd(CgCoconut *c) { c->seed = c->seed * 1664525u + 1013904223u; return (int)(c->seed >> 24); }
static cg_u16 dw(const CgCoconut *c, int i) { return (cg_u16)rdw(c->digits, i); }   /* CCNDigits: 256 lines x 1 word */

/* ---- DoTheSprite */
static void bls(const CgCoconut *c, cg_u16 *a, int d) { int i; for (i = 0; i < 16; i++) a[i] = dw(c, 16 + 16 * d + i); }
static void dospr(cg_u16 *a, cg_u16 line)   /* one line down, the new line from the strip, line 14 cleared */
{
    int i;
    for (i = 15; i > 0; i--) a[i] = a[i - 1];
    a[0] = line;
    a[14] = 0;
}

static void do_the_sprite(CgCoconut *c)
{
    if (c->nut_counter != c->nut22) {
        int t = 0, u = c->nut_counter;
        c->nut22 = c->nut_counter;
        while (u >= 10) { u -= 10; t++; }   /* no division (the 68000 has no runtime for it here) */
        while (t >= 10) t -= 10;
        bls(c, c->cnt1, u);
        bls(c, c->cnt2, t);
    }
    if (--c->y1 == 16) { c->y1 = 176; c->flag1 = 1; }
    dospr(c->spr3, dw(c, c->y1));   /* units of the timer: one line per frame */
    if (c->flag1) {   /* tens: scroll for 16 frames after every wrap of the units */
        if (--c->y2 == 16) c->y2 = 176;
        if (++c->flag1 == 17) c->flag1 = 0;
        dospr(c->spr2, dw(c, c->y2));
    }
}

static void fang(CgCoconut *c) { c->n.y = 0; c->n.img = 34; }   /* the coconut gone (image 34 = nothing), wait 50 */

/* control (CCNInt: LetsGame ... NoMoveNut) */
static void logic(CgCoconut *c)
{
    int right = c->dx > 0 || c->key_r, left = c->dx < 0 || c->key_l, fire = c->btn || c->clicked || c->key_j, move = 1;
    CgCcnPos *h = &c->h;
    c->dx = 0; c->clicked = 0;   /* AskJoy / AskMouse */
    if (c->wait_lock) {   /* caught: everything stands still for 5 frames */
        if (--c->wait_lock == 0) fang(c);
        return;
    }
    if (c->jump_lock) {   /* jump: HupfTab2 (x offset, y), the image advances every 7th frame */
        int d1 = rdw(c->hupf, c->hupf_off);
        move = 0;
        if (d1 != -1) {
            int x = (h->img > 22 ? d1 : 5 - d1) + c->x_off;   /* the left jump mirrors the x offset */
            if (x >= 200) x = 210;
            if (x < 10) x = 5;
            h->x = (cg_s16)x;
            h->y = (cg_s16)(rdw(c->hupf, c->hupf_off + 1) + 37);
            c->hupf_off += 2;
        }
        if (++c->anim_counter == 7) {
            c->anim_counter = 0;
            if (++h->img == 26 || h->img == 23) {   /* EndJump / EndJump2 */
                c->jump_lock = 0; c->hupf_off = 0; move = 1;
                if (h->img == 26) { h->img = 19; c->anim_counter = 3; }
                else h->img = 0;
            }
        }
    }
    if (move) {
        int d1 = h->img;
        if (right) {
            if (h->x <= 210) h->x += 2;
            if (d1 <= 9) { h->x += 38; d1 = 10; }   /* turn from left to right: sprite offset */
            else if (++c->anim_counter == 4) { c->anim_counter = 0; if (++d1 == 20) d1 = 10; }
        }
        if (left) {
            if (h->x >= 3) h->x -= 2;
            if (++c->anim_counter == 4) {
                c->anim_counter = 0;
                if (d1 >= 10) { h->x -= 38; if (h->x < 0) h->x = 0; }
                if (++d1 >= 10) d1 = 0;
            }
        }
        h->img = (cg_s16)d1;
        if (fire) { c->x_off = h->x; h->img = (cg_s16)(h->img >= 10 ? 23 : 20); c->jump_lock = 1; }   /* jump right / left */
    }
    if (c->n.img == 34) {   /* the coconut */
        if (++c->wait_counter != 50) return;
        c->wait_counter = 0;
    }
    if (c->n.y == 0) { c->n.x = (cg_s16)(rnd(c) + 20); c->n.img = 33; }   /* TakeNewX */
    if (!c->jump_lock) {   /* caught only while Herby is on the ground */
        int y0 = c->h.y + 20, x0 = c->h.x + 5 + (c->h.img >= 10 ? 50 : 0);
        if (c->n.y >= y0 && c->n.y <= y0 + 10 && c->n.x >= x0 && c->n.x <= x0 + 33) {
            c->nut_counter++;
            c->wait_lock = 5;
            return;   /* (the SoundFX code is commented out in game.s) */
        }
    }
    c->n.y += (cg_s16)(2 + (c->nut_counter >= 4) + (c->nut_counter >= 10) + (c->nut_counter >= 15));
    if (c->n.y >= 256) fang(c);   /* missed */
}

/* the rest of DrawBobs2: snake animation and movement (after drawing) */
static void worm_step(CgCoconut *c)
{
    if (++c->w_ac == 8) {
        c->w_ac = 0;
        if (rdw(c->anim, c->w_ai) == -1) c->w_ai = 0;
        c->w.img = rdw(c->anim, c->w_ai++);
    }
    if (c->w_rem == 0) {
        int m = rdw(c->move, c->w_mi);
        if (m == -1) { c->w_mi = 0; return; }
        c->w_rem = (cg_s16)m;
        c->w_bits = rdw(c->move, c->w_mi + 1);
        c->w_mi += 2;
    }
    c->w_rem--;
    c->w.x += (cg_s16)((c->w_bits & 1) - ((c->w_bits >> 1) & 1));
    c->w.y += (cg_s16)(((c->w_bits >> 2) & 1) - ((c->w_bits >> 3) & 1));
}

static void cycle(CgCoconut *c)   /* Cycle: the water colours 28..31, every 5th frame */
{
    if (++c->cyc_cnt == 5) {
        cg_u16 t = c->colbuf[31];
        c->cyc_cnt = 0;
        c->colbuf[31] = c->colbuf[30]; c->colbuf[30] = c->colbuf[29]; c->colbuf[29] = c->colbuf[28]; c->colbuf[28] = t;
    }
}

static void take_snap(CgCoconut *c)
{
    int i;
    c->cur.b[0] = c->h; c->cur.b[1] = c->w; c->cur.b[2] = c->n;
    for (i = 0; i < 16; i++) {
        c->cur.spr[0][i] = c->spr2[i]; c->cur.spr[1][i] = c->spr3[i]; c->cur.spr[2][i] = c->cnt2[i]; c->cur.spr[3][i] = c->cnt1[i];
    }
    for (i = 0; i < 32; i++) c->cur.col[i] = c->colbuf[i];
}

void cg_coconut_init(CgCoconut *c, const cg_u8 *hupf, const cg_u8 *anim, const cg_u8 *move, const cg_u8 *pal,
                     const cg_u8 *digits, cg_u32 seed)
{
    unsigned char *p = (unsigned char *)c;
    unsigned int i;
    for (i = 0; i < sizeof(*c); i++) p[i] = 0;
    c->hupf = hupf; c->anim = anim; c->move = move; c->pal = pal; c->digits = digits;
    c->seed = seed;
    c->h.y = 123;
    c->w.y = 150; c->w.img = 29;
    c->n.img = 33;
    c->nut22 = 23; c->y1 = 160; c->y2 = 160;
    for (i = 0; i < 16; i++) { c->spr2[i] = dw(c, c->y2 + i); c->spr3[i] = dw(c, c->y1 + i); }   /* WSpr */
    for (i = 0; i < 32; i++) c->colbuf[i] = (cg_u16)rdw(pal, i);
    take_snap(c);
}

void cg_coconut_step(CgCoconut *c)
{
    if (c->done || c->paused) return;
    if (c->stop_cnt) { c->done = (cg_u8)(++c->end_wait >= END_WAIT); return; }
    do_the_sprite(c);
    c->stop_cnt = (cg_u8)(++c->timer == TIMEOUT);
    logic(c);
    take_snap(c);
    worm_step(c);
    cycle(c);
}

int cg_coconut_result(const CgCoconut *c) { return c->quit ? 0 : c->done ? c->nut_counter : -1; }
void cg_coconut_quit(CgCoconut *c) { c->quit = 1; }
void cg_coconut_toggle_pause(CgCoconut *c) { c->paused = !c->paused; c->dx = 0; c->clicked = 0; }
void cg_coconut_mouse(CgCoconut *c, cg_s32 dx) { c->dx += dx; }

void cg_coconut_button(CgCoconut *c, int down)
{
    if (down && c->paused) { cg_coconut_toggle_pause(c); return; }   /* a press ends the pause (no jump) */
    c->btn = (cg_u8)(down != 0);
    c->clicked |= (cg_u8)(down != 0);
}

void cg_coconut_key(CgCoconut *c, int key, int down)
{
    if (key == CG_CK_LEFT) c->key_l = (cg_u8)(down != 0);
    else if (key == CG_CK_RIGHT) c->key_r = (cg_u8)(down != 0);
    else if (key == CG_CK_JUMP) c->key_j = (cg_u8)(down != 0);
}
