/* Software renderer of intro 1: see cg_intro1_render.h. As the former Rust Intro1::render. */
#include "cg_intro1_render.h"
#include "cg_topaz.h"

#define PX 154   /* frame (0, 0) = page pixel (154, -30) */
#define PY 30
static const cg_u32 GRAD[8] = {0xddddee, 0xccccee, 0xaaaaee, 0x9999ee, 0x8888ee, 0x6666ee, 0x4444ee, 0x2222ee};
static const char *const TEXTS[2] = {"   \xa9 1988-95 by Ren\xe9 Straub", "\xa9 1988-95 by Ren\xe9 Straub"};

static cg_u32 rd32(const cg_u8 *p) { return (cg_u32)p[0] << 24 | (cg_u32)p[1] << 16 | (cg_u32)p[2] << 8 | p[3]; }
static const cg_u8 *sec(const cg_u8 *bin, int i) { return bin + rd32(bin + 8 + 4 * i); }
static cg_u32 rgb(cg_s32 v) { return (cg_u32)((v >> 8) & 15) * 17 << 16 | (cg_u32)((v >> 4) & 15) * 17 << 8 | (cg_u32)(v & 15) * 17; }

const cg_u8 *cg_intro1_tables(const cg_u8 *bin) { return sec(bin, 0); }

/* into the 512-wide page: the bitplane pointer sits 20 bytes (160 px) into the 64-byte line, so x >= 352 runs off
 * the end of a line and wraps to the left edge of the next line */
static void draw_bob(cg_u8 *buf, const CgI1Bob *b, const cg_u8 *sheet, int sheet_w, int w, int h, int sx)
{
    long base = (long)b->y * 512 + 160 + b->x;
    int r, c;
    for (r = 0; r < h; r++)
        for (c = 0; c < w; c++) {
            cg_u8 v = sheet[r * sheet_w + sx + c];
            long di = base + r * 512 + c;
            if (!(v & 0x80)) continue;
            if (di >= 0 && di < 512 * 232) buf[di] = v & 31;
        }
}

void cg_intro1_render(const CgIntro1 *s, const cg_u8 *bin, int text, CgIntro1Render *rr, cg_u32 *out)
{
    const cg_u8 *page = sec(bin, 1), *star;
    cg_u32 p[32], grad[8];
    int i, fx, fy, r, k = s->faded * 17;
    for (i = 0; i < 512 * 230; i++) rr->buf[i] = page[i];
    for (; i < 512 * 232; i++) rr->buf[i] = 0;
    if (s->phase != CG_I1_FADE) {   /* the bobs from the main phase on; they stay (frozen) afterwards */
        draw_bob(rr->buf, &s->herby, sec(bin, 2), 1536, 96, 72, s->herby.img * 96);
        draw_bob(rr->buf, &s->logo, sec(bin, 3), 176, 176, 50, 0);
    }
    for (i = 0; i < 32; i++) p[i] = rgb(s->pal[i]);
    for (fy = 0; fy < CG_I1_H; fy++) {
        int py = fy - PY;
        for (fx = 0; fx < CG_I1_W; fx++) {
            cg_u32 c = p[py < 0 || py >= 232 ? 0 : rr->buf[py * 512 + fx + PX] & 31];
            out[fy * CG_I1_FB_W + 2 * fx] = c;
            out[fy * CG_I1_FB_W + 2 * fx + 1] = c;
        }
    }
    if ((star = cg_intro1_star(s)) != 0) {   /* a star cut off by a click stays (sprite, frozen) and fades too */
        int left = 2 * s->star_x - 107, top = s->star_y - 26;
        cg_u32 col = p[19];   /* both sprite planes set: colour 3 = sprite palette entry 19 */
        for (r = 0; r < 25; r++) {
            int w = star[2 * r] << 8 | star[2 * r + 1], b;
            for (b = 0; b < 16; b++) {
                int x = left + b, y = top + r;
                if (!((w >> (15 - b)) & 1) || x < 0 || x >= CG_I1_W || y < 0 || y >= CG_I1_H) continue;
                out[y * CG_I1_FB_W + 2 * x] = col;
                out[y * CG_I1_FB_W + 2 * x + 1] = col;
            }
        }
    }
    for (i = 0; i < 8; i++) {   /* the copyright line fades with the rest: every channel k darker */
        cg_u32 c = GRAD[i], o = 0;
        int sh;
        for (sh = 16; sh >= 0; sh -= 8) { int v = (int)((c >> sh) & 255) - k; o |= (cg_u32)(v < 0 ? 0 : v) << sh; }
        grad[i] = o;
    }
    cg_topaz_draw(out, CG_I1_FB_W, CG_I1_H, 465, 242, TEXTS[text ? 1 : 0], grad);   /* hires: x 465, line 242 */
}
