/* New Amiga version: the game screen with the C core (port/core) on the custom chips (game_run, called by the flow
 * in main.c; the game data block is loaded from disk at the start).
 *
 * Display (like game.s): 320 x 200 lores, 6 bitplanes = Extra Half Brite (plane 6 = shadow), copper list with the
 * palette and the per-line colour changes (power tower, colour cycling). Bricks, shadows (v2: shade_cell), HUD digits,
 * level number, life icons, enemy hole and texts are drawn by the CPU; paddle, explosion and the picture
 * copies by the blitter; falling bonus, laser shot and enemy are hardware sprites (slots as in game.s: 2 enemy,
 * 6 shot; v2: the bonuses are the attached pairs 4 / 5 and 0 / 1, the original's one 7). v2: the ball(s) are bobs with a shadow (blitter, see "the ball as a bob"), no longer sprites 0/1.
 * Every frame, after the last display line: the display of the last step, then keys, mouse -> cg_step (v2: in this
 * order, see game_run).
 *
 * Time measurement (like IFD TIME in game.s), key T: the border is red while the screen is drawn and green while the
 * logic runs; the POINTS field of the HUD shows the most raster lines of the last second as drawing * 1000 + whole
 * frame (a PAL frame has 313 lines; drawing must stay below about 112, else the beam reaches the picture first). */
#include "hw.h"
#include "gamedata.h"

/* The screen is interleaved (René 2027-01-01): a row's 6 planes of 40 bytes one after another, then the next row. So one
 * blit covers all planes of an object (rows * 6 high). The picture in memory has the same order with 26 bytes per row
 * and plane, and an empty plane 6: a copy from it clears the shadows too. Files and game block stay planar (interleave). */
#define PLANE 40                         /* bytes to the next plane of the same row */
#define ROWB 240                         /* bytes to the next row */
#define YROW(y) (((cg_u32)(y) << 8) - ((cg_u32)(y) << 4))   /* y * ROWB with shifts (vbcc's multiplication is 32 x 32) */
#define PICP 26                          /* the same of the picture: plane, row */
#define PICROW 156
#define PICY(r) ((cg_u16)((cg_u16)((r) << 7) + (cg_u16)((r) << 4) + (cg_u16)((r) << 3) + (cg_u16)((r) << 2)))   /* row r * PICROW */
#define WORK_LINE 245                   /* first line after the display window ($2c + 200) */
/* v2 (René 2026-12-25): the drawing's start line per frame. Usually START_HI, the line below the paddle and its shadow
 * (picture rows up to 190): the beam still shows rows 191..199 while the drawing starts, the drawing then has
 * 313 - 235 + 44 = 122 lines. WORK_LINE when the next drawing touches rows 191..199 early (low_rows_due: the life icons,
 * the door, a ball below the paddle, a whole new screen); the hi score field (rows 184..193, drawn last) waits for line
 * 244 instead. Chosen after the logic, for the next pass (start_line). The limits below count from the start, so a frame
 * does the same work either way and the early start is margin (bench: rubble stress scene 158 -> 34 frames over the
 * limit, frames lost 140 -> 127). */
#define START_HI 235
static int start_line = WORK_LINE;

static CgGame g;
static CgAssets assets;

static const cg_u8 *gdp[GD_COUNT];   /* address of every data entry, filled once at start (no call per access) */
#define gd(i) (gdp[i])

/* v2: the drawing's tail (the 112-line limit from WORK_LINE, 122 from START_HI). Big batches of work are spread over frames
 * by the beam: the bricks stop after a cell once the beam is BRICK_LATE lines past the start (the rest next frame; a hit or two stays in one
 * frame, a shine of many bricks spreads), the HUD draws at most HUD_DIGITS changed digits a frame (about 6 lines each)
 * and waits a frame when the beam is already HUD_LATE lines on; the enemy hole's next picture (12 lines) waits a frame
 * when the beam is HOLE_LATE lines on. With three balls everything after the bricks takes about 80 lines. To tune:
 * these four (make amiga-bench: three balls whenever one flies high) */
#define BRICK_LATE 28
#define HUD_DIGITS 2
#define HUD_LATE 90
#define HOLE_LATE 40
static int work_lines(void)   /* raster lines since start_line (the drawing's start): an early start (START_HI) does the
                                * same work per frame and only gains margin before the picture (bench 2026-12-25:
                                * counted from WORK_LINE, it did more bricks per frame and lost more frames) */
{
    int l = line() - start_line;
    return l < 0 ? l + 313 : l;
}
#define GDW(i) ((const cg_u16 *)gd(i))

/* ---------------------------------------------------------------- copper list and sprites (chip RAM: all of it) */
/* v2: two copper lists of the same layout, each with its own sprite buffers (René 2026-12-09). The logic phase writes
 * the colours and sprites of the new step into the back list (update_copper, after cg_step, while the beam shows the
 * picture) and sets COP1LC to it; the copper starts it at the next vertical blank, together with the bobs that the
 * drawing at line 245 puts on the screen. Colours and sprites are thereby out of the drawing's 112 lines, and the
 * list on the screen is never written while it is shown. The slot pointers point into list 0; list 1 is reached by
 * cop_d (byte offset of the list being written). Slots without an event write the spare word after a list's end. */
#define COP_WORDS 360                    /* the game list needs 346 words (70 events on 33 lines; v2 magnet) */
static cg_u16 cop[2][COP_WORDS];
static int cop_front;                    /* the list the copper shows (or starts at the next vertical blank) */
static cg_s32 cop_d;                     /* byte offset of the list being written from list 0 */
#define CSLOT(p) (*(cg_u16 *)((cg_u8 *)(p) + cop_d))   /* a slot of list 0, in the list being written */
static cg_u16 *col_top;                  /* the 32 colour values at the top of the frame */
static cg_u16 *ev_val[80];               /* value word of every colour event */
static int nev;
static cg_u16 *c1slot[9], *c2slot[23], *twslot[25];   /* the moving ones by cycle index / tower band */
/* v2 (René 2026-12-24): the colour values cheaper. Cycle: the slots per copper list (no cop_d add) and its source lists
 * with the wrap written out (cyc1 / cyc2: the list, then its first entries again: no wrap test); tower / magnet: written
 * only when they differ from what that list holds (tw_have / mg_have, cleared when a fade or build_copper wrote the slots) */
static cg_u16 *c1s[2][9], *c2s[2][23];
#define CYC_MAX 160
static cg_u16 cyc1[CYC_MAX + 9], cyc2[CYC_MAX + 23];
static int cyc_ok;                       /* the lists fit cyc1 / cyc2 (else the loop with the wrap test) */
static cg_u32 tw_have[2][12];            /* tower bands 1..24 as longs, per list */
static cg_s16 tw_ok[2], mg_have[2] = {-1, -1};
static cg_u16 *magslot[4], magcol[9 * 4], lascol[9 * 4];   /* v2 item 50: the magnet ends' slots (kind 4); their colours per pulse
                                             * level 0 (plain) .. 8 (armed set), 4 each (cg_magnet_glow); v2: the
                                             * laser's the same per flash level (cg_laser_flash) */
/* sprite 6: the start aim pointer (16 rows + the end words) or v2 the laser shots, one after the other down the screen
 * (CG_SHOTS x (control words + 5 rows) + the end words) */
#define SHOT_SLOT 12
#define SHOT_WORDS (CG_SHOTS * SHOT_SLOT + 2 > 4 + 2 * 16 ? CG_SHOTS * SHOT_SLOT + 2 : 4 + 2 * 16)
static cg_u16 spr_bonus[2][CG_FALLS][2][4 + 2 * CG_FALL_H], spr_shot[2][SHOT_WORDS];   /* per copper list */
#if !CG_ENEMY2
static cg_u16 spr_enemy[2][4 + 2 * 64];   /* the original's enemy (sprite 2) */
#endif
static int spr_bonus_k[2][CG_FALLS], spr_enemy_h[2];   /* the picture in spr_bonus (cg_fall_pic), the enemy's height and */
static cg_s32 spr_enemy_k[2] = {-1, -1};                /* picture key, per buffer */
static cg_s32 spr_shot_k[2];   /* v2: what spr_shot holds: CG_AIM_OFF = the laser shot, else the start aim pointer's k */
/* v2 (René 2026-12-24, the frame time): the control words with 16-bit arithmetic in place (hw.c spr_pos: a call with long
 * arguments, about 6 a frame), and a sprite that is off is not written again while its buffer still holds the off words
 * (the falling bonus pairs are off most of the time); cleared by build_copper */
#define SPR_SET(s, v, h, rows) do { cg_u16 v_ = (cg_u16)(v), e_ = (cg_u16)(v_ + (rows)); \
        (s)[0] = (cg_u16)((v_ << 8) | ((h) & 255)); \
        (s)[1] = (cg_u16)((e_ << 8) | ((v_ >> 6) & 4) | ((e_ >> 7) & 2)); } while (0)   /* as spr_pos, rows > 0 */
static cg_u8 spr_fall_off[2][CG_FALLS], spr_enemy_off[2];
#if CG_ENEMY2
/* v2 enemies (docs/ENEMIES_V2.md 6, 7): sprites 2 + 3 per copper list (control words, FOE_HMAX rows, the end words),
 * what each holds (foe_sprite's key, -1 = to be made) and whether it is off */
#define FOE_HMAX 16
static cg_u16 spr_foe[2][2][4 + 2 * FOE_HMAX];
static cg_s32 spr_foe_k[2][2];
static cg_u8 spr_foe_off[2][2];
static cg_u16 foe_col[3];          /* colours 21..23 for update_colours: the enemy's (register 23 white while one flashes) */
static cg_s16 sc_want = -1;        /* the mason beetle's scaffold of the last step: cell (-1 none), stage (scaffold_update) */
static cg_u8 sc_wstage;
static cg_s16 sc_cell = -1;        /* the scaffold on the screen: cell (-1 none), stage (scaffold_update) */
static cg_u8 sc_stage;
#endif
static void shot_image(cg_u16 *s);
static void ball_build(void);   /* v2: the ball as a bob (below) */

static void build_copper(void)
{
    const cg_u16 *e = GDW(GD_EVENTS);
    int b, i, n = e[0], nm = 0;
    for (b = 0; b < 2; b++) {   /* 0/1 (the balls before v2) the second bonus; 3 and 7 unused */
#if CG_ENEMY2
        cg_u16 *const spr[8] = {spr_bonus[b][1][0], spr_bonus[b][1][1], spr_foe[b][0], spr_foe[b][1],
                                spr_bonus[b][0][0], spr_bonus[b][0][1], spr_shot[b], spr_null};
#else
        cg_u16 *const spr[8] = {spr_bonus[b][1][0], spr_bonus[b][1][1], spr_enemy[b], spr_null,
                                spr_bonus[b][0][0], spr_bonus[b][0][1], spr_shot[b], spr_null};
#endif
        cg_u16 *p = cop[b];
        int last = -1;
        cop_begin(cop[b], COP_WORDS - 1);   /* the last word: spare slot */
        p = cmove(p, DIWSTRT, 0x2c81); p = cmove(p, DIWSTOP, 0xf4c1); p = cmove(p, DDFSTRT, 0x38); p = cmove(p, DDFSTOP, 0xd0);
        p = cmove(p, BPLCON0, 0x6200);   /* 6 planes, lores, colour: Extra Half Brite */
        p = cmove(p, BPLCON1, 0); p = cmove(p, BPLCON2, 0x24);   /* sprites in front of the playfield */
        p = cmove(p, BPL1MOD, ROWB - 40); p = cmove(p, BPL2MOD, ROWB - 40);   /* interleaved: over the other 5 planes */
        for (i = 0; i < 6; i++) {
            cg_u32 a = (cg_u32)(SCREEN + i * PLANE);
            p = cmove(p, BPL1PTH + 4 * i, (cg_u16)(a >> 16)); p = cmove(p, BPL1PTH + 4 * i + 2, (cg_u16)a);
        }
        for (i = 0; i < 8; i++) {
            cg_u32 a = (cg_u32)spr[i];
            p = cmove(p, SPR0PTH + 4 * i, (cg_u16)(a >> 16)); p = cmove(p, SPR0PTH + 4 * i + 2, (cg_u16)a);
        }
        if (b == 0) col_top = p;
        for (i = 0; i < 32; i++) p = cmove(p, COLOR00 + 2 * i, 0);
        if (b == 0) {
            nev = 0;
            for (i = 0; i < 9; i++) c1slot[i] = cop[0] + COP_WORDS - 1;   /* the spare word */
            for (i = 0; i < 23; i++) c2slot[i] = cop[0] + COP_WORDS - 1;
            for (i = 0; i < 25; i++) twslot[i] = cop[0] + COP_WORDS - 1;
            for (i = 0; i < 4; i++) magslot[i] = cop[0] + COP_WORDS - 1;
            nm = 0;
        }
        for (i = 0; i < n; i++) {
            const cg_u16 *x = e + 1 + 4 * i;   /* line, register, kind, value */
            if (x[0] != last) { p = cop_wait(p, (cg_u16)(((0x2c + x[0]) << 8) | 0x07)); last = x[0]; }
            if (b == 0) {
                ev_val[nev++] = p + 1;
                if (x[2] == 1 && x[3] < 9) c1slot[x[3]] = p + 1;
                else if (x[2] == 2 && x[3] < 23) c2slot[x[3]] = p + 1;
                else if (x[2] == 3 && x[3] < 25) twslot[x[3]] = p + 1;
                else if (x[2] == 4 && nm < 4) {   /* the armed colours follow the event list (make_gamedata.py) */
                    int t;   /* once at the start: the multiplications of cg_mix_col do not matter here */
                    magslot[nm] = p + 1;
                    for (t = 0; t <= 8; t++) {
                        magcol[4 * t + nm] = (cg_u16)cg_mix_col(x[3], e[1 + 4 * n + nm], t);
                        lascol[4 * t + nm] = (cg_u16)cg_mix_col(e[1 + 4 * n + 4 + nm], e[1 + 4 * n + 8 + nm], t);
                    }
                    nm++;
                }
            }
            p = cmove(p, COLOR00 + 2 * x[1], 0);
        }
        COP_END(p, cop[b], COP_WORDS - 1);   /* the last word: spare slot */
        for (i = 0; i < 9; i++) c1s[b][i] = c1slot[i] + (b ? COP_WORDS : 0);
        for (i = 0; i < 23; i++) c2s[b][i] = c2slot[i] + (b ? COP_WORDS : 0);
        tw_ok[b] = 0; mg_have[b] = -1;
        shot_image(spr_shot[b]); spr_shot_k[b] = CG_AIM_OFF;
        spr_bonus_k[b][0] = -1; spr_bonus_k[b][1] = -1; spr_enemy_k[b] = -1;
        spr_fall_off[b][0] = 0; spr_fall_off[b][1] = 0; spr_enemy_off[b] = 0;
#if CG_ENEMY2
        for (i = 0; i < 2; i++) { spr_foe[b][i][0] = 0; spr_foe[b][i][1] = 0; spr_foe_k[b][i] = -1; spr_foe_off[b][i] = 1; }
#endif
    }
    {   /* the cycle lists with the wrap written out (once per game) */
        const cg_u16 *c = GDW(GD_CYCLE), *mem1 = c + 4, *list2 = c + 4 + c[0];
        int n1 = c[1] + 1, n2 = c[3] + 1;
        cyc_ok = n1 <= CYC_MAX && n2 <= CYC_MAX;
        if (cyc_ok) {   /* (no division on the 68000: k wraps) */
            int k;
            for (i = 0, k = 0; i < n1 + 9; i++) { cyc1[i] = mem1[k]; if (++k == n1) k = 0; }
            for (i = 0, k = 0; i < n2 + 23; i++) { cyc2[i] = list2[k]; if (++k == n2) k = 0; }
        }
    }
    ball_build();   /* v2: the balls are bobs */
}

/* ---------------------------------------------------------------- palette (Rust render: INIT, events, fade) */
static cg_u16 st[32];

/* ColorCycle1 values straight into the copper list: c1 entry i = (list1+list2)[c1cnt/2 + i], c2 entry i =
 * list2[c2cnt/2 + i], each wrapping after its end index */
static void cycle_values(void)
{
    /* every frame (the counters step every frame): pointers, no indices (vbcc: 32-bit index arithmetic) */
    const cg_u16 *c = GDW(GD_CYCLE);
    const cg_u16 *mem1 = c + 4, *list2 = c + 4 + c[0], *end1 = mem1 + c[1], *end2 = list2 + c[3], *m;
    cg_u16 **sl;
    int i, k1 = g.c1cnt >> 1, k2 = g.c2cnt >> 1;
    if (cyc_ok && k1 <= c[1] && k2 <= c[3]) {   /* the start inside the list (always, with the shipped data) */
        sl = c1s[cop_d != 0];
        m = cyc1 + k1;
#define CW(k) (*sl[(k)] = m[(k)])
        CW(0); CW(1); CW(2); CW(3); CW(4); CW(5); CW(6); CW(7); CW(8);
        sl = c2s[cop_d != 0];
        m = cyc2 + k2;
        CW(0); CW(1); CW(2); CW(3); CW(4); CW(5); CW(6); CW(7); CW(8); CW(9); CW(10); CW(11);
        CW(12); CW(13); CW(14); CW(15); CW(16); CW(17); CW(18); CW(19); CW(20); CW(21); CW(22);
#undef CW
        return;
    }
    for (i = 9, sl = c1slot, m = mem1 + k1; i; i--) { CSLOT(*sl++) = *m; if (++m > end1) m = mem1; }
    for (i = 23, sl = c2slot, m = list2 + k2; i; i--) { CSLOT(*sl++) = *m; if (++m > end2) m = list2; }
}

/* the power tower bands 1..24 (a function of its own: in update_colours vbcc kept these pointers on the stack, about
 * 120 cycles per band) */
static void tower_values(void)
{
    cg_u16 **t = twslot + 1;
    const cg_s16 *pc = g.pw_col + 1;
    const cg_u32 *n = (const cg_u32 *)pc;   /* (word aligned: enough for the 68000's long accesses) */
    cg_u32 *h = tw_have[cop_d != 0];
    int i;
    if (tw_ok[cop_d != 0]) {   /* unchanged since this list was written: nothing to do */
        if (n[0] == h[0] && n[1] == h[1] && n[2] == h[2] && n[3] == h[3] && n[4] == h[4] && n[5] == h[5] &&
            n[6] == h[6] && n[7] == h[7] && n[8] == h[8] && n[9] == h[9] && n[10] == h[10] && n[11] == h[11]) return;
    }
    for (i = 12; i; i--) *h++ = *n++;
    tw_ok[cop_d != 0] = 1;
    for (i = 24; i; i--) CSLOT(*t++) = (cg_u16)*pc++;
}

/* v2 item 50: the magnet's ends, plain, or pulsing while it is armed (would catch now), every frame (4 copper words);
 * v2: while the laser is on the laser's ends, with its flash after a shot */
static void magnet_values(void)
{
    cg_s16 key = (cg_s16)(g.laser ? 16 + cg_laser_flash(&g) : cg_magnet_glow(&g));
    const cg_u16 *c = g.laser ? lascol + ((key - 16) << 2) : magcol + (key << 2);   /* 4 colours */
    cg_u16 **s = magslot;
    int i;
    if (key == mg_have[cop_d != 0]) return;   /* this list shows them already */
    mg_have[cop_d != 0] = key;
    for (i = 4; i; i--) CSLOT(*s++) = *c++;
}

/* v2: while fading the tower keeps its bands, f steps darker like the palette (the original showed the plain
 * colour 5 of the picture, green, at every band; cg_render.c does the same) */
static void tower_fade(int f)
{
    cg_u16 **t = twslot + 1;
    const cg_s16 *pc = g.pw_col + 1;
    int i;
    for (i = 24; i; i--) {
        int c = *pc++, r = ((c >> 8) & 15) - f, gg = ((c >> 4) & 15) - f, b = (c & 15) - f;
        CSLOT(*t++) = (cg_u16)(((r < 0 ? 0 : r) << 8) | ((gg < 0 ? 0 : gg) << 4) | (b < 0 ? 0 : b));
    }
}

static cg_s32 pal_keys[2][8] = {{-1}, {-1}};   /* inputs of the static palette per copper list (update_colours) */

static void update_colours(void)
{
    const cg_u16 *e = GDW(GD_EVENTS);
    int black = g.phase == CG_BLACK;
    int i, fading = black || g.phase == CG_FADE || g.phase == CG_LFADE || g.phase == CG_HELL;
    int f = fading ? (black ? 16 : g.fade_n) : 0;
    cg_s32 *pal_key = pal_keys[cop_d != 0];   /* of the list being written */
#if CG_ENEMY2
    cg_s32 e3 = foe_col[0], e4 = foe_col[1], e5 = foe_col[2];   /* v2 enemies: colours 21..23 */
    if ((e3 != pal_key[3] || e4 != pal_key[4] || e5 != pal_key[5]) && fading == 0 && pal_key[6] == 0 &&
        g.pic_no == pal_key[0] && g.level_no == pal_key[1] && g.stage == pal_key[2]) {
        /* only an enemy's colours changed (in play): these three, not the whole palette (~65 raster lines a list) */
        cg_u16 *ct = col_top + 1 + 2 * 21;
        st[21] = foe_col[0]; st[22] = foe_col[1]; st[23] = foe_col[2];
        CSLOT(ct) = st[21]; CSLOT(ct + 2) = st[22]; CSLOT(ct + 4) = st[23];
        pal_key[3] = e3; pal_key[4] = e4; pal_key[5] = e5;
    }
#else
    cg_s32 e3 = g.en_col_on, e4 = g.en_c1, e5 = g.en_c2;
#endif
    if (g.pic_no != pal_key[0] || g.level_no != pal_key[1] || g.stage != pal_key[2] || e3 != pal_key[3] ||
        e4 != pal_key[4] || e5 != pal_key[5] || fading != pal_key[6] || f != pal_key[7]) {
        /* palette changed: base colours, level colours 8..13, picture colours, enemy colours, fade */
        /* pointers, no indices (vbcc: 32-bit index arithmetic at every access; this ran up to ~90 raster lines) */
        const cg_u16 *init = GDW(GD_INIT), *pal = GDW(GD_PIC_PAL) + ((g.pic_no - 1) << 5), *x;
        const cg_u8 *lv = g.z + 2;   /* the level's colour words, as loaded (v2: the demo level in the demo) */
        cg_u16 *s, *ct, **ev;
#ifdef BENCH
        ++*(volatile cg_u32 *)0x1bc;   /* the bench: palette rebuilds */
#endif
        pal_key[0] = g.pic_no; pal_key[1] = g.level_no; pal_key[2] = g.stage; pal_key[3] = e3;
        pal_key[4] = e4; pal_key[5] = e5; pal_key[6] = fading; pal_key[7] = f;
        /* 0..7 picture, 8..13 level colours, 14..15 base, 16..30 picture, 31 base */
        for (i = 8, s = st, x = pal; i; i--) *s++ = *x++;
        for (i = 6; i; i--, lv += 2) *s++ = (cg_u16)((lv[0] << 8) | lv[1]);
        *s++ = init[14]; *s++ = init[15];
        for (i = 15, x = pal + 16; i; i--) *s++ = *x++;
        *s = init[31];
#if CG_ENEMY2
        st[21] = foe_col[0]; st[22] = foe_col[1]; st[23] = foe_col[2];   /* (the v2 pictures leave 21..23 free) */
#else
        if (g.en_col_on) { st[21] = (cg_u16)g.en_c1; st[22] = (cg_u16)g.en_c2; }
#endif
        if (fading)
            for (i = 32, s = st; i; i--, s++) {
                int c = *s, r = ((c >> 8) & 15) - f, gg = ((c >> 4) & 15) - f, b = (c & 15) - f;
                *s = (cg_u16)(((r < 0 ? 0 : r) << 8) | ((gg < 0 ? 0 : gg) << 4) | (b < 0 ? 0 : b));
            }
        for (i = 32, s = st, ct = col_top + 1; i; i--, ct += 2) CSLOT(ct) = *s++;
        for (i = nev, ev = ev_val, x = e + 1; i; i--, ev++, x += 4) {   /* fixed events; while fading every event
                                                                          * shows the plain block (copperl2) */
            if (fading) CSLOT(*ev) = st[x[1]];
            else if (x[2] == 0) CSLOT(*ev) = x[3];
        }
    }
    if (fading) { tower_fade(f); tw_ok[cop_d != 0] = 0; mg_have[cop_d != 0] = -1; return; }   /* (the fade wrote their slots) */
    cycle_values();
    tower_values();
    magnet_values();
}

/* ---------------------------------------------------------------- bitplanes */
/* the current background picture (194 rows x 6 planes x 26 bytes, plane 6 empty), read from disk at a level start */
#define PICBUF MEM_G_PIC                /* memmap.h; unpacked planar into MEM_G_TMP first */
#define STAGEBUF MEM_G_STAGE            /* the chosen stage file (6144 bytes), below PICBUF */
static const cg_u8 *pic(void) { return PICBUF; }

static int bg_pic;   /* the picture number loading in the background (bg_start) or loaded, 0 = none */

static void bg_begin(int n)
{
    static const long pic_disk[] = PIC_DISK;
    bg_start(MEM_G_NEXT, pic_disk[n - 1]);
    bg_pic = n;
}

/* 5 planes one after another (rows of nw words) -> interleaved rows with an empty plane 6 (the picture, the frame; at a
 * level start: 2 colour clocks per word, so at least 133 and 211 raster lines) */
static void interleave(const cg_u8 *src, cg_u8 *dst, int nw, int rows)
{
    int p, rb = 2 * nw;   /* bytes per row and plane */
    cg_u16 sz = (cg_u16)((rows << 6) | nw);
#ifdef PROFILE   /* the emulator of the tests has no blitter */
    int r, x;
    for (r = 0; r < rows; r++)
        for (p = 0; p < 6; p++)
            for (x = 0; x < rb; x++) *dst++ = (cg_u8)(p < 5 ? src[(p * rows + r) * rb + x] : 0);
    return;
#endif
    BWAIT();
    REG(BLTCON0) = 0x09f0; REG(BLTCON1) = 0; REG(BLTAFWM) = 0xffff; REG(BLTALWM) = 0xffff;
    REG(BLTAMOD) = 0; REG(BLTDMOD) = (cg_u16)(5 * rb);
    for (p = 0; p < 5; p++, src += rows * rb, dst += rb) {
        BWAIT();
        bptr(BLTAPTH, src); bptr(BLTDPTH, dst);
        REG(BLTSIZE) = sz;
    }
    BWAIT();
    REG(BLTCON0) = 0x0100;   /* plane 6: cleared */
    bptr(BLTDPTH, dst);
    REG(BLTSIZE) = sz;
    BWAIT();
}

/* the picture of g.pic_no into PICBUF: the next level's picture was started in the background while the power tower
 * counts down (game_run); else (game start) it is loaded now. Waits for the end of the load; if the background load
 * failed, the blocking load reads it again (with its retries; the error screen if that fails too) */
static void load_pic(void)
{
    static const long pic_disk[] = PIC_DISK;
    if (bg_pic != g.pic_no) bg_begin(g.pic_no);
    bg_pic = 0;
    if (bg_finish(MEM_G_TMP)) {
        disk_check(load_packed(MEM_G_TMP, pic_disk[g.pic_no - 1]));   /* the blocking load, with retries */
        set_copper(cop[cop_front]);   /* it showed the black copper list */
    }
    interleave(MEM_G_TMP, PICBUF, PICP / 2, 194);
    disk_idle();   /* the last load of a game start or level change (the motor ran on from the block and the stage) */
}

/* Blitter cost (CLAUDE.md "Amiga frame budget"): the setup costs the 68000 more than most of these small blits take.
 * The registers keep their values from blit to blit, so per object the common ones (BLTCON, masks, modulos) are
 * written once, after waiting (a write while a blit runs would change that blit), and per plane only the pointers and
 * BLTSIZE. v2 2027-01-01: one blit over all planes of the interleaved screen, neighbouring registers as one long through
 * a struct pointer (hw.h BlitRegs). Addresses from row tables (scr_row, pic_row) or shifts, the wait as a macro (BWAIT): no multiplications, no calls per plane. */

/* y * ROWB and (y - 6) * PICROW (the picture's first row is screen row 6): a table read is cheaper than the shifts
 * (row_build, once at start) */
static cg_u16 scr_row[200], pic_row[200];
static cg_u32 pic_mod[14];   /* BLTAMOD, BLTDMOD of a copy picture -> screen, nw words wide */
static void row_build(void)
{
    int i;
    for (i = 0; i < 200; i++) {
        scr_row[i] = (cg_u16)(i * ROWB);
        pic_row[i] = (cg_u16)(i < 6 ? 0 : (i - 6) * PICROW);
    }
    for (i = 0; i < 14; i++) pic_mod[i] = TWO(PICP - 2 * i, PLANE - 2 * i);
}

/* BLTSIZE of a blit over all planes: rows * 6 high, nw words wide (at most 170 rows: the blitter's limit is 1024) */
#define SZ6(rows, nw) ((cg_u16)((cg_u16)((cg_u16)((rows) << 8) + (cg_u16)((rows) << 7)) | (nw)))

/* restore all 6 planes from the picture (one blitter copy A -> D): rows y0..y1-1, words w0..w1 of a 320 px row; plane 6
 * is empty in the picture: the shadows there go too (the picture lies at x 16, y 6: screen word w = picture word w-1) */
static void restore(int y0, int y1, int w0, int w1)
{
    volatile BlitRegs *bl = BLIT;
    const cg_u8 *s;
    cg_u8 *d;
    int nw = w1 - w0 + 1;
    cg_u16 sz;
    if (nw <= 0 || y1 <= y0) return;   /* nothing (BLTSIZE 0 would mean 64 words / 1024 rows) */
    w0 += w0;
    s = PICBUF + (cg_u16)(pic_row[y0] + w0 - 2);
    d = SCREEN + scr_row[y0] + w0;
    sz = SZ6(y1 - y0, nw);
    BWAIT();
    bl->con0 = 0x09f0; bl->con1 = 0; bl->mask = 0xffffffffu;
    bl->admod = pic_mod[nw];
    bl->a = s; bl->d = d;
    bl->size = sz;
}

/* plane 6 (shadow) := 0 in rows y0..y1-1, words w0..w1 (blitter: D only, minterm 0) */
static void clear6(int y0, int y1, int w0, int w1)
{
    int nw = w1 - w0 + 1;
    if (nw <= 0 || y1 <= y0) return;
#ifdef PROFILE   /* the emulator of the tests has no blitter: clear with the CPU there */
    int y, w;
    for (y = y0; y < y1; y++) for (w = w0; w <= w1; w++) ((cg_u16 *)(SCREEN + 5 * PLANE + YROW(y)))[w] = 0;
    return;
#endif
    BWAIT();
    REG(BLTCON0) = 0x0100; REG(BLTCON1) = 0; REG(BLTDMOD) = (cg_u16)(ROWB - 2 * nw);
    bptr(BLTDPTH, SCREEN + 5 * PLANE + YROW(y0) + w0 * 2);
    REG(BLTSIZE) = (cg_u16)(((y1 - y0) << 6) | nw);
}

/* byte offset of a character's glyph in the font (10 bytes each, from ' '), without a multiplication */
#define GLYPH(ch) ((((cg_u32)((ch) - 32)) << 3) + (((cg_u32)((ch) - 32)) << 1))

#define HUDPOS(y, b) ((y) * ROWB + (b))   /* row y, byte column b: constants only */
/* hud_num: n characters, the last one at byte offset base of the screen (HUDPOS), font bits in all 5 planes (colour 31; v2 grey:
 * planes 0..2 only = colour 7, $777 in every level, for the frozen score of a continued game: cg_render.c hud_num).
 * old: what is on the screen (n characters, 0 = unknown): only changed characters are drawn, v2: at most max of them
 * (about 6 raster lines each). Returns 1 when the field shows s, 0 when changed characters are left for a next call. */
static int font_digits(int base, const char *s, int n, char *old, int max, int grey)
{
    const cg_u8 *font = gd(GD_FONT);
    int k, r;
    BWAIT();
    for (k = 0; k < n; k++) {
        const cg_u8 *gl;
        cg_u8 *d;
        if (s[k] == old[k]) continue;
        if (!max) return 0;
        max--;
        old[k] = s[k];
        gl = font + GLYPH(s[k]) + 1;   /* v2: rows 1..8 only, as cg_render.c hud_num (the fields' rounded corners) */
        d = SCREEN + base - (n - 1 - k) + ROWB;
        for (r = 1; r < 9; r++, d += ROWB) {
            cg_u8 v = *gl++, w = grey ? 0 : v;
            d[0] = v; d[PLANE] = v; d[2 * PLANE] = v; d[3 * PLANE] = w; d[4 * PLANE] = w;
        }
    }
    return 1;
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
    BWAIT();
    for (n = 0; n < 2; n++) {
        const cg_u8 *gl = font + GLYPH(s[n]);
        cg_u8 *row = SCREEN + HUDPOS(92, 30) + n;
        for (r = 0; r < 10; r++, row += ROWB) {
            cg_u8 v = gl[r], *d = row;
            for (p = 0; p < 5; p++, d += PLANE) *d = v;
        }
    }
}

/* bricks: what is on the screen per cell (type 1..9, 0 = picture) and flash frame */
static cg_u8 drawn_t[176];
static cg_u16 drawn_k[176];   /* (a fade's fk holds its tile * 8: up to 50 * 8 + 7) */

/* what one blit over all planes needs: images and masks with 6 plane rows per row, as the screen. Built once per game
 * from the game block (bob_build), which stays planar: so neither the disk nor the CPU's tile copy changes. Plane 6 of an
 * image is empty: a cookie cut clears the shadows under its mask. */
#define NTILE (CG_CRACK_TILE + CG_CRACK_PATS * CG_CRACK_STAGES)
#define EXPL_BYTES (64 * 36)            /* the explosion's used rows of all frames (63) x 6 planes x 6 bytes */
typedef struct {
    cg_u16 pad[12][8 * 6 * 3];          /* the paddles: 6 sizes, 6 magnet ones */
    cg_u16 pad_mask[6][8 * 6 * 3];
    cg_u8 expl[EXPL_BYTES], expl_mask[EXPL_BYTES];   /* a frame at its data offset (GD_EXPL); the mask's plane 6 is empty: no change there */
    cg_u16 tile[NTILE][8 * 6];
    cg_u16 glint[CG_GLINT_N + 1][8 * 6], hit[CG_HIT_N + 1][8 * 6];
    cg_u16 fade[5][(8 + 7) * 6];        /* level f - 1, the 8 rows from row shift 0..7 on */
    cg_u16 white[8 * 6];                /* colour 1 */
} BobData;
#define BOB ((BobData *)MEM_G_BOB)
typedef char bob_size_check[sizeof(BobData) <= 20480 ? 1 : -1];

/* rows x nw words, planar (np planes, one after another) -> 6 plane rows per row, the planes above np empty */
static void bob_planes(const cg_u16 *s, cg_u16 *d, int rows, int nw, int np)
{
    int r, p, w;
    for (r = 0; r < rows; r++)
        for (p = 0; p < 6; p++)
            for (w = 0; w < nw; w++) *d++ = (cg_u16)(p < np ? s[(p * rows + r) * nw + w] : 0);
}
/* one plane of rows x nw words (a mask) n times per row, then 6 - n empty ones */
static void bob_mask(const cg_u16 *s, cg_u16 *d, int rows, int nw, int n)
{
    int r, p, w;
    for (r = 0; r < rows; r++, s += nw)
        for (p = 0; p < 6; p++)
            for (w = 0; w < nw; w++) *d++ = (cg_u16)(p < n ? s[w] : 0);
}
static void bob_build(void)   /* at the game's start: multiplications and indexing do not matter here */
{
    const cg_u16 *t = GDW(GD_EXPL);
    int i, y;
    for (i = 0; i < 6; i++) {
        const cg_u16 *pd = GDW(GD_PADDLE) + i * 168;   /* 5 colour planes, mask, shadow: 24 words each */
        bob_planes(pd, BOB->pad[i], 8, 3, 5);
        bob_planes(GDW(GD_PADMAG) + i * 120, BOB->pad[6 + i], 8, 3, 5);
        bob_mask(pd + 120, BOB->pad_mask[i], 8, 3, 6);
    }
    for (i = 0; i < 18; i++, t += 3) {
        const cg_u16 *e = GDW(GD_EXPL) + 54 + (t[2] >> 1);   /* after the table: 5 colour planes + mask of t[1] rows x 3 words */
        bob_planes(e, (cg_u16 *)(BOB->expl + t[2]), t[1], 3, 5);
        bob_mask(e + 15 * t[1], (cg_u16 *)(BOB->expl_mask + t[2]), t[1], 3, 5);
    }
    for (i = 0; i < NTILE; i++) bob_planes(GDW(GD_TILES) + i * 40, BOB->tile[i], 8, 1, 5);
    for (i = 0; i <= CG_GLINT_N; i++) bob_mask(cg_glint_mask[i], BOB->glint[i], 8, 1, 6);
    for (i = 0; i <= CG_HIT_N; i++) bob_mask(cg_hit_mask[i], BOB->hit[i], 8, 1, 6);
    for (i = 0; i < 5; i++)
        for (y = 0; y < 8 + 7; y++) bob_mask(&cg_fade_mask[i][y & 7], BOB->fade[i] + 6 * y, 1, 1, 6);
    for (i = 0; i < 8 * 6; i++) BOB->white[i] = (cg_u16)(i % 6 == 0 ? 0xffff : 0);
}

/* tt 65..69 (v2): a destroyed brick fading out (cg_game.h CG_FADE_F), dither level f = tt - 64, fk = the row shift + 8 * its tile: the tile
 * merged into the picture with the mask of level f (as cg_render.c build_layer): A = mask, B = tile,
 * C = picture, D = screen = (picture & ~mask) | (tile & mask) (minterm $CA). With the CPU a cell took 23 lines, two at
 * once broke the 112-line limit.
 * tt 13..22 (v2): a bonus symbol, fk = the step of the glint over it (cg_glint_mask, white = colour 1): A = mask, B = tile,
 * C = white, D = (white & mask) | (tile & ~mask) (minterm $AC). The same for a grey brick (tt 7, 23..50) while its hit
 * flashes (fk = the step of cg_hit_mask); without the flash it is a plain tile.
 * All with one blit over the 6 planes; plane 6 is empty on a brick anyway (shade_cell). */
static void draw_cell(int r, int c, int tt, int fk)
{
    volatile BlitRegs *bl = BLIT;
    cg_u16 *d;
    int y = 7 + (r << 3);
    d = (cg_u16 *)(SCREEN + scr_row[y]) + 2 + c;
    if (tt == 0) {   /* the picture (as restore) */
        const cg_u8 *s = PICBUF + pic_row[y] + 2 + c + c;
        BWAIT();
        bl->con0 = 0x09f0; bl->con1 = 0; bl->mask = 0xffffffffu;
        bl->admod = TWO(PICP - 2, PLANE - 2);
        bl->a = s; bl->d = d;
        bl->size = SZ6(8, 1);
        return;
    }
    if ((tt > 12 && tt < CG_CRACK_TILE) || (fk && tt < 64 && (tt == 7 || tt >= CG_CRACK_TILE))) {
        const cg_u8 *t = (const cg_u8 *)BOB->tile + (cg_u16)((tt << 6) + (tt << 5));   /* 96 bytes a tile, a mask */
        const cg_u8 *m = (const cg_u8 *)(tt > 12 && tt < CG_CRACK_TILE ? BOB->glint : BOB->hit) + (cg_u16)((fk << 6) + (fk << 5));
        BWAIT();
        bl->con0 = 0x0fac; bl->con1 = 0; bl->mask = 0xffffffffu;
        bl->cbmod = 0; bl->admod = TWO(0, PLANE - 2);
        bl->a = m; bl->b = t; bl->c = BOB->white; bl->d = d;
        bl->size = SZ6(8, 1);
        return;
    }
    if (tt > 64) {
        cg_u16 t8 = (cg_u16)(fk & 0x1f8), sh = (cg_u16)(fk & 7);
        const cg_u8 *t = (const cg_u8 *)BOB->tile + (cg_u16)((t8 << 3) + (t8 << 2));   /* tile * 96 */
        const cg_u8 *m = (const cg_u8 *)BOB->fade[tt - 65] + (cg_u16)((sh << 3) + (sh << 2));   /* from row sh on */
        const cg_u8 *s = PICBUF + pic_row[y] + 2 + c + c;   /* word 1 + c */
        BWAIT();
        bl->con0 = 0x0fca; bl->con1 = 0; bl->mask = 0xffffffffu;
        bl->cbmod = TWO(PICP - 2, 0); bl->admod = TWO(0, PLANE - 2);
        bl->a = m; bl->b = t; bl->c = s; bl->d = d;
        bl->size = SZ6(8, 1);
        return;
    }
    {
        /* the tile with the CPU (cheaper than 5 blits): 80 bytes, 8 rows x 5 planes. Tile * 80 with shifts and the
         * copy unrolled with constant offsets (a loop cost ~70 cycles a word in vbcc, the multiplication ~200) */
        cg_u16 n = (cg_u16)(fk ? (fk >= 150 ? 7 + fk - 150 : fk - 2) : tt);
        const cg_u16 *t = (const cg_u16 *)((fk ? gd(GD_FLASH) : gd(GD_TILES)) + (cg_u16)((n << 6) + (n << 4)));
#define CELL_ROWS(o, s) do { d[(o)] = t[(s)]; d[(o) + 120] = t[(s) + 1]; d[(o) + 240] = t[(s) + 2]; d[(o) + 360] = t[(s) + 3]; \
        d[(o) + 480] = t[(s) + 4]; d[(o) + 600] = t[(s) + 5]; d[(o) + 720] = t[(s) + 6]; d[(o) + 840] = t[(s) + 7]; } while (0)
        BWAIT();
        CELL_ROWS(0, 0);
        CELL_ROWS(PLANE / 2, 8);
        CELL_ROWS(PLANE, 16);
        CELL_ROWS(3 * PLANE / 2, 24);
        CELL_ROWS(2 * PLANE, 32);
#undef CELL_ROWS
    }
}

static cg_u8 cell_r[176], cell_c[176];   /* row / column of a cell (no division) */

/* v2 (René 2026-12-11): the brick shadows 2 pixels down right on plane 6, as build_layer of port/core/cg_render.c
 * (the original's ShadowAll / Shadow: 4 pixels). Only an empty cell holds shadow bits, and only from its upper-left,
 * upper and left neighbours: rows 0..1 = 2 bits from the upper left (x 0..1) | 14 bits from the upper one (x 2..15),
 * rows 2..7 = 2 bits from the left one. shade_cell writes the 8 words of cell i (0 for a brick). v2 (René 2026-12-21):
 * all 16 rows cast one (the original's ShadowAll only rows 0..13); row 15's lies below the brick area, on the 2 lines
 * y 135..136 that no cell covers: shade_low. */
#define CASTS(j) (g.z[14 + (j)] != 0)

static void shade_cell(int i)
{
    int r = cell_r[i], c = cell_c[i], y;
    cg_u16 top = 0, side = 0, *d;
    if (g.z[14 + i] == 0 && g.z[542 + i] == 0) {   /* none on a brick still fading out */
        if (r > 0 && c > 0 && CASTS(i - 12)) top = 0xc000;
        if (r > 0 && CASTS(i - 11)) top |= 0x3fff;
        if (c > 0 && CASTS(i - 1)) side = 0xc000;
    }
    d = (cg_u16 *)(SCREEN + 5 * PLANE + scr_row[7 + (r << 3)]) + 2 + c;
    d[0] = top; d[120] = top;
    for (y = 2, d += 240; y < 8; y++, d += 120) *d = side;
}

/* the shadow of row 15 below the brick area in column c: y 135..136, 2 bits from the brick upper left, 14 from the one
 * above (as rows 0..1 of shade_cell) */
static void shade_low(int c)
{
    cg_u16 top = 0, *d = (cg_u16 *)(SCREEN + 5 * PLANE + 135 * (cg_u32)ROWB) + 2 + c;
    if (c > 0 && CASTS(164 + c)) top = 0xc000;
    if (CASTS(165 + c)) top |= 0x3fff;
    d[0] = top; d[120] = top;
}

/* cell i changed between empty and brick: its own words and those of the cells its shadow falls on */
static void shade_around(int i)
{
    int c = cell_c[i];
    shade_cell(i);
    if (c < 10) shade_cell(i + 1);
    if (i < 165) { shade_cell(i + 11); if (c < 10) shade_cell(i + 12); }
    else { shade_low(c); if (c < 10) shade_low(c + 1); }   /* row 15: the strip below the bricks */
}

/* all brick shadows anew (as shade_cell for every cell, without calls and index math): plane 6 of the brick area
 * cleared (blitter), then only the empty cells with shadow bits written; p = the cell in g.z, d = its first word */
static void shade_all(void)
{
    const cg_u8 *p = g.z + 14;
    cg_u16 *row = (cg_u16 *)(SCREEN + 5 * PLANE + 7 * ROWB) + 2, *d;
    int r, c;
    cg_u16 top, side;
    clear6(7, 137, 2, 12);   /* v2: with the 2 lines below row 15 (shade_low) */
    BWAIT();
    for (r = 0; r < 16; r++, row += 960) {
        for (c = 0, d = row; c < 11; c++, p++, d++) {
            if (*p) continue;
            top = 0; side = 0;
            if (r) { if (c && p[-12]) top = 0xc000; if (p[-11]) top |= 0x3fff; }
            if (c && p[-1]) side = 0xc000;
            if (!(top | side)) continue;
            d[0] = top; d[120] = top;
            d[240] = side; d[360] = side; d[480] = side; d[600] = side; d[720] = side; d[840] = side;
        }
    }
    /* row now at y 135, p past the last cell: the strip below row 15 (p - 11 = column 0 of row 15) */
    for (c = 0, d = row, p -= 11; c < 11; c++, p++, d++) {
        top = 0;
        if (c && p[-1]) top = 0xc000;
        if (*p) top |= 0x3fff;
        if (!top) continue;
        d[0] = top; d[120] = top;
    }
}

/* one cell: draw it if it differs from what is on the screen; with shade, its shadows anew if it went from empty to
 * a brick or back. Returns 0 if nothing was drawn, else 1, or 3 if it went from empty to a brick or back. */
static int brick_cell(int i, int shade)
{
    int tt = g.z[14 + i] & 31, fk = g.fkeep[i];
    if (CG_IS_BONUS(tt)) tt += CG_BONUS_TILE;   /* v2: the bonus symbols are tiles 13..22, fk = the glint */
    else if (tt > 8) tt = 9;
    else if (tt == 7) tt = g.z[366 + i];   /* v2: the grey brick's tile (7, cracks 23..50), fk = its hit flash */
    if (tt == 0) { fk = 0; if (g.z[542 + i]) { tt = 64 + ((g.z[542 + i] + 1) >> 1); fk = (i & 7) | (g.z[366 + i] << 3); } }   /* v2: fading out = 65..69, fk = row shift + 8 * tile */
    int moved;
    if (g.rub.on && cell_r[i] == g.rub.row && g.rub.st[cell_c[i]] != CG_RUB_GONE) return 0;   /* v2 item 39: drawn by rub_draw */
    if (tt == drawn_t[i] && fk == drawn_k[i]) return 0;
    draw_cell(cell_r[i], cell_c[i], tt, fk);
    moved = (tt == 0) != (drawn_t[i] == 0);
    if (shade && moved) { BWAIT(); shade_around(i); }
    drawn_t[i] = (cg_u8)tt;
    drawn_k[i] = (cg_u16)fk;
    return moved ? 3 : 1;
}

/* v2: brick work left for the next frames (BRICK_LATE): a ring of the cells the core marked (pend_m: queued), and the
 * sweep over every cell of a dirty_all: sw_left cells still to compare from sw_i on, round the field (a new dirty_all
 * goes on from where the last one stopped: a shine marks every frame, the far cells would never come); all shadows
 * at its end if a cell came or went */
static cg_u8 pend_c[176], pend_m[176];
static int pend_h, pend_n, sw_i, sw_left, sw_moved;
static cg_s16 mk_cell[2] = {-1, -1};   /* v2 item 71: the cells with the aim mark drawn (mark_update), -1 = none */
static cg_u8 mk_t[2];
static cg_u16 mk_k[2];
#define BRICKS_PENDING (pend_n || sw_left)

/* bricks: all = level start (every cell, all shadows); dirty_all (the level again, or more changes than CG_MAXDIRTY):
 * every cell, all shadows if one came or went; else only the cells the core marked as changed (g.dirty), each with
 * the shadows around it. v2: the marked cells first, then the sweep; after a drawn cell, once the beam is BRICK_LATE
 * lines on, the rest waits for the next frame (a cell drawn later shows the core's newest state) */
static void draw_bricks(int all)
{
    int i, r, late = 0;
    if (all) {
        for (i = 0; i < 176; i++) { drawn_t[i] = 0xff; brick_cell(i, 0); pend_m[i] = 0; }
        shade_all();
        pend_n = 0;
        sw_left = 0;
        sw_moved = 0;
    } else {
        if (g.dirty_all) sw_left = 176;   /* every cell once more, from sw_i on */
        else for (i = 0; i < g.dirty_n; i++) {
            int c = g.dirty[i];
            if (!pend_m[c]) {
                int t = pend_h + pend_n;
                if (t >= 176) t -= 176;
                pend_c[t] = (cg_u8)c;
                pend_m[c] = 1;
                pend_n++;
            }
        }
        while (pend_n && !late) {
            int c = pend_c[pend_h];
            if (++pend_h == 176) pend_h = 0;
            pend_n--;
            pend_m[c] = 0;
            if (brick_cell(c, 1) && work_lines() >= BRICK_LATE) late = 1;
        }
        while (sw_left && !late) {   /* the compare alone: about 30 lines for all 176 cells, so the beam is read */
            r = brick_cell(sw_i, 0);  /* after a drawn cell and every 8 cells */
            if (r != 0 && drawn_t[sw_i] == 0) { BWAIT(); shade_cell(sw_i); }   /* emptied: the copy cleared its shadow bits too */
            sw_moved |= r >> 1;
            if (++sw_i == 176) sw_i = 0;
            if (!--sw_left) {
                if (sw_moved) shade_all();
                sw_moved = 0;
            }
            if ((r || !(sw_left & 7)) && work_lines() >= BRICK_LATE) late = 1;
        }
    }
    g.bricks_dirty = 0;
    g.dirty_n = 0;
    g.dirty_all = 0;
    if (all) { mk_cell[0] = -1; mk_cell[1] = -1; }   /* v2 item 71: the whole field anew, no mark on it */
#if CG_ENEMY2
    if (all) sc_cell = -1;   /* (nor a scaffold) */
#endif
}

/* v2 item 71 (EASY, René 2026-12-25): the brick the waiting ball would hit, drawn into the bitplanes (as cg_render.c):
 * its inside darkened (plane 6, the halfbrite bit: a brick's plane 6 is 0) and its edge pixels white (colour 1: plane 1
 * set, planes 2..6 clear). The cell's words are aligned (x 32 + 16 c): 8 rows x 6 planes of CPU writes. Gone = the
 * brick drawn again (brick_cell) and its plane 6 (shade_cell). mk_t / mk_k = the brick under the mark when it was
 * drawn: when brick_cell draws the cell anew (a glint, a hit flash, another ball), the mark is drawn on it again. */
static void mark_paint(int i)
{
    cg_u16 *d = (cg_u16 *)(SCREEN + YROW(7 + (cell_r[i] << 3))) + 2 + cell_c[i], *s = d + 5 * PLANE / 2, e, ne;
    int y;
    BWAIT();
    for (y = 0; y < 8; y++, d += ROWB / 2, s += ROWB / 2) {
        e = (y == 0 || y == 7) ? 0xffff : 0x8001;
        ne = (cg_u16)~e;
        d[0] |= e;
        d[PLANE / 2] &= ne; d[PLANE] &= ne; d[3 * PLANE / 2] &= ne; d[2 * PLANE] &= ne;
        *s = (y == 0 || y == 7) ? 0 : 0x7ffe;
    }
}

static void mark_clear(int i)
{
    if (g.rub.on && cell_r[i] == g.rub.row) return;   /* the rubble draws that row */
    drawn_t[i] = 0xff;   /* (drawn anew whatever it is) */
    brick_cell(i, 0);
    BWAIT();
    shade_cell(i);
}

static void mark_update(void)
{
    cg_s32 w0 = cg_aim_mark(&g, 0), w1 = cg_aim_mark(&g, 1);
    int k;
    for (k = 0; k < 2; k++) {   /* first take away what is no longer wanted */
        int c = mk_cell[k];
        if (c >= 0 && c != w0 && c != w1) { mark_clear(c); mk_cell[k] = -1; }
    }
    for (k = 0; k < 2; k++) {
        int c = (int)(k ? w1 : w0), s;
        if (c < 0 || drawn_t[c] == 0 || drawn_t[c] == 0xff || pend_m[c]) continue;   /* a brick on the screen only */
        if (g.rub.on && cell_r[c] == g.rub.row) continue;
        s = mk_cell[0] == c ? 0 : mk_cell[1] == c ? 1 : mk_cell[0] < 0 ? 0 : 1;
        if (mk_cell[s] == c && mk_t[s] == drawn_t[c] && mk_k[s] == drawn_k[c]) continue;   /* drawn, the brick the same */
        mark_paint(c);
        mk_cell[s] = (cg_s16)c;
        mk_t[s] = drawn_t[c];
        mk_k[s] = drawn_k[c];
    }
}

#if CG_ENEMY2
/* v2 enemies: the mason beetle's scaffold on the empty cell c, stage 0..2 (as cg_render.c draw_scaffold): a dotted
 * outline (every other pixel; top / left colour 2, bottom / right colour 7: the bricks' bevel), filled from the bottom,
 * 2 rows per stage, in the colour the brick gets (a coloured neighbour's: level colours 8..13); its pixels without the
 * shadow bit. CPU writes into the cell's aligned word (as mark_paint), at most once per stage. Gone = mark_clear. */
static void scaffold_paint(int c, int stage)
{
    static const cg_s8 NB[4] = {-1, 1, -11, 11};
    cg_u16 *d = (cg_u16 *)(SCREEN + YROW(7 + (cell_r[c] << 3))) + 2 + cell_c[c];
    int y, k, p, col = 1, fc, y0 = 7 - stage - stage;
    for (k = 0; k < 4; k++) {
        int j = c + NB[k], t;
        if (j < 0 || j >= 176 || (k < 2 && cell_r[j] != cell_r[c])) continue;
        t = g.z[14 + j] & 31;
        if (t >= 1 && t <= 6) { col = t; break; }
    }
    fc = 7 + col;
#ifdef BENCH_ENEMY
    ++*(volatile cg_u32 *)0x1b4;
#endif
    BWAIT();
    for (y = 0; y < 8; y++, d += ROWB / 2) {
        cg_u16 m2 = (cg_u16)(y == 0 ? 0xaaaa : (y & 1) ? 0 : 0x8000), m7 = (cg_u16)(y == 7 ? 0x5555 : (y & 1) ? 1 : 0);
        cg_u16 mf = (cg_u16)(y && y < 7 && y >= y0 ? 0x7ffe : 0), all = (cg_u16)~(m2 | m7 | mf), *q = d;
        for (p = 0; p < 6; p++, q += PLANE / 2) {
            cg_u16 v = (cg_u16)(*q & all);
            if (p == 1) v |= m2;
            if (p < 3) v |= m7;
            if (p < 5 && ((fc >> p) & 1)) v |= mf;
            *q = v;
        }
    }
}
/* the scaffold of the last step (sc_want, foe_sprites): taken away when it went or its stage fell (a new build),
 * drawn when its stage grew; only on an empty cell that is on the screen (not queued, not in the rubble's row) */
static void scaffold_update(void)
{
    if (sc_cell >= 0 && (sc_cell != sc_want || sc_wstage < sc_stage)) { mark_clear(sc_cell); sc_cell = -1; }
    if (sc_want < 0 || (sc_cell == sc_want && sc_stage == sc_wstage)) return;
    if (drawn_t[sc_want] != 0 || pend_m[sc_want] || (g.rub.on && cell_r[sc_want] == g.rub.row)) return;
    scaffold_paint(sc_want, sc_wstage);
    sc_cell = sc_want;
    sc_stage = sc_wstage;
}
#endif

#include "rubble.h"   /* v2 item 39: the falling rubble of a cleared row */

/* paddle (DrawSchlaeger): 48 x 8 at x0, y PAD_Y, shadow on plane 6 (v2: 2 down right, original 3), clipped to x 32..207.
 * v2: y 181 (the original 179, René 2026-12-11: a little more time to react), the explosion with it; the shadow ends
 * at y 190, above the life icons (191..) */
#define PAD_Y 181
#define EXPL_Y 172
static int pad_on, pad_x0;
/* v2 (René 2026-12-11: hard to hit the ball in vAmiga): the mouse is read just before the drawing (game_run), so the
 * paddle is drawn at the newest MousX, one frame (20 ms) sooner than the step's pad_x; the ball waiting on it
 * (ready_step: rest_x) and the aim pointer follow. The logic still runs after the drawing, with the same input. Not
 * while paused (the paddle stands) nor in the other phases. */
static int fresh_pad(void) { return g.phase == CG_PLAY && !g.game_paused && !CG_RUB_HALT(&g); }
static cg_s32 pad_now(void) { return fresh_pad() ? g.mous_x : g.pad_x; }
static cg_s32 ball0_x(void) { return fresh_pad() && g.kept ? (g.mous_x & ~1) + 44 : CG_BALL_X(&g); }

static void paddle_restore(int x0)
{
    int w0 = x0 >> 4, w1 = (x0 + 47) >> 4;
    if (w0 < 2) w0 = 2;
    if (w1 > 12) w1 = 12;
    restore(PAD_Y, PAD_Y + 10, w0, w1);   /* with the shadow's last 2 rows */
}

/* a 48 px wide object with the blitter (DrawSchlaeger, Explosion): a cookie cut D = A&B | ~A&C over all planes
 * (A mask, B colour, C/D screen), both shifted by x0 & 15; optionally a shadow D = A|C on plane 6, sh_dy lines lower.
 * Source: `rows` rows of 6 planes x 3 words (BobData), the shadow's one plane. v2: the paddle's empty plane 6 clears the
 * shadows under it, so a ball shadow lies behind the paddle. A blit of 4 words reads
 * one word too many (modulo -2) and masks it with BLTALWM = 0. Clipped at x 208 by a narrower blit whose last word
 * is masked to the visible bits (else the shifter carries the clipped bits into the next row). x0 >= 32. */
static void bob_blit(const cg_u8 *src, const cg_u8 *mask, const cg_u8 *shadow, int rows, int x0, int y, int sh_dy)
{
    static const cg_u32 CB[5] = {0, TWO(PLANE - 2, 4), TWO(PLANE - 4, 2), TWO(PLANE - 6, 0), TWO(PLANE - 8, -2)};   /* per width: C, B modulo */
    static const cg_u32 AD[5] = {0, TWO(4, PLANE - 2), TWO(2, PLANE - 4), TWO(0, PLANE - 6), TWO(-2, PLANE - 8)};   /* A, D modulo */
    volatile BlitRegs *bl = BLIT;
    int w0 = x0 >> 4, nw = 13 - w0;
    cg_u16 sh = (cg_u16)((cg_u16)x0 << 12), sz;   /* the other bits of x0 fall out */
    cg_u32 wm = 0xffff0000u, cb, ad;
    cg_u8 *d;
    if (nw <= 0) return;   /* wholly right of x 208 (end of the slide-out): BLTSIZE width 0 would mean 64 words */
    if (nw >= 4) nw = 4;
    else wm |= (cg_u16)(0xffffu << (x0 & 15));
    cb = CB[nw]; ad = AD[nw];
    sz = SZ6(rows, nw);
    d = SCREEN + scr_row[y] + w0 + w0;
    BWAIT();
    bl->con0 = (cg_u16)(sh | 0x0fca); bl->con1 = sh; bl->mask = wm;
    bl->cbmod = cb; bl->admod = ad;
    bl->a = mask; bl->b = src; bl->c = d; bl->d = d;
    bl->size = sz;
    if (shadow) {   /* on plane 6 alone; the masks and the A modulo stay (B is not used) */
        d += 5 * PLANE + scr_row[sh_dy];
        cb += TWO(ROWB - PLANE, 0); ad += ROWB - PLANE;
        sz = (cg_u16)((cg_u16)((cg_u16)rows << 6) | nw);
        BWAIT();
        bl->con0 = (cg_u16)(sh | 0x0bfa); bl->cbmod = cb; bl->admod = ad;
        bl->a = shadow; bl->c = d; bl->d = d;
        bl->size = sz;
    }
}

/* the paddle (DrawSchlaeger): size ps, at x0, y PAD_Y, shadow 2 lines lower (v2; its data 2 right, make_gamedata.py) */
static void paddle_blit(int x0, int ps, int shadow, int magnet)
{
    cg_u16 o = (cg_u16)((cg_u16)(ps << 8) + (cg_u16)(ps << 5));   /* ps * 288: the size's image and mask (BobData) */
    const cg_u8 *sh = 0;
    if (shadow) sh = gd(GD_PADDLE) + 288 + (cg_u16)(o + (cg_u16)((ps << 5) + (ps << 4)));   /* ps * 336 + 288: after 5 colour planes and the mask of 48 bytes */
    bob_blit((const cg_u8 *)(magnet ? BOB->pad[6] : BOB->pad[0]) + o, (const cg_u8 *)BOB->pad_mask + o, sh, 8, x0, PAD_Y, 2);   /* v2 magnet */
}

/* restore the picture under a 48 px object at x0 (rows y .. y+rows-1), clipped to x 32..207 */
static void bob_restore(int x0, int y, int rows)
{
    int w0 = x0 >> 4, w1 = (x0 + 47) >> 4;
    if (w0 < 2) w0 = 2;
    if (w1 > 12) w1 = 12;
    restore(y, y + rows, w0, w1);
}

/* ---------------------------------------------------------------- v2: the ball as a bob (not in the original) */
/* The ball(s) in the playfield instead of sprites 0/1 (René 2026-12-09; as draw_ball_at / draw_ball_shadow of
 * port/core/cg_render.c): v2 colours BALLCOL (0..7, shaded; before: the sprite colours 17 / 18), plane 6
 * cleared under it after all shadows (René 2026-12-31: never darker in a brick's, the paddle's or a ball's shadow); its shadow lies BALL_SH_DX / _DY down right on plane 6 (the
 * shape moved, minus the ball itself), not on a brick (ball_pat, René 2026-12-31), behind the paddles (bob_blit clears plane 6 under the paddle). One display
 * buffer: each ball saves the 6 planes under its box (9 rows x 2 words) before anything of it is drawn and puts them
 * back first thing in the next frame, before the bricks change. Box clipped at the frame (word 13) and at line 200. */
#define BALL_SH_DX 2
#define BALL_SH_DY 2
#define BALL_ROWS (7 + BALL_SH_DY)
#define BALL_LSH 2   /* the image BALL_LSH columns left of the sprite's (cols 7..12 instead of 9..14): room for the
                        shadow's right edge in the same word; the box is BALL_LSH pixels further right */
/* one word per row (the sprite's word), per shape (v2 ball dent, cg_ball_col: round, four with a flat side); image and
 * mask with 6 plane rows per row, as the screen (the image's plane 6 empty: the shadows under the ball go) */
typedef struct { cg_u16 img[7 * 6], mask[7 * 6], shadow[BALL_ROWS]; } BallShape;
static BallShape ball_shape[CG_DENTS];
#define NBALL (1 + CG_XBALLS)   /* v2: up to three balls */
/* one ball's box, set by ball_box. One struct per ball, used through a pointer: vbcc reads a field as d16(An), an array
 * per value cost it the index again each time (17.6 lines for three ball_box calls, René 2027-01-01) */
/* the blitter values of a box: the usual one (2 words wide, all rows) is a constant (ball_mod2); at the frame (1 word) and
 * cut at the picture's end they are made in BallBox.cut */
typedef struct {
    cg_u32 mask;            /* first / last word mask of a 1-word source */
    cg_u32 pic_ad;          /* A, D modulo picture -> screen */
    cg_u32 buf_ad, save_ad; /* A, D modulo save -> screen, screen -> save */
    cg_u32 cb, ad;          /* image over all planes: C, B and A, D modulo */
    cg_u32 sh_cb, sh_ad;    /* shadow on one plane, B = BallBox.bmp */
    cg_u16 sz, isz;         /* BLTSIZE over all planes: of the box, of the image (7 rows at most) */
    cg_u16 ssz;             /* BLTSIZE of the box on one plane (the shadow) */
} BallMod;
/* w words wide, source modulo am, B modulo of the shadow bm */
#define BALL_MOD(w, am, bm) { 0xffff0000u, TWO(PICP - 2 * (w), PLANE - 2 * (w)), TWO(0, PLANE - 2 * (w)), TWO(PLANE - 2 * (w), 0), \
    TWO(PLANE - 2 * (w), am), TWO(am, PLANE - 2 * (w)), TWO(ROWB - 2 * (w), bm), TWO(am, ROWB - 2 * (w)), \
    SZ6(BALL_ROWS, w), SZ6(7, w), (BALL_ROWS << 6) | (w) }
static const BallMod ball_mod2 = BALL_MOD(2, -2, 0), ball_mod1 = BALL_MOD(1, 0, 2);
typedef struct {
    cg_u8 *d;               /* top left of the box on plane 1 */
    const cg_u8 *src;       /* the box's place in the picture, 0 = saved (see ball_keep) */
    const BallShape *ps;    /* the ball's shape */
    const BallMod *m;       /* its blitter values */
    const cg_u32 *bmp;      /* the bricks under it, channel B of the shadow (ball_pat); only set with bk */
    cg_u16 sh;              /* shift << 12 */
    cg_u8 on;               /* drawn: to be put back in the next frame */
    cg_u8 low;              /* the drawn box reaches picture rows 191..199 */
    cg_u8 bk;               /* a brick under the box */
    BallMod cut;            /* of a box that is not the usual one */
    cg_u16 save[6 * BALL_ROWS * 2];   /* what is under it (ball_save; chip RAM, as all of the BSS) */
} BallBox;
static BallBox ball_st[NBALL];
static const BallShape *ball_sp[CG_DENTS];   /* &ball_shape[s] (indexed by a shift, no mulu per frame) */
/* v2 (René 2026-12-31): the bricks under a ball's box, channel B of its shadow blit, which leaves them out: a long
 * word a row (the box's 2 words, 0xffff = a brick on the screen in the cell under that word, drawn_t; also one
 * fading out). The brick cells are word aligned (column c = screen word c + 2, 8 lines each), so B is not shifted,
 * and the 9 rows of a box lie in at most 2 cell rows: the first 8 - (l & 7) rows (l = the box's line in the brick
 * area) in cell row l >> 3, the others in the one below. ball_pat[k], k = 4 * upper + lower (each 2 * left + right
 * brick): 8 rows of the upper value, then 9 of the lower one; the box starts at its row l & 7 (built once, no work
 * per frame): BallBox.bmp = ball_pat[k] + (l & 7). bk = 0: no brick under the box, the shadow blit without B (as before). */
static cg_u32 ball_pat_data[16][8 + BALL_ROWS];
static const cg_u32 *ball_pat[16];   /* ball_pat_data[k] */
/* v2 (René 2027-01-01): a box away from the bricks lies on the picture alone (planes 1..5, plane 6 empty): it is not
 * saved but put back from there (ball_back). BallBox.src = the box's place in the picture, 0 = saved (ball_save).
 * So nothing lasting may be drawn into such a box between ball_box and the put back of the next frame (the paddle and
 * the explosion are drawn anew every frame, after the put back). Away from the bricks (ball_box): not on the top wall
 * and its hole (y < 9) nor the life icons (rows 191..), no brick (drawn_t, also one fading out) in a cell under the box
 * or 2 pixels up / left of it, whose shadow (2 down right) reaches the box; the aim marks lie on bricks only; while a
 * scaffold stands, every box in the brick area is saved. ball_keep: every box is saved in this frame (the rubble
 * effect, the pause / continue box: update_display). */
static int ball_keep;
#if CG_ENEMY2
#define BALL_SCAFFOLD (sc_cell >= 0)   /* a scaffold on the screen */
#else
#define BALL_SCAFFOLD 0
#endif

static void ball_build(void)   /* once at start: multiplications and indexing do not matter here */
{
    int s, k, c, p;
    for (s = 0; s < CG_DENTS; s++) {
        BallShape *bs = &ball_shape[s];
        cg_u16 mask[7];
        ball_sp[s] = bs;
        for (k = 0; k < 7; k++) {   /* row 0 of the sprite's image is empty: the ball in rows 1..6, columns 9..14 */
            mask[k] = 0;
            for (p = 0; p < 6; p++) bs->img[6 * k + p] = 0;
            if (k > 0)
                for (c = 0; c < 6; c++) {
                    int col = cg_ball_col[s][k - 1][c];
                    cg_u16 bit = (cg_u16)((0x8000u >> (9 + c)) << BALL_LSH);
                    if (col == 0xff) continue;
                    mask[k] |= bit;
                    for (p = 0; p < 5; p++)
                        if ((col >> p) & 1) bs->img[6 * k + p] |= bit;
                }
            for (p = 0; p < 6; p++) bs->mask[6 * k + p] = mask[k];
        }
        for (k = 0; k < BALL_ROWS; k++) {
            cg_u16 sh = k >= BALL_SH_DY ? (cg_u16)(mask[k - BALL_SH_DY] >> BALL_SH_DX) : 0;
            bs->shadow[k] = (cg_u16)(sh & ~(k < 7 ? mask[k] : 0));
        }
    }
    for (s = 0; s < 16; s++) {   /* the brick patterns (ball_pat): s = 4 * upper + lower, each 2 * left + right */
        cg_u32 *pt = ball_pat_data[s];
        for (k = 0; k < 8 + BALL_ROWS; k++) {
            int v = k < 8 ? s >> 2 : s & 3;
            pt[k] = ((v & 2) != 0 ? 0xffff0000u : 0) | ((v & 1) != 0 ? 0xffffu : 0);
        }
        ball_pat[s] = pt;
    }
}

/* the box b of a ball at screen pixel (bx, by), the visible ball's top-left (v2 ball model; the image rows are the
 * original sprite's: the ball in columns 9..14, rows 1..6, so the sprite is at (bx - 9, by - 1)); 0 = nothing visible */
/* A 1-word-per-row source at the box: 2 words wide (one word read too many, source modulo -2, masked by BLTALWM 0),
 * at the frame 1 word whose bits shifted out are masked (else the shifter carries them into the next row). */
/* dent: the ball's dent byte (cg_game.h CG_DENT_HIT: frames left << 4 | the shape drawn now); on the hit's frame
 * (CG_DENT_AT_OF, one per hit) ball_box_at moves the box against the brick and comes back with the shape alone, so
 * this path neither keeps bx / by nor takes an address (vbcc keeps x in a register) */
/* 16-bit values throughout, and the usual box (2 words, all rows) as constants: the 32-bit shifts were the cost */
static int ball_box_at(BallBox *b, int bx, int by, int dent);
static int ball_box(BallBox *b, int bx, int by, int dent)
{
    cg_u16 x, y, w0;
    cg_u8 clear = 0;   /* only the picture under the box (src) */
    if (CG_DENT_AT_OF(dent)) return ball_box_at(b, bx, by, dent);
    x = (cg_u16)(bx - 9 + BALL_LSH); y = (cg_u16)(by - 1);   /* negative ones wrap: too big for the tests */
    w0 = (cg_u16)(x >> 4);
    if (y >= 200 || w0 < 1 || w0 > 12) return 0;
    b->src = 0;
    b->bk = 0;
    b->low = 0;
    b->ps = ball_sp[CG_DENT_OF(dent)];
    b->sh = (cg_u16)(x << 12);   /* the other bits of x fall out */
    b->d = SCREEN + (cg_u16)(scr_row[y] + w0 + w0);   /* at most 199 * ROWB + 24: 16 bits */
    b->m = &ball_mod2;
    if (w0 == 12) {   /* 1 word */
        b->cut = ball_mod1;
        b->cut.mask = 0xffff0000u | (cg_u16)(0xffffu << (b->sh >> 12));
        b->m = &b->cut;
    }
    /* the box's line in the brick area (ball_pat): l = y - 7, -1..-7 above it; (y + 1) & 7 = l & 7 */
    if (y > 191 - BALL_ROWS) {   /* it reaches rows 191..199 (start_line) */
        b->low = 1;
        if (y > 200 - BALL_ROWS) {   /* cut at the picture's end */
            cg_u16 n = (cg_u16)(200 - y), w = (cg_u16)(b->m->ssz & 63);
            if (w == 2) b->cut = ball_mod2;
            b->cut.sz = SZ6(n, w);
            b->cut.ssz = (cg_u16)((cg_u16)(n << 6) | w);
            if (b->cut.sz < b->cut.isz) b->cut.isz = b->cut.sz;
            b->m = &b->cut;
        }
    } else if (y >= 7 + 16 * 8 + 2) {   /* below the bricks and the shadow of row 15 */
        if (ball_keep == 0) clear = 1;
    } else if (y < 7 + 16 * 8) {
        cg_u16 r1 = (cg_u16)((cg_u16)(y + 1) >> 3);   /* the upper cell row + 1, 0 above the brick area */
        cg_u8 k = 0;
        const cg_u8 *t = drawn_t + (cg_s16)((cg_u16)(r1 << 3) + (cg_u16)(r1 << 1) + r1 + w0 - 13);   /* its cell under word w0: (r1 - 1) * 11 + w0 - 2 */
        if (r1 > 0) {
            if (t[0] != 0) k = 8;
            if (t[1] != 0) k += 4;
        }
        if (r1 < 16) {
            if (t[11] != 0) k += 2;
            if (t[12] != 0) k += 1;
        }
        if (w0 == 1) k &= 5;   /* the left word on the frame */
        else if (w0 == 12) k &= 10;   /* a 1-word box: no right word */
        if (k != 0) {
            b->bk = 1;
            b->bmp = ball_pat[k] + ((y + 1) & 7);
        } else if (ball_keep == 0 && y >= 9 && BALL_SCAFFOLD == 0) {   /* no brick under the box: the cells whose shadows reach it */
            clear = 1;
            if (w0 > 2) {   /* left of it */
                if (t[-1] != 0) clear = 0;
                if (r1 < 16 && t[10] != 0) clear = 0;
            }
            if (((y + 1) & 7) < 2) {   /* the row above (l >= 8 here) */
                if (w0 > 2 && t[-12] != 0) clear = 0;
                if (w0 > 1 && t[-11] != 0) clear = 0;
                if (w0 < 12 && t[-10] != 0) clear = 0;
            }
        }
    }
    if (clear != 0)   /* the picture lies at x 16, y 6 (as restore) */
        b->src = PICBUF + (cg_u16)(pic_row[y] + w0 + w0 - 2);
    return 1;
}
static int ball_box_at(BallBox *b, int bx, int by, int dent)
{   /* v2 ball dent, the hit's frame: the box against the brick / paddle (cg_ball_dent_at), the shape alone */
    int dx = bx, dy = by, shape = CG_DENT_OF(dent);
    cg_ball_dent_at(shape, &dx, &dy);
    return ball_box(b, dx, dy, shape);
}

/* save the 6 planes under the ball's box (the buffer: the box's words without gaps) */
static void ball_save(BallBox *b)
{
    volatile BlitRegs *bl = BLIT;
    const BallMod *m = b->m;
    BWAIT();
    bl->con0 = 0x09f0; bl->con1 = 0; bl->mask = 0xffffffffu;
    bl->admod = m->save_ad;
    bl->a = b->d; bl->d = b->save;
    bl->size = m->sz;
}

/* the ball's box as it was before the ball was drawn: from the picture (src; its plane 6 is empty) or as saved */
static void ball_back(BallBox *b)
{
    volatile BlitRegs *bl = BLIT;
    const BallMod *m = b->m;
    const cg_u8 *s = b->src;
    cg_u32 ad = m->pic_ad;
    if (s == 0) { s = (const cg_u8 *)b->save; ad = m->buf_ad; }
    BWAIT();
    bl->con0 = 0x09f0; bl->con1 = 0; bl->mask = 0xffffffffu;
    bl->admod = ad;
    bl->a = s; bl->d = b->d;
    bl->size = m->sz;
}

/* the ball's shadow: D = A | C on plane 6; with bricks under the box D = A & ~B | C (B = bmp: not on a brick,
 * René 2026-12-31; B not shifted) */
static void ball_shadow_blit(const BallBox *b)
{
    volatile BlitRegs *bl = BLIT;
    const BallMod *m = b->m;
    cg_u8 *d = b->d + 5 * PLANE;
    BWAIT();
    bl->con0 = (cg_u16)(b->sh | (b->bk != 0 ? 0x0fba : 0x0bfa)); bl->con1 = 0;
    bl->mask = m->mask;
    bl->cbmod = m->sh_cb; bl->admod = m->sh_ad;
    bl->a = b->ps->shadow; bl->b = b->bmp; bl->c = d; bl->d = d;
    bl->size = m->ssz;
}

/* the ball: cookie cut D = A&B | ~A&C (A mask, B image) over all planes; the image's plane 6 is empty, so plane 6 := 0
 * under the mask (René 2026-12-31: the ball never darkened). After all ball shadows and the paddle, so no shadow lies on a ball. */
static void ball_blit(const BallBox *b)
{
    volatile BlitRegs *bl = BLIT;
    const BallMod *m = b->m;
    const BallShape *ps = b->ps;
    cg_u8 *d = b->d;
    cg_u16 sh = b->sh;
    BWAIT();
    bl->con0 = (cg_u16)(sh | 0x0fca); bl->con1 = sh;
    bl->mask = m->mask;
    bl->cbmod = m->cb; bl->admod = m->ad;
    bl->a = ps->mask; bl->b = ps->img; bl->c = d; bl->d = d;
    bl->size = m->isz;
}

/* v2 item 46: the gate in the right bamboo (cg_game.h CG_DOOR_*; draw_gate of cg_render.c). Only word 13
 * (x 208..223), which the paddle's restore never touches: drawn only when its state changes (and after draw_screen).
 * It moves in play (also with two balls): a step of one row, either way, writes only what changes, 8 words per plane,
 * unrolled and with the node rows cached (a full redraw is ~24 raster lines). */
static int gate_n, gate_arrow;   /* on the screen: rows open each way, the '>' */
static cg_u16 gate_cap[15];      /* per plane: the node's 3 rows of word 13 */

static void gate_reset(void)     /* after draw_screen: the picture's pole (the gate is shut at a new level) */
{
    const cg_u16 *s = (const cg_u16 *)(pic() + (CG_DOOR_NODE - 6) * PICROW + 24);   /* the picture lies at x 16, y 6 */
    cg_u16 *c = gate_cap;
    int p;
    for (p = 5; p; p--, s += PICP / 2) {
        *c++ = (cg_u16)(s[0] & 0xfe00); *c++ = (cg_u16)(s[PICROW / 2] & 0xfe00); *c++ = (cg_u16)(s[PICROW] & 0xfe00);
    }
    gate_n = 0; gate_arrow = 0;
}

static void draw_gate(void)
{
    enum { CAP = 0xfe00, ARROW = 0x3800, ROW = ROWB / 2, PROW = PICROW / 2 };   /* ROW, PROW: a row of the screen, of the picture in words */
    int n = g.door_k >> 1, arrow = g.door_k == CG_DOOR_OPEN, step = n - gate_n, p;
    int un_arrow = gate_arrow && !arrow;
    cg_u16 *a = (cg_u16 *)(SCREEN + 26 + YROW(CG_DOOR_Y - n - 3));   /* the top cap, word 13 */
    cg_u16 *b = (cg_u16 *)(SCREEN + 26 + YROW(CG_DOOR_Y + n));       /* the bottom cap */
    cg_u16 *m = (cg_u16 *)(SCREEN + 26 + YROW(CG_DOOR_Y - 3));       /* the '>' */
    const cg_u16 *q = 0, *c = gate_cap;
    int below = 0;
    if (step == -1) {   /* the old caps' outer rows come back from the picture (picture word 12) */
        int y = CG_DOOR_Y - 6 - 4 - n, k = (n << 1) + 7;
        q = (const cg_u16 *)(pic() + 24 + PICY(y));
        below = (k << 6) + (k << 3) + (k << 2) + (k << 1);          /* k picture rows of PROW = 78 words */
    }
    gate_n = n; gate_arrow = arrow;
    BWAIT();
    for (p = 5; p; p--, a += PLANE / 2, b += PLANE / 2, m += PLANE / 2, c += 3) {
        if (un_arrow) {
            m[0] &= (cg_u16)~ARROW; m[ROW] &= (cg_u16)~ARROW; m[2 * ROW] &= (cg_u16)~ARROW;
            m[3 * ROW] &= (cg_u16)~ARROW; m[4 * ROW] &= (cg_u16)~ARROW;
        }
        if (step == 1) {          /* opening: the old caps' inner rows go black */
            a[3 * ROW] &= (cg_u16)~CAP;
            b[-ROW] &= (cg_u16)~CAP;
        } else {                  /* closing */
            a[-ROW] = q[0];
            b[3 * ROW] = q[below];
            q += PICP / 2;
            if (!n) {             /* shut: the rest of the caps and the gap too (rows 182..187, the picture's) */
                const cg_u16 *s = q - PICP / 2 + PROW;
                a[0] = s[0]; a[ROW] = s[PROW]; a[2 * ROW] = s[2 * PROW];
                a[3 * ROW] = s[3 * PROW]; a[4 * ROW] = s[4 * PROW]; a[5 * ROW] = s[5 * PROW];
                continue;
            }
        }
        a[0] = (cg_u16)((a[0] & ~CAP) | c[0]); b[0] = (cg_u16)((b[0] & ~CAP) | c[0]);
        a[ROW] = (cg_u16)((a[ROW] & ~CAP) | c[1]); b[ROW] = (cg_u16)((b[ROW] & ~CAP) | c[1]);
        a[2 * ROW] = (cg_u16)((a[2 * ROW] & ~CAP) | c[2]); b[2 * ROW] = (cg_u16)((b[2 * ROW] & ~CAP) | c[2]);
        if (arrow) {
            m[0] |= 0x2000; m[ROW] |= 0x1000; m[2 * ROW] |= 0x0800; m[3 * ROW] |= 0x1000; m[4 * ROW] |= 0x2000;
        }
    }
}

/* explosion (Explosion): frame k (0..17) of 48 x 16 at x0, y EXPL_Y */
static int expl_on, expl_x0;

static void expl_blit(int k, int x0)
{
    const cg_u16 *t = GDW(GD_EXPL) + k * 3;   /* first row, rows, data offset; the frames are stored as their used rows only */
    int nr = t[1];
    if (!nr) return;   /* the last frames are empty */
    bob_blit(BOB->expl + t[2], BOB->expl_mask + t[2], 0, nr, x0, EXPL_Y + t[0], 0);
}

/* the enemy hole in the top border (DrawLoch): frame k, 48 x 7 at x 96, y 0, planes 1-5 (stays on the screen) */
static int hole_drawn = -1;

static void draw_hole(void)
{
    const cg_u16 *h = GDW(GD_HOLE) + g.hole_frame * 105;   /* 5 planes x 7 rows x 3 words */
    cg_u8 *pl = SCREEN + 12;                                 /* word 6 of row 0 */
    int p, r;
    BWAIT();
    for (p = 0; p < 5; p++, pl += PLANE) {   /* pointers: vbcc would multiply p * PLANE and r * ROWB per row */
        cg_u16 *d = (cg_u16 *)pl;
        for (r = 0; r < 7; r++, d += ROWB / 2) { d[0] = *h++; d[1] = *h++; d[2] = *h++; }
    }
    hole_drawn = g.hole_frame;
}

/* text T (game font) at byte column b (x = 8 b), row y (Printtext: font bits OR-ed into all 5 planes = colour 31,
 * cycled by the copper). v2 (cg_render.c print_text): colour 1 (plane 0 set, planes 1..4 cleared under the text) with
 * a drop shadow 1 pixel down right on plane 6, plane 6 cleared under the text. CPU, only when the text changes. */
static void draw_text(const char *T, int y, int b)
{
    const cg_u8 *font = gd(GD_FONT);
    cg_u8 *at = SCREEN + YROW(y) + b;
    int len = 0, n, r, p;
    while (T[len]) len++;
    BWAIT();
    for (n = 0; n <= len; n++) {   /* shadow: byte n of row r+1 = glyph n >> 1 | glyph n-1 << 7 of row r, not on text */
        const cg_u8 *gl = n < len ? font + GLYPH(T[n]) : 0, *gp = n > 0 ? font + GLYPH(T[n - 1]) : 0;
        cg_u8 *d = at + 5 * PLANE + n;
        for (r = 0; r < 11; r++, d += ROWB) {
            cg_u8 t = gl && r < 10 ? gl[r] : 0;
            cg_u8 s = (cg_u8)((gl && r > 0 ? gl[r - 1] >> 1 : 0) | (gp && r > 0 ? gp[r - 1] << 7 : 0));
            *d = (cg_u8)((*d | s) & ~t);
        }
    }
    for (n = 0; n < len; n++) {
        const cg_u8 *gl = font + GLYPH(T[n]);
        cg_u8 *row = at + n;
        for (r = 0; r < 10; r++, row += ROWB) {
            cg_u8 bits = gl[r], *d = row;
            *d |= bits;
            for (p = 1, d += PLANE; p < 5; p++, d += PLANE) *d &= (cg_u8)~bits;
        }
    }
}

/* v2 (René 2026-12-23): the pause and the continue prompt (item 23) are a box (cg_game.h CG_BOX_*, as cg_render.c):
 * the inside at half brightness (plane 6 set), a white frame (colour 1: plane 1 set, planes 2..6 clear) with rounded
 * corners, four text lines (draw_text: its shadow on plane 6 is lost in the half brightness, the letters clear it).
 * Drawn in parts, one per frame (box_step 0: the box, 1..4: a line; the whole at once costs more than the drawing
 * budget, as the continue prompt's 15 characters once did), then only the countdown digit when it changes. Taken away:
 * the picture put back (5 planes, plane 6 cleared) and the bricks of rows 13..15 (y 111..134, under the box) with all
 * shadows drawn again. The balls lie under the box (drawn before it, frozen meanwhile). */
static int box_kind, box_step, box_digit;

/* x0..x1 (inclusive) of row y: white (colour 1, plane 6 clear) or the half brightness (plane 6 set) */
static void box_span(int y, int x0, int x1, int white)
{
    cg_u8 *d = SCREEN + YROW(y) + (x0 >> 3);
    int b, b1 = x1 >> 3, p;
    for (b = x0 >> 3; b <= b1; b++, d++) {
        cg_u8 m = 0xff, *q;
        if (b == (x0 >> 3)) m = (cg_u8)(m & (0xff >> (x0 & 7)));
        if (b == b1) m = (cg_u8)(m & (0xff << (7 - (x1 & 7))));
        if (!white) { d[5 * PLANE] |= m; continue; }
        *d |= m;
        for (p = 1, q = d + PLANE; p < 6; p++, q += PLANE) *q &= (cg_u8)~m;
    }
}

static void box_part(int step)
{
    int y;
    BWAIT();
    if (step == 0) {
        for (y = CG_BOX_Y0 + 1; y < CG_BOX_Y1; y++) box_span(y, CG_BOX_X0 + 1, CG_BOX_X1 - 1, 0);
        box_span(CG_BOX_Y0, CG_BOX_X0 + 2, CG_BOX_X1 - 2, 1); box_span(CG_BOX_Y1, CG_BOX_X0 + 2, CG_BOX_X1 - 2, 1);
        for (y = CG_BOX_Y0 + 2; y <= CG_BOX_Y1 - 2; y++) { box_span(y, CG_BOX_X0, CG_BOX_X0, 1); box_span(y, CG_BOX_X1, CG_BOX_X1, 1); }
        box_span(CG_BOX_Y0 + 1, CG_BOX_X0 + 1, CG_BOX_X0 + 1, 1); box_span(CG_BOX_Y0 + 1, CG_BOX_X1 - 1, CG_BOX_X1 - 1, 1);
        box_span(CG_BOX_Y1 - 1, CG_BOX_X0 + 1, CG_BOX_X0 + 1, 1); box_span(CG_BOX_Y1 - 1, CG_BOX_X1 - 1, CG_BOX_X1 - 1, 1);
        return;
    }
    {   static char s[16];
        const char *t = cg_box_text(box_kind, step - 1);
        int n = 0;
        while (t[n] && n < 15) { s[n] = t[n]; n++; }
        s[n] = 0;
        if (box_kind == CG_BOX_CONTINUE && step == 1) { s[9] = (char)('0' + box_digit); }
        draw_text(s, cg_box_line_y(step - 1), cg_box_line_x(step - 1) >> 3);
    }
}

/* the countdown digit again: its word put back, half brightness, the digit (x 152..159, byte 19 of line 0) */
static void box_digit_draw(void)
{
    static char s[2];
    int y0 = cg_box_line_y(0), y, x = cg_box_line_x(0) + 72;
    restore(y0, y0 + 11, x >> 4, x >> 4);
    BWAIT();
    for (y = y0; y < y0 + 11; y++) box_span(y, x & ~15, (x & ~15) + 15, 0);
    s[0] = (char)('0' + box_digit);
    draw_text(s, y0, x >> 3);
}

static void box_remove(void)
{
    int i;
    restore(CG_BOX_Y0, CG_BOX_Y1 + 1, CG_BOX_X0 >> 4, CG_BOX_X1 >> 4);
    BWAIT();
    for (i = 13 * 11; i < 176; i++) { drawn_t[i] = 0xff; brick_cell(i, 0); }
    BWAIT();
    shade_all();
}

/* once per frame: the box the game shows now (kind, countdown digit) */
static void box_update(void)
{
    int kind = cg_box_kind(g.phase, g.game_paused), dg = g.phase == CG_CONTINUE ? g.cont_n : 0;
    if (kind != box_kind) {
        if (box_kind != CG_BOX_NONE) box_remove();
        box_kind = kind; box_step = 0; box_digit = dg;
    }
    if (box_kind == CG_BOX_NONE) return;
    if (box_step <= CG_BOX_LINES) { box_part(box_step); box_step++; }
    else if (box_kind == CG_BOX_CONTINUE && dg != box_digit) { box_digit = dg; box_digit_draw(); }
}

/* life icons (MakeLives): min(lives, 5); v2: icon 15x7 with a drop shadow 2 down right on plane 6, at x 191 - 17 n,
 * y 191 (original: 16x8 at 192 - 16 n, 192). Data (make_game.py lives): a 32x9 cell, 5 colour planes, mask, shadow,
 * one long per row. The icons in place are drawn with the CPU, only when the lives change (each row shifted right by
 * x & 15 into the two words at x >> 4). v2 item 58: a new icon rises from below the screen, a lost one sinks out
 * of it (CG_LIFE_DY rows low); it alone moves, with the blitter, over a copy of the 6 planes of its place. Rising,
 * each step covers the one before; sinking, the rows it leaves are put back from the copy first. Nothing else casts a shadow into rows 191..199 but the balls, whose boxes are saved (after
 * this) and put back with all 6 planes. */
static int lives_drawn = -1, lives_dy;    /* the icons on the screen: count, rows the moving one is below its place */
static int lives_sink;                    /* the moving one is a lost icon (at index lives_drawn) */
static cg_u8 life_save[6 * 36];           /* under the moving icon: 6 planes x 9 rows x 2 words */
#define LIFE_SZ ((9 << 6) | 2)

/* the rows of the moving icon now; a sink that just ended is 9 (gone) until that is drawn */
static int life_rows(void)
{
    if (lives_sink && !g.life_move && g.lives == lives_drawn) return 9;
    return CG_LIFE_DY(g.life_move);
}

static void draw_lives(void)
{
    const cg_u8 *ic = gd(GD_ICON);
    int n, r, p, x = 191, l = g.lives < 0 ? 0 : g.lives > 5 ? 5 : g.lives;
    int sink = g.life_move < 0 || (lives_sink && !g.life_move && g.lives == lives_drawn);
    /* rising, or the rise just ended: its last row is still to be drawn */
    int rise = !sink && l && (g.life_move > 0 || (!g.life_move && lives_dy && g.lives == lives_drawn));
    int dy = rise || sink ? life_rows() : 0;
    int changed = g.lives != lives_drawn || (g.life_move < 0 && !lives_sink);
    int at = sink ? l : l - 1;   /* the moving icon's index */
    cg_u8 *d, *buf;
    if (changed && !(rise && g.lives == lives_drawn + 1 && !lives_dy && !lives_sink)) {   /* (one more: the others are there) */
        int still = rise ? l - 1 : l;   /* the icons in place */
        restore(191, 200, 7, 12);
        BWAIT();
        for (n = 0; n < still; n++, x -= 17) {
            int s = x & 15;
            cg_u8 *row = SCREEN + 191 * (cg_u32)ROWB + ((x >> 4) << 1);
            for (r = 0; r < 9; r++, row += ROWB) {   /* plane p row r = ic[9 p + r] (longs); mask = plane 5, shadow 6 */
                const cg_u32 *src = (const cg_u32 *)ic + r;
                cg_u32 m = src[45] >> s, *w = (cg_u32 *)row;
                for (p = 0; p < 5; p++, w += PLANE / 4, src += 9) *w = (*w & ~m) | ((*src >> s) & m);
                *w |= src[9] >> s;
            }
        }
    }
    n = lives_dy;   /* the rows the icon was low in the last step */
    lives_drawn = g.lives;
    lives_sink = sink && dy < 9;
    lives_dy = sink && !lives_sink ? 0 : dy;   /* gone: nothing left to move */
    if (!rise && !sink) return;
    r = n;
    for (x = 191, n = 0; n < at; n++) x -= 17;
    d = SCREEN + 191 * (cg_u32)ROWB + ((x >> 4) << 1);
    if (changed) {   /* copy what is under it: D = A */
        cg_u8 *scr = d;
        BWAIT();
        REG(BLTCON0) = 0x09f0; REG(BLTCON1) = 0; REG(BLTAFWM) = 0xffff; REG(BLTALWM) = 0xffff;
        REG(BLTAMOD) = ROWB - 4; REG(BLTDMOD) = 0;
        for (buf = life_save, p = 0; p < 6; p++, scr += PLANE, buf += 36) {
            BWAIT();
            bptr(BLTAPTH, scr); bptr(BLTDPTH, buf);
            REG(BLTSIZE) = LIFE_SZ;
        }
    } else if (sink) {   /* put back the rows it left (CPU: one or two rows) */
        BWAIT();
        for (; r < dy; r++) {
            cg_u32 *w = (cg_u32 *)(d + YROW(r));
            const cg_u32 *src = (const cg_u32 *)life_save + r;
            for (p = 0; p < 6; p++, w += PLANE / 4, src += 9) *w = *src;
        }
    }
    if (dy < 9) {   /* 9 - dy rows of the icon over the copy: D = A&B | ~A&C on planes 1..5, D = A | C on 6 */
        cg_u16 sh = (cg_u16)((x & 15) << 12), sz = (cg_u16)(((9 - dy) << 6) | 2);
        d += YROW(dy);
        buf = life_save + (dy << 2);
        BWAIT();
        REG(BLTCON0) = (cg_u16)(sh | 0x0fca); REG(BLTCON1) = sh;
        REG(BLTAFWM) = 0xffff; REG(BLTALWM) = 0xffff;
        REG(BLTAMOD) = 0; REG(BLTBMOD) = 0; REG(BLTCMOD) = 0; REG(BLTDMOD) = ROWB - 4;
        for (p = 0; p < 5; p++, d += PLANE, buf += 36) {
            BWAIT();
            bptr(BLTAPTH, ic + 180); bptr(BLTBPTH, ic + 36 * p); bptr(BLTCPTH, buf); bptr(BLTDPTH, d);
            REG(BLTSIZE) = sz;
        }
        BWAIT();
        REG(BLTCON0) = (cg_u16)(sh | 0x0bfa); REG(BLTCON1) = 0;
        bptr(BLTAPTH, ic + 216); bptr(BLTCPTH, buf); bptr(BLTDPTH, d);
        REG(BLTSIZE) = sz;
    }
}

/* ---------------------------------------------------------------- the whole screen at a level start */
static int scr_level = -1, scr_pic = -1, scr_stage = -1;
static cg_s32 hud_v[4] = {-1, -1, -1, -1};
static char hud_s[4][7];   /* characters on the screen per HUD field (0 = unknown, see draw_screen) */
static cg_u8 hud_grey;     /* v2: score, place and points are drawn grey (g.frozen, a continued game) */

static void draw_screen(void)
{
    int i;
    if (g.pic_no != scr_pic) load_pic();
    BWAIT();
    lz_unpack(gd(GD_FRAME), MEM_G_TMP, MEM_G_TMP + 5 * 8000);   /* the frame: planes 1..5, planar */
    interleave(MEM_G_TMP, SCREEN, 20, 200);                     /* to the screen, plane 6 (shadows) cleared */
    restore(6, 103, 1, 13);   /* CopyPic: the picture at x 16..223, y 6..199 (two blits: at most 1024 plane rows each) */
    restore(103, 200, 1, 13);
    draw_level_number();
    draw_bricks(1);
    pad_on = expl_on = 0;
    lives_drawn = -1;
    lives_sink = 0;
    hole_drawn = -1;
    gate_reset();
    box_kind = CG_BOX_NONE; box_step = 0;
    for (i = 0; i < 4; i++) { int k; hud_v[i] = -1; for (k = 0; k < 7; k++) hud_s[i][k] = 0; }
    scr_level = g.level_no; scr_pic = g.pic_no; scr_stage = g.stage;
}

/* key T: 1 = time measurement (red border while working, POINTS = raster lines); v2: 2 = mouse counts (POINTS = MMXXXWW
 * per second: MM frames with movement of 50, XXX the most counts in one frame, WW frames with 100+ counts, near the
 * counter's wrap at 128) */
static int show_time;

/* At most one changed field per frame: a brick hit changes points, score and hi score at once, about 20 raster lines
 * of digits in one frame; the others follow in the next frames (round robin from the field after the last one).
 * v2: at most HUD_DIGITS digits of it (a field not done stays next and is taken up again, with its newest value), and
 * none in a frame whose drawing is already HUD_LATE lines on. */
static void draw_hud(cg_s32 lines)
{
    /* points, score, hi score, place; v2 (René 2026-12-24): score on top (line 46), points below the place (138) */
    static const int BASE[4] = {HUDPOS(138, 36), HUDPOS(46, 36), HUDPOS(184, 36), HUDPOS(92, 37)};
    static int next;
    cg_s32 v[4];
    int i, n, done;
    char s[7];
    if (work_lines() >= HUD_LATE) return;
    if (g.frozen != hud_grey) {   /* v2: a continue froze the score (and so its place and points): these fields again, grey */
        int k;
        hud_grey = g.frozen; hud_v[0] = -1; hud_v[1] = -1; hud_v[3] = -1;
        for (k = 0; k < 7; k++) { hud_s[0][k] = 0; hud_s[1][k] = 0; hud_s[3][k] = 0; }
    }
    v[0] = show_time ? 0x40000000 + lines : g.points; v[1] = g.score; v[2] = g.hi_score; v[3] = g.place;
    for (n = 0, i = next; n < 4; n++, i = (i + 1) & 3) {
        if (v[i] == hud_v[i]) continue;
        if (i == 3) {
            if (v[i]) num(s, v[i], 2);
            else { s[0] = '-'; s[1] = '-'; }   /* v2: below the hall of fame: no place */
            done = font_digits(BASE[i], s, 2, hud_s[i], HUD_DIGITS, hud_grey);
        }
        else if (i == 0 && show_time) { num(s, lines, 7); done = font_digits(BASE[i], s, 7, hud_s[i], HUD_DIGITS, 0); }   /* raster lines / mouse */
        else {
#ifndef PROFILE   /* (the emulator of the tests has no beam) */
            if (i == 2) while (line() >= start_line && line() < 244) ;   /* the hi score (rows 184..193): after the beam */
#endif
            num(s, v[i], 6); s[6] = '0'; done = font_digits(BASE[i], s, 7, hud_s[i], HUD_DIGITS, i != 2 && hud_grey);
        }
        if (done) { hud_v[i] = v[i]; next = (i + 1) & 3; }
        else { hud_v[i] = -1; next = i; }   /* mixed digits on the screen: compared again whatever the value */
        return;
    }
}

/* ---------------------------------------------------------------- one frame of display update (compose of Rust) */
/* the test bench (BENCH): a border colour per section of the drawing (red = put back under the balls, magenta bricks,
 * blue restores / hole / pause / explosion, yellow save under the balls + shadows, cyan paddles, orange balls,
 * grey lives / HUD) and the beam position at the end of every section k (VPOSR:VHPOSR as one long, stamp 0 = start).
 * After the drawing the counter at $1C0 is increased and the stamps go to $1C4.., the number of balls drawn to $1F0, or
 * $40 further (the counter odd): a drawing over 68 lines ends after the frame boundary, the next one may end before
 * vbench looks again and must not overwrite it. $1F8 = 0xBE4C0002 marks the two slots (user vectors, unused);
 * port/tools/amiga/bench/vbench.cpp reads them after every frame. The colours alone cannot be measured in the vertical
 * blank (no picture lines there). Sprites and colours are not part of the drawing (update_copper, logic phase). */
#ifdef BENCH
#define NSTAMP 11
static cg_u32 bench_t[NSTAMP];
#define STAMP(k) (bench_t[k] = *(volatile cg_u32 *)(0xdff000 + VPOSR))
#define SECTION(c, k) (REG(COLOR00) = (c), STAMP(k))
/* the logic time of every frame (whole frame less the drawing, raster lines from line(); v2, for the demo bench):
 * 8 longs at $3E0 (user vectors, unused; the rubble log ends at $3DF), read by vbench at the end: marker 0xBE4C0004,
 * frames, sum of the logic, most logic, most whole frame, frames with a whole frame >= 313 lines (a frame lost),
 * logic >= 150 lines, whole >= 250 */
static void bench_logic(cg_s32 whole, cg_s32 dl)
{
    volatile cg_u32 *b = (volatile cg_u32 *)0x3e0;
    cg_u32 lg;
    if (whole < dl) whole += 313;   /* over a whole frame: the line count wrapped */
    lg = (cg_u32)(whole - dl);
    if (b[0] != 0xBE4C0004u) { b[1] = 0; b[2] = 0; b[3] = 0; b[4] = 0; b[5] = 0; b[6] = 0; b[7] = 0; b[0] = 0xBE4C0004u; }
    b[1]++;
    b[2] += lg;
    if (lg > b[3]) b[3] = lg;
    if ((cg_u32)whole > b[4]) b[4] = (cg_u32)whole;
    if (whole >= 313) b[5]++;
    if (lg >= 150) b[6]++;
    if (whole >= 250) b[7]++;
}

/* the catch-up step (game_run): $1F4 extra steps run, $1FC passes in play that overran without one (the rubble effect,
 * or right after a catch-up); counted from the first bench_publish on (marker $234) */
static void bench_catchup(int ran)
{
    if (*(volatile cg_u32 *)0x234 != 0xBE4C0006u) return;
    ++*(volatile cg_u32 *)(ran ? 0x1f4 : 0x1fc);
}

static void bench_publish(int nb)
{
    cg_u32 n = *(volatile cg_u32 *)0x1c0 + 1;
    volatile cg_u32 *o = (volatile cg_u32 *)(n & 1 ? 0x204 : 0x1c4);
    const cg_u32 *t = bench_t;
    int k;
    for (k = NSTAMP; k; k--) *o++ = *t++;   /* pointers: vbcc's index arithmetic is 32-bit */
    *o = (cg_u32)nb | ((cg_u32)start_line << 16);   /* after the stamps ($1F0 / $230): balls drawn, the start line (v2) */
    *(volatile cg_u32 *)0x1f8 = 0xBE4C0002u;
    *(volatile cg_u32 *)0x1c0 = n;
    /* the rubble effect of a cleared row (cg_row_clear): $238 = 0x10000 + its frame g.rub.h while it runs, else 0;
     * $23C frames with it; marker $234 (vbench: the rubble column of frames.csv) */
    {
        volatile cg_u32 *r = (volatile cg_u32 *)0x234;
        if (r[0] != 0xBE4C0006u) { r[2] = 0; *(volatile cg_u32 *)0x1f4 = 0; *(volatile cg_u32 *)0x1fc = 0; r[0] = 0xBE4C0006u; }
        r[1] = g.rub.on ? 0x10000u | (cg_u16)g.rub.h : 0;
        if (g.rub.on) r[2]++;
    }
}
#else
#define STAMP(k)
#define SECTION(c, k)
#endif

static int low_rows_due(void);
static void update_display(cg_s32 lines)
{
    int show = g.phase == CG_PLAY || g.phase == CG_SLIDE || (g.phase == CG_LFADE && !g.lv_slide);
    int nb = 0, i;
    BallBox *b;
    STAMP(0);
    /* v2: first put back what the balls covered (reverse order), before the bricks change */
    if (ball_st[2].on != 0) ball_back(&ball_st[2]);
    if (ball_st[1].on != 0) ball_back(&ball_st[1]);
    if (ball_st[0].on != 0) ball_back(&ball_st[0]);
    ball_st[0].on = 0; ball_st[1].on = 0; ball_st[2].on = 0;
    SECTION(0xf0f, 1);
    if (g.level_no != scr_level || g.pic_no != scr_pic || g.stage != scr_stage) draw_screen();
    else {
        if (g.bricks_dirty || BRICKS_PENDING) draw_bricks(0);
        if (rub_pend) rub_draw();
    }
    if (g.mark[0] >= 0 || mk_cell[0] >= 0 || mk_cell[1] >= 0) mark_update();   /* v2 item 71 (EASY only sets g.mark) */
#if CG_ENEMY2
    if (sc_want >= 0 || sc_cell >= 0) scaffold_update();   /* v2 enemies: the mason beetle's scaffold */
#endif
    if ((g.door_k >> 1) != gate_n || (g.door_k == CG_DOOR_OPEN) != gate_arrow) draw_gate();
    SECTION(0x00f, 2);
    /* restore the old places of paddles and explosion, then the things on the picture, then draw them anew */
    if (pad_on) paddle_restore(pad_x0);
    if (expl_on) bob_restore(expl_x0, EXPL_Y, 16);
    pad_on = expl_on = 0;
    STAMP(3);
    if (g.hole_frame >= 0 && g.hole_frame != hole_drawn && work_lines() < HOLE_LATE) draw_hole();   /* v2: else next frame */
    STAMP(4);
    STAMP(5);   /* v2: no drops (the bamboos closed), section kept for the bench */
    box_update();   /* v2: the pause / continue box */
    if (g.phase == CG_EXPLODE && g.exp_k < 18) {   /* Explosion: frame exp_k at the paddle's last place */
        expl_x0 = 32 + g.exp_x;
        expl_blit(g.exp_k, expl_x0);
        expl_on = 1;
    }
    /* before the balls: their boxes save the planes, so the icons must be up to date under them */
    if (g.lives != lives_drawn || (g.life_move < 0 && !lives_sink) || life_rows() != lives_dy) draw_lives();
    SECTION(0xff0, 6);
    /* v2: the balls' boxes saved (all before any drawing), their shadows behind the paddles; no balls while the paddle
     * leaves through the door (CG_SLIDE), as cg_render.c */
    if (g.phase == CG_PLAY) {
        ball_keep = g.rub.on || box_kind != CG_BOX_NONE;
        b = ball_st;   /* the next free one */
        if (ball_box(b, ball0_x(), CG_BALL_Y(&g), g.b.dent)) { nb = 1; b++; }
        if (g.xballs && ball_box(b, (int)(g.xb[0].x >> 8), (int)(g.xb[0].y >> 8), g.xb[0].dent)) { nb++; b++; }
        if (g.xballs > 1 && ball_box(b, (int)(g.xb[1].x >> 8), (int)(g.xb[1].y >> 8), g.xb[1].dent)) nb++;
        for (i = 0, b = ball_st; i < nb; i++, b++) {
            if (b->src == 0) ball_save(b);   /* else put back from the picture */
            b->on = 1;
        }
#ifdef BENCH
        if (nb == NBALL) ++*(volatile cg_u32 *)0x1b8;   /* the bench: frames with all three balls drawn */
#endif
        for (i = 0, b = ball_st; i < nb; i++, b++) ball_shadow_blit(b);
    }
    SECTION(0x0ff, 7);
    if (show) {
        int sl = g.phase == CG_SLIDE, x0 = sl ? g.slide_x : 32 + pad_now(), ps = g.size;
        paddle_blit(x0, ps, !sl, (g.hold || g.laser) && !sl);   /* v2: the laser's ends as the magnet's */
        pad_on = 1; pad_x0 = x0;
    }
    SECTION(0xf80, 8);
    for (i = 0, b = ball_st; i < nb; i++, b++) ball_blit(b);   /* v2: the balls in front of the paddles */
    SECTION(0x888, 9);
    draw_hud(lines);
#ifdef BENCH
    STAMP(10);
    bench_publish(nb);
#endif
}

/* v2 (René 2026-12-25, start_line): the next drawing touches picture rows 191..199 early, so it starts at WORK_LINE (after
 * the beam) rather than START_HI: a whole new screen, the door, the life icons (the same tests as update_display), a ball
 * put back or drawn below the paddle (its box with the shadow past row 190) */
static int low_rows_due(void)
{
    int i;
    if (g.level_no != scr_level || g.pic_no != scr_pic || g.stage != scr_stage) return 1;
    if ((g.door_k >> 1) != gate_n || (g.door_k == CG_DOOR_OPEN) != gate_arrow) return 1;
    if (g.lives != lives_drawn || (g.life_move < 0 && !lives_sink) || life_rows() != lives_dy) return 1;
    for (i = 0; i < NBALL; i++) if (ball_st[i].on != 0 && ball_st[i].low != 0) return 1;
    if (g.phase == CG_PLAY) {
        if (CG_BALL_Y(&g) - 1 + BALL_ROWS > 191) return 1;
        for (i = 0; i < g.xballs; i++) if ((int)(g.xb[i].y >> 8) - 1 + BALL_ROWS > 191) return 1;
    }
    return 0;
}

/* sprite 6: the laser shots (5 rows each, colour 3 = register 31; v2: CG_SHOTS of them, each slot its control words and
 * rows; shot_list ends the list after the last one in flight) */
static void shot_image(cg_u16 *s)
{
    static const cg_u16 SHOT[5] = {0x6006, 0xF00F, 0xF00F, 0xF00F, 0x6006};   /* v2 (René 2026-12-24): bolts 4 x 5 (were 3 x 4) */
    int i, k;
    for (k = 0; k < CG_SHOTS; k++, s += SHOT_SLOT) {
        s[0] = 0; s[1] = 0;
        for (i = 0; i < 5; i++) { s[2 + 2 * i] = SHOT[i]; s[3 + 2 * i] = SHOT[i]; }
    }
    s[0] = 0; s[1] = 0;
}
/* v2: the shots in flight down the screen with one sprite: oldest (highest) first, so in line order; between two
 * shots at least CG_SHOT_GAP x 6 lines (the sprite DMA needs one line after a shot's end for the next control words) */
static void shot_list(cg_u16 *s)
{
    const CgShot *t = g.shot;
    int k;
    for (k = g.shot_n; k; k--, t++, s += SHOT_SLOT) {   /* as spr_pos(s, v, h, 5): v 54..226, the end below 256 */
        /* v2 (René 2026-12-31): at screen x 2 h - 129 (the logic's bolts, cg_render.c): HSTART 2 h - 1 = (h - 1, H0 1) */
        s[0] = (cg_u16)((t->v << 8) | ((t->h - 1) & 255));
        s[1] = (cg_u16)(((t->v + 5) << 8) | 1);
    }
    s[0] = 0; s[1] = 0;   /* the end */
}
/* v2: sprite 6 as the start aim pointer of angle index k (cg_aim_dots; as cg_render.c): 16 rows from the ball's centre
 * y - 19, 16 columns from its centre x - 1 (k >= 0) or - 15 (k < 0); 2 x 2 dots in colour 3 (register 31, as the shot,
 * which never flies while the pointer is shown). Logic phase, only when k changes. */
static void aim_image(cg_u16 *s, cg_s32 k)
{
    cg_s16 dx[CG_AIM_DOTS], dy[CG_AIM_DOTS];
    cg_u16 *d = s + 2;
    int i;
    for (i = 2 * 16 + 2; i; i--) *d++ = 0;   /* 16 rows + the end words */
    cg_aim_dots(k, dx, dy);
    for (i = 0; i < CG_AIM_DOTS; i++) {
        int c = dx[i] + (k < 0 ? 14 : 0), r = 18 - dy[i];   /* the dot's left column / top row in the box */
        cg_u16 m = (cg_u16)(0xC000 >> c);
        s[2 + 2 * r] |= m; s[3 + 2 * r] |= m; s[4 + 2 * r] |= m; s[5 + 2 * r] |= m;
    }
}

/* the aim pointer's sprite at the ball (top-left x bx; sprite x 1-pixel exact: H0 in word 1) */
static void aim_place(cg_u16 *ss, cg_s32 aim, cg_s32 bx)
{
    cg_s32 hx = bx + 3 - (aim < 0 ? 15 : 1) + SPR_X0;
    SPR_SET(ss, CG_BALL_Y(&g) + 3 - 19 + 44, hx >> 1, 16);
    ss[1] |= (cg_u16)(hx & 1);
}

/* v2: falling bonus i as an attached sprite pair of copper list b (on = 0: none); the picture only when it changes */
static void fall_sprite(int b, int i, int on)
{
    cg_u16 *sb = spr_bonus[b][i][0], *sc = spr_bonus[b][i][1];
    const CgFall *f = &g.fall[i];
    cg_s32 hx;
    int pic;
    if (!on) {
        if (!spr_fall_off[b][i]) { sb[0] = 0; sb[1] = 0; sc[0] = 0; sc[1] = 0; spr_fall_off[b][i] = 1; }
        return;
    }
    spr_fall_off[b][i] = 0;
    hx = CG_FALL_X(f->h) + SPR_X0;
    pic = cg_fall_pic(f);
    if (pic != spr_bonus_k[b][i]) {
        const cg_u16 *s = GDW(GD_BONUS) + pic * (4 * CG_FALL_H);
        cg_u16 *d = sb + 2, *e = sc + 2;
        int k;
        for (k = 2 * CG_FALL_H; k; k--) *d++ = *s++;
        for (k = 2 * CG_FALL_H; k; k--) *e++ = *s++;
        spr_bonus_k[b][i] = pic;
    }
    SPR_SET(sb, f->v, hx >> 1, CG_FALL_H);
    sb[1] |= (cg_u16)(hx & 1);
    sc[0] = sb[0]; sc[1] = (cg_u16)(sb[1] | 0x80);   /* attached: the pair has 15 colours, 17..31 */
}

#if CG_ENEMY2
/* v2 enemies: a sprite off (its control words 0: no DMA); sp its buffer, off its flag */
static void foe_off(cg_u16 *sp, cg_u8 *off)
{
    if (!*off) { sp[0] = 0; sp[1] = 0; *off = 1; }
}
/* a sprite (buffer sp, what it holds *kp, its off flag *off): 16 px column group gx (0, or 1 the right part of a wide
 * one) of enemy f of type t with look `look`. The rows from the type's picture (cg_foe_pic: per column group h rows of
 * 2 words, at an even address: make_game.py checks it), only when the picture, its look or its clip change
 * (logic phase): rows above the screen cut off (the gate's peek starts above it), a ghost every other screen row empty
 * (as cg_render.c), white every pixel colour 3 (register 23 white, foe_col). Its place 1-pixel exact (H0 in word 1). */
static void foe_sprite(cg_u16 *sp, cg_s32 *kp, cg_u8 *off, const CgFoe *f, const cg_u8 *t, int gx, int look)
{
    const cg_u16 *q;
    int w = (t[0] << 8) | t[1], h = (t[2] << 8) | t[3], r0, sx, sy, odd, n;
    cg_s32 key, hx;
    sx = (f->x >> 4) - (w >> 1) + (gx ? 16 : 0); sy = (f->y >> 4) - (h >> 1);
    r0 = sy < 0 ? -sy : 0;
    if (r0 >= h || h > FOE_HMAX) { foe_off(sp, off); return; }
    odd = (sy + r0) & 1;
    key = ((cg_s32)f->type << 24) | ((cg_s32)f->pic << 16) | ((cg_s32)look << 12) | (gx << 11) | (r0 << 6) |
          (look == CG_LOOK_GHOST ? odd : 0);
    if (key != *kp) {
        cg_u16 *d = sp + 2;
        if (!(q = (const cg_u16 *)cg_foe_pic(&g, f->type, f->pic))) { foe_off(sp, off); return; }
        if (gx) q += h << 1;
        q += r0 << 1;
        n = h - r0;
        if (look == CG_LOOK_SOLID) for (; n; n--) { *d++ = *q++; *d++ = *q++; }
        else if (look == CG_LOOK_WHITE) for (; n; n--, q += 2) { cg_u16 a = (cg_u16)(q[0] | q[1]); *d++ = a; *d++ = a; }
        else for (; n; n--, q += 2, odd ^= 1) {
            if (odd) { *d++ = 0; *d++ = 0; } else { *d++ = q[0]; *d++ = q[1]; }
        }
        d[0] = 0; d[1] = 0;   /* the end words */
        *kp = key;
    }
    hx = sx + SPR_X0;
    SPR_SET(sp, sy + r0 + 44, hx >> 1, h - r0);
    sp[1] |= (cg_u16)(hx & 1);
    *off = 0;
}
/* the enemies of the step into copper list b: slot 0 on sprite 2, slot 1 on sprite 3, a wide one (more than 16 px; then
 * it is alone, cg_game.c foe_pair_ok) on both. Their colours (the first one's type; two at once are of one type) into
 * foe_col for update_colours, kept while none is out (no palette rebuild); the beetle's scaffold for the next drawing.
 * Pointers, no indices (vbcc: an index into spr_foe is a 32-bit multiplication). */
static void foe_sprites(int b)
{
    const CgFoe *f0 = &g.foe[0], *f1 = &g.foe[1];
    const cg_u8 *t0 = 0, *t1 = 0, *tc;
    cg_u16 *s0 = b ? spr_foe[1][0] : spr_foe[0][0], *s1 = b ? spr_foe[1][1] : spr_foe[0][1];
    cg_s32 *k0 = b ? &spr_foe_k[1][0] : &spr_foe_k[0][0];
    cg_u8 *o0 = b ? &spr_foe_off[1][0] : &spr_foe_off[0][0];
    int l0 = CG_LOOK_NONE, l1 = CG_LOOK_NONE, bc, bs;
    sc_want = -1;
    if (f0->on && (t0 = cg_foe_type(&g, f0->type)) != 0) {
        l0 = cg_foe_look(&g, 0, &bc, &bs);
        if (bc >= 0) { sc_want = (cg_s16)bc; sc_wstage = (cg_u8)bs; }
    }
    if (f1->on && (t1 = cg_foe_type(&g, f1->type)) != 0) {
        l1 = cg_foe_look(&g, 1, &bc, &bs);
        if (bc >= 0) { sc_want = (cg_s16)bc; sc_wstage = (cg_u8)bs; }
    }
    if (l0 != CG_LOOK_NONE && ((t0[0] << 8) | t0[1]) > 16) {
        foe_sprite(s0, k0, o0, f0, t0, 0, l0); foe_sprite(s1, k0 + 1, o0 + 1, f0, t0, 1, l0);
    } else if (l1 != CG_LOOK_NONE && ((t1[0] << 8) | t1[1]) > 16) {
        foe_sprite(s0, k0, o0, f1, t1, 0, l1); foe_sprite(s1, k0 + 1, o0 + 1, f1, t1, 1, l1);
    } else {
        if (l0 != CG_LOOK_NONE) foe_sprite(s0, k0, o0, f0, t0, 0, l0); else foe_off(s0, o0);
        if (l1 != CG_LOOK_NONE) foe_sprite(s1, k0 + 1, o0 + 1, f1, t1, 0, l1); else foe_off(s1, o0 + 1);
    }
    tc = l0 != CG_LOOK_NONE ? t0 : l1 != CG_LOOK_NONE ? t1 : 0;
    if (tc) {
        foe_col[0] = (cg_u16)((tc[18] << 8) | tc[19]);
        foe_col[1] = (cg_u16)((tc[20] << 8) | tc[21]);
        foe_col[2] = l0 == CG_LOOK_WHITE || l1 == CG_LOOK_WHITE ? 0xfff : (cg_u16)((tc[22] << 8) | tc[23]);
    }
}
#endif

/* v2: sprites and colours of the step just made into the back copper list (see "copper list and sprites"), then
 * COP1LC to it: the copper starts it at the next vertical blank (not now: no COPJMP1). Called in the logic phase after
 * cg_step. */
static void update_copper(void)
{
    int b = cop_front ^ 1;
    int sprites = (g.phase == CG_PLAY || g.phase == CG_SLIDE);   /* as update_display: shown, not in LFADE */
    cg_u16 *ss = spr_shot[b];
#if !CG_ENEMY2
    cg_u16 *se = spr_enemy[b];
#endif
    cg_s32 aim;
    cop_d = b ? COP_WORDS * 2 : 0;
    if (sprites) {
        /* (an off pair whose buffer is off already: no call, its address math alone costs ~400 cycles) */
        if (g.fall[0].type || !spr_fall_off[b][0]) fall_sprite(b, 0, g.fall[0].type);
        if (g.fall[1].type || !spr_fall_off[b][1]) fall_sprite(b, 1, g.fall[1].type);
        aim = cg_aim(&g);
        if (aim != CG_AIM_OFF) {   /* v2 start aim pointer instead of the shot */
            if (aim != spr_shot_k[b]) { aim_image(ss, aim); spr_shot_k[b] = aim; }
            aim_place(ss, aim, CG_BALL_X(&g));
        } else {
            if (spr_shot_k[b] != CG_AIM_OFF) { shot_image(ss); spr_shot_k[b] = CG_AIM_OFF; }
            shot_list(ss);
        }
#if CG_ENEMY2
        foe_sprites(b);
#else
        if (g.en_on && g.en_data_on && g.en.v) {   /* the picture only when frame / type / height change */
            cg_s32 key = ((cg_s32)g.en_data_t << 16) | ((cg_s32)(g.en.t & 0xff) << 8) | (g.en_data_f & 0xff);
            if (key != spr_enemy_k[b]) {
                const cg_u8 *t = gd(GD_ENEMY) + 2 + 32 + 128 + 20 * g.en_data_t, *te = gd(GD_ENEMY) + 2 + 32 + 128 + 20 * g.en.t;
                int hd = (t[4] << 8) | t[5], h = (te[4] << 8) | te[5], off = (t[18] << 8) | t[19], i;
                const cg_u16 *fr = (const cg_u16 *)(gd(GD_ENEMY) + off) + g.en_data_f * hd * 2;
                cg_u16 *d = se + 2;
                if (h > 64) h = 64;
                if (hd > h) hd = h;
                for (i = 2 * hd; i; i--) *d++ = *fr++;
                for (i = 2 * (h - hd) + 2; i; i--) *d++ = 0;   /* the rest of the height, then the end words */
                spr_enemy_h[b] = h;
                spr_enemy_k[b] = key;
            }
            if (spr_enemy_h[b] > 0) SPR_SET(se, g.en.v, g.en.h, spr_enemy_h[b]);
            else { se[0] = 0; se[1] = 0; }
            spr_enemy_off[b] = 0;
        } else if (!spr_enemy_off[b]) { se[0] = 0; se[1] = 0; spr_enemy_off[b] = 1; }
#endif
    } else {
        if (!spr_fall_off[b][0]) fall_sprite(b, 0, 0);
        if (!spr_fall_off[b][1]) fall_sprite(b, 1, 0);
        ss[0] = 0; ss[1] = 0;
#if CG_ENEMY2
        foe_off(spr_foe[b][0], &spr_foe_off[b][0]); foe_off(spr_foe[b][1], &spr_foe_off[b][1]);
        sc_want = -1;
#else
        se[0] = 0; se[1] = 0; spr_enemy_off[b] = 1;
#endif
    }
    update_colours();
    cop_front = b;
    REG(COP1LCH) = (cg_u16)((cg_u32)cop[b] >> 16); REG(COP1LCL) = (cg_u16)(cg_u32)cop[b];
}

/* both copper lists for the current state and the copper on the newer one at once (start of a game / level, after
 * the disk loads): set_copper restarts it (COPJMP1) */
static void copper_now(void)
{
    update_copper();
    update_copper();
    set_copper(cop[cop_front]);
}

/* ---------------------------------------------------------------- sound (Paula: SoundOn*, Soundi of game.s) */
/* The core's sound events as the original plays them: the channel is switched off, gets the sample and the period
 * and is switched on again (a new effect on a channel restarts it); Paula would loop the sample, so one frame later
 * the 2-word silence Leer is set as the next loop (as game.s at the level end). The counter (SoundcNT1-4) switches
 * the channel off after `frames` frames. The score sound loops with a changing period until period 0. */
#define AUD(c, r) (AUD0LCH + 16 * (c) + (r))
static const cg_u32 SMP[CG_SND_COUNT][2] = {   /* per CG_SND_*: byte offset in GD_SOUND (SoundFX; ClockTick is past 64 KB), length in words */
    {0, 2382},       /* BallStein */
    {4764, 1166},    /* BallHolz */
    {7096, 2512},    /* BallStock */
    {12120, 3926},   /* StockZerfall */
    {39016, 13489},  /* Harve */
    {19972, 3992},   /* Schuss */
    {36390, 1313},   /* ScoreSound */
    {27956, 4217},   /* SpritePlopp */
    {65994, 11800}};  /* ClockTick (v2: tick, tock, boom) */
static cg_u16 snd_leer[2];                  /* Leer (chip RAM: all of it) */
static cg_s16 snd_cnt[4];                   /* frames until the channel is switched off; -1 = not counted */
static cg_u8 snd_loop[4], snd_after[4];     /* the channel loops the score sound; Leer is still to be set */
static cg_u16 snd_gain[4] = {256, 256, 256, 256};   /* v2: per channel, 256 = full (the others duck while a bonus ticks) */
static cg_u16 snd_vol = 60;                 /* vol1: all four channels, every frame (Check_key) */

static void snd_off(void)
{
    int c;
    REG(DMACON) = 0x000f;
    REG(ADKCON) = 0x00ff;   /* no modulation */
    snd_leer[0] = snd_leer[1] = 0;
    for (c = 0; c < 4; c++) { REG(AUD(c, 8)) = 0; snd_cnt[c] = -1; snd_loop[c] = 0; snd_after[c] = 0; }
}

static void snd_start(int c, const cg_u8 *a, int len, int per)
{
    REG(DMACON) = (cg_u16)(1 << c);
    bptr(AUD(c, 0), a);
    REG(AUD(c, 4)) = (cg_u16)len;
    REG(AUD(c, 6)) = (cg_u16)per;
    REG(DMACON) = (cg_u16)(0x8000 | 1 << c);
}

/* once per frame after cg_step */
static void snd_frame(void)
{
    CgSound ev[CG_MAXSND];
    int i, c, n;
    for (c = 0; c < 4; c++) {
        if (snd_after[c]) { snd_after[c] = 0; bptr(AUD(c, 0), snd_leer); REG(AUD(c, 4)) = 2; }
        if (snd_cnt[c] == 0) { REG(DMACON) = (cg_u16)(1 << c); snd_cnt[c] = -1; }   /* Soundi */
        else if (snd_cnt[c] > 0) snd_cnt[c]--;
        REG(AUD(c, 8)) = (cg_u16)((snd_vol * snd_gain[c]) >> 8);
    }
    n = (int)cg_take_sounds(&g, ev, CG_MAXSND);
    if (!sound_effects) n = 0;   /* v2: EFFECTS OFF in the menu */
    for (i = 0; i < n; i++) {
        const CgSound *s = &ev[i];
        const cg_u8 *a = gd(GD_SOUND) + SMP[s->snd][0] + s->offset;
        int len = SMP[s->snd][1] - (int)(s->offset >> 1);
        c = s->chan & 3;
        if (s->looped >= 0) {   /* ScoreSound (CountIt) */
            if (s->looped == 0) { REG(DMACON) = (cg_u16)(1 << c); snd_loop[c] = 0; }
            else if (snd_loop[c]) REG(AUD(c, 6)) = (cg_u16)s->looped;
            else { snd_start(c, a, len, s->looped); snd_gain[c] = 256; snd_loop[c] = 1; snd_after[c] = 0; snd_cnt[c] = -1; }
            continue;
        }
        snd_start(c, a, len, s->period);
        snd_gain[c] = s->gain == 128 ? 256 : (cg_u16)s->gain;   /* 128 = the desktop's fanfare mix-down: Paula plays it as it is */
        REG(AUD(c, 8)) = (cg_u16)((snd_vol * snd_gain[c]) >> 8);   /* from the first frame on */
        snd_loop[c] = 0;
        snd_after[c] = 1;
        snd_cnt[c] = s->frames ? s->frames : -1;
    }
}

/* ---------------------------------------------------------------- the game loop */
/* v2 (René 2026-12-23): Space, Return and Enter, v2 (2026-12-24) also cursor up and W, are the left mouse button (held
 * while down, together with the mouse's), as the desktop's; v2 (2026-12-24) keyboard play: cursor left / right and A / D
 * the paddle keys (cg_keys). A bit per key, set on its down code, cleared on its up code (k | $80). */
static int key_button, key_pad;
static int fstop, fgo;   /* v2 frame step (cheat mode, key . / P; as cg_flow.c): the game stopped, one step due */
static void key_button_track(int k)
{
    int c = k & 0x7f, bit = 0, pad = 0;
    switch (c) {
    case 0x40: bit = 1; break;    /* Space */
    case 0x44: bit = 2; break;    /* Return */
    case 0x43: bit = 4; break;    /* Enter */
    case 0x4c: bit = 8; break;    /* cursor up */
    case 0x11: bit = 16; break;   /* W */
    case 0x4f: pad = 1; break;    /* cursor left */
    case 0x20: pad = 2; break;    /* A */
    case 0x4e: pad = 4; break;    /* cursor right */
    case 0x22: pad = 8; break;    /* D */
    }
    if (k & 0x80) { key_button &= ~bit; key_pad &= ~pad; }
    else { key_button |= bit; key_pad |= pad; }
}

/* raw key codes (Amiga keyboard positions) -> the game keys of the ports (port/core/cg_flow.c) */
static void game_key(int k)
{
    if (k != 0x45 && cg_box_key(&g)) return;   /* v2: any key but Esc ends the pause / continues, nothing else */
    /* v2 (René 2026-12-24): the test keys only in cheat mode (C), as cg_flow.c; lose a life moved from D to B */
    switch (k) {
    case 0x45: case 0x19: case 0x33: case 0x21: case 0x14:
    case 0x0b: case 0x0c: case 0x4a: case 0x5e: break;   /* Esc P C S T, the volume keys: always */
    case 0x39: if (g.cheat == 0 || g.demo != 0) return; break;   /* . (frame step): cheat mode, not the demo */
    default: if (!g.cheat) return;
    }
    switch (k) {
    case 0x45: cg_key(&g, CG_KEY_QUIT); fstop = 0; break;   /* Esc: v2 pause with "ESC TO QUIT", again: end the game */
    case 0x19:   /* P: v2 the pause (was Space; Space, Return, Enter: the button, key_button); stopped: runs again */
        if (fstop != 0) { fstop = 0; fgo = 0; }
        else cg_key(&g, CG_KEY_PAUSE);
        break;
    case 0x39:   /* .: v2 frame step (René 2026-12-31): stops the game, then each . is one step */
        if (fstop == 0) fstop = 1;
        else fgo = 1;
        break;
    case 0x33: cg_key(&g, CG_KEY_CHEAT); break;       /* C */
    case 0x32: cg_key(&g, CG_KEY_NEXTLEVEL); break;   /* X */
    case 0x15: case 0x31: cg_key(&g, CG_KEY_PREVLEVEL); break;   /* Y / Z (QWERTZ) */
    case 0x35: cg_key(&g, CG_KEY_LOSELIFE); break;    /* B (v2; was D, now the paddle) */
    case 0x12: cg_key(&g, CG_KEY_ENLARGE); break;     /* E */
    case 0x36: cg_key(&g, CG_KEY_NORMAL); break;      /* N */
    case 0x0a: cg_key(&g, CG_KEY_SIZE0); break;       /* 0 */
    case 0x01: case 0x02: case 0x03: case 0x04: case 0x05: cg_key(&g, CG_KEY_SIZE0 + k); break;   /* 1..5 */
    case 0x28: cg_key(&g, CG_KEY_DOOR); break;        /* L */
    case 0x27: cg_key(&g, CG_KEY_ENEMY); break;       /* K */
    case 0x37: cg_key(&g, CG_KEY_MAGNET); break;      /* M: v2, cheat mode: the hold bonus */
    case 0x23: cg_key(&g, CG_KEY_LASER); break;       /* F: v2, cheat mode: the laser bonus (fire) */
    case 0x18: cg_key(&g, CG_KEY_BALLS); break;       /* O: v2, cheat mode: three balls (was the second paddle) */
    case 0x25: cg_key(&g, CG_KEY_HISCORE); break;     /* H: v2, cheat mode: the score makes a place in the hall of fame */
    case 0x21: cg_key(&g, CG_KEY_SOUND); break;       /* S */
    case 0x13: cg_key(&g, CG_KEY_RESTART); break;     /* R */
    case 0x14: show_time = show_time == 2 ? 0 : show_time + 1; break;   /* T: off / time / mouse (not in the original) */
    case 0x0c: case 0x5e: if (snd_vol <= 63) snd_vol++; break;   /* = / keypad +, - / keypad -: volume (vol1, 0..64; */
    case 0x0b: case 0x4a: if (snd_vol > 0) snd_vol--; break;      /* v2: was cursor right / left, now the paddle) */
    }
}

/* reset what is cached about the screen (a new game: the screen and the copper list are built anew) */
static void reset_display(void)
{
    int i;
    scr_level = scr_pic = scr_stage = -1;
    bg_abort(); bg_pic = 0;
    for (i = 0; i < 8; i++) pal_keys[0][i] = pal_keys[1][i] = -1;
}

static void game_init(const CgOptions *o, const cg_s32 *hiscores)
{
    int i;
    {   int r, c, k = 0;
        for (r = 0; r < 16; r++) for (c = 0; c < 11; c++, k++) { cell_r[k] = (cg_u8)r; cell_c[k] = (cg_u8)c; } }
    for (i = 0; i < CG_STAGES; i++) assets.stages[i] = STAGEBUF;   /* only the chosen stage is loaded */
    assets.bahn = gd(GD_BAHN);
    assets.enemy = gd(GD_ENEMY);
    assets.demo = gd(GD_DEMO);
    assets.hiscore = hiscores ? hiscores : (const cg_s32 *)gd(GD_HISCORE);
    cg_init(&g, &assets, o);
    snd_off();
    reset_display();
    build_copper();
    /* blitter nasty off in the game (René's measuring task, 2027-01-01): the CPU prepares the next blit while one runs.
     * Bench, drawing with three balls: -2 lines a frame (only off for the copies: -0.7). On again at the end (game_run) */
    REG(DMACON) = 0x0400;
    row_build();
    bob_build();
    rub_init();
    draw_screen();
    update_display(0);
}

#ifdef PROFILE   /* port/amiga/test/profile_game.py: PROFILE frames, the paddle under the ball, launch at frame 26 (after the start fade in) */
#ifdef PROFILE_BALLS
static void force_balls(void);
#endif
void game_profile(void)
{
    CgOptions o;
    int i;
    for (i = 0; i < GD_COUNT; i++) gdp[i] = GDATA + ((const cg_u32 *)GDATA)[2 * i];
    o.stage = 'A'; o.level = 1; o.pic = 1; o.cheat = 0; o.demo = 0; o.seed = 0x12345678u; o.difficulty = CG_DIFF_NORMAL; o.bonus_s = 0;
#ifdef PROFILE_HARD
    o.difficulty = CG_DIFF_HARD;
#endif
    game_init(&o, 0);
    for (i = 0; i < PROFILE; i++) {
        *(volatile cg_u32 *)0x100 = (cg_u32)i;   /* frame number for the profiler (cycles per frame) */
        *(volatile cg_u32 *)0x108 = (cg_u32)&g;  /* the game state, for tests (brick grid) */
#if defined(PROFILE_LOSE)   /* from this frame on the paddle stays at the left edge: game over, restart (tests) */
        cg_pointer(&g, (i < PROFILE_LOSE ? CG_BALL_X(&g) + 4 : 0) * CG_FIX);
#elif defined(PROFILE_DOOR)   /* at this frame the door opens and the paddle goes right: gate, slide-out (tests) */
        if (i == PROFILE_DOOR) cg_key(&g, CG_KEY_DOOR);
        cg_pointer(&g, (i < PROFILE_DOOR ? CG_BALL_X(&g) + 4 : 400) * CG_FIX);
#else
        cg_pointer(&g, (CG_BALL_X(&g) + 4) * CG_FIX);
#endif
#ifdef PROFILE_LASER   /* the laser on, the button held after the launch (as the bench's LASER=1) */
        if (g.phase == CG_PLAY) g.laser = 1;
        cg_button(&g, (i >= 26 && i < 28) || (i > 28 && !g.kept && !g.pending_next));
#else
        cg_button(&g, i >= 26 && i < 28);
#endif
        cg_step(&g);
#ifdef PROFILE_BALLS
        force_balls();
#endif
        snd_frame();
        *(volatile cg_u32 *)0x104 = (cg_u32)g.phase;
        update_display(0);
        update_copper();
    }
}
#endif

/* code review L20: the game block's entries against their lengths, once after the load (gamedata.h): the fixed sizes,
 * the copper events (at most the 80 slots of ev_val, registers below 32, the 12 magnet / laser colours after them),
 * the cycle lists, the explosion's table, the enemy table (as cg_flow_init does it on the other platforms), the
 * samples of SMP. Loading-time code: the multiplications do not matter. */
static int game_data_ok(void)
{
    static const cg_u32 min[GD_COUNT] = {
        0, CG_PICS * 64, 64, 0, 8, (CG_CRACK_TILE + CG_CRACK_PATS * CG_CRACK_STAGES) * 80, 14 * 80, 6 * 7 * 48, 59 * 10, 0, 1,   /* .. bahn */
        0, 400, ((CG_BONUS_LAST - 8) * 5 + 3) * 2 * 16 * 4, 7 * 36, 108, 11 * 5 * 42, 6 * 5 * 48, 190 };      /* enemy .. demo */
    const cg_u16 *e = GDW(GD_EVENTS), *c = GDW(GD_CYCLE), *x = GDW(GD_EXPL);
    cg_u32 n, i;
    if (!block_sizes_ok(GDATA, min, GD_COUNT)) return 0;
    if (block_len(GDATA, GD_EVENTS) < 2) return 0;
    n = e[0];
    if (n > 80 || block_len(GDATA, GD_EVENTS) < 2 + 8 * n + 24) return 0;
    for (i = 0; i < n; i++) if (e[2 + 4 * i] >= 32) return 0;
    if (block_len(GDATA, GD_CYCLE) < 8 + 2 * ((cg_u32)c[0] + c[2]) || c[1] >= c[0] || c[3] >= c[2]) return 0;
    for (i = 0; i < 18; i++, x += 3)   /* first row, rows, data offset; 6 x rows x 6 bytes */
        if (x[0] + x[1] > 16 || 108 + (cg_u32)x[2] + 36 * (cg_u32)x[1] > block_len(GDATA, GD_EXPL) ||
            (cg_u32)x[2] + 36 * (cg_u32)x[1] > EXPL_BYTES) return 0;   /* (and into BobData) */
    for (i = 0; i < CG_SND_COUNT; i++) if (SMP[i][0] + 2 * SMP[i][1] > block_len(GDATA, GD_SOUND)) return 0;
    return cg_enemy_ok(gd(GD_ENEMY), block_len(GDATA, GD_ENEMY));
}

/* the game block and the chosen stage file from disk (at the start) */
static void game_load(int stage)
{
    static const long stage_disk[] = STAGE_DISK;
    music_gone();   /* the screen covers the music player */
    disk_check(load_block(GDATA, GAME_DISK, gdp, GD_COUNT));
    data_check(game_data_ok());
    disk_check(load_packed(STAGEBUF, stage_disk[stage]));
}


#ifdef BENCH
/* the test bench (make amiga-bench): the paddle steered as the catch script of the headless test
 * (port/core/test/headless.c): under the ball with a changing offset, under a falling bonus while the ball is high or
 * the bonus is about to be caught; a click at frame 26 (after the start fade in) and every 300 frames (launch, release a held ball) */
#ifdef BENCH_AIM
/* v2 item 71 (AIM=1 / 2): the ball waits for ever; the paddle sweeps 1 px per frame over the field 300 of 400 frames
 * and stands still 100 (the trace's result kept while nothing changes); the movement keeps the auto launch away */
static void bench_input(cg_s32 f)
{
    static int ax = 60, ad = 1, c400;
    if (c400 < 300) { ax += ad; if (ax <= 50 || ax >= 190) ad = -ad; }
    if (++c400 == 400) c400 = 0;
    cg_pointer(&g, ax * CG_FIX);
}
#else
static void bench_input(cg_s32 f)
{
    static const signed char TAB2[6] = {19, 18, 17, 16, 15, 15}, OFF[5] = {0, 4, -4, 8, -8};
    const CgFall *fl = g.fall[1].type && (!g.fall[0].type || g.fall[1].v > g.fall[0].v) ? &g.fall[1] : &g.fall[0];   /* the lower coin */
    static int c250, ph, c300;   /* f % 250 / 250 % 5 / f % 300 without a division (vbcc: 32-bit helper calls) */
    cg_s32 t;
    if (fl->type && (CG_BALL_Y(&g) < 107 || (fl->v > 190 && CG_BALL_Y(&g) < 152))) t = 2 * (fl->h - 74) - TAB2[g.size];
    else t = CG_BALL_X(&g) - 42 + OFF[ph];
    cg_pointer(&g, (t + 46) * CG_FIX);
    if (f == 26 || (f >= 300 && c300 == 0)) cg_button(&g, 1);
    if (f == 28 || (f >= 302 && c300 == 2)) cg_button(&g, 0);
#ifdef BENCH_LASER
    /* the button held: the laser fires as fast as it may; let go when the level is cleared (it waits for that) */
    if (g.pending_next) { if (g.btn) cg_button(&g, 0); }
    else if (f > 28 && !g.kept && !g.btn) cg_button(&g, 1);
#endif
    if (++c250 == 250) { c250 = 0; ph = ph == 4 ? 0 : ph + 1; }
    if (++c300 == 300) c300 = 0;
}
#endif
#endif

#if defined(BENCH) || defined(THREEBALL) || defined(PROFILE_BALLS)
/* test load (bench, THREEBALL=1 build): three balls whenever ball 1 flies high (the worst case of the drawing), with
 * the core's test key (as bonus 16: add_balls, in cheat mode just for the call). After cg_step, before the drawing. */
static void force_balls(void)
{
    if (g.phase == CG_PLAY && g.xballs < CG_XBALLS && !g.kept && !g.held && !g.game_paused && CG_BALL_Y(&g) < 107) {
        cg_u8 c = g.cheat;
        g.cheat = 1;
        cg_key(&g, CG_KEY_BALLS);
        g.cheat = c;
    }
}
#endif

#ifdef BENCH_ENEMY
/* the enemy bench: counters for vbench: $1A8 marker, $1AC frames with two enemies out, $1B0 frames with a wide one,
 * $1B4 the scaffold's drawings (scaffold_paint). After cg_step. */
static void bench_enemy(void)
{
    volatile cg_u32 *c = (volatile cg_u32 *)0x1a8;
    int i, n = 0, wide = 0;
    c[0] = 0xBE4C0007u;
    for (i = 0; i < CG_FOE_N; i++)
        if (g.foe[i].on) {
            const cg_u8 *t = cg_foe_type(&g, g.foe[i].type);
            n++;
            if (t && ((t[0] << 8) | t[1]) > 16) wide = 1;
        }
    if (n == 2) c[1]++;
    if (wide) c[2]++;
}
#endif

#ifdef BENCH_LASER
/* the laser bench: the laser always on in play (another bonus caught ends it), counters for vbench: $1A8 marker, $1AC
 * shots fired, $1B0 / $1B4 frames with 2 / 3 shots in flight. After cg_step. */
static void bench_laser(void)
{
    volatile cg_u32 *c = (volatile cg_u32 *)0x1a8;
    if (g.phase == CG_PLAY && !g.game_paused) { g.laser = 1; g.las_heat = 0; }   /* cold: nonstop fire at the full rate */
    c[0] = 0xBE4C0005u;
    if (g.shot_t == 0) c[1]++;
    if (g.shot_n == 2) c[2]++;
    if (g.shot_n == 3) c[3]++;
}
#endif

#ifdef BENCH
/* micro benchmark (frames 100..107, one item per frame from line 245 before the drawing, so that every item runs in
 * the border without bitplane DMA): colour clocks (227 per line) of 5 calls each of: nothing (the loop and the
 * measurement), BWAIT alone, one blit of 1 word (clear6), a restore of 8 rows x 4 words (all planes), a paddle blit
 * (with its shadow), update_colours (no palette change), cycle_values, the score field of the HUD with +10 points.
 * Results as longs at $180 (user vectors, unused), read by vbench: [0] = 0xBE4C0001 (marker), [1..8] the clocks. */
static cg_u32 bench_now(void)
{
    cg_u16 v1, h, v2;
    do { v1 = REG(VPOSR); h = REG(VHPOSR); v2 = REG(VPOSR); } while ((v1 ^ v2) & 1);
    cg_u32 l = (cg_u32)(((v1 & 1) << 8) | (h >> 8));
    return (l << 8) - (l << 5) + l + l + l + (h & 0xff);   /* l * 227 without a multiplication */
}
static void bench_micro(int k)
{
    volatile cg_u32 *res = (volatile cg_u32 *)0x180;
    cg_u32 t;
    int i;
    char s[7];
    BWAIT();
    t = bench_now();
    switch (k) {
    case 0: for (i = 0; i < 5; i++) ; break;
    case 1: for (i = 0; i < 5; i++) BWAIT(); break;
    case 2: for (i = 0; i < 5; i++) clear6(200, 201, 2, 2); BWAIT(); break;
    case 3: for (i = 0; i < 5; i++) restore(PAD_Y, PAD_Y + 8, 5, 8); BWAIT(); break;
    case 4: for (i = 0; i < 5; i++) paddle_blit(100, 4, 1, 0); BWAIT(); break;
    case 5: for (i = 0; i < 5; i++) update_colours(); break;
    case 6: for (i = 0; i < 5; i++) cycle_values(); break;
    case 7:   /* as draw_hud for the score field; drawn again right after (hud_v / hud_s unknown) */
        for (i = 0; i < 5; i++) { num(s, g.score + 1 + i, 6); s[6] = '0'; font_digits(HUDPOS(138, 36), s, 7, hud_s[1], 7, 0); }
        for (i = 0; i < 7; i++) hud_s[1][i] = 0;
        hud_v[1] = -1;
        break;
    }
    res[1 + k] = bench_now() - t;
    /* the paddles of item 4 are on the screen: the picture back under them (else a stale paddle stayed at x 100 until
     * the bench's paddle passed over it; seen 2026-12-28 with a paddle jumping to the far side) */
    if (k == 4) paddle_restore(100);
    if (k == 7) res[0] = 0xBE4C0001u;
}
#endif

/* the bench: the parts of the logic phase (game_run): the beam position (VPOSR:VHPOSR) at the start and after the input,
 * the catch-up step, cg_step, rub_lists + the bench's test load, sound + background load, copper (colours, sprites), as
 * 7 longs at $118, $134 the phase, $136 g.rub.on; $110 marker 0xBE4C0009, $114 counter (vbench: logic.csv, "parts of the
 * logic"). Only raw stamps here: their own time counts as logic. Collected in lstamp and copied when complete: the next
 * logic phase can start before the frame ends, where vbench reads them */
#ifdef BENCH
static cg_u32 lstamp[7];
#define LSTAMP(k) (lstamp[k] = *(volatile cg_u32 *)(0xdff000 + VPOSR))
static void bench_parts(void)
{
    const cg_u32 *s = lstamp;
    volatile cg_u32 *d = (volatile cg_u32 *)0x118;
    cg_u16 i;
    for (i = 0; i < 7; i++) *d++ = *s++;
    *(volatile cg_u16 *)0x134 = (cg_u16)g.phase;
    *(volatile cg_u16 *)0x136 = (cg_u16)g.rub.on;
    if (*(volatile cg_u32 *)0x110 != 0xBE4C0009u) { *(volatile cg_u32 *)0x114 = 0; *(volatile cg_u32 *)0x110 = 0xBE4C0009u; }
    ++*(volatile cg_u32 *)0x114;
}
#else
#define LSTAMP(k)
#endif

int game_run(const CgOptions *o, const cg_s32 *hiscores, cg_s32 *score, cg_s32 *hi_level)
{
#ifdef BENCH
    cg_s32 bench_f = 0;
    show_time = 1;   /* the time measurement on from the start */
#endif
    cg_s32 lines = 0, maxl = 0, maxd = 0, shown = 0, nframes = 0;
    int oldx, btn, btn2, res, finished, pending = 0;
    int last_catch = 0;
#ifndef BENCH
    int mmov = 0, mmax = 0, mfix = 0;   /* v2: key T mode 2 statistics of the mouse counts */
#endif
    {   unsigned st = (unsigned char)(o->stage - 'A');
        game_load(st >= CG_STAGES ? CG_STAGES - 1 : (int)st); }
    game_init(o, hiscores);
    wait_line(WORK_LINE);
    copper_now();
    oldx = REG(JOY0DAT) & 0xff;
    key_button = 0;   /* v2: no key held from the screen before */
    key_pad = 0;
    fstop = 0; fgo = 0;
    btn = mouse_left(); btn2 = mouse_right();
    if (btn) cg_button(&g, 1);
    /* v2 (René 2026-12-09): first the screen of the last step, then input and logic for the next one. One display
     * buffer: everything that is drawn has the whole time without picture (line 245 to the top of the next picture,
     * about 112 lines) and cannot race the beam (the balls flickered with two balls when the logic came first); the
     * logic then runs while the beam shows the picture. Costs one frame (20 ms) of input latency, as double
     * buffering would; v2: the mouse is read before the drawing, so the paddle has it back (pad_now). TIME (key T): red while drawing, green during the logic; POINTS = the most lines of the last
     * second: drawing * 1000 + whole frame (e.g. 0045130: drawing 45 lines, everything 130 lines). */
    for (;;) {
        int b, k, start, end, dl = 0, nf, catchup;
#ifndef BENCH
        int x, b2, dx2 = 0;
#endif
        /* v2 (René 2026-12-24): the catch-up step. A pass that overran the frame (wait_frame > 1: the picture was shown
         * twice) is followed by two steps instead of one, so the game keeps its 50 Hz time (before: it slowed down for
         * that frame); at most one extra step per pass, in play only, not while the rubble effect runs (rub_lists makes
         * one set of draw lists per step, for one drawing), and not in the pass right after one: the extra step's logic
         * (~120 lines) made the next pass overrun too, a chain at 25 Hz (bench: frames lost 154 -> 421; with this rule
         * 146, about half of them caught up) */
        nf = wait_frame(start_line);
        catchup = nf > 1 && g.phase == CG_PLAY && !g.rub.on && !last_catch;
        last_catch = catchup;
        start = start_line;
#ifdef BENCH
        if (nf > 1 && !catchup && g.phase == CG_PLAY) bench_catchup(0);
#endif
#ifdef BENCH
        if (bench_f >= 100 && bench_f < 108) bench_micro((int)(bench_f - 100));
#endif
#ifndef BENCH
        x = REG(JOY0DAT) & 0xff;   /* v2: before the drawing, so the paddle is drawn at it (pad_now) */
        {   int dx = (x - oldx) & 0xff; if (dx >= 128) dx -= 256; oldx = x;
            /* the 8-bit counter cannot tell +140 counts in a frame from -116 (vAmiga adds the host's movement at once,
             * after macOS's acceleration); guessing from the last frame flipped real fast turns at the edge (René
             * 2026-12-21), so a reading of 100+ counts is only counted (key T mode 2: WW) */
            if (dx >= 100 || dx <= -100) mfix++;
            if (dx) {
                if (catchup) { dx2 = dx >> 1; cg_pointer_rel(&g, (dx - dx2) * (CG_FIX / 2)); }   /* the rest before the 2nd step */
                else cg_pointer_rel(&g, dx * (CG_FIX / 2));   /* 2 mouse counts = 1 paddle pixel (MouseHandler) */
                mmov++;
                if (dx < 0) dx = -dx;
                if (dx > mmax) mmax = dx;
            } }
        {   cg_s32 aim = cg_aim(&g);   /* the aim pointer of the list starting at the next vertical blank: at the ball */
            if (aim != CG_AIM_OFF && aim == spr_shot_k[cop_front]) aim_place(spr_shot[cop_front], aim, ball0_x()); }
#endif
        if (pending) {
            if (show_time == 1) REG(COLOR00) = 0xf00;   /* TIME: red while drawing */
#ifdef RUBBLE
            rub_timed(shown);
#else
            update_display(shown);
#endif
            dl = line() - start;
            if (dl < 0) dl += 313;
        }
        if (show_time == 1) REG(COLOR00) = 0x0f0;   /* TIME: green during the logic */
        LSTAMP(0);
        while ((k = read_key()) >= 0) { key_button_track(k); if (!(k & 0x80)) game_key(k); }
#ifdef BENCH
#ifdef BENCH_DEMO
        bench_f++;   /* the demo bench: the demo steers itself (a click would end it) */
#else
        bench_input(bench_f++);   /* the test bench: no mouse, the program steers */
#endif
#else
        b = mouse_left() || key_button; b2 = mouse_right();   /* v2: Space / Return / Enter as the left button */
        if (b != btn) { cg_button(&g, b); btn = b; }
        cg_keys(&g, ((key_pad & 3) ? CG_KEYS_LEFT : 0) | ((key_pad & 12) ? CG_KEYS_RIGHT : 0));   /* v2 keyboard play */
        if (g.demo && b2 && !btn2) { cg_button(&g, 1); cg_button(&g, 0); }   /* demo: any mouse button ends it */
        btn2 = b2;
#endif
#ifndef BENCH
        if (fstop != 0) {   /* v2 frame step: no step, no sound, no drawing until key . asks for one */
            if (fgo == 0) { pending = 0; continue; }
            fgo = 0; catchup = 0;
        }
#endif
        LSTAMP(1);
        LSTAMP(2);
#ifdef RUBBLE
        rub_logic();
        LSTAMP(3);
#else
        if (catchup) {   /* the extra step (the rubble may start in it: rub_lists sets it up for the next one) */
            cg_step(&g);
            rub_lists();
#ifndef BENCH
            if (dx2) cg_pointer_rel(&g, dx2 * (CG_FIX / 2));
#endif
#ifdef BENCH
            bench_catchup(1);
#endif
            LSTAMP(2);
        }
        cg_step(&g);
        LSTAMP(3);
        rub_lists();   /* v2 item 39 */
#endif
#if defined(BENCH) || defined(THREEBALL)
        if (!g.demo) force_balls();
#endif
#ifdef BENCH_LASER
        bench_laser();
#endif
#ifdef BENCH_ENEMY
        bench_enemy();
#endif
        LSTAMP(4);
        snd_frame();
        if (g.phase == CG_PDOWN && !bg_pic) bg_begin(CG_NEXT_PIC(g.pic_no));  /* the next level's picture (cg_game.c apply_level_change) */
        if (bg_pic) bg_poll();
        res = cg_result(&g, score, &finished, hi_level);
        if (res != CG_END_NONE) break;
        LSTAMP(5);
        update_copper();   /* v2: colours + sprites of this step into the back list, shown from the next frame on */
        LSTAMP(6);
#ifdef BENCH
        bench_parts();
#endif
        pending = 1;       /* the bitplanes: drawn at the start of the next frame */
        start_line = low_rows_due() ? WORK_LINE : START_HI;   /* v2: where the next drawing starts */
#ifdef BENCH
        if (bench_f >= 100 && bench_f < 108) start_line = WORK_LINE;   /* the micro benchmark: in the border */
#endif
        end = line();
        if (show_time) REG(COLOR00) = st[0];   /* also in mode 2: T may switch from 1 during this frame */
        lines = end - start;
        if (lines < 0) lines += 313;
        if (lines > maxl) maxl = lines;
        if (dl > maxd) maxd = dl;
#ifdef BENCH
        if (pending && dl >= 0) bench_logic(lines, dl);
#endif
#ifdef RUBBLE
        if (g.rub.on && nframes == 49) nframes = 48;   /* no new time in the HUD during the effect: it would count as drawing */
#endif
        if (++nframes == 50) {
            shown = maxd * 1000 + maxl; maxl = maxd = 0; nframes = 0;
#ifndef BENCH
            if (show_time == 2) shown = (cg_s32)(mmov > 99 ? 99 : mmov) * 100000 + mmax * 100 + (mfix > 99 ? 99 : mfix);   /* key T: mouse */
            mmov = 0; mmax = 0; mfix = 0;
#endif
        }
    }
    snd_off();
    REG(DMACON) = 0x8400;   /* blitter nasty on again, as the other screens have it */
    return res;
}
