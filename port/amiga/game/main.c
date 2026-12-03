/* New Amiga version, prototype (branch c-core): the game screen with the C core (port/core) on the custom chips.
 *
 * Start: the bootblock loads this program to $12000. It loads the game data block (make_gamedata.py) from disk
 * offset DATA_DISK to DATA with trackdisk, switches the floppy motor off, then takes over the machine (Forbid,
 * no interrupts, own copper list). Every frame, after the last display line: mouse -> cg_step -> display update.
 *
 * Display (like game.s): 320 x 200 lores, 6 bitplanes = Extra Half Brite (plane 6 = shadow), copper list with the
 * palette and the per-line colour changes (power tower, colour cycling). Bricks, shadows (ShadowAll), HUD digits,
 * level number, life icons and paddle are drawn into the bitplanes by the CPU; ball(s), falling bonus, laser shot
 * and enemy are hardware sprites (slots as in game.s: 0/1 balls, 2 enemy, 6 shot, 7 bonus).
 * Not yet: fades (only the palette), explosion, drops, enemy hole, slide-out picture, texts, sound, keyboard.
 *
 * Time measurement (like IFD TIME in game.s): the border is red while the frame's work runs; the POINTS field of the
 * HUD shows the most raster lines one frame needed during the last second (a PAL frame has 313 lines). */
#include "cg_game.h"
#include "gamedata.h"

#define REG(o) (*(volatile cg_u16 *)(0xdff000 + (o)))   /* custom chip register at byte offset o */
#define CIAA_PRA (*(volatile cg_u8 *)0xbfe001)
#define CIAA_SDR (*(volatile cg_u8 *)0xbfec01)   /* keyboard: serial data register */
#define CIAA_ICR (*(volatile cg_u8 *)0xbfed01)   /* interrupt control (reading clears it); bit 3 = SDR full */
#define CIAA_CRA (*(volatile cg_u8 *)0xbfee01)   /* control A; bit 6 = serial port output (keyboard handshake) */
#define VPOSR 0x004
#define VHPOSR 0x006
#define JOY0DAT 0x00a
#define COP1LCH 0x080
#define COP1LCL 0x082
#define COPJMP1 0x088
#define DIWSTRT 0x08e
#define DIWSTOP 0x090
#define DDFSTRT 0x092
#define DDFSTOP 0x094
#define DMACON 0x096
#define INTENA 0x09a
#define INTREQ 0x09c
#define BPL1PTH 0x0e0
#define BPLCON0 0x100
#define BPLCON1 0x102
#define BPLCON2 0x104
#define BPL1MOD 0x108
#define BPL2MOD 0x10a
#define SPR0PTH 0x120
#define COLOR00 0x180
#define DMACONR 0x002
#define BLTCON0 0x040
#define BLTCON1 0x042
#define BLTAFWM 0x044
#define BLTALWM 0x046
#define BLTCPTH 0x048
#define BLTBPTH 0x04c
#define BLTAPTH 0x050
#define BLTDPTH 0x054
#define BLTSIZE 0x058
#define BLTCMOD 0x060
#define BLTBMOD 0x062
#define BLTAMOD 0x064
#define BLTDMOD 0x066

#define SCREEN ((cg_u8 *)0x1a000)        /* 6 planes x 8000 bytes, up to $25b80 */
#define DATA ((cg_u8 *)0x26000)          /* game data block, up to about $7b800 */
#define DATA_DISK 0x10000                /* disk offset of the data block (make_adf.py --data-offset) */
#define PLANE 8000
#define WORK_LINE 245                    /* first line after the display window ($2c + 200) */

#ifdef PROFILE   /* port/amiga/test/profile_game.py: in the 68000 emulator, data preloaded, no OS, scripted mouse */
#define td_read(b, o, l) 0
#define td_motor_off()
#define forbid()
#else
extern int td_read(void *buf, long offset, long length);
extern void td_motor_off(void);
extern void forbid(void);
#endif

static CgGame g;
static CgAssets assets;

static const cg_u8 *gdp[GD_COUNT];   /* address of every data entry, filled once at start (no call per access) */
#define gd(i) (gdp[i])
#define GDW(i) ((const cg_u16 *)gd(i))

/* ---------------------------------------------------------------- copper list and sprites (chip RAM: all of it) */
static cg_u16 cop[600];
static cg_u16 *col_top;                  /* the 32 colour values at the top of the frame */
static cg_u16 *ev_val[80];               /* value word of every colour event */
static int nev;
static cg_u16 *c1slot[9], *c2slot[23], *twslot[25];   /* the moving ones by cycle index / tower band */
static cg_u16 dummy_slot;                              /* for an index without an event */
static cg_u16 spr_ball[4 + 14], spr_ball2[4 + 14], spr_enemy[4 + 2 * 64], spr_bonus[4 + 26], spr_shot[4 + 10], spr_null[4];
static const cg_u16 BALLROWS[7][2] = {{0, 0}, {0x38, 0x04}, {0x7C, 0x02}, {0x78, 0x06}, {0x78, 0x06}, {0x70, 0x0E}, {0x00, 0x3C}};

static cg_u16 *cmove(cg_u16 *p, cg_u16 reg, cg_u16 val) { p[0] = reg; p[1] = val; return p + 2; }

static void build_copper(void)
{
    static cg_u16 *const spr[8] = {spr_ball, spr_ball2, spr_enemy, spr_null, spr_null, spr_null, spr_shot, spr_bonus};
    const cg_u16 *e = GDW(GD_EVENTS);
    cg_u16 *p = cop;
    int i, n = e[0], last = -1;
    p = cmove(p, DIWSTRT, 0x2c81); p = cmove(p, DIWSTOP, 0xf4c1); p = cmove(p, DDFSTRT, 0x38); p = cmove(p, DDFSTOP, 0xd0);
    p = cmove(p, BPLCON0, 0x6200);   /* 6 planes, lores, colour: Extra Half Brite */
    p = cmove(p, BPLCON1, 0); p = cmove(p, BPLCON2, 0x24);   /* sprites in front of the playfield */
    p = cmove(p, BPL1MOD, 0); p = cmove(p, BPL2MOD, 0);
    for (i = 0; i < 6; i++) {
        cg_u32 a = (cg_u32)(SCREEN + i * PLANE);
        p = cmove(p, BPL1PTH + 4 * i, (cg_u16)(a >> 16)); p = cmove(p, BPL1PTH + 4 * i + 2, (cg_u16)a);
    }
    for (i = 0; i < 8; i++) {
        cg_u32 a = (cg_u32)spr[i];
        p = cmove(p, SPR0PTH + 4 * i, (cg_u16)(a >> 16)); p = cmove(p, SPR0PTH + 4 * i + 2, (cg_u16)a);
    }
    col_top = p;
    for (i = 0; i < 32; i++) p = cmove(p, COLOR00 + 2 * i, 0);
    nev = 0;
    for (i = 0; i < n; i++) {
        const cg_u16 *x = e + 1 + 4 * i;   /* line, register, kind, value */
        if (x[0] != last) { p[0] = (cg_u16)(((0x2c + x[0]) << 8) | 0x07); p[1] = 0xfffe; p += 2; last = x[0]; }   /* WAIT */
        ev_val[nev++] = p + 1;
        if (x[2] == 1 && x[3] < 9) c1slot[x[3]] = p + 1;
        else if (x[2] == 2 && x[3] < 23) c2slot[x[3]] = p + 1;
        else if (x[2] == 3 && x[3] < 25) twslot[x[3]] = p + 1;
        p = cmove(p, COLOR00 + 2 * x[1], 0);
    }
    p[0] = 0xffff; p[1] = 0xfffe;   /* end */
    for (i = 0; i < 9; i++) if (!c1slot[i]) c1slot[i] = &dummy_slot;
    for (i = 0; i < 23; i++) if (!c2slot[i]) c2slot[i] = &dummy_slot;
    for (i = 0; i < 25; i++) if (!twslot[i]) twslot[i] = &dummy_slot;
    for (i = 0; i < 7; i++) { spr_ball[2 + 2 * i] = BALLROWS[i][0]; spr_ball[3 + 2 * i] = BALLROWS[i][1];
                              spr_ball2[2 + 2 * i] = BALLROWS[i][0]; spr_ball2[3 + 2 * i] = BALLROWS[i][1]; }
    {   static const cg_u16 SHOT[5] = {0x4002, 0xE007, 0xE007, 0x4002, 0};   /* colour 3 = register 31 */
        for (i = 0; i < 5; i++) { spr_shot[2 + 2 * i] = SHOT[i]; spr_shot[3 + 2 * i] = SHOT[i]; } }
}

/* sprite control words: vstart v, hstart byte h (screen x = 2h - 129), rows; rows 0 = off */
static void spr_pos(cg_u16 *s, cg_s32 v, cg_s32 h, cg_s32 rows)
{
    cg_s32 e = v + rows;
    if (rows <= 0) { s[0] = 0; s[1] = 0; return; }
    s[0] = (cg_u16)(((v & 255) << 8) | (h & 255));
    s[1] = (cg_u16)(((e & 255) << 8) | (((v >> 8) & 1) << 2) | (((e >> 8) & 1) << 1));
}

/* ---------------------------------------------------------------- palette (Rust render: INIT, events, fade) */
static cg_u16 st[32];

/* ColorCycle1 values straight into the copper list: c1 entry i = (list1+list2)[c1cnt/2 + i], c2 entry i =
 * list2[c2cnt/2 + i], each wrapping after its end index */
static void cycle_values(void)
{
    const cg_u16 *c = GDW(GD_CYCLE);
    int len1 = c[0], end1 = c[1], end2 = c[3], i, a;
    const cg_u16 *mem1 = c + 4, *list2 = c + 4 + len1;
    a = g.c1cnt >> 1;
    for (i = 0; i < 9; i++) { *c1slot[i] = mem1[a]; if (++a > end1) a = 0; }
    a = g.c2cnt >> 1;
    for (i = 0; i < 23; i++) { *c2slot[i] = list2[a]; if (++a > end2) a = 0; }
}

static cg_s32 pal_key[8] = {-1};   /* inputs of the static palette (see update_colours) */

static void update_colours(void)
{
    const cg_u16 *e = GDW(GD_EVENTS);
    int i, fading = g.phase == CG_FADE || g.phase == CG_BLACK || g.phase == CG_LFADE || g.phase == CG_HELL;
    int f = g.phase == CG_BLACK ? 16 : g.fade_n;
    cg_s32 key[8];
    key[0] = g.pic_no; key[1] = g.level_no; key[2] = g.stage; key[3] = g.en_col_on; key[4] = g.en_c1; key[5] = g.en_c2;
    key[6] = fading; key[7] = fading ? f : 0;
    for (i = 0; i < 8 && key[i] == pal_key[i]; i++) ;
    if (i < 8) {   /* palette changed: base colours, level colours 8..13, picture colours, enemy colours, fade */
        const cg_u16 *init = GDW(GD_INIT), *pal = GDW(GD_PIC_PAL) + 32 * (g.pic_no - 1);
        const cg_u8 *lv = assets.stages[g.stage] + (g.level_no - 1) * 190;
        for (i = 0; i < 8; i++) pal_key[i] = key[i];
        for (i = 0; i < 32; i++) st[i] = init[i];
        for (i = 0; i < 6; i++) st[8 + i] = (cg_u16)((lv[2 + 2 * i] << 8) | lv[3 + 2 * i]);
        for (i = 0; i < 31; i++) if (i < 8 || i >= 16) st[i] = pal[i];
        if (g.en_col_on) { st[21] = (cg_u16)g.en_c1; st[22] = (cg_u16)g.en_c2; }
        if (fading)
            for (i = 0; i < 32; i++) {
                int r = ((st[i] >> 8) & 15) - f, gg = ((st[i] >> 4) & 15) - f, b = (st[i] & 15) - f;
                st[i] = (cg_u16)(((r < 0 ? 0 : r) << 8) | ((gg < 0 ? 0 : gg) << 4) | (b < 0 ? 0 : b));
            }
        for (i = 0; i < 32; i++) col_top[2 * i + 1] = st[i];
        for (i = 0; i < nev; i++) {   /* fixed events; while fading every event shows the plain block (copperl2) */
            const cg_u16 *x = e + 1 + 4 * i;
            if (fading) *ev_val[i] = st[x[1]];
            else if (x[2] == 0) *ev_val[i] = x[3];
        }
    }
    if (fading) return;
    cycle_values();
    for (i = 1; i < 25; i++) *twslot[i] = (cg_u16)g.pw_col[i];   /* power tower bands */
}

/* ---------------------------------------------------------------- blitter */
/* wait until the blitter is idle (DMACONR bit 14; read twice for the early Agnus); before every blit and before the
 * CPU draws into the screen */
static void bwait(void)
{
    (void)REG(DMACONR);
    while (REG(DMACONR) & 0x4000) ;
}
#define bptr(reg, a) (*(volatile cg_u32 *)(0xdff000 + (reg)) = (cg_u32)(a))   /* BLTxPTH/L in one long write */

/* ---------------------------------------------------------------- bitplanes */
static const cg_u8 *pic(void) { return gd(GD_PICS) + (g.pic_no - 1) * (5 * 26 * 194); }   /* 5 planes x 26 x 194 */

/* restore planes 0..4 from the picture (blitter copy A -> D): rows y0..y1-1, words w0..w1 of a 320 px row
 * (the picture lies at x 16, y 6: screen word w = picture word w-1) */
static void restore(int y0, int y1, int w0, int w1)
{
    const cg_u8 *s = pic() + (y0 - 6) * 26 + (w0 - 1) * 2;
    cg_u8 *d = SCREEN + y0 * 40 + w0 * 2;
    int p, nw = w1 - w0 + 1;
    if (nw <= 0 || y1 <= y0) return;   /* nothing (BLTSIZE 0 would mean 64 words / 1024 rows) */
    for (p = 0; p < 5; p++, s += 26 * 194, d += PLANE) {
        bwait();
        REG(BLTCON0) = 0x09f0; REG(BLTCON1) = 0; REG(BLTAFWM) = 0xffff; REG(BLTALWM) = 0xffff;
        REG(BLTAMOD) = (cg_u16)(26 - 2 * nw); REG(BLTDMOD) = (cg_u16)(40 - 2 * nw);
        bptr(BLTAPTH, s); bptr(BLTDPTH, d);
        REG(BLTSIZE) = (cg_u16)(((y1 - y0) << 6) | nw);
    }
}

/* plane 6 (shadow) := 0 in rows y0..y1-1, words w0..w1 (blitter: D only, minterm 0) */
static void clear6(int y0, int y1, int w0, int w1)
{
    int nw = w1 - w0 + 1;
    if (nw <= 0 || y1 <= y0) return;
#ifdef PROFILE   /* the emulator of the tests has no blitter: clear with the CPU there */
    int y, w;
    for (y = y0; y < y1; y++) for (w = w0; w <= w1; w++) ((cg_u16 *)(SCREEN + 5 * PLANE + y * 40))[w] = 0;
    return;
#endif
    bwait();
    REG(BLTCON0) = 0x0100; REG(BLTCON1) = 0; REG(BLTDMOD) = (cg_u16)(40 - 2 * nw);
    bptr(BLTDPTH, SCREEN + 5 * PLANE + y0 * 40 + w0 * 2);
    REG(BLTSIZE) = (cg_u16)(((y1 - y0) << 6) | nw);
}

/* hud_num: n characters, the last one at byte offset base of a plane, font bits in all 5 planes (colour 31).
 * old: what is on the screen (n characters, 0 = unknown): only changed characters are drawn. */
static void font_digits(int base, const char *s, int n, char *old)
{
    const cg_u8 *font = gd(GD_FONT);
    int k, r;
    bwait();
    for (k = 0; k < n; k++) {
        const cg_u8 *gl;
        cg_u8 *d;
        if (s[k] == old[k]) continue;
        old[k] = s[k];
        gl = font + (s[k] - 32) * 10;
        d = SCREEN + base - (n - 1 - k);
        for (r = 0; r < 10; r++, d += 40) {
            cg_u8 v = gl[r];
            d[0] = v; d[PLANE] = v; d[2 * PLANE] = v; d[3 * PLANE] = v; d[4 * PLANE] = v;
        }
    }
}

static void num(char *s, cg_s32 v, int digits)   /* v % 10^digits as decimal digits, without division */
{
    static const cg_s32 POW[7] = {1000000, 100000, 10000, 1000, 100, 10, 1};
    int i;
    if (v < 0) v = 0;
    while (v >= 1000000) v -= 1000000;
    for (i = 1; i < 7 - digits; i++) while (v >= POW[i]) v -= POW[i];   /* keep the last `digits` digits */
    for (i = 7 - digits; i < 7; i++) {
        char c = '0';
        while (v >= POW[i]) { v -= POW[i]; c++; }
        if (c > '9') c = '9';
        s[i - (7 - digits)] = c;
    }
}

static void draw_level_number(void)   /* HUD level number: 2 digits at bytes 30/31, line 92 */
{
    char s[2];
    const cg_u8 *font = gd(GD_FONT);
    int n, r, p;
    num(s, g.level_no, 2);
    bwait();
    for (n = 0; n < 2; n++)
        for (r = 0; r < 10; r++)
            for (p = 0; p < 5; p++) SCREEN[p * PLANE + (92 + r) * 40 + 30 + n] = font[(s[n] - 32) * 10 + r];
}

/* bricks: what is on the screen per cell (type 1..9, 0 = picture) and flash frame */
static cg_u8 drawn_t[176], drawn_k[176];

static void draw_cell(int r, int c, int tt, int fk)
{
    int p, y;
    if (tt == 0) { restore(7 + r * 8, 15 + r * 8, 2 + c, 2 + c); return; }
    {
        const cg_u16 *t = fk ? (const cg_u16 *)(gd(GD_FLASH) + (fk >= 150 ? 7 + fk - 150 : fk - 2) * 80)
                             : (const cg_u16 *)(gd(GD_TILES) + tt * 80);
        cg_u16 *d = (cg_u16 *)(SCREEN + (7 + r * 8) * 40) + 2 + c;
        bwait();
        for (p = 0; p < 5; p++, d += (PLANE - 8 * 40) / 2)
            for (y = 0; y < 8; y++, d += 20) *d = *t++;
    }
}

/* ShadowAll of game.s on plane 6 (as build_layer of the Rust core). The offsets are even, so the word operations
 * of the Rust core are plain 16-bit accesses here (big-endian, like the Amiga). */

/* Shadow of game.s: one pass over the brick rows refy-1 .. refy+1 (refy 0: rows 0..2); the word operations with
 * fixed offsets like the original (the offsets are even: plain 16-bit accesses) */
#define W16(o) (*(cg_u16 *)(q + (o)))
static void shadow_pass(int refy)
{
    int r0 = refy > 0 ? refy - 1 : 0, ylo, d5;
    cg_u8 *q = SCREEN + 5 * PLANE + 284 + r0 * 320;
    const cg_u8 *z = g.z + 14 + r0 * 11;
    for (ylo = 0; ylo < 3; ylo++, q += 320 - 22) {
        for (d5 = 1; d5 < 12; d5++, z++, q += 2) {
            if (z[0] == 0) {
                W16(162) &= 0x0f; W16(202) &= 0x0f; W16(242) &= 0x0f; W16(282) &= 0x0f;
                W16(322) &= 0x0f; W16(362) &= 0x0f; W16(402) &= 0x0f; W16(442) &= 0x0f;
                W16(320) &= 0xf000; W16(360) &= 0xf000; W16(400) &= 0xf000; W16(440) &= 0xf000;
            } else {
                if (d5 != 11 && z[1] == 0) { q[162] |= 0xf0; q[202] |= 0xf0; q[242] |= 0xf0; q[282] |= 0xf0; }
                if (z[11] == 0) { W16(320) |= 0x0fff; W16(360) |= 0x0fff; W16(400) |= 0x0fff; W16(440) |= 0x0fff; }
                if (d5 != 11 && z[12] == 0) { q[322] |= 0xf0; q[362] |= 0xf0; q[402] |= 0xf0; q[442] |= 0xf0; }
            }
        }
    }
}

/* ShadowAll (level start): plane 6 cleared, passes 1..14. After a hit the original only runs Shadow for the hit
 * row (DrawBlock); tested against ShadowAll on all levels of stages A-G (2026-12-02): identical, also with several
 * rows changed at once (one pass per row, in ascending order). */
static void shadow_all(void)
{
    int refy;
    clear6(6, 144, 0, 19);
    bwait();
    for (refy = 1; refy < 15; refy++) shadow_pass(refy);
}

static cg_u8 cell_r[176], cell_c[176];   /* row / column of a cell (no division) */

/* one cell: draw it if it differs from what is on the screen; *rows gets the row bit if a brick went, bit 31 if a
 * brick came (into an empty cell: the shadows have to be computed anew, see draw_bricks) */
static void brick_cell(int i, cg_u32 *rows)
{
    int tt = g.z[14 + i] & 31, fk = g.fkeep[i];
    if (tt > 8) tt = 9;
    if (tt == 0) fk = 0;
    if (tt == drawn_t[i] && fk == drawn_k[i]) return;
    if (tt == 0 && drawn_t[i] != 0) *rows |= 1u << cell_r[i];
    else if (tt != 0 && drawn_t[i] == 0) *rows |= 0x80000000u;
    draw_cell(cell_r[i], cell_c[i], tt, fk);
    drawn_t[i] = (cg_u8)tt;
    drawn_k[i] = (cg_u8)fk;
}

/* bricks: all = level start (every cell, ShadowAll); else only the cells the core marked as changed (g.dirty).
 * Bricks gone: one Shadow pass per row (as DrawBlock of game.s; tested equal to ShadowAll for removed bricks).
 * Bricks come back (a restart or a new level with the same picture): a pass only adds shadow bits in filled cells
 * and would keep the old ones, so ShadowAll. */
static void draw_bricks(int all)
{
    cg_u32 rows = 0;
    int i, r;
    if (all) {
        for (i = 0; i < 176; i++) { drawn_t[i] = 0xff; brick_cell(i, &rows); }
        shadow_all();
    } else {
        if (g.dirty_all) for (i = 0; i < 176; i++) brick_cell(i, &rows);
        else for (i = 0; i < g.dirty_n; i++) brick_cell(g.dirty[i], &rows);
        if (rows & 0x80000000u) shadow_all();
        else if (rows) {
            bwait();
            for (r = 0; r < 16; r++) if (rows & (1u << r)) shadow_pass(r);
        }
    }
    g.bricks_dirty = 0;
    g.dirty_n = 0;
    g.dirty_all = 0;
}

/* paddle (DrawSchlaeger): 48 x 8 at x0, y 179, shadow 3 lines lower on plane 6, clipped to x 32..207 */
static int pad_on, pad_x0, pad2_on, pad2_x0;

static void paddle_restore(int x0)
{
    int w0 = x0 >> 4, w1 = (x0 + 47) >> 4;
    if (w0 < 2) w0 = 2;
    if (w1 > 12) w1 = 12;
    restore(179, 187, w0, w1);
    clear6(182, 190, w0, w1);
}

/* a 48 px wide object with the blitter (DrawSchlaeger, Explosion): per colour plane a cookie cut D = A&B | ~A&C
 * (A mask, B colour, C/D screen), both shifted by x0 & 15; optionally a shadow D = A|C on plane 6, sh_dy lines lower.
 * Source: `rows` rows of 3 words per plane (colour planes after each other, then the mask). A blit of 4 words reads
 * one word too many (modulo -2) and masks it with BLTALWM = 0. Clipped at x 208 by a narrower blit whose last word
 * is masked to the visible bits (else the shifter carries the clipped bits into the next row). x0 >= 32. */
static void bob_blit(const cg_u8 *src, const cg_u8 *mask, const cg_u8 *shadow, int rows, int x0, int y, int sh_dy)
{
    int s = x0 & 15, w0 = x0 >> 4, nw = 13 - w0, p, pb = rows * 6;
    cg_u16 amod, lwm, sz;
    cg_u8 *d = SCREEN + y * 40 + w0 * 2;
    if (nw <= 0) return;   /* wholly right of x 208 (end of the slide-out): BLTSIZE width 0 would mean 64 words */
    if (nw > 4) nw = 4;
    amod = (cg_u16)(nw == 4 ? -2 : 6 - 2 * nw);
    lwm = (cg_u16)(nw == 4 ? 0 : (0xffff << s) & 0xffff);
    sz = (cg_u16)((rows << 6) | nw);
    for (p = 0; p < 5; p++, d += PLANE, src += pb) {
        bwait();
        REG(BLTCON0) = (cg_u16)((s << 12) | 0x0fca); REG(BLTCON1) = (cg_u16)(s << 12);
        REG(BLTAFWM) = 0xffff; REG(BLTALWM) = lwm;
        REG(BLTAMOD) = amod; REG(BLTBMOD) = amod; REG(BLTCMOD) = (cg_u16)(40 - 2 * nw); REG(BLTDMOD) = (cg_u16)(40 - 2 * nw);
        bptr(BLTAPTH, mask); bptr(BLTBPTH, src); bptr(BLTCPTH, d); bptr(BLTDPTH, d);
        REG(BLTSIZE) = sz;
    }
    if (shadow) {
        d = SCREEN + 5 * PLANE + (y + sh_dy) * 40 + w0 * 2;
        bwait();
        REG(BLTCON0) = (cg_u16)((s << 12) | 0x0bfa); REG(BLTCON1) = 0;
        REG(BLTAFWM) = 0xffff; REG(BLTALWM) = lwm;
        REG(BLTAMOD) = amod; REG(BLTCMOD) = (cg_u16)(40 - 2 * nw); REG(BLTDMOD) = (cg_u16)(40 - 2 * nw);
        bptr(BLTAPTH, shadow); bptr(BLTCPTH, d); bptr(BLTDPTH, d);
        REG(BLTSIZE) = sz;
    }
}

/* the paddle (DrawSchlaeger): size ps, at x0, y 179, shadow 3 lines lower */
static void paddle_blit(int x0, int ps, int shadow)
{
    const cg_u8 *pd = gd(GD_PADDLE) + ps * 336;   /* 5 colour planes, mask, shadow: 48 bytes each */
    bob_blit(pd, pd + 240, shadow ? pd + 288 : 0, 8, x0, 179, 3);
}

/* restore the picture under a 48 px object at x0 (rows y .. y+rows-1), clipped to x 32..207 */
static void bob_restore(int x0, int y, int rows)
{
    int w0 = x0 >> 4, w1 = (x0 + 47) >> 4;
    if (w0 < 2) w0 = 2;
    if (w1 > 12) w1 = 12;
    restore(y, y + rows, w0, w1);
}

/* CPU version: only for the slide-out through the left opening (x0 < 32, clipped on the left). Only the visible
 * words (x 32.., at most 3): word k of the shifted row = (source word k-1 : source word k) >> s. Pointers, no
 * array indexing (vbcc multiplies indices with 32-bit helpers: 158k cycles per frame before). */
#define SW(q) (cg_u16)((((cg_u32)(k > 0 ? (q)[-1] : 0) << 16) | (k < 3 ? (q)[0] : 0)) >> s)
static void paddle_cpu(int x0, int ps, int shadow)
{
    const cg_u16 *pd = (const cg_u16 *)(gd(GD_PADDLE) + ps * 336);   /* 5 colour planes, mask, shadow: 7 x 24 words */
    int s = x0 & 15, w0 = x0 >> 4, k = 2 - w0, r, p;
    bwait();
    for (; k < 4; k++) {
        const cg_u16 *src = pd + k;
        cg_u16 *row = (cg_u16 *)(SCREEN + 179 * 40) + w0 + k;
        cg_u16 *srow = (cg_u16 *)(SCREEN + 5 * PLANE + 182 * 40) + w0 + k;
        for (r = 0; r < 8; r++, src += 3, row += 20, srow += 20) {
            const cg_u16 *q = src;
            cg_u16 *d = row;
            cg_u16 m = SW(src + 5 * 24);
            if (m)
                for (p = 0; p < 5; p++, q += 24, d += PLANE / 2) *d = (cg_u16)((*d & ~m) | (SW(q) & m));
            if (shadow) *srow |= SW(src + 6 * 24);
        }
    }
}
#undef SW

/* explosion (Explosion): frame k (0..17) of 48 x 16 at x0, y 170 */
static int expl_on, expl_x0;

static void expl_blit(int k, int x0)
{
    const cg_u8 *e = gd(GD_EXPL) + k * 576;   /* 5 colour planes + mask, 96 bytes each */
    bob_blit(e, e + 480, 0, 16, x0, 170, 0);
}

/* the side drops (MakeBlitz, also blits there): every frame the texture window cur_d0 through the masks into
 * planes 1-5, cookie cut with shift 8 (A mask, B texture, C/D screen).
 * Right drop: mask rows at x 200 (word 12 + 8), 15 rows from y 175: 1 source word per row, blit 2 words (the extra
 * word masked with BLTALWM = 0). Left drop: x 16 shifted by 8, i.e. only the mask's left half is seen (x 24..31),
 * 14 rows from y 176: a 1-word blit into word 1 with the source masked to $ff00 (the cut-off half would be carried
 * into the next row). Before that the shadow bits of byte 26 (x 208..215) in rows 175..190 are cleared ('cl'). */
static void drop_blit(const cg_u16 *mask, const cg_u16 *tex, int rows, cg_u8 *d, int nw, cg_u16 fwm, cg_u16 lwm)
{
    int p;
    cg_u16 smod = (cg_u16)(nw == 2 ? -2 : 0);
    for (p = 0; p < 5; p++, d += PLANE, tex += 47) {
        bwait();
        REG(BLTCON0) = 0x8fca; REG(BLTCON1) = 0x8000;   /* A and B shifted by 8 */
        REG(BLTAFWM) = fwm; REG(BLTALWM) = lwm;
        REG(BLTAMOD) = smod; REG(BLTBMOD) = smod; REG(BLTCMOD) = (cg_u16)(40 - 2 * nw); REG(BLTDMOD) = (cg_u16)(40 - 2 * nw);
        bptr(BLTAPTH, mask); bptr(BLTBPTH, tex); bptr(BLTCPTH, d); bptr(BLTDPTH, d);
        REG(BLTSIZE) = (cg_u16)((rows << 6) | nw);
    }
}

static void draw_drops(void)
{
    const cg_u16 *dr = GDW(GD_DROP), *mR = dr, *mL = dr + 15, *tR = dr + 29, *tL = dr + 29 + 5 * 47;
    int off = g.cur_d0, r;
    cg_u8 *q;
    bwait();
    for (r = 175, q = SCREEN + 5 * PLANE + 175 * 40 + 26; r < 191; r++, q += 40) *q = 0;
    drop_blit(mR, tR + off, 15, SCREEN + 175 * 40 + 24, 2, 0xffff, 0x0000);
    drop_blit(mL, tL + off, 14, SCREEN + 176 * 40 + 2, 1, 0xff00, 0xff00);
}

/* the enemy hole in the top border (DrawLoch): frame k, 48 x 7 at x 96, y 0, planes 1-5 (stays on the screen) */
static int hole_drawn = -1;

static void draw_hole(void)
{
    const cg_u16 *h = GDW(GD_HOLE) + g.hole_frame * 105;   /* 5 planes x 7 rows x 3 words */
    int p, r;
    bwait();
    for (p = 0; p < 5; p++)
        for (r = 0; r < 7; r++) {
            cg_u16 *d = (cg_u16 *)(SCREEN + p * PLANE + r * 40) + 6;
            d[0] = *h++; d[1] = *h++; d[2] = *h++;
        }
    hole_drawn = g.hole_frame;
}

/* "GAME PAUSED" (Printtext: font bits OR-ed into all 5 planes = colour 31) at x 80, y 150 while paused */
static int pause_drawn;

static void draw_pause(int on)
{
    static const char T[] = "GAME PAUSED";
    const cg_u8 *font = gd(GD_FONT);
    int n, r, p;
    if (!on) { restore(150, 160, 5, 10); pause_drawn = 0; return; }
    bwait();
    for (n = 0; n < 11; n++)
        for (r = 0; r < 10; r++) {
            cg_u8 b = font[(T[n] - 32) * 10 + r], *d = SCREEN + (150 + r) * 40 + 10 + n;
            for (p = 0; p < 5; p++, d += PLANE) *d |= b;
        }
    pause_drawn = 1;
}

/* life icons (MakeLives): min(lives, 5) at x 192 - 16 n, y 192 */
static int lives_drawn = -1;

static void draw_lives(void)
{
    const cg_u16 *ic = (const cg_u16 *)gd(GD_ICON);
    int n, r, p, l = g.lives < 0 ? 0 : g.lives > 5 ? 5 : g.lives;
    restore(192, 200, 8, 12);
    bwait();
    for (n = 0; n < l; n++)
        for (r = 0; r < 8; r++) {
            cg_u16 m = ic[40 + r];
            for (p = 0; p < 5; p++) {
                cg_u16 *d = (cg_u16 *)(SCREEN + p * PLANE + (192 + r) * 40) + 12 - n;
                *d = (cg_u16)((*d & ~m) | (ic[p * 8 + r] & m));
            }
        }
    lives_drawn = g.lives;
}

/* ---------------------------------------------------------------- the whole screen at a level start */
static int scr_level = -1, scr_pic = -1, scr_stage = -1;
static cg_s32 hud_v[4] = {-1, -1, -1, -1};
static char hud_s[4][7];   /* characters on the screen per HUD field (0 = unknown, see draw_screen) */

static void draw_screen(void)
{
    const cg_u32 *f = (const cg_u32 *)gd(GD_FRAME);
    cg_u32 *d = (cg_u32 *)SCREEN;
    int i;
    bwait();
    for (i = 0; i < 5 * PLANE / 4; i++) d[i] = f[i];
    for (; i < 6 * PLANE / 4; i++) d[i] = 0;
    restore(6, 200, 1, 13);   /* CopyPic: the picture at x 16..223, y 6..199 */
    draw_level_number();
    draw_bricks(1);
    pad_on = pad2_on = expl_on = 0;
    lives_drawn = -1;
    hole_drawn = -1;
    pause_drawn = 0;
    for (i = 0; i < 4; i++) { int k; hud_v[i] = -1; for (k = 0; k < 7; k++) hud_s[i][k] = 0; }
    scr_level = g.level_no; scr_pic = g.pic_no; scr_stage = g.stage;
}

static int show_time;   /* key T: time measurement on (red border while working, POINTS = raster lines) */

static void draw_hud(cg_s32 lines)
{
    static const int BASE[4] = {1876, 5556, 7396, 3717};
    cg_s32 v[4];
    int i;
    char s[7];
    v[0] = show_time ? 0x40000000 + lines : g.points; v[1] = g.score; v[2] = g.hi_score; v[3] = g.place;
    for (i = 0; i < 4; i++) {
        if (v[i] == hud_v[i]) continue;
        hud_v[i] = v[i];
        if (i == 3) { num(s, v[i], 2); font_digits(BASE[i], s, 2, hud_s[i]); }
        else if (i == 0 && show_time) { num(s, lines, 7); font_digits(BASE[i], s, 7, hud_s[i]); }   /* raster lines */
        else { num(s, v[i], 6); s[6] = '0'; font_digits(BASE[i], s, 7, hud_s[i]); }
    }
}

/* ---------------------------------------------------------------- one frame of display update (compose of Rust) */
static void update_display(cg_s32 lines)
{
    int show = g.phase == CG_PLAY || g.phase == CG_SLIDE || (g.phase == CG_LFADE && !g.lv_slide);
    int sprites = show && g.phase != CG_LFADE;
    if (g.level_no != scr_level || g.pic_no != scr_pic || g.stage != scr_stage) draw_screen();
    else if (g.bricks_dirty) draw_bricks(0);
    /* restore the old places of paddles and explosion, then the things on the picture, then draw them anew */
    if (pad_on) paddle_restore(pad_x0);
    if (pad2_on) paddle_restore(pad2_x0);
    if (expl_on) bob_restore(expl_x0, 170, 16);
    pad_on = pad2_on = expl_on = 0;
    if (g.hole_frame >= 0 && g.hole_frame != hole_drawn) draw_hole();
    draw_drops();
    {   int paused = g.game_paused && g.phase == CG_PLAY;
        if (paused != pause_drawn) draw_pause(paused); }
    if (g.phase == CG_EXPLODE && g.exp_k < 18) {   /* Explosion: frame exp_k at the paddle's last place */
        expl_x0 = 32 + g.exp_x;
        expl_blit(g.exp_k, expl_x0);
        expl_on = 1;
    }
    if (show) {
        int sl = g.phase == CG_SLIDE, x0 = sl ? g.slide_x : 32 + g.pad_x, ps = sl ? 4 : g.size;
        if (x0 >= 32) paddle_blit(x0, ps, !sl); else paddle_cpu(x0, ps, !sl);
        pad_on = 1; pad_x0 = x0;
        if (g.twoschl && !sl) {
            cg_s32 m = g.pad_x, t3 = g.size < 2 ? 150 : 152, tab = 140 + 2 * (g.size < 5 ? g.size : 4);
            cg_s32 x2 = t3 - m;   /* pad2(): max(1, min(TAB[size], TAB3[size] - m)) */
            if (x2 > tab) x2 = tab;
            if (x2 < 1) x2 = 1;
            paddle_blit(32 + x2, ps, 1); pad2_on = 1; pad2_x0 = 32 + x2;
        }
    }
    if (g.lives != lives_drawn) draw_lives();
    draw_hud(lines);
    /* sprites */
    if (sprites) {
        spr_pos(spr_ball, g.by, g.bx, 7);
        spr_pos(spr_ball2, g.b2y, g.b2x, g.twoball ? 7 : 0);
        if (g.fall && g.fh) {
            const cg_u16 *b = GDW(GD_BONUS) + g.fcnt * 26;
            int i;
            for (i = 0; i < 26; i++) spr_bonus[2 + i] = b[i];
            spr_pos(spr_bonus, g.fv, g.fh, 13);
        } else spr_pos(spr_bonus, 0, 0, 0);
        spr_pos(spr_shot, g.shot_v, g.shot_h, g.shot_v ? 5 : 0);
        if (g.en_on && g.en_data_on && g.en.v) {
            const cg_u8 *t = gd(GD_ENEMY) + 2 + 32 + 128 + 20 * g.en_data_t, *te = gd(GD_ENEMY) + 2 + 32 + 128 + 20 * g.en.t;
            int hd = (t[4] << 8) | t[5], h = (te[4] << 8) | te[5], off = (t[18] << 8) | t[19], i;
            const cg_u16 *fr = (const cg_u16 *)(gd(GD_ENEMY) + off) + g.en_data_f * hd * 2;
            if (h > 64) h = 64;
            for (i = 0; i < 2 * h; i++) spr_enemy[2 + i] = i < 2 * hd ? fr[i] : 0;
            spr_enemy[2 + 2 * h] = 0; spr_enemy[3 + 2 * h] = 0;
            spr_pos(spr_enemy, g.en.v, g.en.h, h);
        } else spr_pos(spr_enemy, 0, 0, 0);
    } else {
        spr_pos(spr_ball, 0, 0, 0); spr_pos(spr_ball2, 0, 0, 0); spr_pos(spr_bonus, 0, 0, 0);
        spr_pos(spr_shot, 0, 0, 0); spr_pos(spr_enemy, 0, 0, 0);
    }
    update_colours();
}

/* ---------------------------------------------------------------- main */
static int line(void) { return ((REG(VPOSR) & 1) << 8) | (REG(VHPOSR) >> 8); }

/* keyboard without the OS (interrupts are off): a byte in the CIA-A serial register = one key event; acknowledge it
 * by pulling KDAT low for at least 85 us (serial port as output). Returns the raw key code, bit 7 set = released;
 * -1 = nothing. */
static int read_key(void)
{
    cg_u8 c;
    int l;
    if (!(CIAA_ICR & 0x08)) return -1;
    c = CIAA_SDR;
    CIAA_CRA |= 0x40;
    l = line();
    for (;;) {   /* 3 raster lines = 192 us */
        int d = line() - l;
        if (d < 0) d += 313;
        if (d >= 3) break;
    }
    CIAA_CRA &= 0xbf;
    c = (cg_u8)~c;
    return ((c >> 1) | (c << 7)) & 0xff;
}

/* raw key codes (Amiga keyboard positions) -> the game keys of the ports (crack-core flow.rs) */
static void game_key(int k)
{
    switch (k) {
    case 0x45: cg_key(&g, CG_KEY_QUIT); break;        /* Esc: end the game */
    case 0x40: cg_key(&g, CG_KEY_PAUSE); break;       /* Space */
    case 0x33: cg_key(&g, CG_KEY_CHEAT); break;       /* C */
    case 0x32: cg_key(&g, CG_KEY_NEXTLEVEL); break;   /* X */
    case 0x15: case 0x31: cg_key(&g, CG_KEY_PREVLEVEL); break;   /* Y / Z (QWERTZ) */
    case 0x22: cg_key(&g, CG_KEY_LOSELIFE); break;    /* D */
    case 0x12: cg_key(&g, CG_KEY_ENLARGE); break;     /* E */
    case 0x36: cg_key(&g, CG_KEY_NORMAL); break;      /* N */
    case 0x0a: cg_key(&g, CG_KEY_SIZE0); break;       /* 0 */
    case 0x01: case 0x02: case 0x03: case 0x04: case 0x05: cg_key(&g, CG_KEY_SIZE0 + k); break;   /* 1..5 */
    case 0x28: cg_key(&g, CG_KEY_DOOR); break;        /* L */
    case 0x27: cg_key(&g, CG_KEY_ENEMY); break;       /* K */
    case 0x21: cg_key(&g, CG_KEY_SOUND); break;       /* S */
    case 0x13: cg_key(&g, CG_KEY_RESTART); break;     /* R */
    case 0x14: show_time = !show_time; break;         /* T: time measurement (not in the original) */
    }
}

static void halt(cg_u16 colour) { for (;;) REG(COLOR00) = colour; }

int main(void)
{
    CgOptions o;
    cg_u32 total = 0;
    cg_s32 lines = 0, maxl = 0, shown = 0, nframes = 0;
    int i, oldx, btn = 0;
    /* load the data block while the OS still runs */
    if (td_read(DATA, DATA_DISK, 512)) halt(0xf00);
    for (i = 0; i < GD_COUNT; i++) {
        cg_u32 end = ((const cg_u32 *)DATA)[2 * i] + ((const cg_u32 *)DATA)[2 * i + 1];
        if (end > total) total = end;
    }
    total = (total + 511) & ~511u;
    if (td_read(DATA, DATA_DISK, (long)total)) halt(0xf00);
    td_motor_off();
    forbid();
    REG(INTENA) = 0x7fff; REG(INTREQ) = 0x7fff; REG(DMACON) = 0x7fff;   /* the machine is ours */
    REG(DMACON) = 0x8240;   /* blitter DMA on at once: the first screen build already blits (else bwait never ends) */
    for (i = 0; i < GD_COUNT; i++) gdp[i] = DATA + ((const cg_u32 *)DATA)[2 * i];
    {   int r, c, k = 0;
        for (r = 0; r < 16; r++) for (c = 0; c < 11; c++, k++) { cell_r[k] = (cg_u8)r; cell_c[k] = (cg_u8)c; } }
    for (i = 0; i < 15; i++) assets.stages[i] = gd(GD_STAGES) + gd(GD_STAGE_MAP)[i] * 6144;
    assets.bahn = gd(GD_BAHN);
    assets.enemy = gd(GD_ENEMY);
    assets.hiscore = (const cg_s32 *)gd(GD_HISCORE);
    o.stage = 'A'; o.level = 1; o.pic = 1; o.cheat = 0; o.demo = 0; o.coconut = 0; o.lgame = 0;
    o.seed = 0x12345678u ^ ((cg_u32)REG(VHPOSR) << 16) ^ REG(VPOSR);
    cg_init(&g, &assets, &o);
    build_copper();
    draw_screen();
    update_display(0);
    REG(COP1LCH) = (cg_u16)((cg_u32)cop >> 16); REG(COP1LCL) = (cg_u16)(cg_u32)cop; REG(COPJMP1) = 0;
    REG(DMACON) = 0x83e0;   /* DMA on: bitplanes, copper, blitter, sprites */
    oldx = REG(JOY0DAT) & 0xff;
#ifdef PROFILE
    for (i = 0; i < PROFILE; i++) {   /* PROFILE frames, the paddle under the ball, launch at frame 10 */
        *(volatile cg_u32 *)0x100 = (cg_u32)i;   /* frame number for the profiler (cycles per frame) */
        *(volatile cg_u32 *)0x108 = (cg_u32)&g;  /* the game state, for tests (brick grid) */
#if defined(PROFILE_LOSE)   /* from this frame on the paddle stays at the left edge: game over, restart (tests) */
        cg_pointer(&g, (i < PROFILE_LOSE ? 2 * g.bx - 162 + 46 : 0) * CG_FIX);
#elif defined(PROFILE_DOOR)   /* at this frame the door opens and the paddle goes left: slide-out (tests) */
        if (i == PROFILE_DOOR) cg_key(&g, CG_KEY_DOOR);
        cg_pointer(&g, (i < PROFILE_DOOR ? 2 * g.bx - 162 + 46 : 0) * CG_FIX);
#else
        cg_pointer(&g, (2 * g.bx - 162 + 46) * CG_FIX);
#endif
        cg_button(&g, i >= 10 && i < 12);
        cg_step(&g);
        g.nsnd = 0;
        *(volatile cg_u32 *)0x104 = (cg_u32)g.phase;
        update_display(0);
    }
    return 0;
#endif
    for (;;) {
        int x, b, start, end;
        while (line() == WORK_LINE) ;   /* a short frame must not run twice */
        while (line() != WORK_LINE) ;
        start = WORK_LINE;
        if (show_time) REG(COLOR00) = 0xf00;   /* TIME: red while the frame's work runs */
        {   int k = read_key(); if (k >= 0 && !(k & 0x80)) game_key(k); }
        x = REG(JOY0DAT) & 0xff;
        {   int dx = (x - oldx) & 0xff; if (dx >= 128) dx -= 256; oldx = x;
            if (dx) cg_pointer_rel(&g, dx * (CG_FIX / 2)); }   /* 2 mouse counts = 1 paddle pixel (MouseHandler) */
        b = !(CIAA_PRA & 0x40);
        if (b != btn) { cg_button(&g, b); btn = b; }
        if (g.phase == CG_BLACK && g.quitting) cg_key(&g, CG_KEY_RESTART);   /* Esc: no menu yet, a new game */
        cg_step(&g);
        g.nsnd = 0;   /* no sound yet */
        update_display(shown);
        end = line();
        if (show_time) REG(COLOR00) = st[0];
        lines = end - start;
        if (lines < 0) lines += 313;
        if (lines > maxl) maxl = lines;
        if (++nframes == 50) { shown = maxl; maxl = 0; nframes = 0; }
    }
    return 0;
}
