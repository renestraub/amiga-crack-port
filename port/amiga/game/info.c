/* New Amiga version: the menu's pages ABOUT and HOW TO PLAY (v2, René 2026-12-27; state, rules and layout: the C
 * core, port/core/cg_info.c; the software renderer port/core/cg_info_render.c draws the same items). menu.c runs them
 * in its loop (the pointer, the input) and calls here when a page is to be shown:
 *   info_draw: the page into a page screen not shown (MEM_M_PAGE0 / 1): the empty picture (MEM_M_CLEAN, all 200
 *     rows), then the items: texts in the menu font (colour 26 = label, 29 = value, 17 = bright) or the small
 *     font (MD_SFONT), the pictures (MD_PICS) in their Amiga colours with a black shadow 2 px right / down, the ball's
 *     paths and the arrows with a black shadow 1 px right / down, the buttons' squares carved (cg_menu_carve) with
 *     their triangles in colour 29. By the CPU, once per page (several frames; the page shown stays meanwhile).
 *   info_copper: its copper list (MEM_M_PCOP): the menu list's head on the page screen, the page's gradient (MD_COP_ABOUT /
 *     _HOWTO, make_menu.py) and per line: from CG_INFO_COL_Y colours 17 = $DDD, 18 = $FFF, at each enemy's first row
 *     its three colours in 14..16, at the BACK line the slots of colours 26 / 29 (menu.c: white under the pointer),
 *     at CG_INFO_COL_END colours 14..18 back to the picture's (its ground uses them). Built below the picture
 *     (menu.c: wait_line(MWORK)), so the copper never runs a half-written list. */
#include "menu.h"

static CgMenuFont sft;   /* the small font */

static void draw_pic(cg_u8 *pic, const CgInfoItem *it)
{
    CgInfoPic p;
    int x0 = it->x, y0 = it->y, x, y, pass;
    const cg_u8 *s;
    if (!cg_info_pic(md[MD_PICS], it->arg, &p)) return;
    if (it->align == CG_IA_CENTRE) { x0 -= p.w >> 1; y0 -= p.h >> 1; }
    for (pass = 0; pass < 2; pass++) {   /* the shadow (colour 0), then the picture */
        s = p.pix;
        for (y = 0; y < p.h; y++)
            for (x = 0; x < p.w; x++, s++) {
                int k = *s;
                if (!k || k > p.ncol) continue;   /* 0 = clear; past the palette: not drawn (code review L19) */
                if (pass) menu_plot(pic, x0 + x, y0 + y, p.amiga[k - 1]);
                else menu_plot(pic, x0 + x + 2, y0 + y + 2, 0);
            }
    }
}

static void draw_points(cg_u8 *pic, const cg_s16 *xs, const cg_s16 *ys, int n, int c)
{
    int k;
    for (k = 0; k < n; k++) menu_plot(pic, xs[k] + 1, ys[k] + 1, 0);
    for (k = 0; k < n; k++) menu_plot(pic, xs[k], ys[k], c);
}

static int colour(int col) { return col == CG_IC_VALUE ? CG_MENU_VALUE_COL : col == CG_IC_BRIGHT ? 17 : CG_MENU_LABEL_COL; }

void info_draw(const CgInfo *in, cg_u8 *pic)
{
    static CgInfoItem it[CG_INFO_MAXITEMS];
    static cg_s16 xs[160], ys[160];
    int n, k, px = 0, pw = 0;
    if (!sft.nchars && !cg_menu_font_init(&sft, md[MD_SFONT], block_len(MEM_M_DATA, MD_SFONT))) halt(0xf0f);
    {   /* the whole empty picture: nothing else writes the page screens (rows 0..29 and 180..199 showed what an earlier
         * screen had left in that memory while only the slab's rows were copied) */
        cg_u32 *d = (cg_u32 *)pic, *s = (cg_u32 *)MEM_M_CLEAN;
        int w;
        for (w = (5 * MPLANE) >> 2; w; w--) *d++ = *s++;
    }
    n = cg_info_items(in, md[MD_LAYOUT], it);
    for (k = 0; k < n; k++) {
        const CgInfoItem *t = &it[k];
        switch (t->kind) {
        case CG_II_BIG: case CG_II_SMALL: {
            const CgMenuFont *f = t->kind == CG_II_BIG ? &menu_ft : &sft;
            int w = cg_menu_font_width(f, t->text), x = t->x;
            if (t->align == CG_IA_CENTRE) x -= w >> 1;
            else if (t->align == CG_IA_RIGHT) x -= w;
            else if (t->align == CG_IA_AFTER) x = px + pw + t->x;
            menu_text(pic, f, x, t->y, t->text, colour(t->col));
            px = x; pw = w;
            break;
        }
        case CG_II_PIC: draw_pic(pic, t); break;
        case CG_II_PATH: draw_points(pic, xs, ys, cg_info_path(t, xs, ys, 160), colour(t->col)); break;
        case CG_II_ARROW: draw_points(pic, xs, ys, cg_info_arrow(t, xs, ys, 160), colour(t->col)); break;
        case CG_II_BUTTON:
            menu_carve(pic, t->x, t->y);
            menu_triangle(pic, t->x, t->y, t->arg ? 1 : -1, CG_MENU_VALUE_COL);
            break;
        }
    }
}

/* the copper's extra moves of a page, by line: (line, register, colour) */
#define MAXX 40
static cg_s16 xl[MAXX], xr[MAXX];
static cg_u16 xv[MAXX];
static int nx;
static void extra(int line, int reg, cg_u16 v)
{
    int k = nx;
    if (nx >= MAXX) return;
    while (k > 0 && xl[k - 1] > line) { xl[k] = xl[k - 1]; xr[k] = xr[k - 1]; xv[k] = xv[k - 1]; k--; }   /* by line, stable */
    xl[k] = (cg_s16)line; xr[k] = (cg_s16)reg; xv[k] = v; nx++;
}

void info_copper(const CgInfo *in, const cg_u8 *pic, cg_u16 **lab, cg_u16 **val)
{
    static CgInfoItem it[CG_INFO_MAXITEMS];
    const cg_u16 *pal = (const cg_u16 *)md[MD_PAL];
    const cg_u16 *c = (const cg_u16 *)md[in->page == CG_PAGE_ABOUT ? MD_COP_ABOUT : MD_COP_HOWTO], *e = c + 1;
    cg_u16 *p = menu_cop_head(MEM_M_PCOP, pic);
    int n = c[0], k, ln, x = 0, items = cg_info_items(in, md[MD_LAYOUT], it), backln = CG_INFO_BTN_Y - 1;
    nx = 0;
    extra(CG_INFO_COL_Y, 17, CG_INFO_BRIGHT);
    extra(CG_INFO_COL_Y, 18, 0xfff);
    for (k = 0; k < items; k++) {   /* the enemies' colours from their first row */
        const CgInfoItem *t = &it[k];
        CgInfoPic q;
        int i;
        if (t->kind != CG_II_PIC || !cg_info_pic(md[MD_PICS], t->arg, &q)) continue;
        for (i = 0; i < q.ncol; i++)
            if (q.amiga[i] >= 14 && q.amiga[i] <= 16)
                extra(t->align == CG_IA_CENTRE ? t->y - (q.h >> 1) : t->y, q.amiga[i], (cg_u16)((q.rgb[2 * i] << 8) | q.rgb[2 * i + 1]));
    }
    for (k = 14; k <= 18; k++) extra(CG_INFO_COL_END, k, pal[k]);
    for (ln = 0; ln < CG_MENU_H; ln++) {
        int waited = 0;
        if (ln == backln) {
            p = menu_cwait(p, ln); waited = 1;
            *lab = p + 1; p = cmove(p, COLOR00 + 2 * CG_MENU_LABEL_COL, menu_ft.col_label);
            *val = p + 1; p = cmove(p, COLOR00 + 2 * CG_MENU_VALUE_COL, menu_ft.col_value);
        }
        for (; x < nx && xl[x] == ln; x++) {
            if (!waited) { p = menu_cwait(p, ln); waited = 1; }
            p = cmove(p, (cg_u16)(COLOR00 + 2 * xr[x]), xv[x]);
        }
        for (; n > 0 && e[0] == ln; n--) {   /* line, register, colour */
            if (!waited) { p = menu_cwait(p, ln); waited = 1; }
            p = cmove(p, (cg_u16)(COLOR00 + 2 * (e[1] & 31)), e[2]);
            e += 3;
        }
    }
    p = menu_cwait(p, CG_MENU_H);   /* the border below the window black */
    p = cmove(p, COLOR00, 0);
    COP_END(p, MEM_M_PCOP, MCOP_N);
}
