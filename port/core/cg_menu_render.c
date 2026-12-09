/* Software renderer of the main menu (desktop, iOS, web): the picture with the copper colour changes per line (the
 * selected item's bars, the setting labels) and the stage letter sprite, as the former Rust Menu::render.
 * Data: build/assets/menu/bin/menu.bin (make_menu.py). Output: 320 x 256 pixels 0x00RRGGBB. */
#include "cg_menu_render.h"

#define MENUCOLOR 0x965
#define MENUCOLOR2 0xECA

static cg_u32 rd32(const cg_u8 *p) { return (cg_u32)p[0] << 24 | (cg_u32)p[1] << 16 | (cg_u32)p[2] << 8 | p[3]; }
static cg_s32 rdu16(const cg_u8 *p) { return (p[0] << 8) | p[1]; }
static cg_u32 rgb(cg_s32 v) { return (cg_u32)((v >> 8) & 15) * 17 << 16 | (cg_u32)((v >> 4) & 15) * 17 << 8 | (cg_u32)(v & 15) * 17; }

int cg_menu_render_check(const cg_u8 *bin, cg_u32 len)
{
    return len >= 24 && bin[0] == 'C' && bin[1] == 'G' && bin[2] == 'F' && bin[3] == 'X' && rdu16(bin + 6) >= 4 &&
           rd32(bin + 8 + 4 * 3) < len;
}

/* the colour of a labelled register (the menu code patches them), -1 = not one of them */
static cg_s32 over(const CgMenu *m, int label)
{
    int on;
    if (label <= 6) on = label == m->mouse_pos;
    else if (label == 7) on = !m->joy2;    /* mouse */
    else if (label == 8) on = m->joy2;     /* Joystick */
    else if (label == 9) on = m->ccn;      /* CCNon */
    else if (label == 10) on = !m->ccn;    /* CCNoff */
    else return -1;
    return on ? MENUCOLOR2 : MENUCOLOR;
}

void cg_menu_render(const CgMenu *m, const cg_u8 *bin, cg_u32 *out)
{
    const cg_u8 *pic = bin + rd32(bin + 8), *pal = bin + rd32(bin + 12), *cop = bin + rd32(bin + 16), *font = bin + rd32(bin + 20);
    cg_s32 st[32], v;
    int i, n = rdu16(cop), k = 0, y, x;
    for (i = 0; i < 32; i++) st[i] = rdu16(pal + 2 * i);
    for (i = 0; i < n; i++) {   /* the initial block (line < 0): only the labelled registers, patched by the menu code */
        const cg_u8 *e = cop + 2 + 8 * i;
        if ((cg_s16)rdu16(e) < 0 && (v = over(m, rdu16(e + 6))) >= 0) st[rdu16(e + 2) & 31] = v;
    }
    while (k < n && (cg_s16)rdu16(cop + 2 + 8 * k) < 0) k++;
    for (y = 0; y < CG_MENU_H; y++) {
        cg_u32 p[32];
        while (k < n && (cg_s16)rdu16(cop + 2 + 8 * k) <= y) {
            const cg_u8 *e = cop + 2 + 8 * k;
            int label = rdu16(e + 6);
            k++;
            v = over(m, label);
            if (v < 0) v = label == 11 ? rdu16(pal + 2 * 13) : rdu16(e + 4);   /* rightcol: colour 13 of the palette */
            st[rdu16(e + 2) & 31] = v;
        }
        for (i = 0; i < 32; i++) p[i] = rgb(st[i]);
        if (cg_menu_wiped(m, y)) for (x = 0; x < CG_MENU_W; x++) out[y * CG_MENU_W + x] = p[0];
        else for (x = 0; x < CG_MENU_W; x++) out[y * CG_MENU_W + x] = p[pic[y * CG_MENU_W + x] & 31];
    }
    if (m->sprite) {   /* stage letter (sprite 4, colour 27): glyph rows 1..7 doubled in x and y, at x 239, line $7b */
        cg_u32 col = rgb(st[27]);
        const cg_u8 *g = font + (m->stage - 32) * 10 + 1;
        int r, dy, dx;
        for (r = 0; r < 7; r++)
            for (x = 0; x < 8; x++)
                if ((g[r] >> (7 - x)) & 1)
                    for (dy = 0; dy < 2; dy++)
                        for (dx = 0; dx < 2; dx++) out[(0x7b - 0x2c + 2 * r + dy) * CG_MENU_W + 239 + 2 * x + dx] = col;
    }
}
