/* Software renderer of the coconut game: see cg_coconut_render.h. As the former Rust Coconut::draw / render. */
#include "cg_coconut_render.h"

#define W CG_CCN_W
#define H CG_CCN_H

static cg_u32 rd32(const cg_u8 *p) { return (cg_u32)p[0] << 24 | (cg_u32)p[1] << 16 | (cg_u32)p[2] << 8 | p[3]; }
const cg_u8 *cg_coconut_section(const cg_u8 *bin, int i) { return bin + rd32(bin + 8 + 4 * i); }

/* DrawBobs2 (blitter cookie cut at word aligned x, shift x & 15): the last (x & 15) columns of a row are cut off, x
 * beyond the line wraps into the next line; 255 = transparent */
static void bob(cg_u8 *dst, const cg_u8 *src, int w, int h, int fr, int x, int y)
{
    int s = x & 15, r, c;
    long base = (long)fr * w * h;
    for (r = 0; r < h; r++) {
        int yy = y + r;
        if (yy < 0 || yy >= H) continue;
        for (c = 0; c < w - s; c++) {
            cg_u8 v = src[base + r * w + c];
            long o = (long)yy * W + x + c;
            if (v != 255 && o >= 0 && o < (long)W * H) dst[o] = v;
        }
    }
}

static cg_u32 rgb(int v) { return (cg_u32)((v >> 8) & 15) * 17 << 16 | (cg_u32)((v >> 4) & 15) * 17 << 8 | (cg_u32)(v & 15) * 17; }

static void spr(cg_u8 *dst, const cg_u16 *lines, int x, cg_u8 col)   /* sprite lines at y 8 */
{
    int r, b;
    for (r = 0; r < 16; r++)
        for (b = 0; b < 16; b++)
            if ((lines[r] >> (15 - b)) & 1 && x + b < W) dst[(8 + r) * W + x + b] = col;
}

void cg_coconut_render(const CgCoconut *c, const cg_u8 *bin, CgCoconutRender *rr, cg_u32 *out)
{
    const CgCcnSnap *s = &c->cur;
    const cg_u8 *bg = cg_coconut_section(bin, 5), *font = cg_coconut_section(bin, 9);
    cg_u32 pal[32];
    int i;
    for (i = 0; i < W * H; i++) rr->scr[i] = bg[i];
    bob(rr->scr, cg_coconut_section(bin, 6), 112, 57, s->b[0].img, s->b[0].x, s->b[0].y);
    bob(rr->scr, cg_coconut_section(bin, 7), 80, 28, s->b[1].img - 26, s->b[1].x, s->b[1].y);
    bob(rr->scr, cg_coconut_section(bin, 8), 32, 16, s->b[2].img - 33, s->b[2].x, s->b[2].y);
    spr(rr->scr, s->spr[0], 11, 21);    /* sprites 2/3: colour 1 = register 21 */
    spr(rr->scr, s->spr[1], 23, 21);
    spr(rr->scr, s->spr[2], 211, 25);   /* sprites 4/5: register 25 */
    spr(rr->scr, s->spr[3], 223, 25);
    for (i = 0; i < 32; i++) pal[i] = rgb(s->col[i]);
    /* the copper list (copperlCCN): from line $10, above the picture, colours 21 and 25 white (the time and the count:
     * sprites at rows 8..23) and 27 $00c (for the whole picture); from line $40 (row 24) 21 / 25 = $666 / $ddd */
    pal[27] = rgb(0x00c);
    for (i = 0; i < W * H; i++) {
        if (i == 24 * W) { pal[21] = rgb(0x666); pal[25] = rgb(0xddd); }
        else if (i == 0) { pal[21] = rgb(0xfff); pal[25] = rgb(0xfff); }
        out[i] = pal[rr->scr[i] & 31];
    }
    if (c->paused) {   /* not in the original: the pause text */
        static const char T[] = "GAME PAUSED";
        int n, r, k;
        for (n = 0; T[n]; n++)
            for (r = 0; r < 10; r++) {
                cg_u8 b = font[(T[n] - 32) * 10 + r];
                for (k = 0; k < 8; k++) if ((b >> (7 - k)) & 1) out[(60 + r) * W + 116 + n * 8 + k] = 0xffff00;
            }
    }
}
