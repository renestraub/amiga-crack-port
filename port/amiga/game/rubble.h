/* Item 39: the falling rubble of a cleared row on the Amiga (included by game.c; the pieces and the halt: cg_game.c CgRubble, the same
 * picture: cg_render.c draw_rubble). After each step the logic phase makes the list of copies (rub_lists), the drawing only
 * runs it (rub_draw, ../rubble.s): the CPU copies whole words, the pieces (CG_RUB_WIDE: 16 x 4) stand at word columns (a piece with the
 * blitter: 10 small blits, about 10 lines). Only the rows a piece has left are put back from the picture. The pieces are opaque; plane 6 (the shadows)
 * stays, so they are shaded under the bricks. */
void rub_list(const cg_u16 *list);
void rub_cell(const cg_u16 *tile, cg_u8 *screen);
extern const cg_u16 rub_code[8];

typedef struct { cg_s16 y, n; cg_u16 x; const cg_u8 *tile; } RubOld;   /* on the screen: first row, rows; screen byte, the piece's tile */
typedef struct {
    cg_u16 ops[8 * 15 + 1];             /* at most 8 pieces move (4 of 11 columns): 2 restores and 1 draw of 5 words each */
    cg_u16 buf[2][40];                  /* the next pictures of the changed bricks */
    cg_u16 keep[8];                     /* the pixels a cracked brick keeps: where crack tile 11 is as 7 */
    RubOld old[CG_RUB_N];
} RubWork;
#define RUB ((RubWork *)MEM_G_RUB)
static cg_s16 rub_seen;                 /* the frame of the effect (g.rub.h) the lists were made for */
static int rub_pend, rub_ncell, rub_cellc[2], rub_nshade, rub_shade[2];

static cg_u16 rub_row11(void) { cg_u16 r = g.rub.row; return (cg_u16)((r << 3) + (r << 1) + r); }
static const cg_u8 *rub_tile(int c) { cg_u16 t = g.rub.tile[c]; return gd(GD_TILES) + (cg_u16)((t << 6) + (t << 4)); }

static void rub_init(void)
{
    const cg_u16 *a = GDW(GD_TILES) + 7 * 40, *k = GDW(GD_TILES) + 11 * 40;
    int i;
    for (i = 0; i < 8; i++, a++, k++)
        RUB->keep[i] = (cg_u16)~((a[0] ^ k[0]) | (a[8] ^ k[8]) | (a[16] ^ k[16]) | (a[24] ^ k[24]) | (a[32] ^ k[32]));
    rub_pend = 0;
}
static void rub_compose(int b, int c, int state)
{
    const cg_u16 *t = (const cg_u16 *)rub_tile(c), *m;
    cg_u16 *d = RUB->buf[b];
    cg_s16 p, y;
    if (state == CG_RUB_WHITE) {   /* colour 1 without the light edge (top row, left column) */
        *d++ = *t++;
        for (y = 7; y; y--) *d++ = (cg_u16)(*t++ | 0x7fff);
        for (p = 4; p; p--) {
            *d++ = *t++;
            for (y = 7; y; y--) *d++ = (cg_u16)(*t++ & 0x8000);
        }
    } else
        for (p = 5; p; p--)
            for (y = 8, m = RUB->keep; y; y--) *d++ = (cg_u16)(*t++ & *m++);
}
void rub_pieces(const CgPiece *p, RubOld *e, cg_u16 *o);   /* rubble.s: the list of the pieces; it relies on these sizes: */
typedef char rub_size_check[sizeof(CgPiece) == 10 && sizeof(RubOld) == 10 && CG_RUB_WIDE && CG_RUB_N == 22 ? 1 : -1];
/* logic phase, after cg_step: a new frame of the effect -> the lists of the next drawing */
static void rub_lists(void)
{
    int i;
    if (g.rub.on && g.rub.h == 0) {   /* the step of the hit */
        RubOld *e = RUB->old;
        rub_seen = 0;
        for (i = CG_RUB_N; i; i--, e++) { e->y = 0; e->n = 0; }
        return;
    }
    if (g.rub.h == rub_seen) return;
    rub_seen = g.rub.h;
    rub_ncell = rub_nshade = 0;
    for (i = 0; i < g.rub.nchg; i++) {
        int c = g.rub.chg[i], st = g.rub.st[c];
        if (st != CG_RUB_GONE) { rub_compose(rub_ncell, c, st); rub_cellc[rub_ncell++] = c; }
        else {   /* broken: its pieces are on the screen already, as the brick */
            int z = rub_row11() + c, k;
            const cg_u8 *t = rub_tile(c);
            const CgPiece *p = g.rub.p + (c << 1);
            RubOld *e = RUB->old + (c << 1);
            drawn_t[z] = 0; drawn_k[z] = 0;
            rub_shade[rub_nshade++] = z;
            for (k = 0; k < CG_RUB_PER; k++, p++, e++) {
                e->y = p->top; e->n = p->n; e->x = (cg_u16)(4 + c + c);
                e->tile = t + (CG_RUB_UP(k) ? 0 : 8);
            }
        }
    }
#ifdef RUBCHECK
#include "rub_check.h"
#else
    rub_pieces(g.rub.p, RUB->old, RUB->ops);
#endif
    rub_pend = 1;
}
static void rub_draw(void)
{
    cg_u8 *d = SCREEN + (7 * ROWB + 4) + ((cg_u32)g.rub.row << 11) - ((cg_u32)g.rub.row << 7);   /* 8 rows of ROWB a cell */
    int i;
    BWAIT();
    for (i = 0; i < rub_ncell; i++) rub_cell(RUB->buf[i], d + (rub_cellc[i] << 1));
    for (i = 0; i < rub_nshade; i++) shade_around(rub_shade[i]);
    rub_list(RUB->ops);
    rub_pend = 0;
}

#ifdef RUBBLE
/* the bench of the effect (RUBBLE=1 make amiga-bench): every RUB_EVERY frames with two balls row RUB_ROW, full, is cleared from brick
 * RUB_HIT; alternately above an open field (the most drawing) and above the level's own bricks. Afterwards the bricks are as before.
 * The log for vbench: $240 marker, $244 runs, $248.. per frame of the effect: pieces moved << 24 | in the air << 16 | the most colour clocks
 * of the drawing (over all runs), $348 the most of the logic (cg_step + rub_lists), $34C frame of the effect (0 = none),
 * $360.. per frame the most clocks of the logic (words) */
#define RUB_ROW 2
#define RUB_HIT 6
#define RUB_EVERY 500
static cg_u32 bench_now(void);
static void update_display(cg_s32 lines);
static int rub_wait, rub_open;          /* rub_wait: frames; RUB_EVERY + 1 = the scene stands, + 2 = the effect runs */
static cg_u8 rub_keepz[176];
static cg_s32 rub_clocks(cg_s32 t)
{
    t = (cg_s32)bench_now() - t;
    if (t < 0) t += 313 * 227L;
    return t > 0xffff ? 0xffff : t;
}
static void rub_timed(cg_s32 shown)     /* in place of update_display */
{
    cg_s16 h = g.rub.h;
    int halted = g.rub.on && h > 0,   /* the effect runs */
        i, air = 0, moved = 0;
    cg_s32 t;
    t = (cg_s32)bench_now();
    update_display(shown);
    BWAIT();
    t = rub_clocks(t);
    if (halted && h < 64) {
        volatile cg_u32 *l = (volatile cg_u32 *)(0x248 + (h << 2));
        if ((cg_u32)t > (*l & 0xffff)) {   /* counted only for a new maximum: it takes time itself */
            const cg_u16 *o = RUB->ops;
            for (i = 0; i < CG_RUB_N; i++) air += g.rub.p[i].live;
            for (; *o; o += 5) if (*o >= rub_code[7]) moved++;   /* (the tile routines lie behind the picture's, 4 rows first) */
            *l = ((cg_u32)moved << 24) | ((cg_u32)air << 16) | (cg_u32)t;
        }
    }
    *(volatile cg_u32 *)0x34c = halted ? h : 0;
    *(volatile cg_u32 *)0x240 = 0xBE4C0003u;
}
static void rub_logic(void)             /* in place of cg_step + rub_lists */
{
    cg_u8 *z = g.z + 14;
    cg_s32 t;
    int i;
    if (rub_wait == RUB_EVERY) {
        if (g.phase == CG_PLAY && g.xballs && !g.rub.on && !g.pending_next) {
            for (i = 0; i < 176; i++) rub_keepz[i] = z[i];
            for (i = 0; i < 11; i++) z[RUB_ROW * 11 + i] = (cg_u8)(i == RUB_HIT ? 14 : 1 + (i < 6 ? i : i - 6));
            if (rub_open) for (i = (RUB_ROW + 1) * 11; i < 176; i++) z[i] = 0;
            g.dirty_all = 1; g.bricks_dirty = 1; g.bb_state = 0;   /* z written directly: the brick box anew */
            rub_wait++;
            return;   /* drawn once as usual */
        }
    } else if (rub_wait == RUB_EVERY + 1) { cg_row_clear(&g, RUB_ROW, RUB_HIT); rub_lists(); rub_wait++; }
    else if (rub_wait == RUB_EVERY + 2 && !g.rub.on) {
        for (i = 0; i < 176; i++) z[i] = rub_keepz[i];
        g.dirty_all = 1; g.bricks_dirty = 1; g.bb_state = 0;   /* z written directly: the brick box anew */
        rub_open = !rub_open; rub_wait = 0;
        ++*(volatile cg_u32 *)0x244;
        return;
    } else if (rub_wait < RUB_EVERY && g.phase == CG_PLAY && g.xballs) rub_wait++;
    i = g.rub.on;
    t = (cg_s32)bench_now();
    cg_step(&g);
    rub_lists();
    t = rub_clocks(t);
    if (i && g.rub.h > 0 && g.rub.h < 64) {
        volatile cg_u16 *w = (volatile cg_u16 *)(0x360 + (g.rub.h << 1));
        if ((cg_u16)t > *w) *w = (cg_u16)t;
        if ((cg_u32)t > *(volatile cg_u32 *)0x348) *(volatile cg_u32 *)0x348 = (cg_u32)t;
    }
}
#endif
