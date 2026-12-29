/* The data's inner structure against its section's length: see cg_data.h (code review L20). Loading-time code (once
 * per load): plain loops, no speed rules. */
#include "cg_data.h"
#include "cg_info.h"

static cg_u32 rw(const cg_u8 *p) { return (cg_u32)p[0] << 8 | p[1]; }
static cg_s32 rs(const cg_u8 *p) { return (cg_s16)(p[0] << 8 | p[1]); }
static cg_u32 rl(const cg_u8 *p) { return (cg_u32)p[0] << 24 | (cg_u32)p[1] << 16 | (cg_u32)p[2] << 8 | p[3]; }

#if CG_VIEW   /* the hosts' CGFX files only (the Amiga's blocks have a table of lengths) */
cg_u32 cg_cgfx_len(const cg_u8 *bin, cg_u32 len, int i)
{
    cg_u32 k = rw(bin + 6), o = rl(bin + 8 + 4 * i);
    return ((cg_u32)i + 1 < k ? rl(bin + 12 + 4 * i) : len) - o;
}
#endif

int cg_list_ok(const cg_u8 *p, cg_u32 len, cg_u32 rec, cg_u32 max)
{
    cg_u32 n;
    if (!p || len < 2) return 0;
    n = rw(p);
    return n <= max && 2 + n * rec <= len;
}

int cg_colour_list_ok(const cg_u8 *p, cg_u32 len)
{
    cg_u32 i, n;
    if (!cg_list_ok(p, len, 6, 0xffff)) return 0;
    for (i = 0, n = rw(p); i < n; i++)
        if (rw(p + 4 + 6 * i) >= 32) return 0;
    return 1;
}

#if CG_VIEW   /* gfx.bin: the hosts' renderer only (the Amiga's game block: game.c game_data_ok) */
int cg_gfx_events_ok(const cg_u8 *p, cg_u32 len)
{
    cg_u32 i, n;
    if (!cg_list_ok(p, len, 8, 0xffff)) return 0;
    for (i = 0, n = rw(p); i < n; i++) {
        const cg_u8 *e = p + 2 + 8 * i;   /* line; register, kind, index, 0; value */
        if (e[2] >= 32 || (e[3] == 1 && e[4] >= 16) || (e[3] == 2 && e[4] >= 32)) return 0;
    }
    return 1;
}

/* the largest index the cycle counters start from (cg_game.c: c1cnt <= 176, c2cnt <= 180, read halved) */
#define CYC1_START 88
#define CYC2_START 90
int cg_gfx_cycle_ok(const cg_u8 *p, cg_u32 len)
{
    cg_u32 n1, end1, n2, end2;
    if (!p || len < 8) return 0;
    n1 = rw(p); end1 = rw(p + 2); n2 = rw(p + 4); end2 = rw(p + 6);
    if (8 + 2 * (n1 + n2) > len) return 0;
    if (end1 < CYC1_START) end1 = CYC1_START;
    if (end2 < CYC2_START) end2 = CYC2_START;
    return end1 < n1 + n2 && end2 < n2;   /* list 1 runs on into list 2 (cg_render.c: mem1 = list1, list2) */
}
#endif

/* a count word and that many words inside [p, end): the words' start, or 0 */
static const cg_u8 *words(const cg_u8 *p, const cg_u8 *end, cg_u32 per, cg_u32 *n)
{
    if (!p || end - p < 2) return 0;
    *n = rw(p) * per;
    if ((cg_u32)(end - p - 2) / 2 < *n) return 0;
    return p + 2;
}
/* images in a sequence: below nimg (negative words are the readers' marks: -1 again, -3 stop; no image) */
static int images_ok(const cg_u8 *w, cg_u32 n, int nimg)
{
    cg_u32 i;
    for (i = 0; i < n; i++)
        if (rs(w + 2 * i) >= nimg) return 0;
    return 1;
}

int cg_intro2_anim_ok(const cg_u8 *p, cg_u32 len, int nimg)
{
    const cg_u8 *end, *w;
    cg_u32 n;
    int k;
    if (!p) return 0;
    end = p + len;
    for (k = 0; k < 9; k++) {   /* sequences 1..3, move lists 1..4, sequence 5, move list 5 (cg_intro2.c mk_bob) */
        if (!(w = words(p, end, 1, &n))) return 0;
        if ((k < 3 || k == 7) && !images_ok(w, n, nimg)) return 0;
        if (k == 6 && n < 3) return 0;   /* bob 4: swing_bob reads entry n / 3 - 1 */
        p = w + 2 * n;
    }
    return 1;
}

int cg_intro2_scroll_ok(const cg_u8 *p, cg_u32 len, int nglyph)
{
    const cg_u8 *t;
    cg_u32 n, i = 0;
    if (!p || !(t = words(p, p + len, 1, &n))) return 0;
    while (i < n) {   /* as print_tick reads it, from the start to the 0 */
        cg_s32 c = rs(t + 2 * i);
        if (c == 0) return 1;
        if (c == -1) { if (i + 1 >= n) return 0; i += 2; continue; }
        if (c < 32 || c >= 32 + nglyph) return 0;
        i++;
    }
    return 0;
}

int cg_hiscore_anim_ok(const cg_u8 *p, cg_u32 len, int nframes)
{
    const cg_u8 *end, *w;
    cg_u32 n;
    int k;
    if (!p) return 0;
    end = p + len;
    for (k = 0; k < 5; k++) {   /* sequences 1..3, move lists 1..2 (cg_hiscore.c table) */
        if (!(w = words(p, end, k < 3 ? 1 : 3, &n))) return 0;
        if (k < 3 && !images_ok(w, n, nframes)) return 0;
        p = w + 2 * n;
    }
    return 1;
}

int cg_info_pics_ok(const cg_u8 *p, cg_u32 len)
{
    cg_u32 n, id;
    if (!p || len < 2) return 0;
    n = rw(p);
    if (n < CG_PP_COUNT || 2 + 4 * n > len) return 0;
    for (id = 0; id < n; id++) {   /* w, h, ncol words; ncol $RGB words; ncol bytes (padded to even); w x h bytes */
        cg_u32 o = rl(p + 2 + 4 * id), w, h, nc;
        if (o > len || len - o < 6) return 0;
        w = rw(p + o); h = rw(p + o + 2); nc = rw(p + o + 4);
        if (w < 1 || w > 32 || h < 1 || h > CG_MENU_H || nc > 256) return 0;
        if (len - o - 6 < 2 * nc + ((nc + 1) & ~1u) + w * h) return 0;
    }
    return 1;
}

int cg_info_layout_ok(const cg_u8 *p, cg_u32 len)
{
    cg_u32 pg, k;
    if (!p || len < 2 + 2 * CG_PAGES || rw(p) < CG_PAGES) return 0;
    if (2 + 2 * rw(p) > len) return 0;
    for (pg = 0; pg < CG_PAGES; pg++) {
        cg_u32 o = rw(p + 2 + 2 * pg), n;
        if (o > len || len - o < 2) return 0;
        n = rw(p + o);
        if ((len - o - 2) / 16 < n) return 0;
        for (k = 0; k < n; k++) {   /* kind, col, align, arg, hit, flags; x, y, x1, y1; text offset */
            const cg_u8 *it = p + o + 2 + 16 * k;
            cg_u32 to = rw(it + 14), e;
            cg_s32 x = rs(it + 6), y = rs(it + 8) + ((it[5] & 1) ? 5 : 0) + ((it[5] & 4) ? 3 : 0);   /* as moved
                                                                      * with a pre-release line (cg_info_items) */
            if (it[0] > CG_II_BUTTON) return 0;
            if (it[0] <= CG_II_SMALL && to == 0) return 0;   /* a text item without its text */
            if (to >= 3) {   /* a text of the layout: ends in a 0 inside it */
                if (to >= len) return 0;
                for (e = to; e < len && p[e]; e++) {}
                if (e >= len) return 0;
            }
            if (it[0] == CG_II_PIC && it[3] >= CG_PP_COUNT) return 0;
            /* the carve and the triangle write without clipping (cg_menu_render.c, the Amiga's menu.c: three words
             * from the square's word on, x + 1 for the triangle's shadow) */
            if (it[0] == CG_II_BUTTON && (x < 0 || x > 286 || y < 0 || y > CG_MENU_H - CG_MENU_BTN_H)) return 0;
        }
    }
    return 1;
}
