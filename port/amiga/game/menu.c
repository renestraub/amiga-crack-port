/* New Amiga version: the main menu (Menu of game.s; the state and rules are the C core's, port/core/cg_menu.c, shared
 * with the desktop, iOS and web apps); this file feeds the input and draws.
 * v2 menu (René 2026-12-12): the empty stone picture of the menu block, 5 planes, shown directly (320 x 200,
 * the rows below the 200 shown were cut); all texts (cg_menu.h: START, HISCORE, STAGE:, DIFFICULTY:, MUSIC:, EFFECTS: and the values) drawn into it
 * by the CPU from the menu font (MD_FONT; shadows first, then letters, as cg_menu_render.c): the labels in colour 26,
 * the values in colour 29. A value that changes is drawn again on its box restored from a copy of the empty picture
 * (MEM_M_CLEAN). The copper sets colours 26 / 29 per item line: white on the item under the pointer (as the
 * original's highlight bars). v2 (René 2026-12-23): STAGE and DIFFICULTY have previous / next buttons, squares carved
 * into the picture by make_menu.py with a triangle in colour 29 drawn by draw_arrows (the core takes the clicks). The original copper list's other colour changes per line (colour 13) stay.
 * Mouse: the original took the item from the vertical mouse counter (zones of 32 counts, wrapping round after 256);
 * v2 (René 2026-12-21): a pointer (a stone hammer, sprites 6 + 7 attached; it fades with the copper's colours) moved
 * by both counters, held at the screen's edges; 2 counts = 1 pixel, the odd count carried over (René 2026-12-21: 1 count
 * = 1 pixel was too fast to hit an item), a move of PTR_FAST+ counts in a frame counts twice (a flick still crosses the screen);
 * the core takes the item under it (cg_menu_pointer / cg_menu_down with the position, as on the desktop: a click
 * beside the items chooses nothing; the name entry test area: the top left Herby). Left / right button choose (DIFFICULTY, STAGE: right = back;
 * STAGE steps at once and counts on while held, faster and faster).
 * Keys: H = hall of fame (the original: Space; v2 René 2026-12-23: Space = Return), cursor up / down, cursor left / right = the value, Return = choose, N = name
 * entry test with the lowest score that makes the list (not in the original). After 4800 frames (96 s) without
 * input: demo and hall of fame in turns (MenuCnt, FromMenu). Leaving: the original's DelScrLine wipe (4 lines per
 * frame); v2 (2026-12-18): no wipe and no opening, the picture fades in from black and out when leaving (cg_menu_fade_up / _down:
 * the copper's colours scaled from MEM_M_COPB, the copy at full brightness; no second screen buffer).
 * Music as on the shipped disk (the 1995 source has it commented out): LoadSound, song B, the player ticked every
 * frame (also during the fade out), cleanup at the end; v2: MUSIC switches it at once, and it fades out with the
 * picture into the game or the demo (cg_menu_music_volume).
 * v2 (René 2026-12-27): HOW TO PLAY and ABOUT open the pages of port/core/cg_info.h (drawn by info.c) at once: each is
 * drawn into a page screen not shown (MEM_M_PAGE0 / 1, a copy of the empty picture), then shown with its own copper
 * list (MEM_M_PCOP); the menu's picture stays as it is, so the way back is a switch of the copper list. The pointer and
 * this loop serve both. The buttons' squares are carved by the code (cg_menu_carve, from the empty picture's copy).
 * Memory (memmap.h): the music file (MUSIC), the menu block MEM_M_DATA, its copper list MEM_M_COP and the copy of it
 * MEM_M_COPB, the picture copy MEM_M_CLEAN, the pages' screens and copper list. */
#include "menu.h"
#include "cg_data.h"

#define MWORK 245                /* first line after the display window ($2c + CG_MENU_H 200; the original 256) */
#define IDLE_FRAMES 4800
#define MAXG 40                  /* glyphs per text (v2 2026-12-27: the pages' lines) */

const cg_u8 *md[MD_COUNT];
CgMenuFont menu_ft;
#define ft menu_ft
#define MDATA MEM_M_DATA
#define mcop MEM_M_COP
#define clean MEM_M_CLEAN
#define mcopb MEM_M_COPB
static cg_u16 *lab_col[CG_MENU_ITEMS], *val_col[CG_MENU_ITEMS];   /* the copper's COLOR26 / COLOR29 values per item */

/* v2 (René 2026-12-21): the mouse pointer is a stone hammer, sprites 6 + 7 attached (colour 16 + a 4-bit index), hot
 * spot = the head's top tip. Colours of the picture the copper never changes per line (19 / 25 / 21 the
 * stone; not 13, 26..29: gradients and texts) and 20, 30, 31, unused by the picture: wood, outline, light wood.
 * K outline 30, L light stone 19, M stone 25, D dark stone 21, W wood 20, H light wood 31. */
#define PTR_SPR 6                /* and 7 */
#define PTR_FAST 10              /* counts per frame from which a move counts twice (2 counts = 1 pixel below) */
#define PTR_OUT 0x000            /* colour 30 */
#define PTR_LIGHT 0xdb8          /* colour 31 */
#define PTR_WOOD 0x965           /* colour 20 */
#define PTR_H 15
#define PTR_FLIP 1               /* 1: mirrored (handle to the bottom right, head on the left) */
#define PTR_HX (PTR_FLIP ? 15 - 8 : 8)   /* the hot spot: the head's top tip (column 8, row 1 of PTR_ART) */
#define PTR_HY 1
#define PTR_WORDS (4 + 2 * PTR_H)   /* one sprite: control words, rows, end */
static const char *const PTR_ART[PTR_H] = {
    "      KKKK",
    "     KKLLKK",
    "    KKMMMLKK",
    "    KDMMMLLKK",
    "    KDDMMMLMKK",
    "    KKDDMMMLLKK",
    "     KKDDMMMLLK",
    "    KKHWDDMMMKK",
    "   KKHWWKDDMKK",
    "  KKHWWKKKDKK",
    " KKHWWKK KKK",
    "KKHWWKK",
    "KHWWKK",
    "KKWKK",
    " KKK" };
static int ptr_index(char c)
{
    switch (c) {
    case 'K': return 30 - 16;
    case 'L': return 19 - 16;
    case 'M': return 25 - 16;
    case 'D': return 21 - 16;
    case 'W': return 20 - 16;
    case 'H': return 31 - 16;
    }
    return 0;
}
static void ptr_init(void)
{
    cg_u16 *s = MEM_M_PTR, *t = MEM_M_PTR + PTR_WORDS;   /* sprite 6: index bits 0, 1; sprite 7: bits 2, 3 */
    int r, c;
    for (r = 0; r < PTR_H; r++) {
        cg_u16 p0 = 0, p1 = 0, p2 = 0, p3 = 0;
        for (c = 0; PTR_ART[r][c]; c++) {
            cg_u16 bit = (cg_u16)(PTR_FLIP ? 0x8000 >> (15 - c) : 0x8000 >> c);
            int i = ptr_index(PTR_ART[r][c]);
            if (i & 1) p0 |= bit;
            if (i & 2) p1 |= bit;
            if (i & 4) p2 |= bit;
            if (i & 8) p3 |= bit;
        }
        s[2 + 2 * r] = p0; s[3 + 2 * r] = p1; t[2 + 2 * r] = p2; t[3 + 2 * r] = p3;
    }
    s[0] = s[1] = t[0] = t[1] = 0;
    s[2 + 2 * PTR_H] = s[3 + 2 * PTR_H] = t[2 + 2 * PTR_H] = t[3 + 2 * PTR_H] = 0;
}
/* the pointer's hot spot at menu pixel (x, y) (as the game's sprites: HSTART = x + SPR_X0, half pixel in word 1), both sprites
 * of the pair at the same place, the odd one attached; rows 0 = hidden */
static void ptr_place(int x, int y, int rows)
{
    cg_s32 hx = x - PTR_HX + SPR_X0;
    cg_u16 *s = MEM_M_PTR, *t = MEM_M_PTR + PTR_WORDS;
    spr_pos(s, y - PTR_HY + 0x2c, hx >> 1, rows);
    if (rows) s[1] |= (cg_u16)(hx & 1);
    t[0] = s[0];
    t[1] = rows ? (cg_u16)(s[1] | 0x80) : 0;
}

int menu_row40(int y) { return (y << 5) + (y << 3); }   /* y * 40 without a multiplication */
#define row40 menu_row40

cg_u16 *menu_cwait(cg_u16 *p, int ln) { return cop_wait(p, (cg_u16)(((0x2c + ln) << 8) | 0x07)); }
#define cwait menu_cwait

cg_u16 *menu_cop_head(cg_u16 *p, const cg_u8 *pic)
{
    const cg_u16 *pal = (const cg_u16 *)md[MD_PAL];
    int i;
    cop_begin(p, MCOP_N);   /* both lists (MEM_M_COP, MEM_M_PCOP) start here and have MCOP_N words */
    p = cmove(p, DIWSTRT, 0x2c81); p = cmove(p, DIWSTOP, 0xf4c1); p = cmove(p, DDFSTRT, 0x38); p = cmove(p, DDFSTOP, 0xd0);
    p = cmove(p, BPLCON0, 0x5200); p = cmove(p, BPLCON1, 0); p = cmove(p, BPLCON2, 0x24);
    p = cmove(p, BPL1MOD, 0); p = cmove(p, BPL2MOD, 0);
    for (i = 0; i < 5; i++) {
        cg_u32 a = (cg_u32)(pic + i * MPLANE);
        p = cmove(p, BPL1PTH + 4 * i, (cg_u16)(a >> 16)); p = cmove(p, BPL1PTH + 4 * i + 2, (cg_u16)a);
    }
    for (i = 0; i < 8; i++) {   /* v2: sprites 6 + 7 the pointer, no others */
        cg_u32 a = i == PTR_SPR ? (cg_u32)MEM_M_PTR : i == PTR_SPR + 1 ? (cg_u32)(MEM_M_PTR + PTR_WORDS) : (cg_u32)spr_null;
        p = cmove(p, SPR0PTH + 4 * i, (cg_u16)(a >> 16)); p = cmove(p, SPR0PTH + 4 * i + 2, (cg_u16)a);
    }
    for (i = 0; i < 32; i++)
        p = cmove(p, COLOR00 + 2 * i, i == CG_MENU_LABEL_COL ? ft.col_label : i == CG_MENU_VALUE_COL ? ft.col_value
                                      : i == 20 ? PTR_WOOD : i == 30 ? PTR_OUT : i == 31 ? PTR_LIGHT : pal[i]);
    return p;
}

/* code review L20: the menu block's entries against their lengths, once after the load (port/core/cg_data.h): the
 * picture and palette, the copper events (the menu's, the pages'), both fonts, the pages' pictures and layout */
static int menu_data_ok(void)
{
    static const cg_u32 min[MD_COUNT] = {5 * MPLANE, 64};
    CgMenuFont f;
    int i;
    if (!block_sizes_ok(MDATA, min, MD_COUNT)) return 0;
    for (i = MD_COPPER; i <= MD_COP_HOWTO; i++)
        if (i != MD_FONT && i != MD_SFONT && !cg_colour_list_ok(md[i], block_len(MDATA, i))) return 0;
    return cg_menu_font_init(&f, md[MD_FONT], block_len(MDATA, MD_FONT)) &&
           cg_menu_font_init(&f, md[MD_SFONT], block_len(MDATA, MD_SFONT)) &&
           cg_info_pics_ok(md[MD_PICS], block_len(MDATA, MD_PICS)) && cg_info_layout_ok(md[MD_LAYOUT], block_len(MDATA, MD_LAYOUT));
}

static void menu_copper(cg_u8 *pic)
{
    const cg_u16 *c = (const cg_u16 *)md[MD_COPPER], *e = c + 1;
    cg_u16 *p = menu_cop_head(mcop, pic);
    int n = c[0], k = 0, ln, item = 0;
    for (ln = 0; ln < CG_MENU_H; ln++) {   /* per line: the item's text colours, the copper events (make_menu.py) */
        int waited = 0, ty = item < CG_MENU_ITEMS ? cg_menu_item_y(item) - ft.oy : -1;
        if (ln == ty) {
            p = cwait(p, ln); waited = 1;
            lab_col[item] = p + 1; p = cmove(p, COLOR00 + 2 * CG_MENU_LABEL_COL, ft.col_label);
            val_col[item] = p + 1; p = cmove(p, COLOR00 + 2 * CG_MENU_VALUE_COL, ft.col_value);
            item++;
        }
        for (; k < n && e[0] == ln; k++) {   /* line, register, colour */
            if (!waited) { p = cwait(p, ln); waited = 1; }
            p = cmove(p, COLOR00 + 2 * (e[1] & 31), e[2]);
            e += 3;
        }
    }
    p = cwait(p, CG_MENU_H);   /* the border below the window black */
    p = cmove(p, COLOR00, 0);
    COP_END(p, mcop, MCOP_N);
}

/* the text t in font f from pen position x, letters' top row y, in colour col: all shadows (colour 0), then letters */
void menu_text(cg_u8 *pic, const CgMenuFont *f, int x, int y, const char *t, int col)
{
    int chr[MAXG], cx[MAXG], n = cg_menu_font_layout(f, t, x, chr, cx, MAXG), pass, i, r, pl;
    for (pass = 0; pass < 2; pass++)
        for (i = 0; i < n; i++) {
            int sh = cx[i] & 15;
            cg_u8 *base = pic + ((cx[i] >> 4) << 1);
            if (cx[i] < 0 || cx[i] >= CG_MENU_W - 32) continue;   /* code review L20: the three words stay in the row
                                                                  * (the pages' places are data) */
            for (r = 0; r < f->cell_h; r++) {
                int row = y - f->oy + r;
                cg_u32 bits = pass ? cg_menu_font_letter(f, chr[i], r) : cg_menu_font_shadow(f, chr[i], r);
                cg_u16 w0, w1, w2;
                cg_u8 *d;
                if (!bits || row < 0 || row >= CG_MENU_H) continue;
                w0 = (cg_u16)(bits >> (16 + sh)); w1 = (cg_u16)(bits >> sh); w2 = sh ? (cg_u16)(bits << (16 - sh)) : 0;
                d = base + row40(row);
                for (pl = 0; pl < 5; pl++, d += MPLANE) {
                    cg_u16 *q = (cg_u16 *)d;
                    if (pass && ((col >> pl) & 1)) { q[0] |= w0; q[1] |= w1; q[2] |= w2; }
                    else { q[0] &= (cg_u16)~w0; q[1] &= (cg_u16)~w1; q[2] &= (cg_u16)~w2; }
                }
            }
        }
}

static void draw_text(cg_u8 *pic, int x, int y, const char *t, int col) { menu_text(pic, &ft, x, y, t, col); }

/* v2 (René 2026-12-23): the triangle of a previous / next button in its square: the shadow (colour 0) one right and one
 * down, then the triangle in colour col (the menu: the value colour, the copper's per line: white with its line) */
void menu_triangle(cg_u8 *pic, int x0, int y0, int dir, int col)
{
    int pass, r, pl;
    y0 += CG_MENU_ARROW_Y;
    for (pass = 0; pass < 2; pass++) {
        int x = pass ? x0 : x0 + 1, sh = x & 15;
        cg_u8 *base = pic + ((x >> 4) << 1);
        for (r = 0; r < CG_MENU_ARROW_H; r++) {
            cg_u32 bits = (cg_u32)cg_menu_arrow_row(dir, r) << 16;
            cg_u16 w0 = (cg_u16)(bits >> (16 + sh)), w1 = (cg_u16)(bits >> sh), w2 = sh ? (cg_u16)(bits << (16 - sh)) : 0;
            cg_u8 *q8 = base + row40(pass ? y0 + r : y0 + r + 1);
            for (pl = 0; pl < 5; pl++, q8 += MPLANE) {
                cg_u16 *q = (cg_u16 *)q8;
                if (pass && ((col >> pl) & 1)) { q[0] |= w0; q[1] |= w1; q[2] |= w2; }
                else { q[0] &= (cg_u16)~w0; q[1] &= (cg_u16)~w1; q[2] &= (cg_u16)~w2; }
            }
        }
    }
}

/* one pixel (the pages' pictures, paths, arrows; the squares): colour c into the 5 planes, and the colour at x, y */
void menu_plot(cg_u8 *pic, int x, int y, int c)
{
    cg_u8 *q, bit;
    int pl;
    if (x < 0 || x >= CG_MENU_W || y < 0 || y >= CG_MENU_H) return;
    q = pic + row40(y) + (x >> 3); bit = (cg_u8)(0x80 >> (x & 7));
    for (pl = 0; pl < 5; pl++, q += MPLANE, c >>= 1)
        if (c & 1) *q |= bit; else *q &= (cg_u8)~bit;
}
int menu_pixel(const cg_u8 *pic, int x, int y)
{
    const cg_u8 *q = pic + row40(y) + (x >> 3) + 4 * MPLANE;   /* plane 4 first (no multiplication at run time) */
    cg_u8 bit = (cg_u8)(0x80 >> (x & 7));
    int pl, c = 0;
    for (pl = 0; pl < 5; pl++, q -= MPLANE) c = (c << 1) | ((*q & bit) ? 1 : 0);
    return c;
}

/* v2 (2026-12-27; was make_menu.py): a button's square carved into the slab, from the empty picture's colours */
void menu_carve(cg_u8 *pic, int x0, int y0)
{
    int x, y;
    for (y = 0; y < CG_MENU_BTN_H; y++)
        for (x = 0; x < CG_MENU_BTN_W; x++)
            menu_plot(pic, x0 + x, y0 + y, cg_menu_carve(menu_pixel(clean, x0 + x, y0 + y), x, y));
}

/* the previous / next buttons of an item: the squares, then the triangles (drawn again after a value: clear_value
 * takes them away) */
static void draw_arrows(cg_u8 *pic, int item)
{
    int d;
    for (d = -1; d <= 1; d += 2) {
        int x0 = cg_menu_button_x(item, d), y0 = cg_menu_item_y(item) - CG_MENU_BTN_UP;
        if (x0 < 0) continue;
        menu_carve(pic, x0, y0);
        menu_triangle(pic, x0, y0, d, CG_MENU_VALUE_COL);
    }
}

/* the value column of an item back to the empty picture (from the copy), rows of its cell */
static void clear_value(cg_u8 *pic, int item)
{
    int y0 = cg_menu_item_y(item) - ft.oy, r, pl, w;
    int w0 = (CG_MENU_VALUE_X - ft.ox) >> 4, w1 = CG_MENU_SLAB_X1 >> 4;
    for (r = 0; r < ft.cell_h; r++) {
        int o = row40(y0 + r);
        for (pl = 0; pl < 5; pl++, o += MPLANE) {
            cg_u16 *d = (cg_u16 *)(pic + o), *s = (cg_u16 *)(clean + o);
            for (w = w0; w <= w1; w++) d[w] = s[w];
        }
    }
}

/* v2: the fade in / out (cg_fade_comp). The copper list is built at full brightness and copied to MEM_M_COPB; every colour
 * move (COLOR00..COLOR31) of the live list is its copy's value with each 4-bit component c changed to
 * max(min(c, up) - down, 0): rising / falling by 1 per frame (fmap: one table per step, so no work per component). The
 * item under the pointer changes its colour moves in both lists (set_col). */
static cg_u16 fmap[16];
static cg_u16 fadec(cg_u16 c) { return (cg_u16)((fmap[(c >> 8) & 15] << 8) | (fmap[(c >> 4) & 15] << 4) | fmap[c & 15]); }

static void fade_set(int up, int down)
{
    cg_u16 *d = mcop;
    const cg_u16 *s = mcopb;
    int n;
    for (n = 0; n < 16; n++) fmap[n] = (cg_u16)cg_fade_comp(n, up, down);
    for (n = MCOP_N / 2; n; n--, d += 2, s += 2)
        if (s[0] >= COLOR00 && s[0] <= COLOR00 + 62) d[1] = fadec(s[1]);
}

static void set_col(cg_u16 *slot, cg_u16 c) { *slot = fadec(c); mcopb[slot - mcop] = c; }

static CgMenu m;
static CgInfo pg;   /* v2 (2026-12-27): the page shown (ABOUT / HOW TO PLAY) */
extern const char crack_version[];   /* port/scripts/amiga.sh: version.c */

int menu_run(MenuOpt *o, int *idle)
{
    cg_u8 *pic, *pbuf = MEM_M_PAGE0;
    cg_u16 oldm, *plab = 0, *pval = 0;
    int lmb, rmb, i, choice, lvl, flvl, px, py, fx, fy, q, page = 0;   /* page: 1 = a page is shown */
    const char *shown[CG_MENU_ITEMS];
    CgMenuOpt mo, res;
    music_load();
    disk_check(load_block(MDATA, MENU_DISK, md, MD_COUNT));
    disk_idle();
    data_check(menu_data_ok());
    if (!cg_menu_font_init(&ft, md[MD_FONT], block_len(MDATA, MD_FONT))) halt(0xf0f);
    pic = (cg_u8 *)md[MD_PIC];
    {   cg_u32 *s = (cg_u32 *)pic, *d = (cg_u32 *)clean;   /* the empty picture, for the values drawn again */
        for (i = 0; i < 5 * MPLANE / 4; i++) d[i] = s[i]; }
    mo.stage = o->stage; mo.difficulty = o->difficulty; mo.music = o->music; mo.effects = o->effects;
    mo.idle_next = (cg_u8)(o->idle_demo ? CG_M_DEMO : CG_M_HISC); mo.idle_frames = IDLE_FRAMES;
    cg_menu_init(&m, &mo);
    menu_copper(pic);
    {   cg_u32 *a = (cg_u32 *)mcop, *b = (cg_u32 *)mcopb;   /* the copy at full brightness */
        for (i = 0; i < MCOP_N / 2; i++) b[i] = a[i]; }
    for (i = 0; i < CG_MENU_ITEMS; i++) {
        draw_text(pic, CG_MENU_LABEL_X, cg_menu_item_y(i), cg_menu_label(i), CG_MENU_LABEL_COL);
        shown[i] = cg_menu_value(&m, i);
        if (shown[i]) draw_text(pic, CG_MENU_VALUE_X, cg_menu_item_y(i), shown[i], CG_MENU_VALUE_COL);
        draw_arrows(pic, i);
    }
    flvl = 0; fade_set(0, 0);   /* v2: it fades in from black */
    oldm = REG(JOY0DAT);
    px = CG_MENU_LABEL_X + 16; py = cg_menu_item_y(CG_MI_START) + 4;   /* v2: the pointer starts on START */
    fx = 0; fy = 0;   /* the counts not yet a pixel (-1..1) */
    ptr_init(); ptr_place(px, py, PTR_H);
    lmb = mouse_left(); rmb = mouse_right();   /* a button still held from the last screen does not count */
    wait_line(MWORK);
    set_copper(mcop);
    if (m.opt.music && !music_playing()) music_start_irq(1);   /* song B (v2: from the hall of fame it plays on) */
    for (;;) {
        int k, l, r;
        cg_u16 j;
        wait_line(MWORK);   /* (the music is ticked by its interrupt) */
        /* input */
        while ((k = read_key()) >= 0) {
            if (k & 0x80) continue;
            if (page) {   /* v2: the pages: Esc back, cursor left / right the HOW TO PLAY pages, Return / Space: the area under the pointer */
                if (k == 0x45) cg_info_key(&pg, CG_IK_ESC);
                else if (k == 0x4f) cg_info_key(&pg, CG_IK_LEFT);
                else if (k == 0x4e) cg_info_key(&pg, CG_IK_RIGHT);
                else if (k == 0x44 || k == 0x43 || k == 0x40) cg_info_key(&pg, CG_IK_ENTER);
                continue;
            }
            if (k == 0x25) cg_menu_key(&m, CG_MK_HISC);                     /* H: hall of fame (v2; the original: Space) */
            else if (k == 0x4c) { cg_menu_key(&m, CG_MK_UP); cg_menu_pointer(&m, -1, -1); }     /* cursor up */
            else if (k == 0x4d) { cg_menu_key(&m, CG_MK_DOWN); cg_menu_pointer(&m, -1, -1); }   /* cursor down */
            else if (k == 0x4f) cg_menu_key(&m, CG_MK_LEFT);                /* cursor left / right: the value */
            else if (k == 0x4e) cg_menu_key(&m, CG_MK_RIGHT);
            else if (k == 0x44 || k == 0x43 || k == 0x40) cg_menu_key(&m, CG_MK_ENTER);  /* Return / Enter, v2: Space */
            else if (k == 0x36) cg_menu_key(&m, CG_MK_HITEST);              /* N: name entry test (not in the original) */
        }
        j = REG(JOY0DAT);
        if (j != oldm) {   /* v2: the pointer moved by both counters' changes (8 bits each, signed), held at the edges */
            int dx = (j - oldm) & 0xff, dy = ((j >> 8) - (oldm >> 8)) & 0xff;
            if (dx >= 128) dx -= 256;
            if (dy >= 128) dy -= 256;
            if (dx >= PTR_FAST || dx <= -PTR_FAST) dx += dx;   /* acceleration: fast moves count twice */
            if (dy >= PTR_FAST || dy <= -PTR_FAST) dy += dy;
            fx += dx; fy += dy;   /* 2 counts = 1 pixel, the odd one kept (no division) */
            q = fx >= 0 ? fx >> 1 : -((-fx) >> 1); px += q; fx -= q + q;
            q = fy >= 0 ? fy >> 1 : -((-fy) >> 1); py += q; fy -= q + q;
            if (px < 0) px = 0; else if (px > CG_MENU_W - 1) px = CG_MENU_W - 1;
            if (py < 0) py = 0; else if (py > CG_MENU_H - 1) py = CG_MENU_H - 1;
            oldm = j;
            /* MenuCnt from 0; the item under the pointer (not while STAGE counts with a button held) */
            if (page) cg_info_pointer(&pg, px, py);
            else if (m.stage_active) cg_menu_pointer(&m, -1, -1); else cg_menu_pointer(&m, px, py);
        }
        l = mouse_left(); r = mouse_right();
        if (page) {   /* v2: only the left button (René 2026-12-27) */
            if (l && !lmb) cg_info_down(&pg, 1, px, py);
            if (!l && lmb) cg_info_up(&pg, 1);
            lmb = l; rmb = r;
            cg_info_step(&pg);
            if (!pg.drawn) {   /* a new page: drawn into the page screen not shown, then shown (at once, below the picture) */
                pbuf = pbuf == MEM_M_PAGE0 ? MEM_M_PAGE1 : MEM_M_PAGE0;
                info_draw(&pg, pbuf);
                wait_line(MWORK);
                info_copper(&pg, pbuf, &plab, &pval);
                set_copper(MEM_M_PCOP);
                pg.drawn = 1;
            }
            *plab = pg.hover == CG_IH_BACK ? ft.col_hover : ft.col_label;   /* the BACK line: white under the pointer */
            *pval = pg.hover == CG_IH_PREV || pg.hover == CG_IH_NEXT ? ft.col_hover : ft.col_value;
            ptr_place(px, py, PTR_H);
            i = cg_info_result(&pg);
            if (i >= 0) {   /* back: the menu's picture and copper list as they were, the item selected */
                cg_menu_init_back(&m, &m.res, i);
                cg_menu_pointer(&m, px, py);
                page = 0;
                wait_line(MWORK);
                set_copper(mcop);
            }
            continue;
        }
        if (l && !lmb) cg_menu_down(&m, CG_MB_LEFT, px, py);
        if (r && !rmb) cg_menu_down(&m, CG_MB_RIGHT, px, py);
        if (!l && lmb) cg_menu_up(&m, CG_MB_LEFT);
        if (!r && rmb) cg_menu_up(&m, CG_MB_RIGHT);
        lmb = l; rmb = r;
        cg_menu_step(&m);
        if (!m.ended && m.opt.music != music_playing()) {   /* MUSIC switched */
            if (m.opt.music) music_start_irq(1); else music_stop();
        }
        lvl = (cg_menu_fade_up(&m) << 6) + cg_menu_fade_down(&m);   /* v2: the fade in / out */
        if (lvl != flvl) { fade_set(cg_menu_fade_up(&m), cg_menu_fade_down(&m)); flvl = lvl; }
        if (m.ended && (m.choice == CG_M_HOWTO || m.choice == CG_M_ABOUT)) {   /* v2: a page, at once (the music plays on) */
            cg_info_init(&pg, m.choice == CG_M_ABOUT ? CG_PAGE_ABOUT : CG_PAGE_HOWTO1, crack_version);
            cg_info_pointer(&pg, px, py);
            page = 1;
            continue;
        }
        ptr_place(px, py, m.wipe >= 0 ? 0 : PTR_H);   /* v2: hidden while leaving */
        if (m.wipe >= 0) {   /* leaving: the picture and the music fade out */
            int vol = cg_menu_music_volume(&m);   /* v2: the music fades out with the picture */
            if (vol >= 0) music_volume(vol);
            if (m.wipe_done) break;
            continue;
        }
        for (i = 0; i < CG_MENU_ITEMS; i++) {
            const char *v = cg_menu_value(&m, i);
            set_col(lab_col[i], i == m.mouse_pos ? ft.col_hover : ft.col_label);
            set_col(val_col[i], i == m.mouse_pos ? ft.col_hover : ft.col_value);
            if (v != shown[i]) {
                clear_value(pic, i);
                draw_text(pic, CG_MENU_VALUE_X, cg_menu_item_y(i), v, CG_MENU_VALUE_COL);
                draw_arrows(pic, i);   /* v2: clear_value took them away */
                shown[i] = v;
            }
        }
    }
    cg_menu_result(&m, &choice, &res, idle);
    if (choice != CG_M_HISC && choice != CG_M_HITEST) music_stop();   /* v2: plays on into the hall of fame */
    o->stage = res.stage; o->difficulty = res.difficulty; o->music = res.music; o->effects = res.effects;
    return choice;
}
