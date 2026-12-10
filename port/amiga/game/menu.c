/* New Amiga version: the main menu (Menu of game.s; logic port/core/cg_menu.c).
 * The state and rules are the C core's (port/core/cg_menu.c); this file feeds the input and draws.
 * Screen 320 x 200 (v2: the top 200 rows of the 256-row picture), 5 planes, the picture of the menu block shown
 * directly. Copper colour bars mark the selected
 * item; the stage letter is drawn into the picture in the menu font (v2; the original: sprite 4). Mouse as in the original: the vertical mouse counter selects the item
 * (8 zones of 32 counts, zone 7 = 6), left / right button choose; on the STAGE item the buttons count the letter
 * down / up (faster while held). Keys: Space = hall of fame (original), cursor up / down, Return = choose (not in
 * the original), N = name entry test with the lowest score that makes the list (not in the original). After 4800 frames (96 s) without input: demo and hall of fame in turns (MenuCnt, FromMenu).
 * Leaving: DelScrLine wipe (4 lines per frame), then the choice is returned.
 * Music as on the shipped disk (the 1995 source has it commented out): LoadSound (the player is read again unless it
 * is still at $20000), song B (jsr $20008), the player ticked every frame (also during the wipe), cleanup at the end.
 * Memory: the player $24000..$3F800, the menu block $40000 (MDATA), its copper list after it. */
#include "hw.h"
#include "gamedata.h"

#define MENUCOLOR 0x965
#define MENUCOLOR2 0xeca
#define MPLANE 10240
#define MWORK 245                /* first line after the display window ($2c + CG_MENU_H 200; the original 256) */
#define IDLE_FRAMES 4800

static const cg_u8 *md[MD_COUNT];
#define MCOP_N 520
#define MDATA MEM_M_DATA            /* above the music player (memmap.h) */
#define mcop MEM_M_COP             /* after the menu block */
static cg_u16 *slot[11][4];      /* copper value words per label (much..much5, stagecol, mouse, Joystick, CCNon, CCNoff) */
static int nslot[11];

static void menu_copper(cg_u8 *pic)
{
    const cg_u16 *pal = (const cg_u16 *)md[MD_PAL], *c = (const cg_u16 *)md[MD_COPPER];
    cg_u16 *p = mcop, *colw[32];
    int i, n = c[0], last = -1000;
    for (i = 0; i < 11; i++) nslot[i] = 0;
    /* v2: the top CG_MENU_H = 200 rows of the 256-row picture (display window lines $2c..$f3; the original to $12b) */
    p = cmove(p, DIWSTRT, 0x2c81); p = cmove(p, DIWSTOP, 0xf4c1); p = cmove(p, DDFSTRT, 0x38); p = cmove(p, DDFSTOP, 0xd0);
    p = cmove(p, BPLCON0, 0x5200); p = cmove(p, BPLCON1, 0); p = cmove(p, BPLCON2, 0x24);
    p = cmove(p, BPL1MOD, 0); p = cmove(p, BPL2MOD, 0);
    for (i = 0; i < 5; i++) {
        cg_u32 a = (cg_u32)(pic + i * MPLANE);
        p = cmove(p, BPL1PTH + 4 * i, (cg_u16)(a >> 16)); p = cmove(p, BPL1PTH + 4 * i + 2, (cg_u16)a);
    }
    for (i = 0; i < 8; i++) {   /* no sprites (v2: the stage letter is drawn into the picture) */
        cg_u32 a = (cg_u32)spr_null;
        p = cmove(p, SPR0PTH + 4 * i, (cg_u16)(a >> 16)); p = cmove(p, SPR0PTH + 4 * i + 2, (cg_u16)a);
    }
    for (i = 0; i < 32; i++) { colw[i] = p + 1; p = cmove(p, COLOR00 + 2 * i, pal[i]); }
    for (i = 0; i < n; i++) {
        const cg_u16 *e = c + 1 + 4 * i;   /* line, register, colour, label */
        int ln = (cg_s16)e[0], lb = e[3];
        if (ln < 0) {   /* the initial block: the palette, patched by the menu code for the labelled registers */
            if (lb < 11 && nslot[lb] < 4) slot[lb][nslot[lb]++] = colw[e[1] & 31];
            continue;
        }
        if (ln >= CG_MENU_H) continue;   /* v2: below the rows shown (the border would take the colours) */
        if (ln != last) { p[0] = (cg_u16)(((0x2c + ln) << 8) | 0x07); p[1] = 0xfffe; p += 2; last = ln; }
        if (lb < 11 && nslot[lb] < 4) slot[lb][nslot[lb]++] = p + 1;
        p = cmove(p, COLOR00 + 2 * (e[1] & 31), lb == 11 ? pal[13] : e[2]);
    }
    /* v2: the border below the window black (colour 0 there is the ground's colour of the last rows) */
    p[0] = (cg_u16)(((0x2c + CG_MENU_H) << 8) | 0x07); p[1] = 0xfffe; p += 2;
    p = cmove(p, COLOR00, 0);
    COP_END(p, mcop, MCOP_N);
}

static void menu_label(int lb, int on)
{
    int k;
    for (k = 0; k < nslot[lb]; k++) *slot[lb][k] = on ? MENUCOLOR2 : MENUCOLOR;
}

/* v2: the stage letter in the menu font with its shadow, drawn into the picture (the original: sprite 4, colour 27,
 * the game font's glyph doubled). The box (CG_MENU_STAGE_ROWS rows x 3 words from x CG_MENU_STAGE_X) is saved once
 * after the load; every change builds it from that copy: off = the picture, on = letter in colour 27, shadow colour 0 */
#define LB_ROW(p, r) ((cg_u16 *)(pic_letter + (p) * MPLANE + (CG_MENU_STAGE_Y + (r)) * 40 + CG_MENU_STAGE_X / 8))
static cg_u8 *pic_letter;
#define letter_bg MEM_M_LETTER   /* 5 planes x CG_MENU_STAGE_ROWS x 3 words (memmap.h: not in the BSS) */
static int letter_shown;   /* the letter in the picture, 0 = none */

static void letter_save(cg_u8 *pic)
{
    cg_u16 *b = letter_bg;
    int p, r;
    pic_letter = pic;
    for (p = 0; p < 5; p++)
        for (r = 0; r < CG_MENU_STAGE_ROWS; r++, b += 3) { cg_u16 *d = LB_ROW(p, r); b[0] = d[0]; b[1] = d[1]; b[2] = d[2]; }
    letter_shown = 0;
}

static void set_letter(int stage, int on)
{
    const cg_u16 *g0 = (const cg_u16 *)md[MD_STAGE], *g;
    const cg_u16 *b = letter_bg;
    int want = on && stage >= 'A' && stage <= 'O' ? stage : 0, p, r, w;
    if (want == letter_shown) return;
    letter_shown = want;
    for (p = 0; p < 5; p++) {
        int bit = (CG_MENU_STAGE_COL >> p) & 1;
        g = g0 + (want ? want - 'A' : 0) * (CG_MENU_STAGE_ROWS * 6);
        for (r = 0; r < CG_MENU_STAGE_ROWS; r++, b += 3, g += 6) {
            cg_u16 *d = LB_ROW(p, r);
            for (w = 0; w < 3; w++) {
                cg_u16 l = want ? g[w] : 0, s = want ? g[3 + w] : 0;
                d[w] = (cg_u16)((b[w] & ~(l | s)) | (bit ? l : 0));
            }
        }
    }
}

static void menu_clear_row(cg_u8 *pic, int y)
{
    int p, i;
    for (p = 0; p < 5; p++) {
        cg_u32 *d = (cg_u32 *)(pic + p * MPLANE + y * 40);
        for (i = 0; i < 10; i++) d[i] = 0;
    }
}

/* the menu state and rules: the C core (port/core/cg_menu.c, shared with the desktop, iOS and web apps); here the input (the mouse
 * counter zones of the original) and the display */
static CgMenu m;

int menu_run(MenuOpt *o, int *idle)
{
    cg_u8 *pic;
    cg_u16 suber, oldm;
    int lmb, rmb, i, wiped = 0, choice;
    CgMenuOpt mo, res;
    disk_keep(1);
    music_load();
    if (load_block(MDATA, MENU_DISK, md, MD_COUNT)) halt(0xf00);
    disk_keep(0);
    pic = (cg_u8 *)md[MD_PIC];
    mo.stage = o->stage; mo.joystick = o->joy2; mo.coconut = o->ccn;
    mo.idle_next = (cg_u8)(o->idle_demo ? CG_M_DEMO : CG_M_HISC); mo.idle_frames = IDLE_FRAMES;
    cg_menu_init(&m, &mo);
    menu_copper(pic);
    for (i = 0; i < 11; i++) menu_label(i, 0);
    letter_save(pic);
    set_letter(m.stage, 1);
    oldm = REG(JOY0DAT);
    suber = (cg_u16)(oldm - 64);   /* the start position is zone 0 */
    lmb = mouse_left(); rmb = mouse_right();   /* a button still held from the last screen does not count */
    wait_line(MWORK);
    set_copper(mcop);
    music_start(1);   /* song B */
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
            else if (k == 0x44 || k == 0x43) cg_menu_key(&m, CG_MK_ENTER);  /* Return / Enter */
            else if (k == 0x36) cg_menu_key(&m, CG_MK_HITEST);              /* N: name entry test (not in the original) */
            else if (k == 0x33) cg_menu_key(&m, CG_MK_COCONUT);             /* C: the coconut game (not in the original) */
        }
        j = REG(JOY0DAT);
        if (j != oldm) { cg_menu_pointer(&m, -1, -1); oldm = j; }   /* moved: MenuCnt from 0 (no position) */
        l = mouse_left(); r = mouse_right();
        if (!m.stage_active) {   /* the zone of the vertical mouse counter (8 of 32 counts, zone 7 = 6) */
            int z = (cg_u16)(j - suber) >> 13;
            cg_menu_select(&m, z == 7 ? 6 : z);
        }
        if (l && !lmb) cg_menu_down(&m, CG_MB_LEFT, -1, -1);
        if (r && !rmb) cg_menu_down(&m, CG_MB_RIGHT, -1, -1);
        if (!l && lmb) cg_menu_up(&m, CG_MB_LEFT);
        if (!r && rmb) cg_menu_up(&m, CG_MB_RIGHT);
        lmb = l; rmb = r;
        cg_menu_step(&m);
        /* display */
        if (m.wipe >= 0) {   /* DelScrLine: the rows the wipe has cleared since the last frame */
            int y;
            for (; wiped < m.wipe; wiped++)
                for (y = 2 * wiped; y < 2 * wiped + 2; y++) {   /* rows as cg_menu_wiped (CG_MENU_H rows) */
                    menu_clear_row(pic, 2 * y); menu_clear_row(pic, CG_MENU_H - 1 - 2 * y);
                }
            set_letter(m.stage, 0);
            if (m.wipe_done) break;
            continue;
        }
        for (i = 0; i < 7; i++) menu_label(i, i == m.mouse_pos);
        menu_label(7, !m.joy2); menu_label(8, m.joy2); menu_label(9, m.ccn); menu_label(10, !m.ccn);
        set_letter(m.stage, m.sprite);
    }
    music_stop();
    cg_menu_result(&m, &choice, &res, idle);
    o->stage = res.stage; o->joy2 = res.joystick; o->ccn = res.coconut;
    return choice;
}
