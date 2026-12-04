/* New Amiga version: the hall of fame (ListScore, DoHiScore, GetName of game.s; logic of
 * port/rust/crack-core/src/hiscore.rs, function by function).
 *
 * Screen 320 x 200, 5 planes, with an invisible margin of 64 px left and 96 px right (60-byte rows), so Herby (a
 * 64 x 72 bob) can walk in from the left and jump out to the right without clipping. The list is a text page of
 * 22 x 1700 bytes (font bytes, Write_Text); the 176 x 160 window at (144, 13) shows planes 3 + 4 := mask ? text :
 * picture (CopyToPic, a blitter cookie cut). Only what changes is drawn: the window when the list scrolls, the rows
 * under the bob, the sign (PrintName), the new list row (the sign copied into it), Herby's eye.
 *
 * Modes: browse (menu Space: Esc closes, mouse up / down scrolls), attract (idle menu: any key or button, or
 * 750 frames), new score (Herby walks in, the name is typed into the sign, he jumps away, the list stays).
 * Music as on the shipped disk (René commented it out in the source later, tired of it): song B of the intro 2
 * player from the end of ShowScore (all modes), ticked every frame (HiscoreInt); at the end (FMenu2) the master
 * volume falls by 2 per frame to 0 while the screen stays, then the cleanup.
 * Memory: the player $24000..$3F800, the block $3FC00 (HDATA), the screen, the text page, the copper list and the
 * working list after it (up to $76AB0). The music is loaded first (its relocation table lies where the block goes). */
#include "hw.h"
#include "gamedata.h"

#define TW 22                      /* text page: 22 bytes (176 px) x 1700 rows */
#define TH 1700
#define HS 60                      /* screen row: 64 px margin + 320 + 96 px margin */
#define HPL 12000                  /* screen plane */
#define HDATA ((cg_u8 *)0x3fc00)   /* the block, above the music player (up to $5E2F0) */
#define HSCR ((cg_u8 *)0x5e400)    /* after the block, 5 x 12000 */
#define TEXT ((cg_u8 *)0x6d000)    /* up to $76118 */
#define HWORK 245
#define ATTRACT_FRAMES 750

static const cg_u8 *hd[HD_COUNT];
static cg_u8 *base;                /* the picture (40-byte rows); PrintName writes into its plane 3 */
static const cg_u8 *font, *mask, *bobs;
static cg_u8 *t = TEXT;
#define HCOP_N 400                 /* 67 setup moves, 44 colour events, up to 44 waits, end: 312 words */
#define hcop ((cg_u16 *)0x76200)   /* after the text page */

/* animation tables (HD_ANIM) */
static const cg_s16 *seqs[3], *coords[2];
static int seqn[3], coordn[2];

enum { WALK, NAME, WAIT, JUMP, LIST };

static const struct { int c, r; const char *s; } HUA[15] = {
    {1, 0, "--------------------"}, {1, 12, " SPECIAL THANKS TO"}, {1, 24, "--------------------"},
    {6, 40, "- CHRIS -"}, {7, 52, "- SCA -"}, {6, 64, "- TIGER -"}, {4, 76, "- BLACK BIRD -"},
    {4, 88, "- CONTROLLER -"}, {1, 100, "- SIN - ALFI - DAK -"}, {2, 112, "AND TO ANYONE ELSE "},
    {3, 124, "WHO SUPPORTED ME"}, {5, 136, "IN ANY WAY."}, {1, 160, "--------------------"}, {8, 172, "CRACK"},
    {1, 184, "--------------------"}};

/* CodeTabelle of game.s: raw key code -> character; $FF = delete, $FD = end, 0 = none */
static const cg_u8 CODES[0x4b] = {
    0, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', 0, 0, '0', 'Q', 'W', 'E', 'R', 'T', 'Y', 'U',
    'I', 'O', 'P', 0, 0, 0, '1', '2', '3', 'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', 0, 0, 0, 0, '4', '5', '6',
    0, 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '.', '.', '?', 0, '.', '7', '8', '9', ' ', 0xff, 0, 0xfd, 0xfd, 0, 0xff,
    0, 0, 0, '-'};

/* ---------------------------------------------------------------- state (hiscore.rs) */
static int mode, img_x, extended, eye2, closed, active, nphase, pos, ptr, cnt, cheat, result, saved;
static int fixed_scroll;           /* -1 = none */
static cg_u32 frame, rnd;
static cg_s32 score;
static char buf[8];
#define entries ((HiEntry *)0x76600)   /* the working list (100 entries, up to $76AB0) */
static HiEntry *defaults;
static struct { int x, y, frame, delay, cnt, idx, seq, coord, cidx, rate, rcnt, dx, dy, df, drawn; } b;

/* ---------------------------------------------------------------- text page (Write_Text) */
static void wt(int col, int row, const char *s, int n)
{
    int k, r;
    for (k = 0; k < n && s[k]; k++) {
        int g = (s[k] < 32 ? 0 : s[k] - 32) * 10;
        cg_u8 *d = t + row * TW + col + k;
        for (r = 0; r < 10; r++, d += TW)
            if (row + r < TH) *d = g + r < 590 ? font[g + r] : 0;
    }
}

static void hi_digits(char *s, cg_s32 v, int n)   /* the last n (<= 6) decimal digits of v, zero-padded, no division */
{
    static const cg_s32 POW[6] = {100000, 10000, 1000, 100, 10, 1};
    int i;
    if (v < 0) v = 0;
    while (v >= 1000000) v -= 1000000;
    for (i = 0; i < 6; i++) {
        char c = '0';
        while (v >= POW[i]) { v -= POW[i]; c++; }
        if (i >= 6 - n) s[i - (6 - n)] = c;
    }
}

static void hi_build_text(void)   /* ClearPic + WritePic */
{
    int k;
    blit_clear(t, 1024, TW / 2, 0);
    blit_clear(t + 1024 * TW, TH - 1024, TW / 2, 0);
    bwait();
    wt(5, 40, "HALL OF FAME", 12);
    for (k = 0; k < 99; k++) {
        char s[6];
        int row = 70 + 12 * k;
        hi_digits(s, k + 1, 2);
        wt(2, row, s, 2);
        wt(5, row, entries[k].name, 8);
        hi_digits(s, entries[k].score, 5);
        s[5] = '0';
        wt(14, row, s, 6);
    }
    for (k = 0; k < 15; k++) wt(HUA[k].c, 1400 + HUA[k].r, HUA[k].s, 20);
}

static int scroll_rows(void)   /* ListcNT2 = imgX * 66 bytes (3 rows per count), limited to $6408 (HELP: $81f0) */
{
    int r = img_x * 3, m = extended ? 1512 : 1164;
    if (fixed_scroll >= 0) return fixed_scroll;
    return r < m ? r : m;
}

static void move_list(int d)
{
    img_x += d;
    if (img_x < 0) img_x = 0;
    if (img_x > 510) img_x = 510;
}

static int name_dirty;

static void print_name(void)   /* PrintName: 8 font cells into plane 3 at x 40, y 41 */
{
    int n, r;
    for (n = 0; n < 8; n++) {
        const cg_u8 *g = font + (buf[n] - 32) * 10;
        for (r = 0; r < 10; r++) base[3 * 8000 + (41 + r) * 40 + 5 + n] = g[r];
    }
    name_dirty = 1;
}

/* ---------------------------------------------------------------- Herby (DrawBobs, MoveBobs) */
static void draw_bobs(void)
{
    b.dx = b.x; b.dy = b.y; b.df = b.frame; b.drawn = 1;
    if (++b.cnt == b.delay) {
        b.cnt = 0;
        for (;;) {
            int w;
            if (b.idx >= seqn[b.seq]) break;
            w = seqs[b.seq][b.idx];
            if (w == -3) break;
            if (w == -1) { b.idx = 0; continue; }
            b.frame = w; b.idx++;
            break;
        }
    }
}

static void move_bobs(void)
{
    if (++b.rcnt == b.rate) {
        b.rcnt = 0;
        if (b.cidx < coordn[b.coord]) {
            const cg_s16 *c = coords[b.coord] + 3 * b.cidx;
            if (!(c[0] == 0 && c[1] == 0)) {
                if (c[0] == -2) { b.x = c[1]; b.y = c[2]; b.cidx++; }
                else {
                    int d0 = b.x, d1 = b.y, d2 = c[0], d3 = c[1];
                    if (d0 == d2 && d1 == d3) b.cidx++;
                    if (d0 != d2) b.x += d2 > d0 ? 1 : -1;
                    if (d1 != d3) b.y += d3 > d1 ? 1 : -1;
                }
            }
        }
    }
}

static int hi_position(const HiEntry *l, cg_s32 sc)   /* GetPosition: 1..100, 0 = below the list */
{
    int d2;
    for (d2 = 1; d2 <= 100; d2++) if (l[d2 - 1].score <= sc) return d2;
    return 0;
}

int hiscore_qualifies(const HiEntry *list, cg_s32 shown)
{
    int p = hi_position(list, shown / 10);
    return p != 0 && p < 100;
}

static void start_new(cg_s32 shown)
{
    int k;
    score = shown / 10;   /* the list keeps score / 10 (shown as 5 digits + '0') */
    for (k = 0; k < 100; k++) entries[k] = defaults[k];
    pos = hi_position(entries, score);
    if (pos == 0 || pos >= 100) { result = 1; return; }   /* NoEntry (the flow checks this before) */
    active = 1; nphase = WALK;
    for (k = 0; k < 8; k++) buf[k] = '.';
    ptr = 0; cheat = 0;
    for (k = 98; k >= pos; k--) entries[k] = entries[k - 1];   /* InsertScore */
    for (k = 0; k < 8; k++) entries[pos - 1].name[k] = '.';
    entries[pos - 1].score = score;
    hi_build_text();
    wt(5, 58 + pos * 12, "        ", 8);   /* LoadAll: OverWrite blanks the name of the new row */
    fixed_scroll = (pos - 1) * 12;
    closed = 0; extended = 0;
    print_name();
    b.x = 0; b.y = 64; b.frame = 0; b.delay = 4; b.cnt = 0; b.idx = 0; b.seq = 0; b.coord = 0; b.cidx = 0;
    b.rate = 1; b.rcnt = 0; b.drawn = 0;
    eye2 = 0;
}

static void new_tick(void)
{
    if (nphase != LIST) { draw_bobs(); move_bobs(); }   /* HiscoreInt */
    switch (nphase) {
    case WALK: if (b.x == 244) nphase = NAME; break;    /* wait for Herby, then GetName */
    case WAIT:
        if (--cnt < 0) { b.cnt = 0; b.idx = 0; b.seq = 2; b.coord = 1; b.cidx = 0; nphase = JUMP; cnt = 76; }
        break;
    case JUMP:
        if (--cnt < 0) {   /* ListScore (NoPrint): the list at the new position, the name in its row */
            nphase = LIST;
            fixed_scroll = -1;
            img_x = (pos - 1) * 4;
            wt(5, 58 + pos * 12, entries[pos - 1].name, 8);
        }
        break;
    }
}

static void end_enter(void)
{
    static const char CHEAT[8] = {'A', 'M', 'I', 'G', 'A', ' ', '8', '8'}, CRACK[8] = {' ', 'C', 'R', 'A', 'C', 'K', ' ', ' '};
    int k, same = 1;
    for (k = 0; k < 8; k++) if (buf[k] != CHEAT[k]) same = 0;
    if (same) { for (k = 0; k < 8; k++) buf[k] = CRACK[k]; cheat = 1; }   /* EndEnter: Cheat = 1 */
    for (k = 0; k < 8; k++) entries[pos - 1].name[k] = buf[k];
    for (k = 0; k < 100; k++) defaults[k] = entries[k];   /* saveHi */
    saved = 1;
    nphase = WAIT;
    cnt = 50;   /* 51 frames, then DrawEye + AnimSeq3 */
}

static void name_key(int raw)
{
    int c = raw < 0x4b ? CODES[raw] : 0;
    if (!c) return;
    b.seq = 1;   /* typing: Herby chisels (AnimSeq2) */
    if (c == 0xff) { if (ptr > 0) buf[--ptr] = ','; }   /* the original writes ',' over the deleted character */
    else if (c == 0xfd) end_enter();
    else if (ptr < 8) buf[ptr++] = (char)c;
    print_name();
}

static void close_list(void) { if (!result) { closed = 1; result = 1; } }

static void hi_key(int raw)
{
    if (mode == HI_ATTRACT) { close_list(); return; }   /* a key ends the attract display at once */
    if (active && nphase == NAME) { name_key(raw); return; }
    if ((active && nphase != LIST) || closed) return;
    switch (raw) {
    case 0x45: close_list(); break;               /* Esc */
    case 0x4d: move_list(2); break;               /* cursor down */
    case 0x4c: move_list(-2); break;              /* cursor up */
    case 0x25: case 0x5f: extended = !extended; break;   /* H / HELP: the hidden credits */
    }
}

static void hi_step(void)   /* HiscoreInt, one 50 Hz frame */
{
    frame++;
    if (active) new_tick();
    if (eye2 > 0) eye2--;   /* Herby blinks: a new blink when Rnd = 0 */
    else { rnd = rnd * 1664525u + 1013904223u; if ((rnd >> 24) == 0) eye2 = 5; }
    if (mode == HI_ATTRACT && frame >= ATTRACT_FRAMES) close_list();
}

/* ---------------------------------------------------------------- display (compose of hiscore.rs, incremental) */
#define SCR(p, y, byte) (HSCR + (p) * HPL + (y) * HS + 8 + (byte))   /* byte of the visible 320 px */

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

/* DrawBobs step 2: plane 3 of the sign (rows 41..50, x 32..111) into planes 3 + 4 of the new list row (x 176, y 83) */
static void hi_overlay(void)
{
    int p;
    for (p = 3; p < 5; p++) {
        bwait();
        REG(BLTCON0) = 0x09f0; REG(BLTCON1) = 0; REG(BLTAFWM) = 0xffff; REG(BLTALWM) = 0xffff;
        REG(BLTAMOD) = 40 - 10; REG(BLTDMOD) = HS - 10;
        bptr(BLTAPTH, base + 3 * 8000 + 41 * 40 + 4); bptr(BLTDPTH, SCR(p, 83, 22));
        REG(BLTSIZE) = (cg_u16)((10 << 6) | 5);
    }
}

/* Herby: frame f at x (the right reference of the 64 px frame: drawn from x - 64), y; cookie cut over 5 planes,
 * 4 words, shift x & 15; the bits shifted out on the right are dropped (BLTALWM), as in hiscore.rs */
static void hi_bob_blit(int x, int y, int f)
{
    const cg_u8 *fb = bobs + f * 3456;
    int p, s = x & 15;
    for (p = 0; p < 5; p++) {
        bwait();
        REG(BLTCON0) = (cg_u16)((s << 12) | 0x0fca); REG(BLTCON1) = (cg_u16)(s << 12);
        REG(BLTAFWM) = 0xffff; REG(BLTALWM) = (cg_u16)((0xffff << s) & 0xffff);
        REG(BLTAMOD) = 0; REG(BLTBMOD) = 0; REG(BLTCMOD) = HS - 8; REG(BLTDMOD) = HS - 8;
        bptr(BLTAPTH, fb + 2880); bptr(BLTBPTH, fb + p * 576);
        bptr(BLTCPTH, HSCR + p * HPL + y * HS + (x >> 4) * 2); bptr(BLTDPTH, HSCR + p * HPL + y * HS + (x >> 4) * 2);
        REG(BLTSIZE) = (72 << 6) | 4;
    }
}

static int drawn_sr, bob_on, bob_x, bob_y, eye_on, overlay_on;

static void hi_display(void)
{
    int sr = scroll_rows(), all = sr != drawn_sr, ov = active && nphase != LIST, p, r;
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
        hi_overlay();
        overlay_on = 1;
        if (b.drawn && b.df >= 0) { hi_bob_blit(b.dx, b.dy, b.df); bob_on = 1; bob_x = b.dx; bob_y = b.dy; }
    }
    if (eye2 > 0 && !eye_on) {   /* CloseEye: rows 25..28, x 72..79 = colour 12 (planes 2 + 3) */
        bwait();
        for (r = 25; r < 29; r++) for (p = 0; p < 5; p++) *SCR(p, r, 9) = (p == 2 || p == 3) ? 0xff : 0;
        eye_on = 1;
    } else if (eye2 == 0 && eye_on) {
        bwait();
        for (r = 25; r < 29; r++) for (p = 0; p < 5; p++) *SCR(p, r, 9) = base[p * 8000 + r * 40 + 9];
        eye_on = 0;
    }
}

static void hi_copper(void)
{
    const cg_u16 *init = (const cg_u16 *)hd[HD_INIT], *e = (const cg_u16 *)hd[HD_EVENTS];
    cg_u16 *p = hcop;
    int i, last = -1;
    p = cmove(p, DIWSTRT, 0x2c81); p = cmove(p, DIWSTOP, 0xf4c1); p = cmove(p, DDFSTRT, 0x38); p = cmove(p, DDFSTOP, 0xd0);
    p = cmove(p, BPLCON0, 0x5200); p = cmove(p, BPLCON1, 0); p = cmove(p, BPLCON2, 0x24);
    p = cmove(p, BPL1MOD, HS - 40); p = cmove(p, BPL2MOD, HS - 40);
    for (i = 0; i < 5; i++) {
        cg_u32 a = (cg_u32)(HSCR + i * HPL + 8);
        p = cmove(p, BPL1PTH + 4 * i, (cg_u16)(a >> 16)); p = cmove(p, BPL1PTH + 4 * i + 2, (cg_u16)a);
    }
    for (i = 0; i < 8; i++) {
        p = cmove(p, SPR0PTH + 4 * i, (cg_u16)((cg_u32)spr_null >> 16)); p = cmove(p, SPR0PTH + 4 * i + 2, (cg_u16)(cg_u32)spr_null);
    }
    for (i = 0; i < 32; i++) p = cmove(p, COLOR00 + 2 * i, init[i]);
    for (i = 0; i < e[0]; i++) {
        const cg_u16 *x = e + 1 + 3 * i;   /* line, register, value */
        if (x[0] != last) { p[0] = (cg_u16)(((0x2c + x[0]) << 8) | 0x07); p[1] = 0xfffe; p += 2; last = x[0]; }
        p = cmove(p, COLOR00 + 2 * (x[1] & 31), x[2]);
    }
    COP_END(p, hcop, HCOP_N);
}

int hiscore_run(int md, cg_s32 shown, HiEntry *list, int *cheat_out)
{
    const cg_s16 *a;
    int i, k, p, lmb, rmb;
    cg_u16 oldy;
    disk_keep(1);
#ifndef HITEST   /* (the emulator test has no music player) */
    music_load();   /* first: its relocation table lies where the block goes */
#endif
    if (load_block(HDATA, HISC_DISK, hd, HD_COUNT)) halt(0xf00);
    disk_keep(0);
    base = (cg_u8 *)hd[HD_PIC]; font = hd[HD_FONT]; mask = hd[HD_MASK]; bobs = hd[HD_BOBS];
    a = (const cg_s16 *)hd[HD_ANIM];
    for (k = 0; k < 3; k++) { seqn[k] = *a++; seqs[k] = a; a += seqn[k]; }
    for (k = 0; k < 2; k++) { coordn[k] = *a++; coords[k] = a; a += 3 * coordn[k]; }
    /* Hiscore::new */
    mode = md; defaults = list;
    for (k = 0; k < 100; k++) entries[k] = list[k];
    img_x = 0; extended = 0; eye2 = 0; frame = 0; closed = 0; active = 0; nphase = LIST; pos = 0; ptr = 0; cnt = 0;
    cheat = 0; result = 0; saved = 0; fixed_scroll = -1; b.drawn = 0;
    rnd = ((cg_u32)REG(VHPOSR) << 16 | REG(VPOSR)) | 1;
    for (k = 0; k < 8; k++) buf[k] = " CRACK  "[k];
    print_name();
    hi_build_text();
    if (md == HI_NEW) start_new(shown);
    /* the whole screen: picture, then the window */
    for (p = 0; p < 5; p++) {
        bwait();
        REG(BLTCON0) = 0x09f0; REG(BLTCON1) = 0; REG(BLTAFWM) = 0xffff; REG(BLTALWM) = 0xffff;
        REG(BLTAMOD) = 0; REG(BLTDMOD) = HS - 40;
        bptr(BLTAPTH, base + p * 8000); bptr(BLTDPTH, SCR(p, 0, 0));
        REG(BLTSIZE) = (200 << 6) | 20;
    }
    drawn_sr = -1; bob_on = 0; eye_on = 0; overlay_on = 0; name_dirty = 0;
    hi_display();
    hi_copper();
    wait_line(HWORK);
    set_copper(hcop);
#ifndef HITEST
    music_start(MUSIC_SONG_B);
#endif
    oldy = REG(JOY0DAT) >> 8;
    lmb = mouse_left(); rmb = mouse_right();
    while (!result) {
        int l, r, dy;
        cg_u16 y;
        wait_line(HWORK);
#ifndef HITEST
        music_call(MUSIC_TICK);
#endif
        while ((k = read_key()) >= 0) if (!(k & 0x80)) hi_key(k);
        y = REG(JOY0DAT) >> 8;   /* vertical mouse counter: 1 count = 1 imgX (3 rows) */
        dy = (cg_s8)(cg_u8)(y - oldy);
        oldy = y;
        if (dy && !closed) move_list(dy);
        l = mouse_left(); r = mouse_right();
        if (((l && !lmb) || (r && !rmb)) && mode == HI_ATTRACT) close_list();
        lmb = l; rmb = r;
        hi_step();
        hi_display();
#ifdef HITEST   /* emulator test (port/amiga/test/test_hiscore.py): state per frame, HITEST frames */
        *(volatile cg_u32 *)0x100 = frame; *(volatile cg_u32 *)0x104 = (cg_u32)nphase; *(volatile cg_u32 *)0x108 = (cg_u32)b.x;
        *(volatile cg_u32 *)0x10c = (cg_u32)b.df; *(volatile cg_u32 *)0x110 = (cg_u32)active;
        if (frame >= HITEST) break;
#endif
    }
#ifndef HITEST
    {   int v;   /* FadeSound: volume - 2 per frame until negative, then the cleanup */
        for (v = 0x80 - 2; v >= 0; v -= 2) {
            wait_line(HWORK);
            *(volatile cg_u16 *)(MUSIC + 0x18) = (cg_u16)v;
            music_call(MUSIC_TICK);
        }
        music_stop(); }
#endif
    for (i = 0; i < 100; i++) list[i] = defaults[i];
    *cheat_out = cheat;
    return saved;
}
