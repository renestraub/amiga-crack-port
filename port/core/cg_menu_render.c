/* Software renderer of the main menu (desktop, iOS, web): the picture with the copper colour changes per line, then the
 * texts in the menu font. v2 menu (René 2026-12-12): the picture is the empty stone (art/menu_stone.png, section 0);
 * the copper events hold only what v2 uses (make_menu.py: the softened gradient and colour 13 back at the ground); all
 * texts (cg_menu.h) are drawn from the menu font (section 4): labels, values, the item under the pointer in white (as
 * the original's copper highlight).
 * Data: build/assets/menu/bin/menu.bin (make_menu.py). Output: 320 x 200 pixels 0x00RRGGBB
 * (CG_MENU_H: the picture has 200 rows, v2), faded in / out (cg_menu_fade_up / _down). */
#include "cg_menu_render.h"

static cg_u32 rd32(const cg_u8 *p) { return (cg_u32)p[0] << 24 | (cg_u32)p[1] << 16 | (cg_u32)p[2] << 8 | p[3]; }
static cg_s32 rdu16(const cg_u8 *p) { return (p[0] << 8) | p[1]; }
static cg_u32 rgb(cg_s32 v) { return (cg_u32)((v >> 8) & 15) * 17 << 16 | (cg_u32)((v >> 4) & 15) * 17 << 8 | (cg_u32)(v & 15) * 17; }

int cg_menu_render_check(const cg_u8 *bin, cg_u32 len)
{
    return len >= 28 && bin[0] == 'C' && bin[1] == 'G' && bin[2] == 'F' && bin[3] == 'X' && rdu16(bin + 6) >= 5 &&
           rd32(bin + 8 + 4 * 4) < len;
}

#define MAXGLYPHS 24

/* a text from pen position x, letters' top row y: all shadows (black), then all letters (colour) */
static void text(const CgMenuFont *ft, cg_u32 *out, int x, int y, const char *t, cg_u32 colour)
{
    int chr[MAXGLYPHS], cx[MAXGLYPHS], n = cg_menu_font_layout(ft, t, x, chr, cx, MAXGLYPHS), pass, i, r, b;
    for (pass = 0; pass < 2; pass++)
        for (i = 0; i < n; i++)
            for (r = 0; r < ft->cell_h; r++) {
                int row = y - ft->oy + r;
                cg_u32 bits;
                if (row < 0 || row >= CG_MENU_H) continue;
                bits = pass ? cg_menu_font_letter(ft, chr[i], r) : cg_menu_font_shadow(ft, chr[i], r);
                for (b = 0; bits; b++, bits <<= 1) {
                    int px = cx[i] + b;
                    if ((bits & 0x80000000u) && px >= 0 && px < CG_MENU_W) out[row * CG_MENU_W + px] = pass ? colour : 0;
                }
            }
}

/* v2: the triangles of an item's previous / next buttons (the squares are in the picture): shadow, then the triangle */
static void arrows(cg_u32 *out, int item, cg_u32 colour)
{
    int d, pass, r, c;
    for (d = -1; d <= 1; d += 2) {
        int x0 = cg_menu_button_x(item, d), y0 = cg_menu_item_y(item) - CG_MENU_BTN_UP + CG_MENU_ARROW_Y;
        if (x0 < 0) continue;
        for (pass = 0; pass < 2; pass++)
            for (r = 0; r < CG_MENU_ARROW_H; r++) {
                unsigned bits = cg_menu_arrow_row(d, r);
                for (c = 0; c < 16; c++)
                    if (bits & (0x8000u >> c)) out[(y0 + r + 1 - pass) * CG_MENU_W + x0 + c + 1 - pass] = pass ? colour : 0;
            }
    }
}

void cg_menu_render(const CgMenu *m, const cg_u8 *bin, cg_u32 *out)
{
    const cg_u8 *pic = bin + rd32(bin + 8), *pal = bin + rd32(bin + 12), *cop = bin + rd32(bin + 16);
    CgMenuFont ft;
    cg_s32 st[32];
    int i, n = rdu16(cop), k = 0, y, x, up, down;
    for (i = 0; i < 32; i++) st[i] = rdu16(pal + 2 * i);
    for (y = 0; y < CG_MENU_H; y++) {   /* the copper events (line, register, colour; make_menu.py) */
        cg_u32 p[32];
        while (k < n && rdu16(cop + 2 + 6 * k) <= y) {
            const cg_u8 *e = cop + 2 + 6 * k;
            k++;
            st[rdu16(e + 2) & 31] = rdu16(e + 4);
        }
        for (i = 0; i < 32; i++) p[i] = rgb(st[i]);
        for (x = 0; x < CG_MENU_W; x++) out[y * CG_MENU_W + x] = p[pic[y * CG_MENU_W + x] & 31];
    }
    if (!cg_menu_font_init(&ft, bin + rd32(bin + 24), 0x10000)) return;
    for (i = 0; i < CG_MENU_ITEMS; i++) {
        int hover = i == m->mouse_pos, yy = cg_menu_item_y(i);
        const char *v = cg_menu_value(m, i);
        text(&ft, out, CG_MENU_LABEL_X, yy, cg_menu_label(i), rgb(hover ? ft.col_hover : ft.col_label));
        if (v) text(&ft, out, CG_MENU_VALUE_X, yy, v, rgb(hover ? ft.col_hover : ft.col_value));
        arrows(out, i, rgb(hover ? ft.col_hover : ft.col_value));
    }
    up = cg_menu_fade_up(m); down = cg_menu_fade_down(m);   /* v2: the fade in / out of the colour components */
    if (up < 15 || down > 0)
        for (i = 0; i < CG_MENU_W * CG_MENU_H; i++) out[i] = cg_fade_rgb(out[i], up, down);
}
