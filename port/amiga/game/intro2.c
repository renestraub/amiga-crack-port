/* New Amiga version: intro 2, Herby Stone carves the logo (intro2.S).
 *
 * Display: DIW $3c81..$04c1, DDF $38..$d0 (20 words = 320 px, lines 60..259 = page rows 4..203: v2, René 2026-12-25, 200
 * rows like the other screens; the original: DIW $3881..$14c1, lines 56..262 = 207 rows, then the copyright line). The original's
 * pages had 48-byte rows (384 px), shown from byte 8 with modulo 8: a bob at x >= 320 ran into the hidden margin of
 * the row and entered at the left edge of the next one (x >= 704: two rows down). Here (2026-12-16) the pages are only
 * what is shown (40 x 207 per plane) and the bobs are clipped at word borders (i2_draw_bob).
 * Double-buffered. Copper: COLOR00 $222 from line $38 (v2: $000, René 2026-12-12: black background and fade), the sky gradient in COLOR29 / 30 (v2: dithered), COLOR31 $950 from line $76
 * (scroller letters; v2: yellow from line $9c, the 2 of CRACK², i2_two_plot); v2: no copyright line (the original: from line 263 a hires 1-plane bitmap with it, colour 1 per line).
 * Herbies: 64 x 72 blitter bobs (cookie cut, 4 words, the shifted-out bits dropped as in intro2.rs), clipped at
 * the last shown row (the lores picture ends at row 207). The vine is sprite 4 (3 px, colours 25-27); v2: sprite 5 shows the
 * chips of the hammer strikes (i2_chip_sprite). The scroller runs
 * from counter 900 in a 160 x 20 buffer, shown through the oval mask with the original's shift of 15.
 * Music: the C player: song A from counter 466, song B from 1051, ticked at 50 Hz.
 * The state and rules are the C core's (port/core/cg_intro2.c, shared with the desktop, iOS and web apps); this file draws them
 * from the events of each step (stone rows, scroller) into its double-buffered pages. v2 (2026-12-18): no reveal / clear
 * of rows; the whole picture is in the pages from the start and the copper's colours fade it in and out (cg_intro2_fade_up / _down).
 * Left mouse button: fade out (as in the original main loop). */
#include "hw.h"
#include "gamedata.h"
#include "cg_intro2.h"
#include "cg_data.h"

#define PWORDS 20                   /* words per page row: what the display fetches (DDF $38..$d0) */
#define PW (2 * PWORDS)             /* page row in bytes */
#define PROWS 207                   /* rows of a page: the original's lines 56..262 (v2: rows TOP..TOP+199 shown) */
#define TOP 4                       /* v2: the first row shown (line 60; cg_intro2_render.h CG_I2_TOP) */
#define PPL (PW * PROWS)
#define BG_W 40                     /* the picture in the block: 40-byte rows, the 207 rows shown (PROWS) */
#define BG_PL (BG_W * PROWS)
#define I2DATA MEM_I2_DATA          /* the block (memmap.h) */
#define PAGE0 MEM_I2_PAGES          /* two pages */
#define PAGE1 (MEM_I2_PAGES + 5 * PPL)
#define WORK 285                    /* below the picture (the DIW ends at line 260) */
#define VR 208                      /* lores rows shown */

static const cg_u8 *d2[I2_COUNT];
#define COP2_N 300
#define SKY_MAX 16                  /* sky events (the block's sky: count, then line, colour 29, colour 30) */
#define cop2 MEM_I2_COP            /* after the music */
static cg_u16 *col_slot[32], *bpl_slot[5], *c0_slot, *sky_slot[SKY_MAX], *c31_slot, *yellow_slot;
#define spr_vine MEM_I2_VINE           /* 2 + 2 x 120 + 2 words */
#define spr_chip MEM_I2_CHIP           /* v2: sprite 5: the chips and sparks (CHIP_WORDS words) */
#define CHIP_WORDS 200
#define CHIP_SHOW 7                    /* chips shown at most (sorting and building them costs lines every frame) */
/* v2: 25 Hz on purpose while the logo is chipped (the hammering with the tiles, chips and Herbie redraws): a frame there
 * takes up to ~430 of 313 lines, so at 50 Hz about every other pass overran (100 overruns, counter ~290..550, measured
 * 2026-12-22). From SLOW_FROM to SLOW_TO every pass waits two frames, steps twice and draws once: each picture shows
 * for two frames and the music (from counter 466) gets its ticks in pairs, both at a fixed rhythm. */
#define SLOW_FROM 260
#define SLOW_TO 560
#define sbuf MEM_I2_SCROLL          /* scroller: 160 x 20, 5 planes of 20-byte rows, after the block */

/* the state and rules: the C core */
static CgIntro2 s;
static int ticking;   /* the music runs (from counter 466) */
static int song_b;    /* song B has started (counter 1051): it plays on into the menu */

/* ---------------------------------------------------------------- drawing */
static cg_u8 *page[2];
static int back;
typedef struct { int on, x, y, img; } DrawnBob;
static DrawnBob drawn[2][3];
static cg_u8 tile_dirty[2];                      /* v2: tiles revealed that this page does not have yet */
static cg_u8 ptile[2][CG_I2_TILES];                /* v2: per page and tile: 0 not shown, 1 flashing, 2 as in the picture */
static int scroll_on[2];
static int cleaned;                               /* bobs and scroller removed for the fade */

/* blitter copy of words c0..c1 (page words, 0..19), rows r0..r1-1, from the picture */
static void i2_restore_seg(cg_u8 *pg, int r0, int r1, int c0, int c1)
{
    int p, nw;
    if (c0 < 0) c0 = 0;
    if (c1 > PWORDS - 1) c1 = PWORDS - 1;
    if (r1 > PROWS) r1 = PROWS;
    nw = c1 - c0 + 1;
    if (nw <= 0 || r1 <= r0) return;
    {   const cg_u8 *s = d2[I2_BG] + r0 * BG_W + 2 * c0;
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

/* Herby's frames are stored as their used box only (make_gamedata.py trimmed_sheet): 25 x 84 KB -> 48 KB */
typedef struct { cg_u16 c0, nw, r0, nr; cg_u32 off; } BobBox;   /* first word, words, first row, rows; data offset */
#define BOXES ((const BobBox *)d2[I2_BOBS])
#define BOBDATA (d2[I2_BOBS] + 25 * sizeof(BobBox))

/* Where a box lies. The original's page had 24 words per row, 4 of them hidden on the left, and a bob's words ran on
 * into the next row: the word column was 4 + (x >> 4) minus 24 for each row it had run over (x >= 320 always, so at
 * least once; x >= 704 twice), on row y one lower for each. So its first word is screen word cw = that column - 4
 * (-4..19), on page row r. Words left of the screen (cw < 0) and from word 20 on (the hidden margin of the next row
 * in the original) are not visible. Returns the rows visible (clipped at PROWS), a = the first visible word, e = one
 * past the last one (the box + the word of the shift: nw + 1 words); e <= a: nothing to draw. */
static int i2_box_pos(const BobBox *bx, int x, int y, int *r, int *cw, int *a, int *e)
{
    int w = 4 + ((x + 16 * bx->c0) >> 4), h;
    *r = y + bx->r0;
    while (w >= 24) { w -= 24; (*r)++; }
    *cw = w - 4;
    *a = *cw < 0 ? 0 : *cw;
    *e = *cw + bx->nw + 1;
    if (*e > PWORDS) *e = PWORDS;
    h = PROWS - *r;
    return h > bx->nr ? bx->nr : h;
}

static void i2_restore_bob(cg_u8 *pg, int x, int y, int img)   /* the box + the word of the shift */
{
    const BobBox *bx = &BOXES[img];
    int r, cw, a, e, h = i2_box_pos(bx, x, y, &r, &cw, &a, &e);
    if (h <= 0 || e <= a) return;
    i2_restore_seg(pg, r, r + h, a, e - 1);
}

/* cookie cut of the box, one word wider for the shift: A / B modulo -2 (the extra word reads the next row's first
 * word), BLTALWM 0 (the mask of that word cleared); the frames end 16 px before the frame width (checked by the
 * generator), so nothing is shifted beyond 64 px, as with the full frames. Clipped: words left of the screen are
 * skipped and the blit starts at word -1 (the last word of the row above) with BLTAFWM = the low s bits: that word only
 * passes its bits on into word 0 (s = the shift) and is written back as it was (A = 0: D = C). The barrel shifter
 * carries the bits of a row's last word over into the next row's first word, so BLTALWM always masks them: 0 for the
 * shift word; cut at the right (the last word is word 19), 0xffff << s drops only the bits that would go on into word 20. */
static void i2_draw_bob(cg_u8 *pg, int x, int y, int img)
{
    const BobBox *bx = &BOXES[img];
    int p, s = x & 15, r, cw, a, e, h = i2_box_pos(bx, x, y, &r, &cw, &a, &e), nw = bx->nw, pl = 2 * nw * bx->nr;
    int w = nw + 1, k = 0, w0 = cw;
    cg_u16 fwm = 0xffff, lwm = 0;
    if (h <= 0 || e <= a) return;
    if (e < cw + w) { w = e - cw; lwm = (cg_u16)((0xffff << s) & 0xffff); }   /* cut at the right: e = PWORDS */
    if (cw < 0) { k = -1 - cw; w -= k; w0 = -1; fwm = (cg_u16)((1 << s) - 1); }
    {   cg_u8 *d = pg + r * PW + 2 * w0;
        const cg_u8 *fb = BOBDATA + bx->off + 2 * k, *mk = fb + 5 * pl;   /* the mask after the 5 planes */
        cg_u16 size = (cg_u16)((h << 6) | w);
        bwait();
        REG(BLTCON0) = (cg_u16)((s << 12) | 0x0fca); REG(BLTCON1) = (cg_u16)(s << 12);
        REG(BLTAFWM) = fwm; REG(BLTALWM) = lwm;
        REG(BLTAMOD) = (cg_u16)(2 * (nw - w)); REG(BLTBMOD) = (cg_u16)(2 * (nw - w));
        REG(BLTCMOD) = (cg_u16)(PW - 2 * w); REG(BLTDMOD) = (cg_u16)(PW - 2 * w);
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
static void i2_copy_row(cg_u8 *pg, int r) { i2_copy5(d2[I2_BG] + r * BG_W, BG_PL, pg + r * PW, PPL, 20); }

/* v2: the logo's tile t (column t >> 2, row t & 3: 16 x 9 px = one word wide, 9 rows, 5 planes) by the CPU: a blit per
 * plane costs more (setup + wait) than the 45 words. The tile's box starts at row 123 + 9 * (t & 3), byte 10 + 2 * (t >> 2)
 * (Y40: PW = BG_W = 40); the pages and the picture have the same row (20 words) and plane (PPL / 2 words) strides. */
static int i2_tile_off(int t) { int r = 123 + 9 * (t & 3); return (r << 5) + (r << 3) + 10 + 2 * (t >> 2); }

/* the tile by the blitter: per plane one blit of 9 rows (the CPU needs about 8 lines for the 45 words, three times per tile) */
static void i2_tile_copy(const cg_u8 *s, int sstride, int splane, cg_u8 *d, int dstride, int dplane, int t)
{
    int p, h = 9;
    if ((t & 3) == 0) { s += sstride; d += dstride; h = 8; }   /* rows 1..34 of the stone only (the original never draws 0 and 35) */
    else if ((t & 3) == 3) h = 8;
    bwait();
    REG(BLTCON0) = 0x09f0; REG(BLTCON1) = 0; REG(BLTAFWM) = 0xffff; REG(BLTALWM) = 0xffff;
    REG(BLTAMOD) = (cg_u16)(sstride - 2); REG(BLTDMOD) = (cg_u16)(dstride - 2);
    for (p = 5; p > 0; p--, s += splane, d += dplane) {
        bptr(BLTAPTH, s); bptr(BLTDPTH, d);
        REG(BLTSIZE) = (cg_u16)((h << 6) | 1);
        bwait();
    }
}

static void i2_tile_to_bg(int t)   /* from the stone picture (5 planes x 18 bytes x 36 rows) into the picture */
{
    i2_tile_copy(d2[I2_STONE] + 18 * 9 * (t & 3) + 2 * (t >> 2), 18, 18 * 36, (cg_u8 *)d2[I2_BG] + i2_tile_off(t), BG_W, BG_PL, t);
}

static void i2_tile_to_page(cg_u8 *pg, int t) { i2_tile_copy(d2[I2_BG] + i2_tile_off(t), BG_W, BG_PL, pg + i2_tile_off(t), PW, PPL, t); }

/* v2: CRACK², the 2's new pixels of this step (cg_intro2.h CG_I2_TWO_*, 4 or 5 a frame) by the CPU into the picture
 * (the restores of the bobs and the scroller copy it back from there) and both pages; the pages and the picture have
 * the same row (40 bytes) and plane strides (PPL = BG_PL). In the shown page a pixel appears a frame early, which does
 * not matter: it stays, and no bob is near the 2 while it dissolves in (Tarzan left at ~904, Herby 5 comes at ~2452). */
static void i2_two_plot(void)
{
    const cg_u16 *v = s.two_px + s.two_from, *e = s.two_px + s.two_shown;
    cg_u8 *bg = (cg_u8 *)d2[I2_BG], *p0 = page[0], *p1 = page[1];
    for (; v < e; v++) {
        int r = CG_I2_TWO_Y + ((*v >> 5) & 31), x = CG_I2_TWO_X + (*v & 31), col = *v >> 10, p;
        long o = (long)((r << 5) + (r << 3) + (x >> 3));
        cg_u8 bit = (cg_u8)(0x80 >> (x & 7)), nbit = (cg_u8)~bit;
        for (p = 5; p > 0; p--, col >>= 1, o += PPL) {
            if (col & 1) { bg[o] |= bit; p0[o] |= bit; p1[o] |= bit; }
            else { bg[o] &= nbit; p0[o] &= nbit; p1[o] &= nbit; }
        }
    }
}

/* CopyScroll: the scroller buffer through the mask into rows 62..81 at x 95 (A mask, B text, both shifted by 15;
 * 9 words from x 80; BLTALWM $8000 keeps mask bit 128 only, as the 129 columns of intro2.rs) */
static void i2_draw_scroll(cg_u8 *pg)
{
    int p;
    cg_u8 *d = pg + 62 * PW + 10, *b = sbuf;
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

/* v2: the two bamboo posts that cross the rail stand in front of the Herbies (as in_post in cg_intro2_render.c:
 * columns 62..67 and 227..232, rows 164..173): their pixels come back from the picture after the bobs. A cookie cut
 * with the constant mask in BLTADAT (A not read), the columns by BLTAFWM / BLTALWM; w words from word c0 */
static void i2_post(cg_u8 *pg, int c0, int w, cg_u16 fwm, cg_u16 lwm)
{
    const cg_u8 *s = d2[I2_BG] + 164 * BG_W + 2 * c0;
    cg_u8 *d = pg + 164 * PW + 2 * c0;
    int p;
    bwait();
    REG(BLTCON0) = 0x07ca; REG(BLTCON1) = 0; REG(BLTAFWM) = fwm; REG(BLTALWM) = lwm; REG(BLTADAT) = 0xffff;
    REG(BLTBMOD) = (cg_u16)(BG_W - 2 * w); REG(BLTCMOD) = (cg_u16)(PW - 2 * w); REG(BLTDMOD) = (cg_u16)(PW - 2 * w);
    for (p = 0; p < 5; p++, s += BG_PL, d += PPL) {
        if (p) bwait();
        bptr(BLTBPTH, s); bptr(BLTCPTH, d); bptr(BLTDPTH, d);
        REG(BLTSIZE) = (cg_u16)((10 << 6) | w);
    }
}

/* tile k into this page: once, when it is revealed (the picture has it from the step on) */
static int i2_tile_op(const cg_s16 *tt, const cg_u8 *pt) { return *tt && *pt != 2; }

/* does tile k's box (word 5 + (k >> 2), rows 123 + 9 * (k & 3) .. +8) touch Herbie's drawn box? */
static int i2_tile_hits(int k, int r, int a, int e, int h)
{
    int tr = 123 + 9 * (k & 3), tw = 5 + (k >> 2);
    return tw >= a && tw < e && r < tr + 9 && tr < r + h;
}

static void i2_draw_page(void)
{
    cg_u8 *pg = page[back];
    DrawnBob *db = drawn[back];
    const CgI2Snap *sn = s.snap;
    int k, keep[3], redo[3], mainok = s.phase == CG_I2_MAIN && s.counter < 900;
    /* (pointers instead of indexes everywhere: an index into an array of structures is a 32-bit multiplication, a
     * library call of about 200 cycles on the 68000) */
    /* v2: a Herbie that is drawn in this page as it is now stays (it changes only every 4th frame); when a tile is put
     * into its box it is only drawn again (over the tile, no restore needed); not when the scroller runs */
    for (k = 0; k < 3; k++, db++, sn++) {
        redo[k] = 0;
        keep[k] = mainok && k < s.nsnap && db->on && db->x == sn->x && db->y == sn->y && db->img == sn->img;
    }
    if (mainok) {   /* the boxes: drawn (old) and to draw (new) of each Herbie */
        int orr[3], oa[3], oe[3], oh[3], nr[3], na[3], ne[3], nh[3], i, j, again = 1, cw;
        db = drawn[back]; sn = s.snap;
        for (j = 0; j < 3; j++, db++, sn++) {
            oh[j] = nh[j] = 0;
            if (db->on) { oh[j] = i2_box_pos(&BOXES[db->img], db->x, db->y, &orr[j], &cw, &oa[j], &oe[j]); if (oe[j] <= oa[j]) oh[j] = 0; }
            if (j < s.nsnap && sn->img >= 0) { nh[j] = i2_box_pos(&BOXES[sn->img], sn->x, sn->y, &nr[j], &cw, &na[j], &ne[j]); if (ne[j] <= na[j]) nh[j] = 0; }
        }
        if (tile_dirty[back]) {   /* a Herbie that stays and has a new tile in its box is drawn again over it (no restore) */
            const cg_s16 *tt = s.tile_t;
            const cg_u8 *pt = ptile[back];
            for (k = 0; k < CG_I2_TILES; k++, tt++, pt++) {
                if (!i2_tile_op(tt, pt)) continue;
                for (j = 0; j < 3; j++)
                    if (keep[j] && oh[j] > 0 && i2_tile_hits(k, orr[j], oa[j], oe[j], oh[j])) redo[j] = 1;
            }
        }
        /* the boxes of the Herbies overlap: a Herbie that is restored wipes the pixels of a neighbour in the overlap, and one
         * that is drawn lies over the neighbours it was drawn before. So a Herbie that stays is drawn again when a neighbour
         * is restored or drawn over it (one with a higher number, drawn later, over). Else the picture shows holes (flicker). */
        while (again) {
            again = 0;
            for (i = 0; i < 3; i++) {
                if (keep[i] && !redo[i]) continue;
                for (j = 0; j < 3; j++) {
                    int hit = 0;
                    if (j == i || !keep[j] || redo[j] || oh[j] <= 0) continue;
                    if (!keep[i]) {
                        if (oh[i] > 0 && oa[i] < oe[j] && oa[j] < oe[i] && orr[i] < orr[j] + oh[j] && orr[j] < orr[i] + oh[i]) hit = 1;
                        if (nh[i] > 0 && na[i] < oe[j] && oa[j] < ne[i] && nr[i] < orr[j] + oh[j] && orr[j] < nr[i] + nh[i]) hit = 1;
                    } else if (j > i && oa[i] < oe[j] && oa[j] < oe[i] && orr[i] < orr[j] + oh[j] && orr[j] < orr[i] + oh[i]) hit = 1;
                    if (hit) { redo[j] = 1; again = 1; }
                }
            }
        }
    }
    db = drawn[back];
    for (k = 0; k < 3; k++, db++) if (db->on && !keep[k] && !redo[k]) { i2_restore_bob(pg, db->x, db->y, db->img); db->on = 0; }
    if (scroll_on[back]) {   /* the scroller window back to the picture (the bobs may have moved out of it) */
        i2_restore_seg(pg, 62, 82, 5, 13);
        scroll_on[back] = 0;
    }
    bwait();
    if (tile_dirty[back]) {
        const cg_s16 *tt = s.tile_t;
        cg_u8 *pt = ptile[back];
        for (k = 0; k < CG_I2_TILES; k++, tt++, pt++)   /* the new tiles: in both pages at once (consecutive frames), else the picture flickers */
            if (i2_tile_op(tt, pt)) { i2_tile_to_page(pg, k); *pt = 2; }
        tile_dirty[back] = 0;
    }
    if (s.phase != CG_I2_MAIN) return;
    {   int postl = 0, postr = 0;   /* v2: the posts again only where a Herbie was drawn over them (rows 164..173, words 3..4 and 14) */
        db = drawn[back]; sn = s.snap;
        for (k = 0; k < s.nsnap; k++, db++, sn++) {
            int r, cw, a, e, h;
            if (sn->img < 0 || (keep[k] && !redo[k])) continue;
            i2_draw_bob(pg, sn->x, sn->y, sn->img);
            db->on = 1; db->x = sn->x; db->y = sn->y; db->img = sn->img;
            h = i2_box_pos(&BOXES[sn->img], sn->x, sn->y, &r, &cw, &a, &e);
            if (h > 0 && r < 174 && r + h > 164) {
                if (a <= 4 && e > 3) postl = 1;
                if (a <= 14 && e > 14) postr = 1;
            }
        }
        if (postl) i2_post(pg, 3, 2, 0x0003, 0xf000);   /* left post: cols 62, 63 | 64..67 */
        if (postr) i2_post(pg, 14, 1, 0x1f80, 0x1f80);  /* right post: cols 227..232 */
    }
    if (s.counter >= 900) { i2_draw_scroll(pg); scroll_on[back] = 1; }
}

/* ---------------------------------------------------------------- the scroller (Print / scroll / WriteLetter) */
/* scroll: 3 px to the left as the original (A = words 1..9 shifted right by 13 -> D = words 0..8; word 9 stays,
   plane 0 set = the background shifted in; the bits shifted into the left of row 0 come from the last blit,
   hidden by the mask) */
static void i2_scroll(void)
{
    int p;
    bwait();
    REG(BLTCON0) = 0xd9f0; REG(BLTCON1) = 0; REG(BLTAFWM) = 0xffff; REG(BLTALWM) = 0xffff;
    REG(BLTAMOD) = 2; REG(BLTDMOD) = 2;
    for (p = 0; p < 5; p++) {
        if (p) bwait();
        bptr(BLTAPTH, sbuf + p * 400 + 2); bptr(BLTDPTH, sbuf + p * 400);
        REG(BLTSIZE) = (20 << 6) | 9;
    }
}

static void i2_letter(int ch)   /* WriteLetter: the glyph at row 5, x 128 in all planes (colour 31) */
{
    const cg_u8 *g = d2[I2_FONT] + (ch - 32) * 10;
    cg_u8 *d = sbuf + 5 * 20 + 16;
    int r;
    bwait();   /* after the scroll blit */
    for (r = 0; r < 10; r++, d += 20) {
        cg_u8 v = g[r];
        d[0] |= v; d[400] |= v; d[800] |= v; d[1200] |= v; d[1600] |= v;
    }
}

/* the fade: the picture without bobs and scroller in both pages (as the software renderer) */
static void i2_clean(void)
{
    int i, k;
    for (k = 0; k < 2; k++) {
        for (i = 0; i < 3; i++) if (drawn[k][i].on) { i2_restore_bob(page[k], drawn[k][i].x, drawn[k][i].y, drawn[k][i].img); drawn[k][i].on = 0; }
        if (scroll_on[k]) { i2_restore_seg(page[k], 62, 82, 5, 13); scroll_on[k] = 0; }
    }
}

/* v2: the Herbies' hammering (before the music starts at counter 466): BallStein's first 1600 bytes on Paula channels
 * 0..2, one per Herbie, the channel switched off after the event's frames (the sample would loop) */
#define HAMMER_WORDS 800
#define HAMMER_VOL 60
static cg_s8 hammer_cnt[3];
static cg_u16 hammer_per[3];

/* From counter 466 the music ticks too and writes all four channels every tick (volume, period, DMA on). The first
 * notes are on channel 3 (from tick 9), channels 0..2 only play silence for the first 45 ticks (checked with the C
 * player), so a hammer on them goes on if its volume and period are written again after each tick. */
static void i2_hammer_keep(void)
{
    int c;
    for (c = 0; c < 3; c++)
        if (hammer_cnt[c] > 0) { REG(AUD0LCH + 16 * c + 6) = hammer_per[c]; REG(AUD0LCH + 16 * c + 8) = HAMMER_VOL; }
}

static void i2_hammer(const CgSound *e)
{
    int c = e->chan % 3, r = AUD0LCH + 16 * c;
    REG(DMACON) = (cg_u16)(1 << c);
    REG(ADKCON) = 0x00ff;   /* no modulation */
    bptr(r, d2[I2_HAMMER]);
    REG(r + 4) = HAMMER_WORDS; REG(r + 6) = (cg_u16)e->period; REG(r + 8) = HAMMER_VOL;
    REG(DMACON) = (cg_u16)(0x8000 | 1 << c);
    hammer_cnt[c] = (cg_s8)e->frames; hammer_per[c] = (cg_u16)e->period;
}

/* one 50 Hz frame: the core's step, then its events into the pages and the music */
static void i2_step(void)
{
    cg_s16 ev[CG_I2_MAXMUSIC][2];
    CgSound hs[CG_I2_MAXSND];
    int i, n;
    for (i = 0; i < 3; i++) if (hammer_cnt[i] > 0 && --hammer_cnt[i] == 0) REG(DMACON) = (cg_u16)(1 << i);
    cg_intro2_step(&s);
    n = cg_intro2_take_sounds(&s, hs, CG_I2_MAXSND);
    if (sound_effects) for (i = 0; i < n; i++) i2_hammer(&hs[i]);
    for (i = 0; i < s.ntile_new; i++) i2_tile_to_bg(s.tile_new[i]);   /* the new tiles into the picture (the pages: i2_draw_page) */
    if (s.ntile_new) tile_dirty[0] = tile_dirty[1] = 1;
    if (s.two_shown != s.two_from) i2_two_plot();
    if (s.scrolled) i2_scroll();
    if (s.letter) i2_letter(s.letter);
    if (s.phase == CG_I2_FADE && !cleaned) { cleaned = 1; i2_clean(); }
    n = cg_intro2_take_music(&s, ev, CG_I2_MAXMUSIC);   /* intro2.S: tick from Counter > 465, song B from Counter > 1050 */
    for (i = 0; i < n; i++) {
        if (ev[i][0] == CG_I2_PLAY) { if (ev[i][1]) { music_song(1); song_b = 1; } else ticking = 1; }
        else if (ev[i][0] == CG_I2_VOLUME) music_volume(ev[i][1] >> 7);   /* master volume, $80 = full */
    }
    if (ticking) { music_tick(); i2_hammer_keep(); }
}

/* v2: CRACK²: colour 31 (the scroller's, from line $76) yellow below the scroller, for the 2 of the logo */
static cg_u16 *i2_cop_yellow(cg_u16 *p)
{
    p = cop_wait(p, (cg_u16)((CG_I2_YELLOW_LINE << 8) | 0x21));
    yellow_slot = p + 1;
    return cmove(p, COLOR00 + 2 * 31, CG_I2_YELLOW);
}

static void i2_build_copper(void)
{
    const cg_u16 *sky = (const cg_u16 *)d2[I2_SKY];
    cg_u16 *p = cop2;
    int i, n = sky[0], line31 = 0, yellow = 0;
    if (n > SKY_MAX) halt(0xf0f);
    cop_begin(cop2, COP2_N);
    for (i = 0; i < 8; i++) {
        cg_u32 a = (cg_u32)(i == 4 ? spr_vine : i == 5 ? spr_chip : spr_null);
        p = cmove(p, SPR0PTH + 4 * i, (cg_u16)(a >> 16)); p = cmove(p, SPR0PTH + 4 * i + 2, (cg_u16)a);
    }
    for (i = 0; i < 5; i++) { bpl_slot[i] = p + 1; p = cmove(p, BPL1PTH + 4 * i, 0); p = cmove(p, BPL1PTH + 4 * i + 2, 0); }
    p = cmove(p, DIWSTRT, 0x3c81); p = cmove(p, DIWSTOP, 0x04c1); p = cmove(p, DDFSTRT, 0x38); p = cmove(p, DDFSTOP, 0xd0);
    p = cmove(p, BPLCON2, 0x24); p = cmove(p, BPLCON1, 0); p = cmove(p, BPL1MOD, 0); p = cmove(p, BPL2MOD, 0);
    for (i = 0; i < 32; i++) { col_slot[i] = p + 1; p = cmove(p, COLOR00 + 2 * i, 0); }
    p = cmove(p, BPLCON0, 0x5200);
    /* the waits of copperl (intro2.S): COLOR00 from line $38, the scroller's colour from line $76, between them the
     * sky: colours 29 and 30 per event (v2: dithered, the original: colour 29 only) */
    p = cop_wait(p, 0x3821);
    c0_slot = p + 1; p = cmove(p, COLOR00, 0);
    for (i = 0; i < n; i++) {
        const cg_u16 *e = sky + 1 + 3 * i;   /* line, colour 29, colour 30 */
        if (!line31 && e[0] >= 0x76) {
            line31 = 1;
            p = cop_wait(p, 0x7621);
            c31_slot = p + 1; p = cmove(p, COLOR00 + 2 * 31, 0x950);
        }
        if (!yellow && e[0] > CG_I2_YELLOW_LINE) { p = i2_cop_yellow(p); yellow = 1; }
        p = cop_wait(p, (cg_u16)((e[0] << 8) | 0x21));
        sky_slot[i] = p + 1;
        p = cmove(p, COLOR00 + 2 * 29, e[1]); p = cmove(p, COLOR00 + 2 * 30, e[2]);
    }
    if (!yellow) p = i2_cop_yellow(p);
    if (!line31) halt(0xf0f);   /* the waits must stay in line order: the sky reaches below the scroller */
    COP_END(p, cop2, COP2_N);
}

static int col_state, vine_end;   /* the fade step of the colours in the copper list (-1 = none yet); the vine's end row (-1 = none) */

/* v2: the fade in / out (cg_fade_comp): the copper's colours are their values with each 4-bit component c changed to
 * max(min(c, up) - down, 0), rising / falling by 1 per frame; fmap is one table per step, so no work per component */
static cg_u16 fmap[16];
static cg_u16 fadec(cg_u16 c) { return (cg_u16)((fmap[(c >> 8) & 15] << 8) | (fmap[(c >> 4) & 15] << 4) | fmap[c & 15]); }

/* v2: the chips and sparks are sprite 5 (it shares the colours 25..27 with the vine, sprite 4: value 3 = $bbb light grey,
 * 1 = $777): no page drawing at all (a chip drawn into the 5 planes cost about 14 lines, the frame has no room for it).
 * One sprite shows objects one below the other, none beside another: sorted by line, a chip that starts above the end of
 * the one before is left out (the chips of a strike fly apart in the first frames). Line = 56 + row; HSTART = column + 127
 * (the vine: HSTART d0 = vine_col + 129 shows its first pixel in column vine_col + 2). */
static void i2_chip_sprite(void)
{
    const CgI2Chip *o[CG_I2_MAXCHIP], *c = s.chip;
    cg_u16 *p = spr_chip;
    int n = 0, i, j, last = 0, skip = s.nchip - CHIP_SHOW;   /* the newest CHIP_SHOW chips */
    if (s.phase == CG_I2_MAIN)
        for (i = s.nchip; i > 0; i--, c++) {
            int cx = c->x >> 4, cy = c->y >> 4;
            if (skip > 0) { skip--; continue; }
            if (cx < 0 || cx + c->w > 320 || cy < 0 || cy + c->h > PROWS) continue;
            for (j = n; j > 0 && (o[j - 1]->y >> 4) > cy; j--) o[j] = o[j - 1];   /* insertion by line */
            o[j] = c; n++;
        }
    for (i = 0; i < n; i++) {
        int cx, vs, ve, hs, h, mask, a, b, r;
        c = o[i];
        cx = c->x >> 4; vs = 56 + (c->y >> 4); h = c->h; ve = vs + h; hs = cx + 127;
        if (vs < last || p + 2 + 2 * h + 2 > spr_chip + CHIP_WORDS) continue;
        mask = (0xffff << (16 - c->w)) & 0xffff;
        a = mask; b = c->col == 25 ? 0 : mask;   /* value 1 ($777) or 3 ($bbb) */
        p[0] = (cg_u16)(((vs & 255) << 8) | ((hs >> 1) & 255));
        p[1] = (cg_u16)(((ve & 255) << 8) | (((vs >> 8) & 1) << 2) | (((ve >> 8) & 1) << 1) | (hs & 1));
        p += 2;
        for (r = h; r > 0; r--) { *p++ = (cg_u16)a; *p++ = (cg_u16)b; }
        last = ve;
    }
    p[0] = 0; p[1] = 0;
}

static void i2_show(void)
{
    const cg_u16 *pal = (const cg_u16 *)d2[I2_PAL];
    int i, black = s.phase == CG_I2_BOOT || s.phase == CG_I2_DONE, lvl = (cg_intro2_fade_up(&s) << 6) + cg_intro2_fade_down(&s);
    cg_u32 a;
    if (lvl != col_state) {   /* the colours change only with the fade step */
        col_state = lvl;
        for (i = 0; i < 16; i++) fmap[i] = (cg_u16)cg_fade_comp(i, cg_intro2_fade_up(&s), cg_intro2_fade_down(&s));
        for (i = 0; i < 32; i++) *col_slot[i] = fadec(pal[i]);
        *c0_slot = 0;   /* v2: always black (the original $222 from line $38) */
        *c31_slot = fadec(0x950);
        *yellow_slot = fadec(CG_I2_YELLOW);
        {   const cg_u16 *sky = (const cg_u16 *)d2[I2_SKY];
            for (i = 0; i < sky[0]; i++) {   /* the two moves: value words 2 apart */
                sky_slot[i][0] = fadec(sky[2 + 3 * i]);
                sky_slot[i][2] = fadec(sky[3 + 3 * i]);
            }
        }
    }
    a = (cg_u32)page[back] + TOP * PW;   /* v2: from row TOP */
    for (i = 0; i < 5; i++, a += PPL) { bpl_slot[i][0] = (cg_u16)(a >> 16); bpl_slot[i][2] = (cg_u16)a; }
    /* the vine (Liane): VSTART 40, HSTART d0 / 2 (bit 0 into H0), VSTOP min(y + 59, 160); rows $2800 / $3000 */
    if (s.vine_on && !black && (s.phase == CG_I2_MAIN || s.phase == CG_I2_FADE)) {
        int d0 = s.vine_col + 129;
        spr_vine[0] = (cg_u16)((40 << 8) | ((d0 >> 1) & 255));
        spr_vine[1] = (cg_u16)(((s.vine_stop & 255) << 8) | (d0 & 1));
        i = s.vine_stop - 40;
        if (i < 0) i = 0;
        if (i != vine_end) {   /* the rows are $2800 / $3000 (filled at the start); move the end marker */
            if (vine_end >= 0) { spr_vine[2 + 2 * vine_end] = 0x2800; spr_vine[3 + 2 * vine_end] = 0x3000; }
            spr_vine[2 + 2 * i] = 0; spr_vine[3 + 2 * i] = 0;
            vine_end = i;
        }
    } else { spr_vine[0] = 0; spr_vine[1] = 0; }
    i2_chip_sprite();
}

/* code review L20: the block's entries against their lengths, once after the load (port/core/cg_data.h): the
 * pictures' sizes, the bobs' boxes (25 images of 64 x 72), the scroller's text in the font, the animation, the sky */
static int i2_data_ok(void)
{
    static const cg_u32 min[I2_COUNT] = {5 * 40 * 207, 5 * 18 * 36, 0, 64, 18 * 20, 0, 0, 0, 0, 2 * HAMMER_WORDS};
    return block_sizes_ok(I2DATA, min, I2_COUNT) && boxes_ok(d2[I2_BOBS], block_len(I2DATA, I2_BOBS), 25, 4, 72) &&
           cg_intro2_scroll_ok(d2[I2_SCROLL], block_len(I2DATA, I2_SCROLL), (int)block_len(I2DATA, I2_FONT) / 10) &&
           cg_intro2_anim_ok(d2[I2_ANIM], block_len(I2DATA, I2_ANIM), 25) &&
           cg_list_ok(d2[I2_SKY], block_len(I2DATA, I2_SKY), 6, SKY_MAX);
}

void intro2_run(void)
{
    int i, k, lmb;
    music_load();
    disk_check(load_block(I2DATA, INTRO2_DISK, d2, I2_COUNT));
    disk_idle();
    data_check(i2_data_ok());
    boot_screen_end();   /* v2: the loading screen stays until the copper list below replaces it (no intro 1) */
    page[0] = PAGE0; page[1] = PAGE1;
    for (k = 0; k < 2; k++) {
        for (i = 0; i < 5; i++) {
            blit_clear(page[k] + i * PPL, PROWS, PW / 2, 0);
        }
        for (i = 0; i < 3; i++) drawn[k][i].on = 0;
        for (i = 0; i < CG_I2_TILES; i++) ptile[k][i] = 0;
        scroll_on[k] = 0; tile_dirty[k] = 0;
        for (i = 0; i < PROWS; i++) i2_copy_row(page[k], i);   /* v2: the whole picture at once (it fades in) */
    }
    for (i = 0; i < 120; i++) { spr_vine[2 + 2 * i] = 0x2800; spr_vine[3 + 2 * i] = 0x3000; }
    vine_end = -1; col_state = -1;
    spr_chip[0] = spr_chip[1] = 0;
    for (i = 0; i < 5 * 400; i++) sbuf[i] = 0;
    for (i = 0; i < 400; i++) sbuf[i] = 0xff;   /* InitSource: plane 0 all ones */
    cg_intro2_init(&s, d2[I2_ANIM], d2[I2_SCROLL], d2[I2_FONT]);
    back = 0; ticking = 0; song_b = 0;
    music_start(0);   /* song A, ticked from counter 466; sets the audio interrupt (level 4, $70) */
    i2_build_copper();
    i2_show();
    bwait();
    wait_line(WORK);
    set_copper(cop2);
    lmb = mouse_left();
    cleaned = 0;
    TIMING[1].max = TIMING[1].over = 0; TIMING[1].frames = TIMING[1].sum = 0;
    wait_frame(WORK);
    while (s.phase != CG_I2_DONE) {
        int l, n, n0, slow;
        slow = s.counter >= SLOW_FROM && s.counter < SLOW_TO;
        n = wait_frame(WORK);   /* frames since the last pass (2 when the drawing overran one) */
        if (slow && n < 2) n += wait_frame(WORK);   /* 25 Hz: a second frame */
        n0 = slow ? n - 1 : n;   /* the overrun count: frames beyond the planned ones */
        bwait();
        i2_show();
        back ^= 1;
        while ((k = read_key()) >= 0)   /* v2 (René 2026-12-23): Esc, Space, Return, Enter as the left button */
            if (k == 0x45 || k == 0x40 || k == 0x44 || k == 0x43) cg_intro2_click(&s);
        l = mouse_left();
        if (l && !lmb) cg_intro2_click(&s);   /* in the main phase: the fade */
        lmb = l;
        if (s.phase == CG_I2_FADE && !cleaned) { cleaned = 1; i2_clean(); }
        i2_step();
        while (--n > 0 && s.phase != CG_I2_DONE) i2_step();   /* catch up: the same speed and music tempo as the original */
        i2_draw_page();
        if (s.phase == CG_I2_MAIN) timing_end(&TIMING[1], n0);
#ifdef PROFILE   /* emulator tests: the state per frame */
        *(volatile cg_u32 *)0x100 += 1; *(volatile cg_u32 *)0x104 = (cg_u32)(16 + s.phase); *(volatile cg_u32 *)0x108 = (cg_u32)s.counter;
#endif
    }
    i2_show();
    wait_line(WORK);
    if (song_b) {   /* v2: song B plays on into the menu (its interrupt ticks it through the loads) */
        for (i = 0; i < 3; i++) if (hammer_cnt[i] > 0) REG(DMACON) = (cg_u16)(1 << i);   /* a hammer still playing */
        music_continue_irq();
    } else {
        REG(DMACON) = 0x0007;   /* a hammer sample still playing (a click during the hammering) */
        music_stop();
    }
}
