/* New Amiga version: intro 1, the Linel logo (intro1.S). The state and rules are the C core's (port/core/cg_intro1.c,
 * shared with the desktop, iOS and web apps); this file draws them.
 *
 * Display as the copper list on the shipped disk: DIW $3871..$16c8, DDF $30..$df (22 words = 352 px; the 1995 source has
 * $3881..$16c1 / $dc, which cuts the big L of the picture at the right), lines 56..262 = 207 rows of 5 planes. The
 * original showed a page of 512 x 230 (64-byte rows) through modulo 20, bitplane pointers 20 bytes into the rows: a bob
 * at x >= 352 ran off the end of a row into the hidden 20 bytes of the next one, one row lower, and came in at the left
 * edge: that is how Herby pushes the logo in from the left. Here the page is only what is shown (22 words x 207 rows)
 * and the bobs are clipped at word borders instead (i1_draw_bob: bob x - 512 = its x on the screen, one row lower;
 * words left of the screen are not drawn, a bob entirely outside is not drawn at all).
 * From line 263 a hires 1-plane bitmap shows the copyright line (Text() at Move(421, 10)), colour 1 changing per
 * line. The sparkle star is sprite 0. Herby (96 x 72) and the logo (176 x 50) are blitter bobs (cookie cut, one word
 * more for the shift); double-buffered here (the original restored saved backgrounds in a copper interrupt).
 * Mouse button or Esc / Space / Return: end the animation, or the wait after PRESENTS. */
#include "hw.h"
#include "gamedata.h"
#include "cg_intro1.h"

#define PWORDS 22                   /* words per page row: what the display fetches (DDF $30..$df) */
#define PW (2 * PWORDS)             /* page row in bytes */
#define PROWS 207                   /* rows shown: lines 56..262 (the copper switches to the copyright line at 263) */
#define PPL (PW * PROWS)            /* page plane */
#define PAGE0 MEM_I1_PAGES          /* two pages after the block (memmap.h) */
#define PAGE1 (MEM_I1_PAGES + 5 * PPL)
#define WORK 285                    /* after the copyright line (DIW ends at line 278) */
#define YPOS 10

static const cg_u8 *d1[I1_COUNT];
#define COP1_N 260
#define cop1 MEM_I1_COP            /* after the pages */
static cg_u16 *col_slot[32], *grad_slot[8], *bpl_slot[5];
#define spr_star MEM_I1_STAR           /* 2 + 2 x 25 + 2 words */

static const cg_u16 GRAD[8] = {0xdde, 0xcce, 0xaae, 0x99e, 0x88e, 0x66e, 0x44e, 0x22e};   /* lines 268..275 */

/* the state and rules: the C core (port/core/cg_intro1.c, shared with the desktop, iOS and web apps); this file draws */
static CgIntro1 s;

/* ---------------------------------------------------------------- drawing */
static cg_u8 *page[2];
static int back;                                  /* the page drawn this frame (shown from the next one) */
static struct { int on, x, y; } drawn[2][2];      /* per page: herby, logo as drawn there */

/* blitted part of a bob: bw words per row (the used columns + one for the shift), h rows, drawn from row r0 of the
 * bob's frame. Only that box is in the block (make_gamedata.py checks the used area: Herby columns 2..58, rows 9..61;
 * the logo columns 1..134, rows 4..45): a sheet row is bw words, a frame h rows. The full frames (7 x 72 + 12 x 50
 * words) did not fit one frame next to the 5-plane display. */
typedef struct { int bw, r0, h; } Blit;
static const Blit BLIT[2] = {{5, 9, 53}, {10, 4, 42}};
#define HERBY_FRAME (6 * 2 * 5 * 53)   /* bytes of a Herby frame in the block */

static int row44(int y) { return (y << 5) + (y << 3) + (y << 2); }   /* y * PW without a multiplication */

/* A bob of the original's x (352 at the start, only to the right: Herby to 563, the logo to 616) wrapped into the next
 * row, so on the screen it is at x - 512 (word x >> 4 - 32, shift x & 15) and one row lower. First visible word a, and
 * one past the last one. e <= a: nothing to draw. No clipping at the right: the bobs end at word 16 of 22 (a cut bob
 * would need a hidden word at the end of the row, as intro 2 has: the barrel shifter carries the last word's bits over
 * into the next row's first word). */
static int i1_words(const Blit *b, int x, int *a)
{
    int w0 = (x >> 4) - 32;
    *a = w0 < 0 ? 0 : w0;
    return w0 + b->bw;
}

/* cookie cut of a bob (5 planes + mask of b->bw words x b->h rows) at x, y into page pg: b->bw words of rows
 * r0.. (A/B modulo skips the words cut off on the left, BLTALWM = 0 for the shift word). Left of the screen: the words
 * that are off are skipped, and the blit starts at word -1 (the last word of the row above) with BLTAFWM = low s bits:
 * that word only passes its bits on into word 0 (s = the shift) and is written back as it was (A = 0: D = C). */
static void i1_draw_bob(cg_u8 *pg, const cg_u8 *src, const Blit *b, int x, int y)
{
    int p, s = x & 15, pb = b->bw * 2 * b->h, a, e = i1_words(b, x, &a), w0 = (x >> 4) - 32, w = b->bw, k = 0;
    cg_u16 fwm = 0xffff;
    cg_u8 *d;
    if (e <= a) return;                                  /* entirely outside */
    if (w0 < 0) { k = -1 - w0; w -= k; w0 = -1; fwm = (cg_u16)((1 << s) - 1); }
    d = pg + row44(y + b->r0 + 1) + 2 * w0;
    src += 2 * k;
    for (p = 0; p < 5; p++, d += PPL) {
        bwait();
        REG(BLTCON0) = (cg_u16)((s << 12) | 0x0fca); REG(BLTCON1) = (cg_u16)(s << 12);
        REG(BLTAFWM) = fwm; REG(BLTALWM) = 0;
        REG(BLTAMOD) = (cg_u16)(2 * (b->bw - w)); REG(BLTBMOD) = (cg_u16)(2 * (b->bw - w));
        REG(BLTCMOD) = (cg_u16)(PW - 2 * w); REG(BLTDMOD) = (cg_u16)(PW - 2 * w);
        bptr(BLTAPTH, src + 5 * pb); bptr(BLTBPTH, src + p * pb); bptr(BLTCPTH, d); bptr(BLTDPTH, d);
        REG(BLTSIZE) = (cg_u16)((b->h << 6) | w);
    }
}

/* the page under a bob back from the original picture (its visible words only; the picture in the block is page-shaped) */
static void i1_restore_bob(cg_u8 *pg, const Blit *b, int x, int y)
{
    int p, a, e = i1_words(b, x, &a), n = e - a, row = y + b->r0 + 1;
    cg_u32 o, so;
    const cg_u8 *sp;
    if (n <= 0) return;
    o = (cg_u32)(row44(row) + 2 * a); so = (cg_u32)(row44(row) + 2 * a);
    sp = d1[I1_PAGE] + so; pg += o;
    for (p = 0; p < 5; p++, sp += PPL, pg += PPL) {
        bwait();
        REG(BLTCON0) = 0x09f0; REG(BLTCON1) = 0; REG(BLTAFWM) = 0xffff; REG(BLTALWM) = 0xffff;
        REG(BLTAMOD) = (cg_u16)(PW - 2 * n); REG(BLTDMOD) = (cg_u16)(PW - 2 * n);
        bptr(BLTAPTH, sp); bptr(BLTDPTH, pg);
        REG(BLTSIZE) = (cg_u16)((b->h << 6) | n);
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
    i1_draw_bob(pg, d1[I1_HERBY] + s.herby.img * HERBY_FRAME, &BLIT[0], s.herby.x, s.herby.y);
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
    p = cmove(p, BPL1MOD, 0); p = cmove(p, BPL2MOD, 0);
    for (i = 0; i < 32; i++) { col_slot[i] = p + 1; p = cmove(p, COLOR00 + 2 * i, 0); }
    for (i = 0; i < 5; i++) { bpl_slot[i] = p + 1; p = cmove(p, BPL1PTH + 4 * i, 0); p = cmove(p, BPL1PTH + 4 * i + 2, 0); }
    p = cmove(p, BPLCON0, 0x5200);
    p[0] = 0xffdf; p[1] = 0xfffe; p += 2;            /* past line 255 */
    p[0] = 0x0721; p[1] = 0xfffe; p += 2;            /* line 263: hires, 1 plane, the copyright line */
    p = cmove(p, COLOR00, 0); p = cmove(p, COLOR01, 0); p = cmove(p, BPLCON0, 0x9200);
    p = cmove(p, BPL1MOD, 20); p = cmove(p, BPL2MOD, 20);   /* the copyright bitmap: 100-byte rows, 80 fetched */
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
        a = (cg_u32)(page[back] + i * PPL);
        bpl_slot[i][0] = (cg_u16)(a >> 16); bpl_slot[i][2] = (cg_u16)a;
    }
}

/* v2: LOADING. PLEASE WAIT (the game font, I1_LOADING) in the middle of a black screen: a copy of the text and a copper
 * list of its own in MEM_I1_LOAD, outside the music's memory (the unpacking overwrites the block) */
#define LOAD_TXT MEM_I1_LOAD
#define LOAD_COP ((cg_u16 *)(MEM_I1_LOAD + 512))
#define LOAD_COP_N 128
#define LOAD_Y 0x8c                 /* the first line of the text (10 lines) */
static void i1_loading(void)
{
    const cg_u8 *t = d1[I1_LOADING];
    cg_u16 *p = LOAD_COP;
    int i;
    for (i = 0; i < 40 * 10; i++) LOAD_TXT[i] = t[i];
    for (i = 0; i < 8; i++) {
        p = cmove(p, SPR0PTH + 4 * i, (cg_u16)((cg_u32)spr_null >> 16)); p = cmove(p, SPR0PTH + 4 * i + 2, (cg_u16)(cg_u32)spr_null);
    }
    p = cmove(p, DIWSTRT, 0x2c81); p = cmove(p, DIWSTOP, 0x2cc1); p = cmove(p, DDFSTRT, 0x38); p = cmove(p, DDFSTOP, 0xd0);
    p = cmove(p, BPLCON1, 0); p = cmove(p, BPLCON2, 0); p = cmove(p, BPL1MOD, 0);
    p = cmove(p, BPLCON0, 0x0200); p = cmove(p, COLOR00, 0); p = cmove(p, COLOR01, 0x0aaf);
    p[0] = (cg_u16)((LOAD_Y << 8) | 0x21); p[1] = 0xfffe; p += 2;   /* lores, 1 plane: the text */
    p = cmove(p, BPL1PTH, (cg_u16)((cg_u32)LOAD_TXT >> 16)); p = cmove(p, BPL1PTH + 2, (cg_u16)(cg_u32)LOAD_TXT);
    p = cmove(p, BPLCON0, 0x1200);
    p[0] = (cg_u16)(((LOAD_Y + 10) << 8) | 0x21); p[1] = 0xfffe; p += 2;
    p = cmove(p, BPLCON0, 0x0200);
    COP_END(p, LOAD_COP, LOAD_COP_N);
    set_copper(LOAD_COP);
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
    boot_screen_end();   /* v2: the loading screen stays until the copper list below replaces it */
    page[0] = PAGE0; page[1] = PAGE1;
    for (k = 0; k < 2; k++) {   /* both pages: the picture (the 22 words and 207 rows shown) */
        for (i = 0; i < 5; i++) {
            bwait();
            REG(BLTCON0) = 0x09f0; REG(BLTCON1) = 0; REG(BLTAFWM) = 0xffff; REG(BLTALWM) = 0xffff;
            REG(BLTAMOD) = 0; REG(BLTDMOD) = 0;
            bptr(BLTAPTH, d1[I1_PAGE] + i * PPL); bptr(BLTDPTH, page[k] + i * PPL);
            REG(BLTSIZE) = (cg_u16)((PROWS << 6) | PWORDS);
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
    music_preload();   /* intro 2's music is read in the background (own loader) while this intro plays; intro2_run unpacks it */
    disk_idle();       /* (the motor runs on from the block for the background load; it stays on after it for intro 2's
                          block, intro2_run switches it off) */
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
        music_preload_poll();   /* one sector or one track scan, at most about 3 ms */
        if (s.phase == CG_I1_MAIN) timing_end(&TIMING[0], n0);   /* the animation (Herby and the logo move) */
#ifdef PROFILE   /* emulator tests: the state per frame */
        *(volatile cg_u32 *)0x100 += 1; *(volatile cg_u32 *)0x104 = (cg_u32)s.phase; *(volatile cg_u32 *)0x108 = (cg_u32)s.cnt;
#endif
    }
    wait_line(WORK);
    /* v2 (René 2026-12-22): intro 2 needs the music, so it is in memory when this intro returns. Its unpacking overwrites
     * this intro's block and pages (MUSIC $24000..$3F800): a black screen, or the loading text while the background
     * load still reads (a click ended the intro early); intro 2's music_load then finds it there */
    if (music_preload_busy()) i1_loading(); else screen_black();
    music_load();
}
