/* New Amiga version: the main menu (Menu of game.s; logic of port/rust/crack-core/src/menu.rs).
 * Screen 320 x 256, 5 planes, the picture of the menu block shown directly. Copper colour bars mark the selected
 * item; the stage letter is sprite 4. Mouse as in the original: the vertical mouse counter selects the item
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
#define MWORK 300                /* first line after the display window ($2c + 256) */
#define IDLE_FRAMES 4800

static const cg_u8 *md[MD_COUNT];
#define MCOP_N 520
#define MDATA ((cg_u8 *)0x40000)    /* above the music player and its relocation table */
#define mcop ((cg_u16 *)0x4d000)   /* after the menu block ($40000 + 52,548) */
static cg_u16 *slot[11][4];      /* copper value words per label (much..much5, stagecol, mouse, Joystick, CCNon, CCNoff) */
static int nslot[11];
static cg_u16 spr_letter[2 + 2 * 14 + 2];

static void menu_copper(cg_u8 *pic)
{
    const cg_u16 *pal = (const cg_u16 *)md[MD_PAL], *c = (const cg_u16 *)md[MD_COPPER];
    cg_u16 *p = mcop, *colw[32];
    int i, n = c[0], last = -1000;
    for (i = 0; i < 11; i++) nslot[i] = 0;
    p = cmove(p, DIWSTRT, 0x2c81); p = cmove(p, DIWSTOP, 0x2cc1); p = cmove(p, DDFSTRT, 0x38); p = cmove(p, DDFSTOP, 0xd0);
    p = cmove(p, BPLCON0, 0x5200); p = cmove(p, BPLCON1, 0); p = cmove(p, BPLCON2, 0x24);
    p = cmove(p, BPL1MOD, 0); p = cmove(p, BPL2MOD, 0);
    for (i = 0; i < 5; i++) {
        cg_u32 a = (cg_u32)(pic + i * MPLANE);
        p = cmove(p, BPL1PTH + 4 * i, (cg_u16)(a >> 16)); p = cmove(p, BPL1PTH + 4 * i + 2, (cg_u16)a);
    }
    for (i = 0; i < 8; i++) {
        cg_u32 a = (cg_u32)(i == 4 ? spr_letter : spr_null);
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
        if (ln != last) { p[0] = (cg_u16)(((0x2c + ln) << 8) | 0x07); p[1] = 0xfffe; p += 2; last = ln; }
        if (lb < 11 && nslot[lb] < 4) slot[lb][nslot[lb]++] = p + 1;
        p = cmove(p, COLOR00 + 2 * (e[1] & 31), lb == 11 ? pal[13] : e[2]);
    }
    COP_END(p, mcop, MCOP_N);
}

static void menu_label(int lb, int on)
{
    int k;
    for (k = 0; k < nslot[lb]; k++) *slot[lb][k] = on ? MENUCOLOR2 : MENUCOLOR;
}

/* stage letter (sprite 4, colour 27): glyph rows 1..7 doubled in x and y, at x 239, line $7b */
static void set_letter(int stage, int on)
{
    const cg_u8 *g = md[MD_FONT] + (stage - 32) * 10 + 1;
    int r, x;
    if (!on) { spr_pos(spr_letter, 0, 0, 0); return; }
    for (r = 0; r < 7; r++) {
        cg_u16 w = 0;
        for (x = 0; x < 8; x++) if ((g[r] >> (7 - x)) & 1) w |= (cg_u16)(3 << (14 - 2 * x));
        spr_letter[2 + 4 * r] = w; spr_letter[3 + 4 * r] = w;
        spr_letter[4 + 4 * r] = w; spr_letter[5 + 4 * r] = w;
    }
    spr_letter[30] = 0; spr_letter[31] = 0;
    spr_pos(spr_letter, 0x7b, 0xb8, 14);
}

static void menu_clear_row(cg_u8 *pic, int y)
{
    int p, i;
    for (p = 0; p < 5; p++) {
        cg_u32 *d = (cg_u32 *)(pic + p * MPLANE + y * 40);
        for (i = 0; i < 10; i++) d[i] = 0;
    }
}

/* menu state (menu.rs) */
static int mouse_pos, joy2, ccn, stage, menu_cnt, ended, wipe, toggle_lock, stage_active, verz, stage_timer, choice, was_idle;

static void menu_report(int c, int idle)   /* EndMenu: sprite off, DelScrLine wipe, then the result */
{
    if (ended) return;
    ended = 1; wipe = 0; choice = c; was_idle = idle;
}

static void menu_press(void)
{
    if (ended) return;
    switch (mouse_pos) {
    case 0: menu_report(M_EDIT, 0); break;
    case 1: menu_report(M_ONE, 0); break;
    case 2: menu_report(M_TWO, 0); break;
    case 3: menu_report(M_BATTLE, 0); break;
    case 4: if (!toggle_lock) { joy2 = !joy2; toggle_lock = 1; } break;
    case 5: if (!toggle_lock) { ccn = !ccn; toggle_lock = 1; } break;
    case 6: if (!stage_active) { stage_active = 1; verz = 5; stage_timer = verz + 1; } break;
    }
}

int menu_run(MenuOpt *o, int *idle)
{
    cg_u8 *pic;
    cg_u16 suber, oldm;
    int lmb, rmb, i;
    disk_keep(1);
    music_load();
    if (load_block(MDATA, MENU_DISK, md, MD_COUNT)) halt(0xf00);
    disk_keep(0);
    pic = (cg_u8 *)md[MD_PIC];
    mouse_pos = 0; joy2 = o->joy2; ccn = o->ccn; stage = o->stage; menu_cnt = 0; ended = 0; wipe = -1;
    toggle_lock = 0; stage_active = 0; verz = 5; stage_timer = 0; choice = M_EDIT; was_idle = 0;
    menu_copper(pic);
    for (i = 0; i < 11; i++) menu_label(i, 0);
    set_letter(stage, 1);
    oldm = REG(JOY0DAT);
    suber = (cg_u16)(oldm - 64);   /* the start position is zone 0 */
    lmb = mouse_left(); rmb = mouse_right();   /* a button still held from the last screen does not count */
    wait_line(MWORK);
    set_copper(mcop);
    music_start(MUSIC_SONG_B);
    for (;;) {
        int k, l, r;
        cg_u16 j;
        wait_line(MWORK);
        music_call(MUSIC_TICK);
        /* input */
        while ((k = read_key()) >= 0) {
            if (k & 0x80) continue;
            menu_cnt = 0;
            if (k == 0x40) menu_report(M_HISC, 0);                       /* Space: hall of fame */
            else if (k == 0x4c) suber = (cg_u16)(suber + 0x2000);   /* cursor up: one zone up */
            else if (k == 0x4d) suber = (cg_u16)(suber - 0x2000);   /* cursor down */
            else if (k == 0x44 || k == 0x43) menu_press();               /* Return / Enter */
            else if (k == 0x36) menu_report(M_HITEST, 0);                /* N: name entry test (not in the original) */
            else if (k == 0x33) menu_report(M_COCONUT, 0);               /* C: the coconut game (not in the original) */
        }
        j = REG(JOY0DAT);
        if (j != oldm) { menu_cnt = 0; oldm = j; }
        l = mouse_left(); r = mouse_right();
        if (!ended && !stage_active) {
            int z = (cg_u16)(j - suber) >> 13;
            mouse_pos = z == 7 ? 6 : z;
        }
        if ((l && !lmb) || (r && !rmb)) { menu_cnt = 0; menu_press(); }
        lmb = l; rmb = r;
        /* one frame (menu.rs step) */
        if (!ended && wipe < 0 && ++menu_cnt >= IDLE_FRAMES) menu_report(o->idle_demo ? M_DEMO : M_HISC, 1);
        if (wipe >= 0) {
            int f = wipe++, y;
            for (y = 2 * f; y < 2 * f + 2; y++) { menu_clear_row(pic, 2 * y); menu_clear_row(pic, 255 - 2 * y); }
            set_letter(stage, 0);
            if (wipe >= 64) break;
            continue;
        }
        if (toggle_lock && !l && !r) toggle_lock = 0;
        if (stage_active && --stage_timer <= 0) {   /* 'updown' of game.s: wait verz+1 frames, step, speed up */
            if (verz > 1) verz--;
            if (l && stage > 'A') stage--;
            if (r && stage < 'O') stage++;
            stage_timer = verz + 1;
            if (!l && !r) stage_active = 0;
        }
        /* display */
        for (i = 0; i < 7; i++) menu_label(i, i == mouse_pos);
        menu_label(7, !joy2); menu_label(8, joy2); menu_label(9, ccn); menu_label(10, !ccn);
        set_letter(stage, 1);
    }
    music_stop();
    o->stage = (char)stage; o->joy2 = (cg_u8)joy2; o->ccn = (cg_u8)ccn;
    *idle = was_idle;
    return choice;
}
