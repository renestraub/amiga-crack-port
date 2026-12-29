/* Software renderer of intro 2: see cg_intro2_render.h. As the former Rust Intro2::render / compose_idx. */
#include "cg_intro2_render.h"

#define W CG_I2_W
#define VR CG_I2_VR
#define SW (64 * 25)   /* bob sheet width */

static cg_u32 rd32(const cg_u8 *p) { return (cg_u32)p[0] << 24 | (cg_u32)p[1] << 16 | (cg_u32)p[2] << 8 | p[3]; }
const cg_u8 *cg_intro2_section(const cg_u8 *bin, int i) { return bin + rd32(bin + 8 + 4 * i); }
static cg_u32 c12(int r, int g, int b) { return (cg_u32)(r * 17) << 16 | (cg_u32)(g * 17) << 8 | (cg_u32)(b * 17); }

/* the picture as built up to now: the logo's tiles (the fade in / out dims the whole frame at the end) */
static void build_base(const CgIntro2 *s, const cg_u8 *bin, cg_u8 *idx)
{
    const cg_u8 *bg = cg_intro2_section(bin, 5), *stone = cg_intro2_section(bin, 6);
    int i, t, x, y;
    for (i = 0; i < W * VR; i++) idx[i] = bg[i];
    for (t = 0; t < CG_I2_TILES; t++) {
        if (!s->tile_t[t]) continue;
        for (y = 0; y < 9; y++) {
            int a = (t & 3) * 9 + y;
            if (a == 0 || a == 35) continue;   /* the original never draws rows 0 and 35 of the stone picture (CopyListe) */
            for (x = 0; x < 16; x++) {
                int sx = (t >> 2) * 16 + x;
                idx[(123 + a) * W + 80 + sx] = stone[a * 144 + sx];
            }
        }
    }
    for (i = 0; i < s->two_shown; i++) {   /* v2: CRACK², the pixels of the 2 shown so far */
        cg_u16 v = s->two_px[i];
        idx[(CG_I2_TWO_Y + ((v >> 5) & 31)) * W + CG_I2_TWO_X + (v & 31)] = (cg_u8)(v >> 10);
    }
}

/* the chips and sparks of the strikes, in front of the Herbies */
static void draw_chips(const CgIntro2 *s, cg_u8 *idx)
{
    int i, x, y;
    for (i = 0; i < s->nchip; i++) {
        int cx = s->chip[i].x >> 4, cy = s->chip[i].y >> 4;
        for (y = 0; y < s->chip[i].h; y++)
            for (x = 0; x < s->chip[i].w; x++)
                if (cx + x >= 0 && cx + x < W && cy + y >= 0 && cy + y < VR) idx[(cy + y) * W + cx + x] = s->chip[i].col;
    }
}

/* v2: the two vertical bamboo posts that cross the rail (lashed with the grey X) stand in front of the Herbies: the
 * bobs do not draw over their pixels (columns 62..67 and 227..232, rows 164..173 of the picture) */
static int in_post(int row, int col)
{
    return row >= 164 && row <= 173 && ((col >= 62 && col <= 67) || (col >= 227 && col <= 232));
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
            if (col < W && row < VR && !in_post((int)row, (int)col)) out[row * W + col] = v & 31;
        }
}

void cg_intro2_render(const CgIntro2 *s, const cg_u8 *bin, CgIntro2Render *rr, cg_u32 *out)
{
    const cg_u8 *sky = cg_intro2_section(bin, 8);   /* count, then line, colour 29, colour 30 */
    int k = 0, nsky = (sky[0] << 8) | sky[1];
    cg_u32 sky29 = 0, sky30 = 0;
    const cg_u8 *pal = cg_intro2_section(bin, 4), *mask = cg_intro2_section(bin, 3);
    cg_u32 base_pal[32];
    int i, r, x, up, down, black = s->phase == CG_I2_BOOT || s->phase == CG_I2_DONE;
    for (i = 0; i < 32; i++) base_pal[i] = (cg_u32)pal[3 * i] << 16 | (cg_u32)pal[3 * i + 1] << 8 | pal[3 * i + 2];
    if (!black) {
        build_base(s, bin, rr->idx);
        if (s->phase == CG_I2_MAIN) {
            for (i = 0; i < s->nsnap; i++) draw_bob(rr->idx, cg_intro2_section(bin, 7), s->snap[i].x, s->snap[i].y, s->snap[i].img);
            draw_chips(s, rr->idx);
            if (s->counter >= 900)   /* CopyScroll: mask and text both shifted right by 15 px */
                for (r = 0; r < 20; r++)
                    for (x = 0; x < 129; x++)
                        if ((mask[r * 18 + (x >> 3)] >> (7 - (x & 7))) & 1) rr->idx[(62 + r) * W + 95 + x] = s->sbuf[r * 160 + x];
        }
    }
    for (r = 0; r < VR; r++) {   /* the colours per line: COLOR00 (the original $222; v2 black, René 2026-12-12: the
                                  * background and the rows the fade clears), the sky gradient (29, 30: v2 dithered), the scroller (31;
                                  * v2: yellow below it, for the 2 of CRACK²) */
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
        if (line >= CG_I2_YELLOW_LINE) p[31] = c12(CG_I2_YELLOW >> 8, (CG_I2_YELLOW >> 4) & 15, CG_I2_YELLOW & 15);   /* v2: the 2 of CRACK² */
        if (r < CG_I2_TOP || r >= CG_I2_TOP + CG_I2_H) continue;   /* v2: cut (the sky gradient above still counts) */
        for (x = 0; x < W; x++) {
            cg_u32 c = black ? 0 : p[rr->idx[r * W + x] & 31];
            out[(r - CG_I2_TOP) * CG_I2_FB_W + 2 * x] = c;
            out[(r - CG_I2_TOP) * CG_I2_FB_W + 2 * x + 1] = c;
        }
    }
    if (!black && (s->phase == CG_I2_MAIN || s->phase == CG_I2_FADE) && s->vine_on) {   /* the vine (sprite) */
        int last = s->vine_stop - 57, vk;
        cg_u32 cols[3];
        cols[0] = base_pal[27]; cols[1] = base_pal[26]; cols[2] = base_pal[25];
        if (last > CG_I2_TOP + CG_I2_H - 1) last = CG_I2_TOP + CG_I2_H - 1;
        for (r = CG_I2_TOP; r <= last; r++)
            for (vk = 0; vk < 3; vk++) {
                cg_u32 *o = out + (r - CG_I2_TOP) * CG_I2_FB_W;
                x = s->vine_col + 2 + vk;
                if (x >= 0 && x < W) { o[2 * x] = cols[vk]; o[2 * x + 1] = cols[vk]; }
            }
    }
    up = cg_intro2_fade_up(s); down = cg_intro2_fade_down(s);   /* v2: the fade in / out of the colour components */
    if (up < 15 || down > 0)
        for (i = 0; i < CG_I2_FB_W * CG_I2_H; i++) out[i] = cg_fade_rgb(out[i], up, down);
}
