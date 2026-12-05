/* New Amiga version: intro 1, the Linel logo (intro1.S). The state and rules are the C core's (port/core/cg_intro1.c,
 * shared with the desktop, iOS and web apps); this file draws them.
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
#include "cg_intro1.h"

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

static const cg_u16 GRAD[8] = {0xdde, 0xcce, 0xaae, 0x99e, 0x88e, 0x66e, 0x44e, 0x22e};   /* lines 268..275 */

/* the state and rules: the C core (port/core/cg_intro1.c, shared with the desktop, iOS and web apps); this file draws */
static CgIntro1 s;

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
    if (s.phase == CG_I1_FADE) return;   /* the bobs appear with the main phase and stay (frozen) afterwards */
    i1_draw_bob(pg, d1[I1_HERBY] + s.herby.img * 5184, &BLIT[0], s.herby.x, s.herby.y);
    drawn[back][0].on = 1; drawn[back][0].x = s.herby.x; drawn[back][0].y = s.herby.y;
    i1_draw_bob(pg, d1[I1_LOGO], &BLIT[1], s.logo.x, s.logo.y);
    drawn[back][1].on = 1; drawn[back][1].x = s.logo.x; drawn[back][1].y = s.logo.y;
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
    for (i = 0; i < 32; i++) *col_slot[i] = s.pal[i];
    for (i = 0; i < 8; i++) *grad_slot[i] = i1_dim(GRAD[i], s.faded);
    for (i = 0; i < 5; i++) {
        a = (cg_u32)(page[back] + i * PPL + 20);
        bpl_slot[i][0] = (cg_u16)(a >> 16); bpl_slot[i][2] = (cg_u16)a;
    }
}

static void i1_set_star(void)
{
    const cg_u16 *st = (const cg_u16 *)cg_intro1_star(&s);   /* the pattern shown (big-endian words = native here) */
    int r;
    if (!st) { spr_star[0] = 0; spr_star[1] = 0; return; }
    for (r = 0; r < 25; r++) { spr_star[2 + 2 * r] = st[r]; spr_star[3 + 2 * r] = st[r]; }   /* colour 3 = 19 */
    spr_star[52] = 0; spr_star[53] = 0;
    spr_star[0] = (cg_u16)((s.star_y << 8) | (s.star_x & 255));   /* as VBlankInt: VSTART y, HSTART x, VSTOP y + 24 */
    spr_star[1] = (cg_u16)(((s.star_y + 24) & 255) << 8);
}

void intro1_run(void)
{
    int i, k;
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
    cg_intro1_init(&s, d1[I1_TABLES]);
    back = 0;
    i1_build_copper();
    i1_show();
    i1_set_star();
    bwait();
    wait_line(WORK);
    set_copper(cop1);
    TIMING[0].max = TIMING[0].over = 0; TIMING[0].frames = TIMING[0].sum = 0;
    wait_frame(WORK);
    while (s.phase != CG_I1_DONE) {
        int l, n, n0, key = 0;
        n = n0 = wait_frame(WORK);   /* frames since the last pass (2 when the drawing overran one) */
        bwait();
        i1_show();                 /* the page drawn last frame becomes visible with the next frame */
        i1_set_star();
        back ^= 1;
        while ((k = read_key()) >= 0) if (k == 0x45 || k == 0x40 || k == 0x44 || k == 0x43) key = 1;   /* as a click */
        l = mouse_left();
        cg_intro1_button(&s, l);
        if (key) cg_intro1_click(&s);
        cg_intro1_step(&s);
        while (--n > 0 && s.phase != CG_I1_DONE) { cg_intro1_button(&s, l); cg_intro1_step(&s); }   /* catch up: the original's speed */
        i1_draw_page();
        if (s.phase == CG_I1_MAIN) timing_end(&TIMING[0], n0);   /* the animation (Herby and the logo move) */
#ifdef PROFILE   /* emulator tests: the state per frame */
        *(volatile cg_u32 *)0x100 += 1; *(volatile cg_u32 *)0x104 = (cg_u32)s.phase; *(volatile cg_u32 *)0x108 = (cg_u32)s.cnt;
#endif
    }
    wait_line(WORK);
}
