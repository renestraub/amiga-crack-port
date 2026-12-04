/* New Amiga version: intro 1, the Linel logo (intro1.S; logic of port/rust/crack-core/src/intro1.rs).
 *
 * Display as the copper list on the shipped disk: a page of 512 x 230 (64-byte rows), 5 planes, shown through DIW
 * $3871..$16c8 with DDF $30..$df and modulo 20 (the 1995 source has $3881..$16c1 / $dc, which cuts the big L of the
 * picture at the right); the bitplane pointers sit 20 bytes into the rows, so a bob at x >= 352 runs off
 * the end of a row and enters at the left edge of the next one: that is how Herby pushes the logo in from the left.
 * From line 263 a hires 1-plane bitmap shows the copyright line (Text() at Move(421, 10)), colour 1 changing per
 * line. The sparkle star is sprite 0. Herby (96 x 72) and the logo (176 x 50) are blitter bobs (cookie cut, one word
 * more for the shift); double-buffered here (the original restored saved backgrounds in a copper interrupt).
 * Mouse button or Esc / Space / Return: end the animation, or the wait after PRESENTS. */
#include "hw.h"
#include "gamedata.h"

#define PW 64                       /* page row */
#define PROWS 232                   /* 230 + 2 spare rows for the wrapped bobs */
#define PPL (PW * PROWS)            /* page plane */
#define PAGE0 ((cg_u8 *)0x53000)    /* two pages after the block ($2a000 + 165,940), up to $77400 */
#define PAGE1 ((cg_u8 *)(0x53000 + 5 * PPL))
#define WORK 285                    /* after the copyright line (DIW ends at line 278) */
#define YPOS 10

static const cg_u8 *d1[I1_COUNT];
#define COP1_N 260
#define cop1 ((cg_u16 *)0x77400)   /* after the pages */
static cg_u16 *col_slot[32], *grad_slot[8], *bpl_slot[5];
#define spr_star ((cg_u16 *)0x77620)   /* 2 + 2 x 25 + 2 words */

static const cg_u16 COLORMAP[16] = {0x000, 0xEBA, 0xDA9, 0xC98, 0xB87, 0xA76, 0x965, 0x854, 0x754, 0x643, 0x532, 0x421,
                                    0x321, 0x8c8, 0x6a6, 0x484};
static const cg_u16 TAIL[5] = {0xeef, 0xddf, 0xccf, 0xbbf, 0xfff};
static const cg_u16 GRAD[8] = {0xdde, 0xcce, 0xaae, 0x99e, 0x88e, 0x66e, 0x44e, 0x22e};   /* lines 268..275 */
static const cg_u8 STLIST[9] = {7, 6, 5, 4, 3, 2, 2, 1, 0};
/* deviations of the ports (René 2026-11-24): shorter wait after PRESENTS, fade-out to black incl. the copyright line */
#define DELAY_FRAMES 25
#define WAIT_FRAMES 50
#define FADE_FRAMES 16

enum { FADE, MAIN, PRESENTS, DELAY, WAIT, FADEOUT, DONE };

typedef struct { int x, y, img, anim_idx, anim_cnt, anim, mv, pause_cnt; } Bob;
static Bob herby, logo;
static cg_u16 pal[32];
static int phase, f, cnt, star_next, faded, star_on, star_x, star_y, star_str, star_cnt, star_cur;
static cg_s8 anim_seq[5 * 13 + 13];
static int nseq;

static void i1_new_bobs(void)
{
    herby.x = 352; herby.y = YPOS; herby.img = 0; herby.anim_idx = 0; herby.anim_cnt = 0; herby.anim = 1; herby.mv = 0;
    herby.pause_cnt = 0;
    logo = herby; logo.img = 16; logo.anim = 0;
}

/* MoveBobs, speed 1: herby = pause 53, then to (563, 10); logo = to (616, 10) */
static void i1_move_bob(Bob *b, int is_herby)
{
    int tx = is_herby ? 547 - 16 + 32 : 632 - 16;
    if (is_herby && b->mv == 0) { b->pause_cnt = 53; b->mv = 1; }
    if (b->pause_cnt > 0) { b->pause_cnt--; return; }
    if (b->mv > (is_herby ? 1 : 0)) return;
    if (b->x == tx && b->y == YPOS) { b->mv++; return; }
    b->x += tx > b->x ? 1 : tx < b->x ? -1 : 0;
    b->y += YPOS > b->y ? 1 : YPOS < b->y ? -1 : 0;
    if (b->x == tx && b->y == YPOS) b->mv++;
}

static void i1_anim_bob(Bob *b)
{
    if (!b->anim || ++b->anim_cnt != 4) return;
    b->anim_cnt = 0;
    for (;;) {
        int v;
        if (b->anim_idx >= nseq) return;
        v = anim_seq[b->anim_idx];
        if (v == -3) return;
        if (v == -1) { b->anim_idx = 0; continue; }
        b->img = v; b->anim_idx++;
        return;
    }
}

/* ---------------------------------------------------------------- drawing */
static cg_u8 *page[2];
static int back;                                  /* the page drawn this frame (shown from the next one) */
static struct { int on, x, y; } drawn[2][2];      /* per page: herby, logo as drawn there */

/* blitted part of a bob: sheet row nw words; bw words per row (the used columns + one for the shift), rows r0..r0+h-1.
 * Only the used area (make_gamedata.py checks it): Herby columns 2..58, rows 9..61; the logo columns 1..134, rows
 * 4..45. The full frames (7 x 72 + 12 x 50 words) did not fit one frame next to the 5-plane display. */
typedef struct { int nw, bw, r0, h, fh; } Blit;
static const Blit BLIT[2] = {{6, 5, 9, 53, 72}, {11, 10, 4, 42, 50}};

static cg_u32 i1_bob_off(int x, int y) { return (cg_u32)(y * PW + 20 + ((x >> 4) << 1)); }   /* page+20: x 0 */

/* cookie cut of a bob (5 planes + mask of b->nw words x b->fh rows) at x, y into page pg: b->bw words of rows
 * r0.. (A/B modulo skips the rest of the sheet row, BLTALWM = 0 for the shift word), the destination runs on
 * linearly (wrap to the next row) */
static void i1_draw_bob(cg_u8 *pg, const cg_u8 *src, const Blit *b, int x, int y)
{
    int p, s = x & 15, pb = b->nw * 2 * b->fh, m = 2 * (b->nw - b->bw);
    cg_u8 *d = pg + i1_bob_off(x, y + b->r0);
    src += b->r0 * 2 * b->nw;
    for (p = 0; p < 5; p++, d += PPL) {
        bwait();
        REG(BLTCON0) = (cg_u16)((s << 12) | 0x0fca); REG(BLTCON1) = (cg_u16)(s << 12);
        REG(BLTAFWM) = 0xffff; REG(BLTALWM) = 0;
        REG(BLTAMOD) = (cg_u16)m; REG(BLTBMOD) = (cg_u16)m;
        REG(BLTCMOD) = (cg_u16)(PW - 2 * b->bw); REG(BLTDMOD) = (cg_u16)(PW - 2 * b->bw);
        bptr(BLTAPTH, src + 5 * pb); bptr(BLTBPTH, src + p * pb); bptr(BLTCPTH, d); bptr(BLTDPTH, d);
        REG(BLTSIZE) = (cg_u16)((b->h << 6) | b->bw);
    }
}

/* the page under a bob back from the original picture (same linear offsets; the 2 spare rows stay as they are) */
static void i1_restore_bob(cg_u8 *pg, const Blit *b, int x, int y)
{
    int p;
    cg_u32 o = i1_bob_off(x, y + b->r0);
    for (p = 0; p < 5; p++) {
        bwait();
        REG(BLTCON0) = 0x09f0; REG(BLTCON1) = 0; REG(BLTAFWM) = 0xffff; REG(BLTALWM) = 0xffff;
        REG(BLTAMOD) = (cg_u16)(PW - 2 * b->bw); REG(BLTDMOD) = (cg_u16)(PW - 2 * b->bw);
        bptr(BLTAPTH, d1[I1_PAGE] + p * (PW * 230) + o); bptr(BLTDPTH, pg + p * PPL + o);
        REG(BLTSIZE) = (cg_u16)((b->h << 6) | b->bw);
    }
}

static void i1_draw_page(void)
{
    cg_u8 *pg = page[back];
    int k;
    for (k = 0; k < 2; k++)
        if (drawn[back][k].on) i1_restore_bob(pg, &BLIT[k], drawn[back][k].x, drawn[back][k].y);
    drawn[back][0].on = drawn[back][1].on = 0;
    if (phase == FADE) return;   /* the bobs appear with the main phase and stay (frozen) afterwards */
    i1_draw_bob(pg, d1[I1_HERBY] + herby.img * 5184, &BLIT[0], herby.x, herby.y);
    drawn[back][0].on = 1; drawn[back][0].x = herby.x; drawn[back][0].y = herby.y;
    i1_draw_bob(pg, d1[I1_LOGO], &BLIT[1], logo.x, logo.y);
    drawn[back][1].on = 1; drawn[back][1].x = logo.x; drawn[back][1].y = logo.y;
}

static void i1_build_copper(void)
{
    cg_u16 *p = cop1;
    int i;
    for (i = 0; i < 8; i++) {
        cg_u32 a = (cg_u32)(i == 0 ? spr_star : spr_null);
        p = cmove(p, SPR0PTH + 4 * i, (cg_u16)(a >> 16)); p = cmove(p, SPR0PTH + 4 * i + 2, (cg_u16)a);
    }
    p = cmove(p, DIWSTRT, 0x3871); p = cmove(p, DIWSTOP, 0x16c8); p = cmove(p, BPLCON2, 0x24);
    p = cmove(p, DDFSTRT, 0x30); p = cmove(p, DDFSTOP, 0xdf); p = cmove(p, BPLCON1, 0);
    p = cmove(p, BPL1MOD, 20); p = cmove(p, BPL2MOD, 20);
    for (i = 0; i < 32; i++) { col_slot[i] = p + 1; p = cmove(p, COLOR00 + 2 * i, 0); }
    for (i = 0; i < 5; i++) { bpl_slot[i] = p + 1; p = cmove(p, BPL1PTH + 4 * i, 0); p = cmove(p, BPL1PTH + 4 * i + 2, 0); }
    p = cmove(p, BPLCON0, 0x5200);
    p[0] = 0xffdf; p[1] = 0xfffe; p += 2;            /* past line 255 */
    p[0] = 0x0721; p[1] = 0xfffe; p += 2;            /* line 263: hires, 1 plane, the copyright line */
    p = cmove(p, COLOR00, 0); p = cmove(p, COLOR01, 0); p = cmove(p, BPLCON0, 0x9200);
    p[0] = 0x0821; p[1] = 0xfffe; p += 2;
    p = cmove(p, BPL1PTH, (cg_u16)((cg_u32)d1[I1_TEXT] >> 16)); p = cmove(p, BPL1PTH + 2, (cg_u16)(cg_u32)d1[I1_TEXT]);
    p = cmove(p, DDFSTRT, 0x3c); p = cmove(p, DDFSTOP, 0xd4);
    for (i = 0; i < 8; i++) {                         /* colour 1 per line: glyph rows 4..11 = lines 268..275 */
        p[0] = (cg_u16)(((0x0c + i) << 8) | 0x21); p[1] = 0xfffe; p += 2;
        grad_slot[i] = p + 1; p = cmove(p, COLOR01, 0);
    }
    COP_END(p, cop1, COP1_N);
}

static cg_u16 i1_dim(cg_u16 v, int k)   /* every channel k steps darker */
{
    int r = ((v >> 8) & 15) - k, g = ((v >> 4) & 15) - k, b = (v & 15) - k;
    return (cg_u16)(((r < 0 ? 0 : r) << 8) | ((g < 0 ? 0 : g) << 4) | (b < 0 ? 0 : b));
}

static void i1_show(void)   /* palette, copyright colours, the page drawn last, the star */
{
    int i;
    cg_u32 a;
    for (i = 0; i < 32; i++) *col_slot[i] = pal[i];
    for (i = 0; i < 8; i++) *grad_slot[i] = i1_dim(GRAD[i], faded);
    for (i = 0; i < 5; i++) {
        a = (cg_u32)(page[back] + i * PPL + 20);
        bpl_slot[i][0] = (cg_u16)(a >> 16); bpl_slot[i][2] = (cg_u16)a;
    }
}

static void i1_set_star(void)
{
    const cg_u16 *st = (const cg_u16 *)(d1[I1_TABLES] + 2 * (15 * 8 + 10 * 3 + 1 + 3 * 9));
    int r;
    if (!star_on || star_cur == 0) { spr_star[0] = 0; spr_star[1] = 0; return; }
    st += 25 * STLIST[star_cur];
    for (r = 0; r < 25; r++) { spr_star[2 + 2 * r] = st[r]; spr_star[3 + 2 * r] = st[r]; }   /* colour 3 = 19 */
    spr_star[52] = 0; spr_star[53] = 0;
    spr_star[0] = (cg_u16)((star_y << 8) | (star_x & 255));   /* as VBlankInt: VSTART y, HSTART x, VSTOP y + 24 */
    spr_star[1] = (cg_u16)(((star_y + 24) & 255) << 8);
}

/* one 50 Hz frame (intro1.rs step) */
static void i1_step(int btn)
{
    const cg_u16 *o1 = (const cg_u16 *)d1[I1_TABLES], *c5 = o1 + 15 * 8, *stars = c5 + 10 * 3;
    int i, nstars = stars[0];
    stars++;
    switch (phase) {
    case FADE:   /* 15 x (WaitTOF, WaitTOF, copy 8 colours) */
        f++;
        if ((f & 1) == 0 && f / 2 - 1 < 15) for (i = 0; i < 8; i++) pal[16 + i] = o1[(f / 2 - 1) * 8 + i];
        if (f >= 30) { phase = MAIN; cnt = 0; }
        break;
    case MAIN:   /* VBlankInt */
        cnt++;
        if (star_next < nstars && stars[3 * star_next] <= cnt) {
            star_on = 1; star_x = stars[3 * star_next + 1]; star_y = stars[3 * star_next + 2];
            star_str = 1; star_cnt = 0; star_cur = 0;
            star_next++;
        }
        if (star_on && star_str) {
            star_cur = star_str;
            if (++star_cnt == 2) {
                star_cnt = 0;
                if (++star_str == 9) { star_str = 0; star_cur = 0; }
            }
        }
        if (cnt >= 332 || btn) { phase = PRESENTS; f = 0; return; }
        i1_anim_bob(&herby);
        i1_move_bob(&herby, 1);
        i1_move_bob(&logo, 0);
        break;
    case PRESENTS:   /* FadeInLogo: 10 steps */
        if (f < 10) { pal[24] = c5[3 * f]; pal[25] = c5[3 * f + 1]; pal[26] = c5[3 * f + 2]; }
        if (++f >= 10) { phase = DELAY; f = 0; }
        break;
    case DELAY:
        if (++f >= DELAY_FRAMES) { phase = WAIT; f = 0; }
        break;
    case WAIT:
        if (++f >= WAIT_FRAMES || btn) { phase = FADEOUT; f = 0; }
        break;
    case FADEOUT:   /* every colour one step towards black */
        for (i = 0; i < 32; i++) pal[i] = i1_dim(pal[i], 1);
        faded++;
        if (++f >= FADE_FRAMES) phase = DONE;
        break;
    }
}

void intro1_run(void)
{
    int i, k, lmb, clicked;
    music_gone();
    if (load_block(DATA, INTRO1_DISK, d1, I1_COUNT)) halt(0xf00);
    page[0] = PAGE0; page[1] = PAGE1;
    for (k = 0; k < 2; k++) {   /* both pages: the picture (the 2 spare rows cleared) */
        for (i = 0; i < 5; i++) {
            bwait();
            REG(BLTCON0) = 0x09f0; REG(BLTCON1) = 0; REG(BLTAFWM) = 0xffff; REG(BLTALWM) = 0xffff;
            REG(BLTAMOD) = 0; REG(BLTDMOD) = 0;
            bptr(BLTAPTH, d1[I1_PAGE] + i * (PW * 230)); bptr(BLTDPTH, page[k] + i * PPL);
            REG(BLTSIZE) = (cg_u16)((230 << 6) | (PW / 2));
            blit_clear(page[k] + i * PPL + 230 * PW, 2, PW / 2, 0);
        }
        drawn[k][0].on = drawn[k][1].on = 0;
    }
    nseq = 0;
    for (k = 0; k < 5; k++) for (i = 0; i <= 12; i++) anim_seq[nseq++] = (cg_s8)i;
    {   static const cg_s8 TAILSEQ[13] = {0, 13, 13, 14, 14, 15, 15, 14, 14, 13, 13, 1, -3};
        for (i = 0; i < 13; i++) anim_seq[nseq++] = TAILSEQ[i]; }
    for (i = 0; i < 16; i++) pal[i] = COLORMAP[i];
    for (i = 16; i < 24; i++) pal[i] = 0x222;
    for (i = 24; i < 27; i++) pal[i] = 0x000;   /* PRESENTS invisible until FadeInLogo */
    for (i = 0; i < 5; i++) pal[27 + i] = TAIL[i];
    i1_new_bobs();
    phase = FADE; f = 0; cnt = 0; star_next = 0; faded = 0; star_on = 0; star_cur = 0;
    back = 0;
    i1_build_copper();
    i1_show();
    i1_set_star();
    bwait();
    wait_line(WORK);
    set_copper(cop1);
    lmb = mouse_left();
    clicked = 0;
    TIMING[0].max = TIMING[0].over = 0; TIMING[0].frames = TIMING[0].sum = 0;
    wait_frame(WORK);
    while (phase != DONE) {
        int l, n, n0, key = 0;
        n = n0 = wait_frame(WORK);   /* frames since the last pass (2 when the drawing overran one) */
        bwait();
        i1_show();                 /* the page drawn last frame becomes visible with the next frame */
        i1_set_star();
        back ^= 1;
        while ((k = read_key()) >= 0) if (k == 0x45 || k == 0x40 || k == 0x44 || k == 0x43) key = 1;   /* as a click */
        l = mouse_left();
        clicked = key || (l && !lmb);
        lmb = l;
        i1_step(l || clicked);
        while (--n > 0 && phase != DONE) i1_step(l);   /* catch up: the same speed as the original */
        i1_draw_page();
        if (phase == MAIN) timing_end(&TIMING[0], n0);   /* the animation (Herby and the logo move) */
#ifdef PROFILE   /* emulator tests: the state per frame */
        *(volatile cg_u32 *)0x100 += 1; *(volatile cg_u32 *)0x104 = (cg_u32)phase; *(volatile cg_u32 *)0x108 = (cg_u32)cnt;
#endif
    }
    wait_line(WORK);
}
