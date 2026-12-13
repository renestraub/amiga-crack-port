/* Software renderer of intro 2: see cg_intro2_render.h. As the former Rust Intro2::render / compose_idx. */
#include "cg_intro2_render.h"
#include "cg_topaz.h"

#define W CG_I2_W
#define VR CG_I2_VR
#define SW (64 * 25)   /* bob sheet width */
static const cg_u32 GRAD[9] = {0xeeeeee, 0xddddee, 0xccccee, 0xbbbbee, 0xaaaaee, 0x9999ee, 0x7777ee, 0x5555ee, 0x3333ee};
static const char TEXT[] = "   \xa9 1988-95 by Ren\xe9 Straub";

static cg_u32 rd32(const cg_u8 *p) { return (cg_u32)p[0] << 24 | (cg_u32)p[1] << 16 | (cg_u32)p[2] << 8 | p[3]; }
const cg_u8 *cg_intro2_section(const cg_u8 *bin, int i) { return bin + rd32(bin + 8 + 4 * i); }
static cg_u32 c12(int r, int g, int b) { return (cg_u32)(r * 17) << 16 | (cg_u32)(g * 17) << 8 | (cg_u32)(b * 17); }

/* the picture as built up to now: revealed rows, the stone rows, the rows the fade has cleared */
static void build_base(const CgIntro2 *s, const cg_u8 *bin, cg_u8 *idx)
{
    const cg_u8 *bg = cg_intro2_section(bin, 5), *stone = cg_intro2_section(bin, 6);
    int i, k, x;
    if (s->phase == CG_I2_REVEAL) {
        for (i = 0; i < W * VR; i++) idx[i] = 0;
        for (i = 0; i < 2 * s->pf && i < 104; i++) {
            int r1 = 1 + 2 * i, r2 = 206 - 2 * i;
            for (x = 0; x < W; x++) { idx[r1 * W + x] = bg[r1 * W + x]; idx[r2 * W + x] = bg[r2 * W + x]; }
        }
        return;
    }
    for (i = 0; i < W * VR; i++) idx[i] = bg[i];
    for (k = 0; k < s->stone_n; k++) {
        int a = cg_intro2_stone_order(k);
        for (x = 0; x < 144; x++) idx[(123 + a) * W + 80 + x] = stone[a * 144 + x];
    }
    if (s->phase == CG_I2_FADE)
        for (i = 0; i < 2 * s->pf && i < 104; i++) {
            int r1 = 1 + 2 * i, r2 = 206 - 2 * i;
            for (x = 0; x < W; x++) { idx[r1 * W + x] = 0; idx[r2 * W + x] = 0; }
        }
}

static void draw_bob(cg_u8 *out, const cg_u8 *bobs, int bx, int by, int img)
{
    int sh = bx & 15, r, p;
    long b0 = (long)by * 48 + ((bx >> 3) & ~1), ox = img * 64L;
    if (img < 0) return;
    for (r = 0; r < 72; r++)
        for (p = 0; p < 64 - sh; p++) {
            cg_u8 v = bobs[r * SW + ox + p];
            long abs = (b0 + r * 48L) * 8 + p + sh, row, col;
            if (!(v & 0x80) || abs < 0) continue;
            row = abs / 384; col = abs % 384;
            if (col < W && row < VR) out[row * W + col] = v & 31;
        }
}

void cg_intro2_render(const CgIntro2 *s, const cg_u8 *bin, CgIntro2Render *rr, cg_u32 *out)
{
    const cg_u8 *sky = cg_intro2_section(bin, 8);   /* count, then line, colour 29, colour 30 */
    int k = 0, nsky = (sky[0] << 8) | sky[1];
    cg_u32 sky29 = 0, sky30 = 0;
    const cg_u8 *pal = cg_intro2_section(bin, 4), *mask = cg_intro2_section(bin, 3);
    cg_u32 base_pal[32];
    int i, r, x, black = s->phase == CG_I2_BOOT || s->phase == CG_I2_DONE;
    for (i = 0; i < 32; i++) base_pal[i] = (cg_u32)pal[3 * i] << 16 | (cg_u32)pal[3 * i + 1] << 8 | pal[3 * i + 2];
    if (!black) {
        build_base(s, bin, rr->idx);
        if (s->phase == CG_I2_MAIN) {
            for (i = 0; i < s->nsnap; i++) draw_bob(rr->idx, cg_intro2_section(bin, 7), s->snap[i].x, s->snap[i].y, s->snap[i].img);
            if (s->counter >= 900)   /* CopyScroll: mask and text both shifted right by 15 px */
                for (r = 0; r < 20; r++)
                    for (x = 0; x < 129; x++)
                        if ((mask[r * 18 + (x >> 3)] >> (7 - (x & 7))) & 1) rr->idx[(62 + r) * W + 95 + x] = s->sbuf[r * 160 + x];
        }
    }
    for (r = 0; r < VR; r++) {   /* the colours per line: COLOR00 (the original $222; v2 black, René 2026-12-12: the
                                  * background and the rows the fade clears), the sky gradient (29, 30: v2 dithered), the scroller (31) */
        cg_u32 p[32];
        int line = 56 + r;
        for (i = 0; i < 32; i++) p[i] = base_pal[i];
        p[0] = c12(0, 0, 0);
        for (; k < nsky && line >= ((sky[2 + 6 * k] << 8) | sky[3 + 6 * k]); k++) {
            sky29 = c12(0, 0, sky[5 + 6 * k] & 15);
            sky30 = c12(0, 0, sky[7 + 6 * k] & 15);
        }
        p[29] = sky29;
        p[30] = sky30;
        if (line >= 0x76) p[31] = c12(9, 5, 0);
        for (x = 0; x < W; x++) {
            cg_u32 c = black ? 0 : p[rr->idx[r * W + x] & 31];
            out[r * CG_I2_FB_W + 2 * x] = c;
            out[r * CG_I2_FB_W + 2 * x + 1] = c;
        }
    }
    for (i = VR * CG_I2_FB_W; i < CG_I2_H * CG_I2_FB_W; i++) out[i] = 0;
    if (!black && (s->phase == CG_I2_MAIN || s->phase == CG_I2_FADE) && s->vine_on) {   /* the vine (sprite) */
        int last = s->vine_stop - 57, k;
        cg_u32 cols[3];
        cols[0] = base_pal[27]; cols[1] = base_pal[26]; cols[2] = base_pal[25];
        if (last > VR - 1) last = VR - 1;
        for (r = 0; r <= last; r++)
            for (k = 0; k < 3; k++) {
                x = s->vine_col + 2 + k;
                if (x >= 0 && x < W) { out[r * CG_I2_FB_W + 2 * x] = cols[k]; out[r * CG_I2_FB_W + 2 * x + 1] = cols[k]; }
            }
    }
    if (s->phase != CG_I2_BOOT) cg_topaz_draw(out, CG_I2_FB_W, CG_I2_H, 420, VR + 3, TEXT, GRAD);   /* Move(420, 10) */
}
