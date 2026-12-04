/* New Amiga version: intro 2, Herby Stone carves the logo (intro2.S; logic of port/rust/crack-core/src/intro2.rs).
 *
 * Display as the original: pages of 48-byte rows (384 px), shown from byte 8 with modulo 8 (DIW $3881..$14c1,
 * DDF $38..$d0), so a bob at x >= 320 runs into the hidden margin and enters at the left edge of the next row.
 * Double-buffered. Copper: COLOR00 $222 from line $38, the sky gradient in COLOR29, COLOR31 $950 from line $76
 * (scroller letters), from line 263 a hires 1-plane bitmap with the copyright line (colour 1 per line).
 * Herbies: 64 x 72 blitter bobs (cookie cut, 4 words, the shifted-out bits dropped as in intro2.rs), clipped at
 * page row 209 (the lores picture ends at row 207). The vine is sprite 4 (3 px, colours 25-27). The scroller runs
 * from counter 900 in a 160 x 20 buffer, shown through the oval mask with the original's shift of 15.
 * Music: the original player (Music, at $20000): song A from counter 466, song B from 1051, ticked at 50 Hz.
 * Left mouse button: fade out (as in the original main loop). */
#include "hw.h"
#include "gamedata.h"

#define PW 48                       /* page row */
#define PROWS 210                   /* rows 0..209 (bobs are clipped there) */
#define PPL (PW * PROWS)
#define BG_W 40                     /* the picture in the block: 40-byte rows, 230 rows */
#define BG_PL (BG_W * 230)
#define I2DATA ((cg_u8 *)0x3fc80)   /* the block (105,040 bytes) up to $59550 */
#define PAGE0 ((cg_u8 *)0x5f000)    /* two pages up to $77a00 */
#define PAGE1 ((cg_u8 *)(0x5f000 + 5 * PPL))
#define WORK 285                    /* after the copyright line (DIW ends at line 276) */
#define VR 208                      /* lores rows shown */

static const cg_u8 *d2[I2_COUNT];
#define COP2_N 300
#define cop2 ((cg_u16 *)0x3f800)   /* after the music ($24000..$3f800; its relocation table lay here) */
static cg_u16 *col_slot[32], *grad_slot[9], *bpl_slot[5], *c0_slot, *c29_slot[13], *c31_slot;
#define spr_vine ((cg_u16 *)0x3fa80)   /* 2 + 2 x 120 + 2 words */
#define sbuf ((cg_u8 *)0x5e800)     /* scroller: 160 x 20, 5 planes of 20-byte rows, after the block */
static const cg_u8 S_ORDER[36] = {1, 34, 2, 33, 4, 31, 6, 29, 8, 27, 10, 25, 12, 23, 14, 21, 16, 19, 18, 17, 20, 15, 22,
                                  13, 24, 11, 26, 9, 28, 7, 30, 5, 32, 3, 34, 1};
static const cg_u16 GRAD[9] = {0xeee, 0xdde, 0xcce, 0xbbe, 0xaae, 0x99e, 0x77e, 0x55e, 0x33e};   /* lines 267..275 */

enum { BOOT, REVEAL, MAIN, FADE, DONE };

typedef struct { int x, y, img, speed, sc, ao, pi, pause, mc, n; const cg_s16 *seq, *mv; int nseq, nmv; } Bob;
static Bob list[3], bob4;
static int nlist, bob4_in_list;
static int phase, pf, counter, stone_k, timer, tcnt, tp, vine_on, vine_d0, vine_stop;
static struct { int x, y, img; } snap[3];
static int nsnap;

static void i2_mk_bob(Bob *b, int n, int x, int y, int img)
{
    const cg_s16 *a = (const cg_s16 *)d2[I2_ANIM];
    int k;
    b->x = x; b->y = y; b->img = img; b->speed = n == 4 ? 0 : 4; b->sc = 0; b->ao = 0; b->pi = 0; b->pause = 0;
    b->mc = 0; b->n = n; b->seq = 0; b->nseq = 0;
    for (k = 1; k <= 3; k++) { if (k == n) { b->nseq = a[0]; b->seq = a + 1; } a += 1 + a[0]; }
    for (k = 1; k <= 4; k++) { if (k == n) { b->nmv = a[0]; b->mv = a + 1; } a += 1 + a[0]; }
}

static void i2_move_bob(Bob *b)
{
    const cg_s16 *m = b->mv;
    int w0, w1;
    if (++b->mc != 1) return;
    b->mc = 0;   /* MoveSpeed 1 */
    if (b->pi + 1 >= b->nmv) return;
    w0 = m[b->pi]; w1 = m[b->pi + 1];
    if (w0 == 0 && w1 == 0) return;
    if (w0 == -2) { b->x = w1; b->y = m[b->pi + 2]; b->pi += 3; return; }
    if (w0 == -1) { b->pi += 2; b->pause = w1; }
    if (b->pause) { b->pause--; return; }
    if (w0 == b->x && w1 == b->y) b->pi += 2;
    if (w0 != b->x) b->x += w0 > b->x ? 1 : -1;
    if (w1 != b->y) b->y += w1 > b->y ? 1 : -1;
}

static void i2_anim_bob(Bob *b)
{
    if (++b->sc != b->speed) return;
    b->sc = 0;
    if (!b->seq) return;
    for (;;) {
        int i = b->ao >> 1, d;
        if (i >= b->nseq || b->seq[i] == -1) { b->ao = 0; continue; }
        d = b->seq[i];
        if (d == -3) return;
        b->img = d; b->ao += 2;
        return;
    }
}

/* ---------------------------------------------------------------- drawing */
static cg_u8 *page[2];
static int back;
static struct { int on, x, y, img; } drawn[2][3];
static int stone_rows[36], nstone, page_stone[2];   /* stone rows in the picture, and how many each page has */
static int scroll_on[2];
static int cleaned;                               /* bobs and scroller removed for the fade */

/* blitter copy of words c0..c1 (page columns 4..23 = the visible ones), rows r0..r1-1, from the picture */
static void i2_restore_seg(cg_u8 *pg, int r0, int r1, int c0, int c1)
{
    int p, nw;
    if (c0 < 4) c0 = 4;
    if (r1 > 230) r1 = 230;
    if (r1 > PROWS) r1 = PROWS;
    nw = c1 - c0 + 1;
    if (nw <= 0 || r1 <= r0) return;
    {   const cg_u8 *s = d2[I2_BG] + r0 * BG_W + 2 * (c0 - 4);
        cg_u8 *d = pg + r0 * PW + 2 * c0;
        cg_u16 size = (cg_u16)(((r1 - r0) << 6) | nw);
        bwait();
        REG(BLTCON0) = 0x09f0; REG(BLTCON1) = 0; REG(BLTAFWM) = 0xffff; REG(BLTALWM) = 0xffff;
        REG(BLTAMOD) = (cg_u16)(BG_W - 2 * nw); REG(BLTDMOD) = (cg_u16)(PW - 2 * nw);
        for (p = 0; p < 5; p++, s += BG_PL, d += PPL) {   /* the other registers stay */
            if (p) bwait();
            bptr(BLTAPTH, s); bptr(BLTDPTH, d);
            REG(BLTSIZE) = size;
        }
    }
}

/* where a bob lies: page row r and word column c (0..23) of its first word (page + 8 + y * 48 + (x >> 4) * 2, the
 * row running on into the next), and the rows it covers (clipped at row 209) */
static void i2_bob_pos(int x, int y, int *r, int *c)
{
    int w = 4 + (x >> 4);
    *r = y;
    while (w >= 24) { w -= 24; (*r)++; }
    *c = w;
}
static int i2_bob_rows(int r, int n) { int h = PROWS - 1 - r; return h > n ? n : h; }

/* Herby's frames are stored as their used box only (make_gamedata.py trimmed_sheet): 25 x 84 KB -> 48 KB */
typedef struct { cg_u16 c0, nw, r0, nr; cg_u32 off; } BobBox;   /* first word, words, first row, rows; data offset */
#define BOXES ((const BobBox *)d2[I2_BOBS])
#define BOBDATA (d2[I2_BOBS] + 25 * sizeof(BobBox))

/* the box of frame img at (x, y): page row r, word column c of its first word, h rows (clipped) */
static int i2_box_pos(const BobBox *bx, int x, int y, int *r, int *c)
{
    i2_bob_pos(x + 16 * bx->c0, y + bx->r0, r, c);
    return i2_bob_rows(*r, bx->nr);
}

static void i2_restore_bob(cg_u8 *pg, int x, int y, int img)   /* the box + the word of the shift */
{
    const BobBox *bx = &BOXES[img];
    int r, c, h = i2_box_pos(bx, x, y, &r, &c), e = c + bx->nw;
    if (h <= 0) return;
    if (e <= 23) i2_restore_seg(pg, r, r + h, c, e);
    else { i2_restore_seg(pg, r, r + h, c, 23); i2_restore_seg(pg, r + 1, r + 1 + h, 0, e - 24); }
}

/* cookie cut of the box, one word wider for the shift: A / B modulo -2 (the extra word reads the next row's first
 * word), BLTALWM 0 (the mask of that word cleared); the frames end 16 px before the frame width (checked by the
 * generator), so nothing is shifted beyond 64 px, as with the full frames */
static void i2_draw_bob(cg_u8 *pg, int x, int y, int img)
{
    const BobBox *bx = &BOXES[img];
    int p, s = x & 15, r, c, h = i2_box_pos(bx, x, y, &r, &c), nw = bx->nw, pl = 2 * nw * bx->nr;
    if (h <= 0) return;
    {   cg_u8 *d = pg + r * PW + 2 * c;
        const cg_u8 *fb = BOBDATA + bx->off, *mk = fb + 5 * pl;   /* the mask after the 5 planes */
        cg_u16 size = (cg_u16)((h << 6) | (nw + 1));
        bwait();
        REG(BLTCON0) = (cg_u16)((s << 12) | 0x0fca); REG(BLTCON1) = (cg_u16)(s << 12);
        REG(BLTAFWM) = 0xffff; REG(BLTALWM) = 0;
        REG(BLTAMOD) = 0xfffe; REG(BLTBMOD) = 0xfffe;
        REG(BLTCMOD) = (cg_u16)(PW - 2 * (nw + 1)); REG(BLTDMOD) = (cg_u16)(PW - 2 * (nw + 1));
        for (p = 0; p < 5; p++, fb += pl, d += PPL) {
            if (p) bwait();
            bptr(BLTAPTH, mk); bptr(BLTBPTH, fb); bptr(BLTCPTH, d); bptr(BLTDPTH, d);
            REG(BLTSIZE) = size;
        }
    }
}

/* one row of n words in all 5 planes with one blit: the planes are the blit's 5 rows (plane strides as modulo) */
static void i2_copy5(const cg_u8 *s, int sstride, cg_u8 *d, int dstride, int n)
{
    bwait();
    REG(BLTCON0) = 0x09f0; REG(BLTCON1) = 0; REG(BLTAFWM) = 0xffff; REG(BLTALWM) = 0xffff;
    REG(BLTAMOD) = (cg_u16)(sstride - 2 * n); REG(BLTDMOD) = (cg_u16)(dstride - 2 * n);
    bptr(BLTAPTH, s); bptr(BLTDPTH, d);
    REG(BLTSIZE) = (cg_u16)((5 << 6) | n);
}

/* one picture row (r) from the picture into a page: visible bytes 8..47 */
static void i2_copy_row(cg_u8 *pg, int r) { i2_copy5(d2[I2_BG] + r * BG_W, BG_PL, pg + r * PW + 8, PPL, 20); }

static void i2_clear_row(cg_u8 *pg, int r) { blit_clear(pg + r * PW + 8, 5, 20, PPL - 40); }

/* stone row a (CopyListe) into the picture: x 80..223 = bytes 10..27 */
static void i2_stone_to_bg(int a)
{
    i2_copy5(d2[I2_STONE] + a * 18, 18 * 36, (cg_u8 *)d2[I2_BG] + (123 + a) * BG_W + 10, BG_PL, 9);
}

static void i2_stone_to_page(cg_u8 *pg, int a)
{
    i2_copy5(d2[I2_BG] + (123 + a) * BG_W + 10, BG_PL, pg + (123 + a) * PW + 18, PPL, 9);
}

/* CopyScroll: the scroller buffer through the mask into rows 62..81 at x 95 (A mask, B text, both shifted by 15;
 * 9 words from x 80; BLTALWM $8000 keeps mask bit 128 only, as the 129 columns of intro2.rs) */
static void i2_draw_scroll(cg_u8 *pg)
{
    int p;
    cg_u8 *d = pg + 62 * PW + 8 + 10, *b = sbuf;
    bwait();
    REG(BLTCON0) = 0xffca; REG(BLTCON1) = 0xf000;
    REG(BLTAFWM) = 0xffff; REG(BLTALWM) = 0x8000;
    REG(BLTAMOD) = 0; REG(BLTBMOD) = 2; REG(BLTCMOD) = PW - 18; REG(BLTDMOD) = PW - 18;
    for (p = 0; p < 5; p++, d += PPL, b += 400) {
        if (p) bwait();
        bptr(BLTAPTH, d2[I2_MASK]); bptr(BLTBPTH, b); bptr(BLTCPTH, d); bptr(BLTDPTH, d);
        REG(BLTSIZE) = (20 << 6) | 9;
    }
}

static void i2_draw_page(void)
{
    cg_u8 *pg = page[back];
    int k;
    for (k = 0; k < 3; k++) if (drawn[back][k].on) { i2_restore_bob(pg, drawn[back][k].x, drawn[back][k].y, drawn[back][k].img); drawn[back][k].on = 0; }
    if (scroll_on[back]) {   /* the scroller window back to the picture (the bobs may have moved out of it) */
        i2_restore_seg(pg, 62, 82, 9, 17);
        scroll_on[back] = 0;
    }
    bwait();
    while (page_stone[back] < nstone) i2_stone_to_page(pg, stone_rows[page_stone[back]++]);
    if (phase != MAIN) return;
    for (k = 0; k < nsnap; k++) {
        if (snap[k].img < 0) continue;
        i2_draw_bob(pg, snap[k].x, snap[k].y, snap[k].img);
        drawn[back][k].on = 1; drawn[back][k].x = snap[k].x; drawn[back][k].y = snap[k].y; drawn[back][k].img = snap[k].img;
    }
    if (counter >= 900) { i2_draw_scroll(pg); scroll_on[back] = 1; }
}

/* ---------------------------------------------------------------- the scroller (Print / scroll / WriteLetter) */
static void i2_print_tick(void)
{
    const cg_s16 *t = (const cg_s16 *)d2[I2_SCROLL] + 1;
    int p, r;
    if (timer > 0) { timer--; return; }
    /* scroll: 3 px to the left as the original (A = words 1..9 shifted right by 13 -> D = words 0..8; word 9 stays,
       plane 0 set = the background shifted in; the bits shifted into the left of row 0 come from the last blit,
       hidden by the mask) */
    bwait();
    REG(BLTCON0) = 0xd9f0; REG(BLTCON1) = 0; REG(BLTAFWM) = 0xffff; REG(BLTALWM) = 0xffff;
    REG(BLTAMOD) = 2; REG(BLTDMOD) = 2;
    for (p = 0; p < 5; p++) {
        if (p) bwait();
        bptr(BLTAPTH, sbuf + p * 400 + 2); bptr(BLTDPTH, sbuf + p * 400);
        REG(BLTSIZE) = (20 << 6) | 9;
    }
    if (++tcnt <= 1) return;
    tcnt = 0;
    if (t[tp] == 0) tp = 0;
    if (t[tp] == -1) { timer = t[tp + 1]; tp += 2; return; }
    bwait();   /* the letter goes in after the scroll blit */
    {   const cg_u8 *g = d2[I2_FONT] + (t[tp] - 32) * 10;
        cg_u8 *d = sbuf + 5 * 20 + 16;   /* row 5, x 128 */
        tp++;
        for (r = 0; r < 10; r++, d += 20) {
            cg_u8 v = g[r];
            d[0] |= v; d[400] |= v; d[800] |= v; d[1200] |= v; d[1600] |= v;
        } }
}

/* ---------------------------------------------------------------- logic (intro2.rs) */
static void i2_start_fade(void)
{
    phase = FADE; pf = 0;
}

static void i2_step_main(void)
{
    Bob *b4 = bob4_in_list ? &list[0] : &bob4;
    int c = counter, k;
    if (c > 10420) { i2_start_fade(); return; }
    vine_d0 = b4->x + 4;   /* Liane: the vine follows bob 4 before it moves */
    if (vine_d0 == 378) vine_d0 -= 20;
    vine_d0 -= 246;
    vine_stop = b4->y + 59 > 160 ? 160 : b4->y + 59;
    vine_on = 1;
    if (b4->x == 378) b4->img = 24;
    if (c >= 365 && c <= 436) {   /* the stone rows (CopyListe) */
        int a = S_ORDER[stone_k > 35 ? 35 : stone_k];
        i2_stone_to_bg(a);
        if (nstone < 36) stone_rows[nstone++] = a;
        else { stone_rows[35] = a; page_stone[0] = page_stone[1] = 35; }
        if ((c & 1) == 0) stone_k++;
    }
    nsnap = nlist;
    for (k = 0; k < nlist; k++) { snap[k].x = list[k].x; snap[k].y = list[k].y; snap[k].img = list[k].img; }
    for (k = 0; k < nlist; k++) i2_anim_bob(&list[k]);
    for (k = 0; k < nlist; k++) i2_move_bob(&list[k]);
    if (c >= 900) i2_print_tick();
    counter++;
    if (counter == 800) { list[0] = bob4; nlist = 1; bob4_in_list = 1; }
    if (counter >= 466) {   /* the music (intro2.S: tick from Counter > 465, song B from Counter > 1050) */
        if (counter == 1051) music_call(MUSIC_SONG_B);
        music_call(MUSIC_TICK);
    }
}

static void i2_step(void)
{
    int i;
    switch (phase) {
    case BOOT:
        if (++pf >= 40) { phase = REVEAL; pf = 0; }
        break;
    case REVEAL:   /* CopyToScr: two interlaced rows per iteration, two iterations per frame, into both pages */
        for (i = 2 * pf; i <= 2 * pf + 1 && i < 104; i++) {
            i2_copy_row(page[0], 1 + 2 * i); i2_copy_row(page[1], 1 + 2 * i);
            i2_copy_row(page[0], 206 - 2 * i); i2_copy_row(page[1], 206 - 2 * i);
        }
        if (++pf >= 52) { phase = MAIN; pf = 0; }
        break;
    case MAIN:
        i2_step_main();
        if (phase == FADE) {   /* the frozen picture: the picture without bobs and scroller (as intro2.rs) */
            int k;
            for (k = 0; k < 2; k++) {
                for (i = 0; i < 3; i++) if (drawn[k][i].on) { i2_restore_bob(page[k], drawn[k][i].x, drawn[k][i].y, drawn[k][i].img); drawn[k][i].on = 0; }
                if (scroll_on[k]) { i2_restore_seg(page[k], 62, 82, 9, 17); scroll_on[k] = 0; }
            }
        }
        break;
    case FADE: {
        int v = 128 - 2 * pf;
        for (i = 2 * pf; i <= 2 * pf + 1 && i < 104; i++) {
            i2_clear_row(page[0], 1 + 2 * i); i2_clear_row(page[1], 1 + 2 * i);
            i2_clear_row(page[0], 206 - 2 * i); i2_clear_row(page[1], 206 - 2 * i);
        }
        if (v < 0) v = 0;
        *(volatile cg_u16 *)(MUSIC + 0x18) = (cg_u16)(v * v >> 7);   /* master volume, $80 = full */
        if (counter >= 466) music_call(MUSIC_TICK);
        if (++pf >= 52) phase = DONE;
        break;
    }
    }
}

static void i2_build_copper(void)
{
    static const struct { cg_u16 line, reg, val; } EV[] = {   /* the waits of copperl (intro2.S) */
        {0x20, 29, 0x00f}, {0x38, 0, 0x222}, {0x40, 29, 0x00e}, {0x58, 29, 0x00d}, {0x60, 29, 0x00c},
        {0x70, 29, 0x00b}, {0x76, 31, 0x950}, {0x80, 29, 0x00a}, {0x90, 29, 0x009}, {0xa0, 29, 0x008},
        {0xb0, 29, 0x007}, {0xc0, 29, 0x006}, {0xd0, 29, 0x005}, {0xe0, 29, 0x004}, {0x60, 29, 0x003}};
    cg_u16 *p = cop2;
    int i, n29 = 0;
    for (i = 0; i < 8; i++) {
        cg_u32 a = (cg_u32)(i == 4 ? spr_vine : spr_null);
        p = cmove(p, SPR0PTH + 4 * i, (cg_u16)(a >> 16)); p = cmove(p, SPR0PTH + 4 * i + 2, (cg_u16)a);
    }
    for (i = 0; i < 5; i++) { bpl_slot[i] = p + 1; p = cmove(p, BPL1PTH + 4 * i, 0); p = cmove(p, BPL1PTH + 4 * i + 2, 0); }
    p = cmove(p, DIWSTRT, 0x3881); p = cmove(p, DIWSTOP, 0x14c1); p = cmove(p, DDFSTRT, 0x38); p = cmove(p, DDFSTOP, 0xd0);
    p = cmove(p, BPLCON2, 0x24); p = cmove(p, BPLCON1, 0); p = cmove(p, BPL1MOD, 8); p = cmove(p, BPL2MOD, 8);
    for (i = 0; i < 32; i++) { col_slot[i] = p + 1; p = cmove(p, COLOR00 + 2 * i, 0); }
    p = cmove(p, BPLCON0, 0x5200);
    for (i = 0; i < (int)(sizeof(EV) / sizeof(EV[0])); i++) {
        p[0] = (cg_u16)((EV[i].line << 8) | 0x21); p[1] = 0xfffe; p += 2;
        if (EV[i].reg == 0) c0_slot = p + 1;
        else if (EV[i].reg == 31) c31_slot = p + 1;
        else c29_slot[n29++] = p + 1;
        p = cmove(p, COLOR00 + 2 * EV[i].reg, EV[i].val);
    }
    p[0] = 0xffdf; p[1] = 0xfffe; p += 2;
    p[0] = 0x0711; p[1] = 0xfffe; p += 2;            /* line 263: hires, 1 plane */
    p = cmove(p, COLOR00, 0); p = cmove(p, COLOR01, 0); p = cmove(p, BPLCON0, 0x9200);
    p[0] = 0x0801; p[1] = 0xfffe; p += 2;
    p = cmove(p, BPL1MOD, 0); p = cmove(p, BPL2MOD, 0);
    p = cmove(p, BPL1PTH, (cg_u16)((cg_u32)d2[I2_TEXT] >> 16)); p = cmove(p, BPL1PTH + 2, (cg_u16)(cg_u32)d2[I2_TEXT]);
    p = cmove(p, DDFSTRT, 0x3c); p = cmove(p, DDFSTOP, 0xd4);
    for (i = 0; i < 9; i++) {                         /* colour 1 per line, lines 267..275 */
        p[0] = (cg_u16)(((0x0b + i) << 8) | 0x21); p[1] = 0xfffe; p += 2;
        grad_slot[i] = p + 1; p = cmove(p, COLOR01, 0);
    }
    COP_END(p, cop2, COP2_N);
}

static const cg_u16 EV29[13] = {0x00f, 0x00e, 0x00d, 0x00c, 0x00b, 0x00a, 0x009, 0x008, 0x007, 0x006, 0x005, 0x004, 0x003};

static int col_state, vine_end;   /* colours in the copper list (-1 = none yet); the vine's end row (-1 = none) */

static void i2_show(void)
{
    const cg_u16 *pal = (const cg_u16 *)d2[I2_PAL];
    int i, black = phase == BOOT || phase == DONE, st = black | (phase == BOOT) << 1;
    cg_u32 a;
    if (st != col_state) {   /* the colours change only with the phase */
        col_state = st;
        for (i = 0; i < 32; i++) *col_slot[i] = black ? 0 : pal[i];
        *c0_slot = black ? 0 : 0x222;
        *c31_slot = black ? 0 : 0x950;
        for (i = 0; i < 13; i++) *c29_slot[i] = black ? 0 : EV29[i];
        for (i = 0; i < 9; i++) *grad_slot[i] = phase == BOOT ? 0 : GRAD[i];
    }
    a = (cg_u32)(page[back] + 8);
    for (i = 0; i < 5; i++, a += PPL) { bpl_slot[i][0] = (cg_u16)(a >> 16); bpl_slot[i][2] = (cg_u16)a; }
    /* the vine (Liane): VSTART 40, HSTART d0 / 2 (bit 0 into H0), VSTOP min(y + 59, 160); rows $2800 / $3000 */
    if (vine_on && !black && (phase == MAIN || phase == FADE)) {
        spr_vine[0] = (cg_u16)((40 << 8) | ((vine_d0 >> 1) & 255));
        spr_vine[1] = (cg_u16)(((vine_stop & 255) << 8) | (vine_d0 & 1));
        i = vine_stop - 40;
        if (i < 0) i = 0;
        if (i != vine_end) {   /* the rows are $2800 / $3000 (filled at the start); move the end marker */
            if (vine_end >= 0) { spr_vine[2 + 2 * vine_end] = 0x2800; spr_vine[3 + 2 * vine_end] = 0x3000; }
            spr_vine[2 + 2 * i] = 0; spr_vine[3 + 2 * i] = 0;
            vine_end = i;
        }
    } else { spr_vine[0] = 0; spr_vine[1] = 0; }
}

void intro2_run(void)
{
    int i, k, lmb;
    disk_keep(1);
    music_load();
    if (load_block(I2DATA, INTRO2_DISK, d2, I2_COUNT)) halt(0xf00);
    disk_keep(0);
    page[0] = PAGE0; page[1] = PAGE1;
    for (k = 0; k < 2; k++) {
        for (i = 0; i < 5; i++) {
            blit_clear(page[k] + i * PPL, PROWS, PW / 2, 0);
        }
        for (i = 0; i < 3; i++) drawn[k][i].on = 0;
        page_stone[k] = 0; scroll_on[k] = 0;
    }
    for (i = 0; i < 120; i++) { spr_vine[2 + 2 * i] = 0x2800; spr_vine[3 + 2 * i] = 0x3000; }
    vine_end = -1; col_state = -1;
    for (i = 0; i < 5 * 400; i++) sbuf[i] = 0;
    for (i = 0; i < 400; i++) sbuf[i] = 0xff;   /* InitSource: plane 0 all ones */
    nlist = 3;
    for (k = 0; k < 3; k++) { i2_mk_bob(&list[k], k + 1, 0, 0, 0); list[k].x = list[k].mv[0]; list[k].y = list[k].mv[1]; list[k].pi = 2; }
    i2_mk_bob(&bob4, 4, 720, 0, 23);
    bob4_in_list = 0; nsnap = 0; nstone = 0; vine_on = 0;
    phase = BOOT; pf = 0; counter = 0; stone_k = 0; timer = 0; tcnt = 0; tp = 0; back = 0;
    music_start(MUSIC_SONG_A);   /* ticked from counter 466; the init hooks the audio interrupt (level 4, $70) */
    i2_build_copper();
    i2_show();
    bwait();
    wait_line(WORK);
    set_copper(cop2);
    lmb = mouse_left();
    cleaned = 0;
    TIMING[1].max = TIMING[1].over = 0; TIMING[1].frames = TIMING[1].sum = 0;
    wait_frame(WORK);
    while (phase != DONE) {
        int l, n, n0;
        n = n0 = wait_frame(WORK);   /* frames since the last pass (2 when the drawing overran one) */
        bwait();
        i2_show();
        back ^= 1;
        while ((k = read_key()) >= 0) ;
        l = mouse_left();
        if (l && !lmb && phase == MAIN) i2_start_fade();
        lmb = l;
        i2_step();
        while (--n > 0 && phase != DONE) i2_step();   /* catch up: the same speed and music tempo as the original */
        if (phase == FADE && !cleaned) {   /* the fade: the picture without bobs and scroller */
            cleaned = 1;
            for (k = 0; k < 2; k++) {
                for (i = 0; i < 3; i++) if (drawn[k][i].on) { i2_restore_bob(page[k], drawn[k][i].x, drawn[k][i].y, drawn[k][i].img); drawn[k][i].on = 0; }
                if (scroll_on[k]) { i2_restore_seg(page[k], 62, 82, 9, 17); scroll_on[k] = 0; }
            }
        }
        i2_draw_page();
        if (phase == MAIN) timing_end(&TIMING[1], n0);
#ifdef PROFILE   /* emulator tests: the state per frame */
        *(volatile cg_u32 *)0x100 += 1; *(volatile cg_u32 *)0x104 = (cg_u32)(16 + phase); *(volatile cg_u32 *)0x108 = (cg_u32)counter;
#endif
    }
    i2_show();
    wait_line(WORK);
    music_stop();
}
