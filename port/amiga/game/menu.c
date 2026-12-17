/* New Amiga version: the main menu (Menu of game.s; the state and rules are the C core's, port/core/cg_menu.c, shared
 * with the desktop, iOS and web apps); this file feeds the input and draws.
 * v2 menu (René 2026-12-12): the empty stone picture of the menu block, 5 planes, shown directly (320 x 200,
 * the rows below the 200 shown were cut); all texts (cg_menu.h: START, HISCORE, STAGE:, DIFFICULTY:, MUSIC:, EFFECTS: and the values) drawn into it
 * by the CPU from the menu font (MD_FONT; shadows first, then letters, as cg_menu_render.c): the labels in colour 26,
 * the values in colour 29. A value that changes is drawn again on its box restored from a copy of the empty picture
 * (MEM_M_CLEAN). The copper sets colours 26 / 29 per item line: white on the item under the pointer (as the
 * original's highlight bars). The original copper list's other colour changes per line (colour 13) stay.
 * Mouse as in the original: the vertical mouse counter selects the item (zones of 32 counts: 0..5, 6 and 7 = 5),
 * left / right button choose (DIFFICULTY: right = back; on STAGE they count the letter down / up, faster while held).
 * Keys: Space = hall of fame (original), cursor up / down, cursor left / right = the value, Return = choose, N = name
 * entry test with the lowest score that makes the list (not in the original). After 4800 frames (96 s) without
 * input: demo and hall of fame in turns (MenuCnt, FromMenu). Leaving: DelScrLine wipe (4 lines per frame).
 * Music as on the shipped disk (the 1995 source has it commented out): LoadSound, song B, the player ticked every
 * frame (also during the wipe), cleanup at the end; v2: MUSIC switches it at once, and it fades out with the wipe
 * into the game or the demo (cg_menu_music_volume). v2 opening: the staging buffer MEM_M_SHOW
 * (shown while the menu opens) starts black, the rows the core shows (cg_menu_shown) are copied in from the picture, then the copper shows the
 * picture itself (value changes meanwhile appear at the switch).
 * Memory: the player $24000..$3F800, the menu block MEM_M_DATA, its copper list MEM_M_COP, the copy MEM_M_CLEAN. */
#include "hw.h"
#include "gamedata.h"

#define MPLANE 8000              /* the picture's plane: 320 x 200 (v2; the original's 256 rows were cut, 2026-12-16) */
#define MWORK 245                /* first line after the display window ($2c + CG_MENU_H 200; the original 256) */
#define IDLE_FRAMES 4800
#define MAXG 16                  /* glyphs per text */

static const cg_u8 *md[MD_COUNT];
static CgMenuFont ft;
#define MCOP_N 520
#define MDATA MEM_M_DATA
#define mcop MEM_M_COP
#define clean MEM_M_CLEAN
#define SHOW MEM_M_SHOW          /* v2: the staging buffer (shown during the opening: black, the rows copied in as they appear) */
#define SPLANE 8000
static cg_u16 *bpl_words;        /* the copper's bitplane pointer values (menu_copper) */
static cg_u16 *lab_col[CG_MENU_ITEMS], *val_col[CG_MENU_ITEMS];   /* the copper's COLOR26 / COLOR29 values per item */

static int row40(int y) { return (y << 5) + (y << 3); }   /* y * 40 without a multiplication */

static cg_u16 *cwait(cg_u16 *p, int ln) { p[0] = (cg_u16)(((0x2c + ln) << 8) | 0x07); p[1] = 0xfffe; return p + 2; }

static void menu_copper(cg_u8 *pic)
{
    const cg_u16 *pal = (const cg_u16 *)md[MD_PAL], *c = (const cg_u16 *)md[MD_COPPER];
    cg_u16 *p = mcop;
    int i, n = c[0], k = 0, ln, item = 0;
    p = cmove(p, DIWSTRT, 0x2c81); p = cmove(p, DIWSTOP, 0xf4c1); p = cmove(p, DDFSTRT, 0x38); p = cmove(p, DDFSTOP, 0xd0);
    p = cmove(p, BPLCON0, 0x5200); p = cmove(p, BPLCON1, 0); p = cmove(p, BPLCON2, 0x24);
    p = cmove(p, BPL1MOD, 0); p = cmove(p, BPL2MOD, 0);
    bpl_words = p + 1;
    for (i = 0; i < 5; i++) {
        cg_u32 a = (cg_u32)(pic + i * MPLANE);
        p = cmove(p, BPL1PTH + 4 * i, (cg_u16)(a >> 16)); p = cmove(p, BPL1PTH + 4 * i + 2, (cg_u16)a);
    }
    for (i = 0; i < 8; i++) {   /* no sprites */
        cg_u32 a = (cg_u32)spr_null;
        p = cmove(p, SPR0PTH + 4 * i, (cg_u16)(a >> 16)); p = cmove(p, SPR0PTH + 4 * i + 2, (cg_u16)a);
    }
    for (i = 0; i < 32; i++)
        p = cmove(p, COLOR00 + 2 * i, i == CG_MENU_LABEL_COL ? ft.col_label : i == CG_MENU_VALUE_COL ? ft.col_value : pal[i]);
    while (k < n && (cg_s16)c[1 + 4 * k] < 0) k++;   /* the initial block: the palette above */
    for (ln = 0; ln < CG_MENU_H; ln++) {   /* per line: the item's text colours, the original's other colour changes */
        int waited = 0, ty = item < CG_MENU_ITEMS ? cg_menu_item_y(item) - ft.oy : -1;
        if (ln == ty) {
            p = cwait(p, ln); waited = 1;
            lab_col[item] = p + 1; p = cmove(p, COLOR00 + 2 * CG_MENU_LABEL_COL, ft.col_label);
            val_col[item] = p + 1; p = cmove(p, COLOR00 + 2 * CG_MENU_VALUE_COL, ft.col_value);
            item++;
        }
        for (; k < n && (cg_s16)c[1 + 4 * k] == ln; k++) {
            const cg_u16 *e = c + 1 + 4 * k;   /* line, register, colour, label */
            if (e[3] <= 10) continue;            /* the original's item highlights (much..CCNoff): v2 texts instead */
            if (!waited) { p = cwait(p, ln); waited = 1; }
            p = cmove(p, COLOR00 + 2 * (e[1] & 31), e[3] == 11 ? pal[13] : e[2]);
        }
    }
    p = cwait(p, CG_MENU_H);   /* the border below the window black */
    p = cmove(p, COLOR00, 0);
    COP_END(p, mcop, MCOP_N);
}

/* the text t from pen position x, letters' top row y, in colour col: all shadows (colour 0), then all letters */
static void draw_text(cg_u8 *pic, int x, int y, const char *t, int col)
{
    int chr[MAXG], cx[MAXG], n = cg_menu_font_layout(&ft, t, x, chr, cx, MAXG), pass, i, r, pl;
    for (pass = 0; pass < 2; pass++)
        for (i = 0; i < n; i++) {
            int sh = cx[i] & 15;
            cg_u8 *base = pic + ((cx[i] >> 4) << 1);
            for (r = 0; r < ft.cell_h; r++) {
                int row = y - ft.oy + r;
                cg_u32 bits = pass ? cg_menu_font_letter(&ft, chr[i], r) : cg_menu_font_shadow(&ft, chr[i], r);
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

static void menu_clear_row(cg_u8 *pic, int stride, int y)
{
    int p, i;
    for (p = 0; p < 5; p++) {
        cg_u32 *d = (cg_u32 *)(pic + p * stride + row40(y));
        for (i = 0; i < 10; i++) d[i] = 0;
    }
}

static void menu_show_row(const cg_u8 *pic, int y)   /* v2, the opening: row y of the picture into the staging buffer */
{
    int p, i;
    for (p = 0; p < 5; p++) {
        const cg_u32 *s = (const cg_u32 *)(pic + p * MPLANE + row40(y));
        cg_u32 *d = (cg_u32 *)(SHOW + p * SPLANE + row40(y));
        for (i = 0; i < 10; i++) d[i] = s[i];
    }
}

static void menu_planes(cg_u8 *base, int stride)   /* the copper's bitplane pointers (at line MWORK: below the picture) */
{
    int i;
    for (i = 0; i < 5; i++) {
        cg_u32 a = (cg_u32)(base + i * stride);
        bpl_words[4 * i] = (cg_u16)(a >> 16); bpl_words[4 * i + 2] = (cg_u16)a;
    }
}

static CgMenu m;

int menu_run(MenuOpt *o, int *idle)
{
    cg_u8 *pic;
    cg_u16 suber, oldm;
    int lmb, rmb, i, wiped = 0, opened = 0, choice;
    const char *shown[CG_MENU_ITEMS];
    CgMenuOpt mo, res;
    disk_keep(1);
    music_load();
    if (load_block(MDATA, MENU_DISK, md, MD_COUNT)) halt(0xf00);
    disk_keep(0);
    if (!cg_menu_font_init(&ft, md[MD_FONT], 0x10000)) halt(0xf0f);
    pic = (cg_u8 *)md[MD_PIC];
    {   cg_u32 *s = (cg_u32 *)pic, *d = (cg_u32 *)clean;   /* the empty picture, for the values drawn again */
        for (i = 0; i < 5 * MPLANE / 4; i++) d[i] = s[i]; }
    mo.stage = o->stage; mo.difficulty = o->difficulty; mo.music = o->music; mo.effects = o->effects;
    mo.idle_next = (cg_u8)(o->idle_demo ? CG_M_DEMO : CG_M_HISC); mo.idle_frames = IDLE_FRAMES;
    cg_menu_init(&m, &mo);
    menu_copper(pic);
    for (i = 0; i < CG_MENU_ITEMS; i++) {
        draw_text(pic, CG_MENU_LABEL_X, cg_menu_item_y(i), cg_menu_label(i), CG_MENU_LABEL_COL);
        shown[i] = cg_menu_value(&m, i);
        if (shown[i]) draw_text(pic, CG_MENU_VALUE_X, cg_menu_item_y(i), shown[i], CG_MENU_VALUE_COL);
    }
    blit_clear(SHOW, 1000, 20, 0);   /* v2: the opening starts black (5 x 200 rows) */
    menu_planes(SHOW, SPLANE);
    oldm = REG(JOY0DAT);
    suber = (cg_u16)(oldm - 64);   /* the start position is zone 0 */
    lmb = mouse_left(); rmb = mouse_right();   /* a button still held from the last screen does not count */
    wait_line(MWORK);
    set_copper(mcop);
    if (m.opt.music && !music_playing()) music_start(1);   /* song B (v2: from the hall of fame it plays on) */
    for (;;) {
        int k, l, r;
        cg_u16 j;
        wait_line(MWORK);
        music_tick();
        /* input */
        while ((k = read_key()) >= 0) {
            if (k & 0x80) continue;
            if (k == 0x40) cg_menu_key(&m, CG_MK_HISC);                     /* Space: hall of fame */
            else if (k == 0x4c) { suber = (cg_u16)(suber + 0x2000); cg_menu_pointer(&m, -1, -1); }   /* cursor up: a zone up */
            else if (k == 0x4d) { suber = (cg_u16)(suber - 0x2000); cg_menu_pointer(&m, -1, -1); }   /* cursor down */
            else if (k == 0x4f) cg_menu_key(&m, CG_MK_LEFT);                /* cursor left / right: the value */
            else if (k == 0x4e) cg_menu_key(&m, CG_MK_RIGHT);
            else if (k == 0x44 || k == 0x43) cg_menu_key(&m, CG_MK_ENTER);  /* Return / Enter */
            else if (k == 0x36) cg_menu_key(&m, CG_MK_HITEST);              /* N: name entry test (not in the original) */
        }
        j = REG(JOY0DAT);
        if (j != oldm) { cg_menu_pointer(&m, -1, -1); oldm = j; }   /* moved: MenuCnt from 0 (no position) */
        l = mouse_left(); r = mouse_right();
        if (!m.stage_active) {   /* the zone of the vertical mouse counter (8 of 32 counts; 6, 7 = the last item) */
            int z = (cg_u16)(j - suber) >> 13;
            cg_menu_select(&m, z >= CG_MENU_ITEMS ? CG_MENU_ITEMS - 1 : z);
        }
        if (l && !lmb) cg_menu_down(&m, CG_MB_LEFT, -1, -1);
        if (r && !rmb) cg_menu_down(&m, CG_MB_RIGHT, -1, -1);
        if (!l && lmb) cg_menu_up(&m, CG_MB_LEFT);
        if (!r && rmb) cg_menu_up(&m, CG_MB_RIGHT);
        lmb = l; rmb = r;
        cg_menu_step(&m);
        if (!m.ended && m.opt.music != music_playing()) {   /* MUSIC switched */
            if (m.opt.music) music_start(1); else music_stop();
        }
        /* display */
        if (opened < CG_MENU_H / 4) {   /* v2, the opening: the rows as cg_menu_shown, then the picture itself */
            int y;
            if (!opened) bwait();
            for (; opened < m.appear; opened++)
                for (y = 2 * opened; y < 2 * opened + 2; y++) { menu_show_row(pic, 2 * y); menu_show_row(pic, CG_MENU_H - 1 - 2 * y); }
            if (opened >= CG_MENU_H / 4) menu_planes(pic, MPLANE);
        }
        if (m.wipe >= 0) {   /* DelScrLine: the rows the wipe has cleared since the last frame */
            int y, vol = cg_menu_music_volume(&m);   /* v2: the music fades out with the wipe */
            if (vol >= 0) music_volume(vol);
            for (; wiped < m.wipe; wiped++)
                for (y = 2 * wiped; y < 2 * wiped + 2; y++) {   /* rows as cg_menu_wiped (CG_MENU_H rows) */
                    menu_clear_row(pic, MPLANE, 2 * y); menu_clear_row(pic, MPLANE, CG_MENU_H - 1 - 2 * y);
                    if (opened < CG_MENU_H / 4) {   /* left during the opening: the staging buffer is still shown */
                        menu_clear_row(SHOW, SPLANE, 2 * y); menu_clear_row(SHOW, SPLANE, CG_MENU_H - 1 - 2 * y);
                    }
                }
            if (m.wipe_done) break;
            continue;
        }
        for (i = 0; i < CG_MENU_ITEMS; i++) {
            const char *v = cg_menu_value(&m, i);
            *lab_col[i] = i == m.mouse_pos ? ft.col_hover : ft.col_label;
            *val_col[i] = i == m.mouse_pos ? ft.col_hover : ft.col_value;
            if (v != shown[i]) { clear_value(pic, i); draw_text(pic, CG_MENU_VALUE_X, cg_menu_item_y(i), v, CG_MENU_VALUE_COL); shown[i] = v; }
        }
    }
    cg_menu_result(&m, &choice, &res, idle);
    if (choice != CG_M_HISC && choice != CG_M_HITEST) music_stop();   /* v2: plays on into the hall of fame */
    o->stage = res.stage; o->difficulty = res.difficulty; o->music = res.music; o->effects = res.effects;
    return choice;
}
