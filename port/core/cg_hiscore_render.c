/* Software renderer of the hall of fame: see cg_hiscore_render.h. As the former Rust Hiscore::compose / render. */
#include "cg_hiscore_render.h"

#define W CG_HI_W
#define H CG_HI_H
#define TW CG_HI_TW

static cg_u32 rd32(const cg_u8 *p) { return (cg_u32)p[0] << 24 | (cg_u32)p[1] << 16 | (cg_u32)p[2] << 8 | p[3]; }
static int rdu16(const cg_u8 *p) { return p[0] << 8 | p[1]; }
const cg_u8 *cg_hiscore_section(const cg_u8 *bin, int i) { return bin + rd32(bin + 8 + 4 * i); }
static cg_u32 rgb(int c) { return (cg_u32)((c >> 8) & 15) * 17 << 16 | (cg_u32)((c >> 4) & 15) * 17 << 8 | (cg_u32)(c & 15) * 17; }

void cg_hiscore_render(const CgHiscore *h, const cg_u8 *bin, CgHiscoreRender *rr, cg_u32 *out)
{
    const CgHiView *v = &h->view;
    const cg_u8 *pic = cg_hiscore_section(bin, 1), *init = cg_hiscore_section(bin, 2), *ev = cg_hiscore_section(bin, 3);
    const cg_u8 *mask = cg_hiscore_section(bin, 4), *font = cg_hiscore_section(bin, 5), *bobs = cg_hiscore_section(bin, 6);
    cg_u8 *cur = rr->cur;
    int i, n, r, k, y, x, b, nev = rdu16(ev), ke = 0, st[32];
    if (!rr->built || rr->gen != v->text_gen) {   /* the text page, built anew with the list */
        CgHiscore t = *h;
        t.blank_pos = v->blank_pos;
        cg_hiscore_build_text(&t, font, rr->t);
        rr->gen = v->text_gen; rr->built = 1;
    }
    for (i = 0; i < W * H; i++) cur[i] = pic[i];
    for (n = 0; n < 8; n++) {   /* PrintName: the name on the sign (plane 3 of 8 x 10 cells at x 40, y 41) */
        const cg_u8 *g = font + ((unsigned char)v->sign[n] - 32) * 10;
        for (r = 0; r < 10; r++)
            for (k = 0; k < 8; k++) {
                int j = (41 + r) * W + 40 + n * 8 + k;
                cur[j] = (cg_u8)((cur[j] & 0xF7) | ((g[r] >> (7 - k)) & 1 ? 8 : 0));
            }
    }
    if (v->cursor >= 0)   /* v2: the blinking cursor under the next letter's cell (rows 8..9, plane 3 as the letters) */
        for (r = 8; r < 10; r++)
            for (k = 0; k < 7; k++) cur[(41 + r) * W + 40 + v->cursor * 8 + k] |= 8;
    for (y = 0; y < 160; y++)   /* CopyToPic: planes 3 + 4 of the 176 x 160 window := mask ? text : picture */
        for (b = 0; b < TW; b++) {
            cg_u8 m = mask[y * TW + b], t;
            if (!m) continue;
            t = rr->t[(v->sr + y) * TW + b];
            for (k = 0; k < 8; k++)
                if ((m >> (7 - k)) & 1) {
                    int j = (13 + y) * W + 144 + b * 8 + k;
                    cur[j] = (cg_u8)((cur[j] & 7) | ((t >> (7 - k)) & 1 ? 24 : 0));
                }
        }
    if (v->overlay) {   /* DrawBobs step 2: plane 3 of the sign (10 rows) into the new list row (y 83). The original copies
                         * x 32..111 to x 176; v2: only the name, x 40..103 to x 184 (the board's edges made yellow bars
                         * beside the place number and the score); v2: only the letters Herby has hammered (row_n) */
        int xe = 8 + (v->row_n << 3);
        for (r = 0; r < 10; r++)
            for (x = 8; x < xe; x++) {
                int bit = (cur[(41 + r) * W + 32 + x] >> 3) & 1, j = (83 + r) * W + 176 + x;
                cur[j] = (cg_u8)((cur[j] & 7) | (bit ? 24 : 0));
            }
        if (v->bob && v->df >= 0) {   /* cookie cut over all 5 planes; 4 words wide, shift x & 15 (right edge clipped) */
            const cg_u8 *f = bobs + v->df * 64 * 72;
            for (y = 0; y < 72; y++) {
                int py = v->dy + y, c;
                if (py < 0 || py >= H) continue;
                for (c = 0; c < 64 - (v->dx & 15); c++) {
                    int sx = v->dx + c - 64;
                    cg_u8 p = f[y * 64 + c];
                    if (sx < 0 || sx >= W || !(p & 0x80)) continue;
                    cur[py * W + sx] = p & 31;
                }
            }
        }
    }
    if (v->eye)   /* CloseEye: planes 2 + 3 set, the others clear */
        for (y = 25; y < 29; y++) for (x = 72; x < 80; x++) cur[y * W + x] = 12;
    for (i = 0; i < 32; i++) st[i] = rdu16(init + 2 * i);
    for (y = 0; y < H; y++) {   /* the copper colour changes per line */
        cg_u32 p[32];
        while (ke < nev && (cg_s16)rdu16(ev + 2 + 6 * ke) <= y) { st[rdu16(ev + 4 + 6 * ke) & 31] = rdu16(ev + 6 + 6 * ke); ke++; }
        for (i = 0; i < 32; i++) p[i] = rgb((cg_fade_comp((st[i] >> 8) & 15, v->appear, v->wipe) << 8) |
                                            (cg_fade_comp((st[i] >> 4) & 15, v->appear, v->wipe) << 4) |
                                            cg_fade_comp(st[i] & 15, v->appear, v->wipe));   /* v2: the fade in / out */
        for (x = 0; x < W; x++) out[y * W + x] = p[cur[y * W + x] & 31];
    }
}
