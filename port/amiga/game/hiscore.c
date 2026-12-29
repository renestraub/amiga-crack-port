/* New Amiga version: the hall of fame (ListScore, DoHiScore, GetName of game.s). The state and rules are the C core's
 * (port/core/cg_hiscore.c, shared with the desktop, iOS and web apps, also the list and the text page builder); this file maps the
 * keys and draws.
 *
 * Screen 320 x 200, 5 planes (40-byte rows). The original had an invisible margin of 64 px left and 96 px right (60-byte
 * rows) so Herby (a 64 x 72 bob) could walk in from the left and jump out to the right without clipping; since
 * 2026-12-16 the bob is clipped at word borders instead (hi_bob_blit). The list is a text page of
 * 22 x 1700 bytes (font bytes, Write_Text); the 176 x 160 window at (144, 13) shows planes 3 + 4 := mask ? text :
 * picture (CopyToPic, a blitter cookie cut). Only what changes is drawn: the window when the list scrolls, the rows
 * under the bob, the sign (PrintName), the new list row (the sign copied into it), Herby's eye.
 *
 * Modes: browse (menu Space: Esc or v2 the left button closes, mouse up / down scrolls), attract (idle menu: any key or button; v2: the
 * core scrolls the list down to the last entry, then closes), new score (Herby walks in, the name is typed into the
 * sign, he jumps away, the list stays).
 * Music as on the shipped disk (René commented it out in the source later, tired of it): song B of the intro 2
 * player from the end of ShowScore (all modes), ticked every frame (HiscoreInt); at the end (FMenu2) the master
 * volume fell by 2 per frame to 0, then the cleanup. v2: the screen fades out instead (2026-12-18: the copper's colours
 * changed from MEM_H_COPB, the list at full brightness: every 4-bit component rises / falls by 1 per frame, as a classic
 * Amiga fade, which keeps the dithered colours apart; the opening fades in the same way, the whole picture is drawn
 * at once) and the music plays on into the menu (also from the menu into the hall of fame;
 * hw.c keeps it going while the next screen loads).
 * Memory (memmap.h): the music file (MUSIC), the block (HDATA), the screen, the text page, the copper lists. */
#include "hw.h"
#include "gamedata.h"
#include "cg_hiscore.h"
#include "cg_data.h"

#define TW 22                      /* text page: 22 bytes (176 px) x 1700 rows */
#define TH 1700
#define HS 40                      /* screen row */
#define HPL 8000                   /* screen plane */
#define HDATA MEM_H_DATA           /* the block, above the music player (memmap.h) */
#define HSCR MEM_H_SCREEN          /* after the block, 5 x 8000 */
#define TEXT MEM_H_TEXT            /* 22 x 1700 bytes */
#define HWORK 245

static const cg_u8 *hd[HD_COUNT];
static cg_u8 *base;                /* the picture (40-byte rows); PrintName writes into its plane 3 */
static const cg_u8 *font, *mask, *bobs;
static cg_u8 *t = TEXT;
#define HCOP_N 1300                /* 67 setup moves, 335 colour events (v2: sky, water), up to 200 waits, end: ~1210 words */
#define hcop MEM_H_COP             /* after the text page */
#define hcopb MEM_H_COPB           /* v2: the list at full brightness */

/* CodeTabelle of game.s: raw key code -> character; $FF = delete, $FD = end, 0 = none (v2: no '=' and '?', the
 * font has no glyph for them) */
static const cg_u8 CODES[0x4b] = {
    0, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', 0, 0, 0, '0', 'Q', 'W', 'E', 'R', 'T', 'Y', 'U',
    'I', 'O', 'P', 0, 0, 0, '1', '2', '3', 'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', 0, 0, 0, 0, '4', '5', '6',
    0, 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '.', '.', 0, 0, '.', '7', '8', '9', ' ', 0xff, 0, 0xfd, 0xfd, 0, 0xff,
    0, 0, 0, '-'};

/* ---------------------------------------------------------------- state: the C core */
static CgHiscore h;
static cg_u32 t_gen;               /* the text_gen the page was built for */
static char sign_drawn[8];         /* the name in the picture's plane 3 */
static int cursor_drawn = -1;      /* v2: the cell with the cursor drawn under it, -1 = none */
static int name_dirty;

int hiscore_qualifies(const HiEntry *list, cg_s32 shown) { return cg_hiscore_qualifies(list, shown); }

/* a raw key code to the core's keys (CodeTabelle for the name) */
static void hi_key(int raw)
{
    int c = raw < 0x4b ? CODES[raw] : 0;
    if (raw == 0x45) cg_hiscore_key(&h, CG_HK_ESC, 0);              /* Esc */
    else if (raw == 0x4d) cg_hiscore_key(&h, CG_HK_DOWN, 0);        /* cursor down */
    else if (raw == 0x4c) cg_hiscore_key(&h, CG_HK_UP, 0);          /* cursor up */
    else if (raw == 0x5f) cg_hiscore_key(&h, CG_HK_HELP, 0);        /* HELP: the hidden credits (H too) */
    else if (c == 0xff) cg_hiscore_key(&h, CG_HK_BACKSPACE, 0);
    else if (c == 0xfd) cg_hiscore_key(&h, CG_HK_ENTER, 0);
    else if (c) cg_hiscore_key(&h, CG_HK_CHAR, c);
    else cg_hiscore_key(&h, CG_HK_OTHER, 0);
}

static void print_name(void)   /* PrintName: the core's sign, 8 font cells into plane 3 at x 40, y 41 */
{
    int n, r, same = 1, cur = cg_hiscore_cursor(&h);
    for (n = 0; n < 8; n++) if (sign_drawn[n] != h.sign[n]) same = 0;
    if (same && cur == cursor_drawn) return;
    for (n = 0; n < 8; n++) {
        const cg_u8 *g = font + (h.sign[n] - 32) * 10;
        for (r = 0; r < 10; r++) base[3 * 8000 + (41 + r) * 40 + 5 + n] = g[r];
        sign_drawn[n] = h.sign[n];
    }
    if (cur >= 0) {   /* v2: the blinking cursor, a bar under the next letter's cell (rows 8..9, 7 px; as cg_hiscore_render.c) */
        base[3 * 8000 + 49 * 40 + 5 + cur] |= 0xfe;
        base[3 * 8000 + 50 * 40 + 5 + cur] |= 0xfe;
    }
    cursor_drawn = cur;
    name_dirty = 1;
}

/* ---------------------------------------------------------------- display (compose of hiscore.rs, incremental) */
#define SCR(p, y, byte) (HSCR + (p) * HPL + (y) * HS + (byte))   /* byte of a row of the screen */

static void hi_restore_rect(int y0, int y1, int w0, int w1)   /* planes 0..4 from the picture, visible words w0..w1 */
{
    int p, nw = w1 - w0 + 1;
    if (w0 < 0) w0 = 0;
    if (w1 > 19) w1 = 19;
    nw = w1 - w0 + 1;
    if (nw <= 0 || y1 <= y0) return;
    for (p = 0; p < 5; p++) {
        bwait();
        REG(BLTCON0) = 0x09f0; REG(BLTCON1) = 0; REG(BLTAFWM) = 0xffff; REG(BLTALWM) = 0xffff;
        REG(BLTAMOD) = (cg_u16)(40 - 2 * nw); REG(BLTDMOD) = (cg_u16)(HS - 2 * nw);
        bptr(BLTAPTH, base + p * 8000 + y0 * 40 + 2 * w0); bptr(BLTDPTH, SCR(p, y0, 2 * w0));
        REG(BLTSIZE) = (cg_u16)(((y1 - y0) << 6) | nw);
    }
}

/* CopyToPic for window rows ra..rb-1 (13..172): planes 3 + 4 := mask ? text : picture (A mask, B text, C picture) */
static void window_rows(int ra, int rb, int sr)
{
    int p;
    if (ra < 13) ra = 13;
    if (rb > 173) rb = 173;
    if (rb <= ra) return;
    for (p = 3; p < 5; p++) {
        bwait();
        REG(BLTCON0) = 0x0fca; REG(BLTCON1) = 0; REG(BLTAFWM) = 0xffff; REG(BLTALWM) = 0xffff;
        REG(BLTAMOD) = 0; REG(BLTBMOD) = 0; REG(BLTCMOD) = 40 - TW; REG(BLTDMOD) = HS - TW;
        bptr(BLTAPTH, mask + (ra - 13) * TW); bptr(BLTBPTH, t + (sr + ra - 13) * TW);
        bptr(BLTCPTH, base + p * 8000 + ra * 40 + 18); bptr(BLTDPTH, SCR(p, ra, 18));
        REG(BLTSIZE) = (cg_u16)(((rb - ra) << 6) | (TW / 2));
    }
}

/* DrawBobs step 2: plane 3 of the sign (rows 41..50, x 32..111) into planes 3 + 4 of the new list row (x 176, y 83).
 * v2: the first / last word masks keep only the name (x 40..103 -> 184..247); the masked edges are written 0, the blank
 * text there (the original copied the board's edges: yellow bars beside the place number and the score) */
static void hi_overlay(int n)
{   /* v2: only the first n letters (Herby hammers them in one by one): x 32 .. 40 + 8n = (n + 2) / 2 words, the last
     * one whole for an odd n (the letter ends on a word edge), else its left half */
    int p, w = (n + 2) >> 1;
    cg_u16 alwm = (n & 1) ? 0xffff : 0xff00;
    if (n <= 0) return;
    for (p = 3; p < 5; p++) {
        bwait();
        REG(BLTCON0) = 0x09f0; REG(BLTCON1) = 0; REG(BLTAFWM) = 0x00ff; REG(BLTALWM) = alwm;
        REG(BLTAMOD) = (cg_u16)(40 - (w << 1)); REG(BLTDMOD) = (cg_u16)(HS - (w << 1));
        bptr(BLTAPTH, base + 3 * 8000 + 41 * 40 + 4); bptr(BLTDPTH, SCR(p, 83, 22));
        REG(BLTSIZE) = (cg_u16)((10 << 6) | w);
    }
}

/* Herby: frame f at x (the right reference of the 64 px frame: drawn from x - 64; the original's page had a margin of
 * 64 px left and 96 px right, x was its pixel), y; cookie cut over 5 planes, shift x & 15. x runs from 0 (all four words
 * left of the screen) to 388 (all right of it). The frames are stored as their used box only (make_gamedata.py
 * trimmed_planar; as intro 2): the box is drawn one word wider for the shift (A / B modulo -2, BLTALWM 0: the bits that
 * spill over land in that word; the frames end 16 px before their width, so nothing is shifted beyond 64 px as with the
 * full frames). Clipped: the first word cw = (x >> 4) - 4 + the box's first word; words left of the screen are skipped
 * and the blit starts at word -1 (the last word of the row above) with BLTAFWM = the low s bits: that word only passes
 * its bits on into word 0 (s = the shift) and is written back as it was (A = 0: D = C). Cut at the right (the last word
 * is word 19): BLTALWM = 0xffff << s drops the bits that would go on into word 20. A bob entirely outside is not drawn. */
typedef struct { cg_u16 c0, nw, r0, nr; cg_u32 off; } BobBox;   /* first word, words, first row, rows; data offset */
#define BOXES ((const BobBox *)bobs)
#define BOBDATA (bobs + 23 * sizeof(BobBox))

static void hi_bob_blit(int x, int y, int f)
{
    const BobBox *bx = &BOXES[f];
    int p, s = x & 15, cw = (x >> 4) - 4 + bx->c0, nw = bx->nw, pl = 2 * nw * bx->nr, w = nw + 1, e = cw + w, a = cw < 0 ? 0 : cw;
    int w0 = cw, k = 0;
    cg_u16 fwm = 0xffff, lwm = 0;
    const cg_u8 *fb = BOBDATA + bx->off, *mk;
    if (e > 20) { e = 20; w = e - cw; lwm = (cg_u16)((0xffff << s) & 0xffff); }
    if (e <= a) return;
    if (cw < 0) { k = -1 - cw; w -= k; w0 = -1; fwm = (cg_u16)((1 << s) - 1); }
    fb += 2 * k; mk = fb + 5 * pl;
    for (p = 0; p < 5; p++, fb += pl) {
        cg_u8 *d = SCR(p, y + bx->r0, 2 * w0);
        bwait();
        REG(BLTCON0) = (cg_u16)((s << 12) | 0x0fca); REG(BLTCON1) = (cg_u16)(s << 12);
        REG(BLTAFWM) = fwm; REG(BLTALWM) = lwm;
        REG(BLTAMOD) = (cg_u16)(2 * (nw - w)); REG(BLTBMOD) = (cg_u16)(2 * (nw - w));
        REG(BLTCMOD) = (cg_u16)(HS - 2 * w); REG(BLTDMOD) = (cg_u16)(HS - 2 * w);
        bptr(BLTAPTH, mk); bptr(BLTBPTH, fb);
        bptr(BLTCPTH, d); bptr(BLTDPTH, d);
        REG(BLTSIZE) = (cg_u16)((bx->nr << 6) | w);
    }
}

static int drawn_sr, bob_on, bob_x, bob_y, eye_on, overlay_on;

static void hi_display(void)
{
    int sr, all, ov = h.active && h.nphase != CG_HN_LIST, p, r;
    if (h.text_gen != t_gen) { cg_hiscore_build_text(&h, font, t); t_gen = h.text_gen; drawn_sr = -1; }   /* the list anew */
    print_name();
    sr = cg_hiscore_scroll_rows(&h); all = sr != drawn_sr;
    if (bob_on) {   /* the picture back under the bob; the window rows it covered come from the text again */
        int w = (bob_x >> 4) - 4;
        hi_restore_rect(bob_y, bob_y + 72, w, w + 3);
        if (!all && w + 3 >= 9) window_rows(bob_y, bob_y + 72, sr);
        bob_on = 0;
    }
    if (name_dirty) {   /* the sign: plane 3, rows 41..50, bytes 5..12 */
        bwait();
        for (r = 41; r < 51; r++) for (p = 5; p < 13; p++) *SCR(3, r, p) = base[3 * 8000 + r * 40 + p];
        name_dirty = 0;
    }
    if (overlay_on && !ov && !all) window_rows(83, 93, sr);
    if (all) { window_rows(13, 173, sr); drawn_sr = sr; }
    overlay_on = 0;
    if (ov) {
        hi_overlay(h.row_n);
        overlay_on = 1;
        if (h.b.drawn && h.b.df >= 0) { hi_bob_blit(h.b.dx, h.b.dy, h.b.df); bob_on = 1; bob_x = h.b.dx; bob_y = h.b.dy; }
    }
    if (h.eye2 > 0 && !eye_on) {   /* CloseEye: rows 25..28, x 72..79 = colour 12 (planes 2 + 3) */
        bwait();
        for (r = 25; r < 29; r++) for (p = 0; p < 5; p++) *SCR(p, r, 9) = (p == 2 || p == 3) ? 0xff : 0;
        eye_on = 1;
    } else if (h.eye2 == 0 && eye_on) {
        bwait();
        for (r = 25; r < 29; r++) for (p = 0; p < 5; p++) *SCR(p, r, 9) = base[p * 8000 + r * 40 + 9];
        eye_on = 0;
    }
}

/* v2: the fade in / out (cg_fade_comp, cg_game.h). The copper list is built at full brightness and copied to MEM_H_COPB; every
 * colour move (COLOR00..COLOR31) of the live list is its copy's value with each 4-bit component c changed to
 * max(min(c, appear) - wipe, 0): rising by 1 per frame until it is its value, falling by 1 per frame (fmap: one table
 * per step, so no work per component). Called first in the frame: the copper reads the list from the top as the frame starts. */
static cg_u16 fmap[16];
static cg_u16 fadec(cg_u16 c) { return (cg_u16)((fmap[(c >> 8) & 15] << 8) | (fmap[(c >> 4) & 15] << 4) | fmap[c & 15]); }

static void hi_fade_set(int appear, int wipe)
{
    cg_u16 *d = hcop;
    const cg_u16 *s = hcopb;
    int n;
    for (n = 0; n < 16; n++) fmap[n] = (cg_u16)cg_fade_comp(n, appear, wipe);
    for (n = HCOP_N / 2; n; n--, d += 2, s += 2)
        if (s[0] >= COLOR00 && s[0] <= COLOR00 + 62) d[1] = fadec(s[1]);
}

static void hi_copper(void)
{
    const cg_u16 *init = (const cg_u16 *)hd[HD_INIT], *e = (const cg_u16 *)hd[HD_EVENTS];
    cg_u16 *p = hcop;
    int i, last = -1;
    cop_begin(hcop, HCOP_N);
    p = cmove(p, DIWSTRT, 0x2c81); p = cmove(p, DIWSTOP, 0xf4c1); p = cmove(p, DDFSTRT, 0x38); p = cmove(p, DDFSTOP, 0xd0);
    p = cmove(p, BPLCON0, 0x5200); p = cmove(p, BPLCON1, 0); p = cmove(p, BPLCON2, 0x24);
    p = cmove(p, BPL1MOD, 0); p = cmove(p, BPL2MOD, 0);
    for (i = 0; i < 5; i++) {
        cg_u32 a = (cg_u32)(HSCR + i * HPL);
        p = cmove(p, BPL1PTH + 4 * i, (cg_u16)(a >> 16)); p = cmove(p, BPL1PTH + 4 * i + 2, (cg_u16)a);
    }
    for (i = 0; i < 8; i++) {
        p = cmove(p, SPR0PTH + 4 * i, (cg_u16)((cg_u32)spr_null >> 16)); p = cmove(p, SPR0PTH + 4 * i + 2, (cg_u16)(cg_u32)spr_null);
    }
    for (i = 0; i < 32; i++) p = cmove(p, COLOR00 + 2 * i, init[i]);
    for (i = 0; i < e[0]; i++) {
        const cg_u16 *x = e + 1 + 3 * i;   /* line, register, value */
        if (x[0] != last) { p = cop_wait(p, (cg_u16)(((0x2c + x[0]) << 8) | 0x07)); last = x[0]; }
        p = cmove(p, COLOR00 + 2 * (x[1] & 31), x[2]);
    }
    COP_END(p, hcop, HCOP_N);
}

/* code review L20: the block's entries against their lengths, once after the load (port/core/cg_data.h): picture,
 * colours, the list window's mask, the font (59 glyphs), Herby's boxes (23 images of 64 x 72), the events, the
 * animation */
static int hi_data_ok(void)
{
    static const cg_u32 min[HD_COUNT] = {5 * HPL, 64, 0, 22 * 160, 59 * 10, 0, 0};
    return block_sizes_ok(HDATA, min, HD_COUNT) && boxes_ok(hd[HD_BOBS], block_len(HDATA, HD_BOBS), 23, 4, 72) &&
           cg_colour_list_ok(hd[HD_EVENTS], block_len(HDATA, HD_EVENTS)) &&
           cg_hiscore_anim_ok(hd[HD_ANIM], block_len(HDATA, HD_ANIM), 23);
}

int hiscore_run(int md, cg_s32 shown, HiEntry *list, int *cheat_out)
{
    int i, k, lmb, rmb, flvl, lvl;
    cg_u16 oldy;
#ifndef HITEST   /* (the emulator test has no music player) */
    music_load();
#endif
    disk_check(load_block(HDATA, HISC_DISK, hd, HD_COUNT));
    disk_idle();
    data_check(hi_data_ok());
    base = (cg_u8 *)hd[HD_PIC]; font = hd[HD_FONT]; mask = hd[HD_MASK]; bobs = hd[HD_BOBS];
    cg_hiscore_init(&h, hd[HD_ANIM], list, md, shown, ((cg_u32)REG(VHPOSR) << 16 | REG(VPOSR)) | 1);
    for (k = 0; k < 8; k++) sign_drawn[k] = 0;   /* the sign and the text page: drawn by the first hi_display */
    cursor_drawn = -1;
    t_gen = h.text_gen - 1;
    /* the whole screen: picture (with the sign), then the window */
    drawn_sr = -1; bob_on = 0; eye_on = 0; overlay_on = 0; name_dirty = 0;
    print_name();   /* into the picture before it is shown */
    name_dirty = 0;
    cg_hiscore_build_text(&h, font, t); t_gen = h.text_gen;
    hi_restore_rect(0, 200, 0, 19);   /* v2: the whole picture and the list window at once; the colours fade it in */
    window_rows(13, 173, cg_hiscore_scroll_rows(&h)); drawn_sr = cg_hiscore_scroll_rows(&h);
    hi_copper();
    {   cg_u32 *a = (cg_u32 *)hcop, *b = (cg_u32 *)hcopb;   /* the copy at full brightness */
        for (i = 0; i < HCOP_N / 2; i++) b[i] = a[i]; }
    hi_fade_set(0, 0); flvl = 0;
    wait_line(HWORK);
    set_copper(hcop);
#ifndef HITEST
    if (sound_music && !music_playing()) music_start_irq(1);   /* song B (v2: unless MUSIC OFF; from the menu it plays on) */
#endif
    oldy = REG(JOY0DAT) >> 8;
    lmb = mouse_left(); rmb = mouse_right();
    while (!h.result) {
        int l, r, dy;
        cg_u16 y;
        wait_line(HWORK);
        lvl = (h.appear << 6) + (h.wipe < 0 ? 0 : h.wipe);   /* v2: the fade in / out (the colours first: the copper starts at the top) */
        if (lvl != flvl) { hi_fade_set(h.appear, h.wipe); flvl = lvl; }
        while ((k = read_key()) >= 0) if (!(k & 0x80)) hi_key(k);
        y = REG(JOY0DAT) >> 8;   /* vertical mouse counter: 1 count = 1 imgX (3 rows) */
        dy = (cg_s8)(cg_u8)(y - oldy);
        oldy = y;
        cg_hiscore_scroll(&h, dy);
        l = mouse_left(); r = mouse_right();
        if (l && !lmb) cg_hiscore_mouse_down(&h, 1);        /* attract: ends it; v2: closes the list as Esc */
        else if (r && !rmb) cg_hiscore_mouse_down(&h, 0);   /* attract: ends it */
        lmb = l; rmb = r;
        cg_hiscore_step(&h);
        hi_display();
#ifdef HITEST   /* emulator test (port/amiga/test/test_hiscore.py): state per frame, HITEST frames */
        *(volatile cg_u32 *)0x100 = h.frame; *(volatile cg_u32 *)0x104 = (cg_u32)h.nphase; *(volatile cg_u32 *)0x108 = (cg_u32)h.b.x;
        *(volatile cg_u32 *)0x10c = (cg_u32)h.b.df; *(volatile cg_u32 *)0x110 = (cg_u32)h.active;
        *(volatile cg_u32 *)0x114 = (cg_u32)h.row_n; *(volatile cg_u32 *)0x118 = (cg_u32)(cg_s32)cg_hiscore_cursor(&h);
        if (h.frame >= HITEST) break;
#endif
    }
#ifndef HITEST
    bwait();   /* v2: the fade out instead of FadeSound; the music plays on into the menu */
    while (!h.wipe_done && h.wipe >= 0) {
        wait_line(HWORK);
        lvl = (h.appear << 6) + (h.wipe < 0 ? 0 : h.wipe);
        if (lvl != flvl) { hi_fade_set(h.appear, h.wipe); flvl = lvl; }
        cg_hiscore_step(&h);   /* the fade out (the core stands still otherwise) */
    }
    hi_fade_set(0, CG_HI_FADE_OUT);
#endif
    for (i = 0; i < 100; i++) list[i] = h.defaults[i];   /* saveHi */
    *cheat_out = h.cheat;
    return h.saved;
}
