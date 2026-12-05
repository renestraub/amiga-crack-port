/* Intro 1: see cg_intro1.h. Same functions and order as the former Rust intro1.rs. */
#include "cg_intro1.h"

static const cg_u16 COLORMAP[16] = {0x000, 0xEBA, 0xDA9, 0xC98, 0xB87, 0xA76, 0x965, 0x854, 0x754, 0x643, 0x532, 0x421,
                                    0x321, 0x8c8, 0x6a6, 0x484};
static const cg_u16 TAIL[5] = {0xeef, 0xddf, 0xccf, 0xbbf, 0xfff};
static const cg_u8 STLIST[9] = {7, 6, 5, 4, 3, 2, 2, 1, 0};   /* stern7..stern0 by Str (1..8) */
static const cg_s8 TAILSEQ[13] = {0, 13, 13, 14, 14, 15, 15, 14, 14, 13, 13, 1, -3};
/* deviations of the ports from intro1.S (René 2026-11-24): shorter wait after PRESENTS (original 100 + 250 frames),
 * fade-out to black incl. the copyright line (original: to $222, 25 steps, the line stays) */
#define DELAY_FRAMES 25
#define WAIT_FRAMES 50
#define FADE_FRAMES 16

static cg_u16 rd(const cg_u8 *p, int i) { return (cg_u16)(p[2 * i] << 8 | p[2 * i + 1]); }
static int anim_seq(int i) { return i < 65 ? i % 13 : i < 78 ? TAILSEQ[i - 65] : -3; }   /* 5 x 0..12, then the tail */

static void new_bobs(CgIntro1 *s)
{
    CgI1Bob *h = &s->herby;
    h->x = 352; h->y = CG_I1_YPOS; h->img = 0; h->anim_idx = 0; h->anim_cnt = 0; h->anim = 1; h->mv = 0; h->pause_cnt = 0;
    s->logo = *h; s->logo.img = 16; s->logo.anim = 0;
}

/* MoveBobs, speed 1: Herby = pause 53, then to (563, 10); the logo = to (616, 10) */
static void move_bob(CgI1Bob *b, int herby)
{
    int tx = herby ? 547 - 16 + 32 : 632 - 16;
    if (herby && b->mv == 0) { b->pause_cnt = 53; b->mv = 1; }
    if (b->pause_cnt > 0) { b->pause_cnt--; return; }
    if (b->mv > (herby ? 1 : 0)) return;
    if (b->x == tx && b->y == CG_I1_YPOS) { b->mv++; return; }
    b->x += tx > b->x ? 1 : tx < b->x ? -1 : 0;
    b->y += CG_I1_YPOS > b->y ? 1 : CG_I1_YPOS < b->y ? -1 : 0;
    if (b->x == tx && b->y == CG_I1_YPOS) b->mv++;
}

static void anim_bob(CgI1Bob *b)
{
    if (!b->anim || ++b->anim_cnt != 4) return;
    b->anim_cnt = 0;
    for (;;) {
        int v = anim_seq(b->anim_idx);
        if (v == -3) return;
        if (v == -1) { b->anim_idx = 0; continue; }
        b->img = (cg_s16)v; b->anim_idx++;
        return;
    }
}

static cg_u16 dim(cg_u16 v)   /* every channel one step darker */
{
    int r = ((v >> 8) & 15) - 1, g = ((v >> 4) & 15) - 1, b = (v & 15) - 1;
    return (cg_u16)(((r < 0 ? 0 : r) << 8) | ((g < 0 ? 0 : g) << 4) | (b < 0 ? 0 : b));
}

void cg_intro1_init(CgIntro1 *s, const cg_u8 *tab)
{
    unsigned char *p = (unsigned char *)s;
    unsigned int i;
    for (i = 0; i < sizeof(*s); i++) p[i] = 0;
    s->tab = tab;
    for (i = 0; i < 16; i++) s->pal[i] = COLORMAP[i];
    for (i = 16; i < 24; i++) s->pal[i] = 0x222;
    for (i = 24; i < 27; i++) s->pal[i] = 0x000;   /* PRESENTS invisible until FadeInLogo */
    for (i = 0; i < 5; i++) s->pal[27 + i] = TAIL[i];
    new_bobs(s);
    s->phase = CG_I1_FADE;
}

void cg_intro1_button(CgIntro1 *s, int down) { s->pressed = (cg_u8)(down != 0); s->clicked |= (cg_u8)(down != 0); }
void cg_intro1_click(CgIntro1 *s) { s->clicked = 1; }

const cg_u8 *cg_intro1_star(const CgIntro1 *s)
{
    int n = rd(s->tab, 150);
    if (!s->star_on || s->star_cur == 0) return 0;
    return s->tab + 2 * (151 + 3 * n + 25 * STLIST[s->star_cur]);
}

void cg_intro1_step(CgIntro1 *s)
{
    const cg_u8 *t = s->tab;   /* o1 at word 0, c5 at 120, the star count at 150 */
    int btn = s->pressed || s->clicked, i, nstars = rd(t, 150);
    s->clicked = 0;
    switch (s->phase) {
    case CG_I1_FADE:   /* 15 x (WaitTOF, WaitTOF, copy 8 colours) */
        s->f++;
        if ((s->f & 1) == 0 && s->f / 2 - 1 < 15) for (i = 0; i < 8; i++) s->pal[16 + i] = rd(t, (s->f / 2 - 1) * 8 + i);
        if (s->f >= 30) { s->phase = CG_I1_MAIN; s->cnt = 0; }
        break;
    case CG_I1_MAIN:   /* VBlankInt */
        s->cnt++;
        if (s->star_next < nstars && rd(t, 151 + 3 * s->star_next) <= s->cnt) {
            s->star_on = 1; s->star_x = (cg_s16)rd(t, 152 + 3 * s->star_next); s->star_y = (cg_s16)rd(t, 153 + 3 * s->star_next);
            s->star_str = 1; s->star_cnt = 0; s->star_cur = 0;
            s->star_next++;
        }
        if (s->star_on && s->star_str) {
            s->star_cur = s->star_str;
            if (++s->star_cnt == 2) {
                s->star_cnt = 0;
                if (++s->star_str == 9) { s->star_str = 0; s->star_cur = 0; }
            }
        }
        if (s->cnt >= 332 || btn) { s->phase = CG_I1_PRESENTS; s->f = 0; return; }
        anim_bob(&s->herby);
        move_bob(&s->herby, 1);
        move_bob(&s->logo, 0);
        break;
    case CG_I1_PRESENTS:   /* FadeInLogo: 10 steps */
        if (s->f < 10) for (i = 0; i < 3; i++) s->pal[24 + i] = rd(t, 120 + 3 * s->f + i);
        if (++s->f >= 10) { s->phase = CG_I1_DELAY; s->f = 0; }
        break;
    case CG_I1_DELAY:   /* ShortDelay */
        if (++s->f >= DELAY_FRAMES) { s->phase = CG_I1_WAIT; s->f = 0; }
        break;
    case CG_I1_WAIT:   /* timer or mouse button */
        if (++s->f >= WAIT_FRAMES || btn) { s->phase = CG_I1_FADEOUT; s->f = 0; }
        break;
    case CG_I1_FADEOUT:   /* every colour one step towards black */
        for (i = 0; i < 32; i++) s->pal[i] = dim(s->pal[i]);
        s->faded++;
        if (++s->f >= FADE_FRAMES) s->phase = CG_I1_DONE;
        break;
    }
}
