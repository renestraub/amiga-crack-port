/* Software renderer of the menu's pages ABOUT and HOW TO PLAY (cg_info.h; desktop, iOS, web; the Amiga draws them in
 * port/amiga/game/info.c): the menu picture with the page's gradient (menu.bin section 6 / 7), then the page's draw
 * items (cg_info_items) in order: texts in the menu font (section 4) or the small font (section 5), the pictures
 * (section 8, in their true colours; the layout: section 9) with a black shadow 2 px right / down, the ball's paths and the arrows with a black
 * shadow 1 px right / down, the buttons' squares carved into the slab. The hit area under the pointer is drawn white.
 * v2, René 2026-12-27. Output: 320 x 200 pixels 0x00RRGGBB (CG_MENU_H). */
#include "cg_info_render.h"

static cg_u32 rd32(const cg_u8 *p) { return (cg_u32)p[0] << 24 | (cg_u32)p[1] << 16 | (cg_u32)p[2] << 8 | p[3]; }
static int rw(const cg_u8 *p) { return (p[0] << 8) | p[1]; }
static const cg_u8 *section(const cg_u8 *bin, int k) { return bin + rd32(bin + 8 + 4 * k); }

static void plot(cg_u32 *out, int x, int y, cg_u32 c)
{
    if (x >= 0 && x < CG_MENU_W && y >= 0 && y < CG_MENU_H) out[y * CG_MENU_W + x] = c;
}

static void picture(const cg_u8 *bin, cg_u32 *out, const CgInfoItem *it)
{
    CgInfoPic p;
    int x0 = it->x, y0 = it->y, x, y, pass;
    if (!cg_info_pic(section(bin, 8), it->arg, &p)) return;
    if (it->align == CG_IA_CENTRE) { x0 -= p.w / 2; y0 -= p.h / 2; }
    for (pass = 0; pass < 2; pass++)   /* the shadow, then the picture */
        for (y = 0; y < p.h; y++)
            for (x = 0; x < p.w; x++) {
                int k = p.pix[y * p.w + x];
                if (!k || k > p.ncol) continue;   /* 0 = clear; past the palette: not drawn (code review L19) */
                if (pass) plot(out, x0 + x, y0 + y, cg_menu_rgb(rw(p.rgb + 2 * (k - 1))));
                else plot(out, x0 + x + 2, y0 + y + 2, 0);
            }
}

static void points(cg_u32 *out, const cg_s16 *xs, const cg_s16 *ys, int n, cg_u32 c)
{
    int k;
    for (k = 0; k < n; k++) plot(out, xs[k] + 1, ys[k] + 1, 0);
    for (k = 0; k < n; k++) plot(out, xs[k], ys[k], c);
}

void cg_info_render(const CgInfo *in, const cg_u8 *bin, cg_u32 *out)
{
    CgMenuFont big, small;
    CgInfoItem it[CG_INFO_MAXITEMS];
    int n = cg_info_items(in, section(bin, 9), it), k, px = 0, pw = 0;
    cg_menu_render_pic(bin, in->page == CG_PAGE_ABOUT ? 6 : 7, out);
    if (!cg_menu_font_init(&big, section(bin, 4), 0x10000) || !cg_menu_font_init(&small, section(bin, 5), 0x10000)) return;
    for (k = 0; k < n; k++) {
        const CgInfoItem *t = &it[k];
        int hot = t->hit != CG_IH_NONE && t->hit == in->hover;
        cg_u32 col = hot ? cg_menu_rgb(big.col_hover)
                   : t->col == CG_IC_VALUE ? cg_menu_rgb(big.col_value)
                   : t->col == CG_IC_BRIGHT ? cg_menu_rgb(CG_INFO_BRIGHT)
                   : cg_menu_rgb(big.col_label);
        switch (t->kind) {
        case CG_II_BIG: case CG_II_SMALL: {
            const CgMenuFont *ft = t->kind == CG_II_BIG ? &big : &small;
            int w = cg_menu_font_width(ft, t->text), x = t->x;
            if (t->align == CG_IA_CENTRE) x -= w / 2;
            else if (t->align == CG_IA_RIGHT) x -= w;
            else if (t->align == CG_IA_AFTER) x = px + pw + t->x;
            cg_menu_render_text(ft, out, x, t->y, t->text, col);
            px = x; pw = w;
            break;
        }
        case CG_II_PIC: picture(bin, out, t); break;
        case CG_II_PATH: case CG_II_ARROW: {   /* the line's points, then drawn: points() reads the n written */
            cg_s16 xs[160], ys[160];
            int np = t->kind == CG_II_PATH ? cg_info_path(t, xs, ys, 160) : cg_info_arrow(t, xs, ys, 160);
            points(out, xs, ys, np, col);
            break;
        }
        case CG_II_BUTTON:
            cg_menu_render_carve(bin, out, t->x, t->y);
            cg_menu_render_triangle(out, t->x, t->y, t->arg ? 1 : -1, col);
            break;
        }
    }
}
