/* Crack game core: the game screen logic. Port of port/rust/crack-core/src/game.rs (same function names and
 * order, so a change there can be found here); drawing (compose, render) is left to the platform. */
#include "cg_game.h"

static const cg_s32 TAB[6] = {140, 142, 144, 146, 148, 148};   /* tabelle: max MousX per paddle size */
static const cg_s32 PW[6] = {36, 34, 32, 30, 28, 28};          /* paddle widths in pixels */
static const cg_s32 TAB2[6] = {19, 18, 17, 16, 15, 15};        /* tabelle2: paddle width in ball units */
static const cg_s32 TAB3[6] = {150, 150, 152, 152, 152, 152};  /* tabelle3 (second paddle) */
static const cg_s8 SHAKE[8][2] = {{1, -1}, {-1, -3}, {1, -2}, {-1, -3}, {-1, -1}, {-1, -2}, {1, -2}, {1, -1}};
static const cg_s32 SHIPTABLE[8] = {2500, 5000, 10000, 25000, 100000, 250000, 0x7fffffff, 0x7fffffff};
static const cg_s32 ORG[25] = {0x0f0, 0x2f0, 0x3f0, 0x4f0, 0x5f0, 0x6f0, 0x7f0, 0x8f0, 0x9f0, 0xaf0, 0xbf0, 0xce0, 0xdd0,
                               0xed0, 0xfc0, 0xfb0, 0xfa0, 0xf90, 0xf80, 0xf70, 0xf60, 0xf50, 0xf30, 0xf00, 0xf00};
#define GREY 0xa9b
static const cg_u16 BALL[7][2] = {{0, 0}, {0x38, 0x04}, {0x7C, 0x02}, {0x78, 0x06}, {0x78, 0x06}, {0x70, 0x0E}, {0x00, 0x3C}};

static cg_s32 s8(cg_s32 v) { v &= 255; return v >= 128 ? v - 256 : v; }
static int neg8(cg_s32 v) { return (v & 128) != 0; }
static cg_s32 mini(cg_s32 a, cg_s32 b) { return a < b ? a : b; }
static cg_s32 maxi(cg_s32 a, cg_s32 b) { return a > b ? a : b; }
static cg_s32 rd16(const cg_u8 *p) { return (cg_s16)((p[0] << 8) | p[1]); }
static cg_s32 rdu16(const cg_u8 *p) { return (p[0] << 8) | p[1]; }
/* round half away from zero (f64::round of the Rust core) for CG_FIX values */
static cg_s32 fround(cg_s32 v) { return v >= 0 ? (v + CG_FIX / 2) >> 8 : -((-v + CG_FIX / 2) >> 8); }   /* CG_FIX = 256 */
/* x / 10 without a division for the power tower (0..1028 exact: x * 205 >> 11), else the normal division */
static cg_s32 div10(cg_s32 x) { return x >= 0 && x <= 1028 ? (x * 205) >> 11 : x / 10; }

/* ---- enemy data (enemy.bin) */
static const cg_u8 *etype(const CgGame *g, cg_s32 t) { return g->a->enemy + 2 + 32 + 128 + 20 * t; }
#define ET_YTEST1(p) rd16((p) + 0)
#define ET_YTEST2(p) rd16((p) + 2)
#define ET_HEIGHT(p) rd16((p) + 4)
#define ET_C1(p) rd16((p) + 6)
#define ET_C2(p) rd16((p) + 8)
#define ET_X(p) rd16((p) + 10)
#define ET_Y(p) rd16((p) + 12)
#define ET_SPEED(p) rd16((p) + 14)
#define ET_NFRAMES(p) rd16((p) + 16)
#define ET_FRAMES(p) rdu16((p) + 18)
static cg_s32 epath(const CgGame *g, cg_s32 k) { return rdu16(g->a->enemy + 2 + 2 * k); }
static cg_s32 ekind(const CgGame *g, cg_s32 k, cg_s32 i) { return g->a->enemy[2 + 32 + 8 * k + i]; }

/* drawing is the platform's job; at the points where the Rust core composed its picture, the snapshot for the
 * software renderer (CgView, cg_render.c) */
#if CG_VIEW
#define compose(g) cg_view((g), &(g)->view)
#else
#define compose(g)
#endif
static void die(CgGame *g);
static void start_slide(CgGame *g, cg_s32 d);
static void set_raw(CgGame *g, cg_s32 v);
static void start_ready(CgGame *g);
static void load_level(CgGame *g);
static void quit_game(CgGame *g);
static void restart(CgGame *g);
static void level_change(CgGame *g, cg_s32 dir, int after_slide);
static void clear_bonus(CgGame *g);

/* ---------------------------------------------------------------- display model: changed brick cells */
static void dirty(CgGame *g, int cell)
{
    if (g->dirty_n < CG_MAXDIRTY) g->dirty[g->dirty_n++] = (cg_s16)cell;
    else g->dirty_all = 1;
}

/* ---------------------------------------------------------------- helpers */
static cg_s32 rnd(CgGame *g)
{
    g->seed = g->seed * 1664525u + 1013904223u;
    return (cg_s32)(g->seed >> 24);
}
static void sound(CgGame *g, int snd, int frames, int chan, cg_s32 offset, int gain, int period, int looped)
{
    CgSound *s;
    if (g->nsnd >= CG_MAXSND) return;
    s = &g->snd[g->nsnd++];
    s->snd = (cg_u8)snd; s->frames = (cg_s16)frames; s->chan = (cg_u8)chan; s->offset = offset;
    s->gain = (cg_s16)gain; s->period = (cg_s16)period; s->looped = (cg_s16)looped;
}
static void sfx(CgGame *g, int snd, int frames, int chan) { if (g->sound_on) sound(g, snd, frames, chan, 0, 256, 180, -1); }
static void sfx_period(CgGame *g, int snd, int frames, int chan, int period) { if (g->sound_on) sound(g, snd, frames, chan, 0, 256, period, -1); }
static void sound_level_end(CgGame *g)
{   /* NextLevel: Harve on all 4 channels (ch0/ch3 from byte 2000), one pass, gain 0.5 */
    if (!g->sound_on) return;
    sound(g, CG_SND_FANFARE, 0, 0, 2000, 128, 180, -1);
    sound(g, CG_SND_FANFARE, 0, 1, 0, 128, 180, -1);
    sound(g, CG_SND_FANFARE, 0, 2, 0, 128, 180, -1);
    sound(g, CG_SND_FANFARE, 0, 3, 2000, 128, 180, -1);
}
static cg_s32 rv(const CgGame *g, cg_s32 v) { return g->revers ? 148 * CG_FIX - v : v; }
static cg_s32 pad2(const CgGame *g, cg_s32 m) { return maxi(1, mini(TAB[g->size], TAB3[g->size] - m)); }
static cg_s32 home(const CgGame *g) { return g->gx - 32 * CG_FIX - ((PW[4] * CG_FIX) >> 1); }   /* gx - 32 - PW[4]/2 */

/* ---------------------------------------------------------------- colour cycling (ColorCycle1): counters only */
static void cycle(CgGame *g)
{
    if (g->c1cnt == 0) g->c1cnt = 178;
    g->c1cnt -= 2;
    if (g->c2cnt == 0) g->c2cnt = 182;
    g->c2cnt -= 2;
}

/* ---------------------------------------------------------------- level */
static void load_level(CgGame *g)
{
    const cg_u8 *lv = g->a->stages[g->stage] + (g->level_no - 1) * 190;
    int i;
    for (i = 0; i < 800; i++) g->z[i] = i < 190 ? lv[i] : 0;
    g->en_col_on = 0;   /* the picture palette again (also colours 21/22) */
    for (i = 0; i < 176; i++) { g->fl[i] = 0; g->fkeep[i] = 0; }
    g->fl_any = 0;
    g->bricks_dirty = 1;
    g->dirty_all = 1;
    g->cleared = 0;
}
static void flash_step(CgGame *g)
{
    int i, any = 0;
    if (!g->fl_any) return;   /* nothing flashes: the loop would change nothing */
    for (i = 0; i < 176; i++) {
        if (g->fl[i] == 0) continue;
        any = 1;   /* stays set while a flash waits under an empty cell (z = 0 skips it, as in Rust) */
        if (g->z[14 + i] == 0) continue;
        g->fl[i]++;
        if (g->fl[i] == 9 || g->fl[i] == 157) { g->fl[i] = 0; continue; }
        g->fkeep[i] = g->fl[i];
        g->bricks_dirty = 1;
        dirty(g, i);
    }
    g->fl_any = (cg_u8)any;
}
static void create_flash(CgGame *g)
{
    int i;
    for (i = 0; i < 176; i++) {
        int n = g->z[14 + i] & 15;
        if (n == 7) { g->fl[i] = 1; g->fl_any = 1; }
        else if (n == 8) { g->fl[i] = 149; g->fl_any = 1; }
    }
}
static void level_change(CgGame *g, cg_s32 dir, int after_slide)
{
    if (g->phase != CG_PLAY && g->phase != CG_SLIDE) return;
    g->lv_dir = dir;
    g->lv_slide = (cg_u8)after_slide;
    g->phase = CG_PDOWN;
    g->fade_n = 0;
    sound_level_end(g);
}
static void finish_level_change(CgGame *g)
{
    g->size = 4; g->ext = 0; g->ex_cnt = 0; g->door = 0; g->smash = 0; g->hold = 0; g->laser = 0; g->autop = 0;
    g->shot_v = 0; g->fall = 0; g->fh = 0;
    load_level(g);
    start_ready(g);
    g->pad_x = g->mous_x;
    g->phase = CG_HELL;
    g->fade_n = 16;
}
static void apply_level_change(CgGame *g)
{
    cg_s32 nl = g->level_no + g->lv_dir;
    if (g->lv_dir > 0 && nl > 32) { g->phase = CG_BLACK; g->finished = 1; return; }   /* EndGame */
    g->level_no = maxi(1, nl);
    if (g->opt.coconut) {
        g->lgame_cnt++;
        if (g->lgame_cnt == 3) { g->lgame_cnt = 0; g->phase = CG_COCONUT; return; }    /* CCNut, picture stays */
    }
    g->pic_no = (g->pic_no & 7) + 1;   /* pic_no % 8 + 1 for 1..8 */
    finish_level_change(g);
}
static void score_sound(CgGame *g, cg_s32 period)
{   /* CountIt: ScoreSound on channels 0 (whole sample) and 1 (from byte 500), both looping; period 0 = stop */
    if (g->sound_on || period == 0) {
        sound(g, CG_SND_SCORE, 0, 0, 0, 128, 180, period);
        sound(g, CG_SND_SCORE, 0, 1, 500, 128, 180, period);
    }
}
void cg_coconut_done(CgGame *g, cg_s32 nuts)
{
    if (g->phase != CG_COCONUT) return;
    if (nuts > 0) {
        g->phase = CG_CCNBONUS;
        g->ccn_left = nuts * 25; g->ccn_lc = 1; g->ccn_spe = 400; g->ccn_shown = g->score; g->ccn_wait = 0;
    } else finish_level_change(g);
}
static void step_ccn_bonus(CgGame *g)
{
    if (g->ccn_left > 0) {
        g->ccn_shown = g->score;
        g->score += 5;
        if (++g->ccn_lc == 4) { g->ccn_lc = 0; g->ccn_spe--; }
        g->ccn_left--;
        score_sound(g, g->ccn_spe);
    } else {
        if (g->ccn_wait == 0) score_sound(g, 0);
        if (++g->ccn_wait >= 30) finish_level_change(g);
    }
}
static void restart(CgGame *g)
{
    int k;
    g->quitting = 0; g->hole_frame = -1; g->finished = 0; g->by_lives = 0; g->stc = 0;
    g->level_no = mini(32, maxi(1, g->opt.level));
    g->pic_no = mini(8, maxi(1, g->opt.pic));
    g->lgame_cnt = g->opt.lgame;
    score_sound(g, 0);
    g->pending_next = 0;
    g->lives = g->demo ? 0 : 2;
    g->score = 0; g->power = 0; g->power_soll = 0;
    for (k = 0; k < 25; k++) g->pw_col[k] = ORG[k];
    g->pw_d0 = -1;
    g->fall = 0; g->fh = 0;
    load_level(g);
    start_ready(g);
    g->phase = CG_PLAY; g->fade_n = 0; g->game_paused = 0; g->size = 4; g->ext = 0;
    g->hi_score = g->hi[0];
    compose(g);
}

/* ---------------------------------------------------------------- score (Print / GetPosition / AddLives) */
static cg_s32 get_position(const CgGame *g, cg_s32 sc)
{
    int d2;
    for (d2 = 1; d2 <= 100; d2++) if (!(g->hi[d2 - 1] > sc)) return d2;
    return 0;
}
static void update_score(CgGame *g)
{
    if (g->score != g->pos_score) {   /* place and points depend only on the score (the list does not change) */
        g->pos_score = g->score;
        g->place = get_position(g, g->score);
        if (g->place == 1) g->points = 0;
        else g->points = g->hi[(g->place == 0 ? 100 : g->place) - 2] - g->score;
    }
    if (g->score >= g->hi_score) g->hi_score = g->score;
    if (g->score >= SHIPTABLE[g->stc]) { if (!g->demo) g->lives++; g->stc++; }
}

/* ---------------------------------------------------------------- power tower */
static void power_step(CgGame *g)
{
    cg_s32 d0; int k;
    if (g->demo && ++g->pw_cnt2 >= 10) { g->pw_cnt2 = 0; g->power_soll++; }   /* Demo: Powercnt2 / PowerSoll */
    if (g->power_soll < g->power) g->power -= 2;
    else if (g->power_soll > g->power) g->power += 2;
    if (g->power > 240) { die(g); return; }
    d0 = div10(g->power);
    if (d0 == g->pw_d0) return;   /* pw_col already shows this level */
    for (k = 0; k < 25; k++) g->pw_col[k] = k <= d0 ? GREY : ORG[k];
    g->pw_d0 = d0;
}
static void start_restore(CgGame *g, int flash_all)
{
    g->power = 0; g->power_soll = 0; g->phase = CG_PRESTORE; g->rp_k = 0; g->rp_next = flash_all;
}
static void start_flash_all(CgGame *g) { g->phase = CG_FLASHALL; g->fa_k = 0; create_flash(g); }

/* ---------------------------------------------------------------- paddle */
static void auto_paddle(CgGame *g)
{
    cg_s32 v = 2 * g->bx - 162;
    g->raw_x = v * CG_FIX;
    g->out_level = 0;
    g->mous_x = v <= 0 ? 1 : v >= TAB[g->size] ? TAB[g->size] : v;
}
static void set_raw(CgGame *g, cg_s32 v)
{
    g->raw_x = v;
    g->out_level = 0;
    if (v <= 0) { g->mous_x = 1; if (g->door) g->out_level = -1; }
    else if (v >= TAB[g->size] * CG_FIX) { g->mous_x = TAB[g->size]; if (g->door) g->out_level = 1; }
    else g->mous_x = fround(v);
    if (g->out_level != 0 && g->door && g->phase == CG_PLAY && !g->game_paused) start_slide(g, v <= 0 ? -1 : 1);
    compose(g);
}
static void start_slide(CgGame *g, cg_s32 d)
{
    g->phase = CG_SLIDE; g->slide_dir = d; g->slide_k = 0; g->slide_x = d < 0 ? 31 : 180;
}
static void handle_schlaeger(CgGame *g)
{
    if (++g->ex_cnt < 2) return;
    g->ex_cnt = 0;
    if (g->ext > 0) {
        if (g->size > 0) g->size--;
        if (g->size == 0) g->ext = 0;
        set_raw(g, g->raw_x);
    } else if (g->ext < 0) {
        g->size++;
        if (g->size >= 4) { g->size = 4; g->ext = 0; }
        set_raw(g, g->raw_x);
    }
}

/* ---------------------------------------------------------------- ball start / wait */
static void start_ready(CgGame *g)
{
    g->away = 0; g->en_on = 0;                 /* WaitStart: ClearSpr, clr Away */
    g->demo_rnd = rnd(g) & 63;                 /* the demo launches the ball after 0..63 frames */
    g->twoschl = 0; g->revers = 0; g->twoball = 0; g->held = 0; g->kept = 1; g->waiter = 0; g->pressed = 0;
    g->raw_x = 0; g->mous_x = 1;
    g->bx = ((g->mous_x >> 1) + 82) & 255; g->by = 218; g->bdx = 1; g->bdy = -3;
    g->lost = 0; g->prev_m = g->mous_x; g->dist = 0;
    set_raw(g, rv(g, home(g)));
    g->pad_x = g->mous_x;
    g->bx = ((g->mous_x >> 1) + 82) & 255;
    g->prev_m = g->mous_x;
}
static void ready_step(CgGame *g)
{
    if (g->demo || g->autop) auto_paddle(g);
    if (!g->pressed) {
        g->bx = ((g->mous_x >> 1) + 82) & 255;
        if (!g->held) g->by = 218;
        g->waiter++;
    }
    if (g->demo && g->waiter >= g->demo_rnd) g->kept = 0;   /* demo: launch after DemoRnd frames */
    if ((g->pressed || g->waiter > 250) && !g->btn) g->kept = 0;
}

/* ---------------------------------------------------------------- falling bonuses */
static void begin(CgGame *g, cg_s32 col, cg_s32 row, cg_s32 tt)
{
    if (g->fall) return;
    g->fall = 1; g->fv = (row * 8 + 50) & 255; g->fh = (col * 8 + 81) & 255; g->bonus_type = tt;
}
static void clear_bonus(CgGame *g)
{
    g->twoschl = 0;
    if (g->revers) { g->revers = 0; set_raw(g, home(g)); }
    g->twoball = 0; g->smash = 0; g->hold = 0; g->ext = -1; g->door = 0; g->laser = 0; g->autop = 0;
}
static void cfall(CgGame *g) { g->fh = 0; g->fall = 0; g->score += 10; sfx_period(g, CG_SND_FANFARE, 35, 2, 170); }   /* SoundOn7 */
static void start_two(CgGame *g)
{
    g->twoball = 1; g->b2x = g->bx; g->b2y = g->by; g->b2dx = -g->bdx; g->b2dy = SHAKE[rnd(g) & 7][1];
}
static void catch_bonus(CgGame *g)
{
    g->power_soll >>= 1;
    switch (g->bonus_type) {
    case 11: if (g->twoschl) return; clear_bonus(g); if (g->size > 0) g->ext = 1; cfall(g); break;
    case 15: clear_bonus(g); g->door = 1; cfall(g); set_raw(g, g->raw_x); break;
    case 17:
        clear_bonus(g);
        if (g->mous_x & 1) { g->revers = 1; set_raw(g, rv(g, home(g))); }
        else g->twoschl = 1;
        cfall(g);
        break;
    case 16: if (g->twoball) return; clear_bonus(g); start_two(g); cfall(g); break;
    case 10: clear_bonus(g); g->lives++; cfall(g); break;
    case 12: clear_bonus(g); g->hold = 1; cfall(g); break;
    case 13: clear_bonus(g); g->autop = 1; cfall(g); break;
    case 9: clear_bonus(g); g->laser = 1; cfall(g); break;
    default: clear_bonus(g); cfall(g); break;
    }
}
static void swap_balls(CgGame *g)
{
    cg_s32 t;
    t = g->bx; g->bx = g->b2x; g->b2x = t;
    t = g->by; g->by = g->b2y; g->b2y = t;
    t = g->bdx; g->bdx = g->b2dx; g->b2dx = t;
    t = g->bdy; g->bdy = g->b2dy; g->b2dy = t;
}
static void move_fspr(CgGame *g)
{
    if (!g->fall) return;
    g->fv = (g->fv + 2) & 255;
    g->fcnt += g->fdir;
    if (g->fcnt == 10) g->fdir = -1;
    else if (g->fcnt == 0) g->fdir = 1;
    if (!g->demo && g->fv > 220 && g->fv <= 232) {
        cg_s32 p = (((g->mous_x & 255) >> 1) + 74) & 255;
        if (g->fh > p && g->fh <= p + TAB2[g->size]) { catch_bonus(g); return; }
        if (g->twoschl) {
            cg_s32 q = (((pad2(g, g->mous_x) & 255) >> 1) + 74) & 255;
            if (g->fh > q && g->fh <= q + TAB2[g->size]) { catch_bonus(g); return; }
        }
    }
    if (g->fv > 240) { g->fall = 0; g->fh = 0; }
}

/* ---------------------------------------------------------------- bricks and ball (CheckBlock, checkball, movespr2) */
static cg_s32 check_block2(CgGame *g, cg_s32 col, cg_s32 row, cg_s32 d4)
{
    cg_s32 ci, cell, tt;
    int destroy = 0, notdel = 0;
    g->changed = 0;
    ci = 14 + col + row * 11;
    if (ci < 0 || ci >= 800) return d4;
    cell = g->z[ci];
    tt = cell & 31;
    if (tt == 0) return d4;
    if (tt == 8) notdel = 1;
    else if (tt <= 6) destroy = 1;
    else if (tt == 14) {
        int k;
        g->score += 10;
        for (k = 0; k < 11; k++) {
            cg_s32 j = 14 + row * 11 + k;
            if (g->z[j] != 8 && g->z[j] != 0) { g->z[j] = 0; dirty(g, j - 14); }
        }
        g->bricks_dirty = 1;
        destroy = 1;
    } else if (tt >= 9 && tt <= 17) { begin(g, col, row, tt); destroy = 1; }
    else if (tt == 7) {
        cg_s32 v = (cell - 32) & 255;
        g->z[ci] = (cg_u8)v;
        dirty(g, ci - 14);
        if (v == 7) destroy = 1; else notdel = 1;
    } else destroy = 1;
    if (destroy) {
        g->z[ci] = 0;
        dirty(g, ci - 14);
        g->score += 5;
        g->bricks_dirty = 1;
        if (!g->smash) { d4 = s8(-d4); g->changed = 1; g->y += 1; sfx(g, CG_SND_BRICK, 4, 0); }
    } else if (notdel) {
        d4 = s8(-d4);
        g->changed = 1;
        g->fl[ci - 14] = tt == 8 ? 149 : 1;
        g->fl_any = 1;
        sfx(g, CG_SND_WALL, 2, 1);
    }
    return d4;
}
static cg_s32 check_block(CgGame *g, cg_s32 d5, cg_s32 d6, cg_s32 d4)
{
    cg_s32 d1 = d5 & 255, d2 = d6 & 255, col, row;
    if (!(d1 > 78)) return d4;
    d1 -= 78;
    d2 = (d2 - 50) & 255;
    col = d1 >> 3;
    row = d2 >> 3;
    if (col == 13) col = 11;
    return check_block2(g, col, row, d4);
}
/* paddle at p: returns 1 and the new dx in *a when the ball x d1 is over it */
static int hit_p(const CgGame *g, cg_s32 p, cg_s32 d1, cg_s32 d3, cg_s32 *a)
{
    cg_s32 p2;
    if (d1 < p) return 0;
    *a = d3;
    if (d1 == p) *a = 255;
    p2 = (p + TAB2[g->size]) & 255;
    if (d1 > p2) return 0;
    if (d1 == p2) *a = 1;
    return 1;
}
static void check_ball(CgGame *g)
{
    cg_s32 d1 = g->bx, d2 = g->by, d3 = g->bdx & 255, d4 = g->bdy & 255, dd = g->dist, a;
    int hit;
    if (neg8(d4)) return;
    if (d2 <= 218 || d2 > 222) return;
    hit = hit_p(g, (((g->mous_x & 255) >> 1) + 74) & 255, d1, d3, &a);
    if (!hit && g->twoschl) {
        hit = hit_p(g, (((pad2(g, g->mous_x) & 255) >> 1) + 74) & 255, d1, d3, &a);
        dd = 0;   /* dist2 is never updated in the one-player game */
    }
    if (!hit) return;
    d3 = a;
    d2 = 217;
    sfx(g, CG_SND_PADDLE, 4, 0);
    if (g->hold) { g->kept = 1; g->waiter = 0; g->held = 1; g->pressed = g->btn; }
    else if (dd != 0) {
        if (dd > 0) {
            if (d4 != 0) { d4 = (d4 + 1) & 255; if (!(d4 > 4)) d4 = 3; }
        } else if (d3 != 0) {
            if (!neg8(d3)) { d4 = (d4 - 1) & 255; if (d4 == 0) d4 = 1; }
            else { d4 = (d4 + 1) & 255; if (!(d4 > 4)) d4 = 3; }
        }
    }
    d4 = (-d4) & 255;
    g->bdy = s8(d4); g->bdx = s8(d3); g->by = d2; g->bx = d1;
}
static void move_ball(CgGame *g, int n)
{
    cg_s32 d1 = g->bx, d2 = g->by, d3 = g->bdx & 255, d4 = g->bdy & 255;
    int down, right, top;
    g->x = d1; g->y = d2;
    down = !neg8(d4); right = !neg8(d3);
    g->ch = right && !down ? 1 : right && down ? 2 : !right && down ? 3 : 4;
    d2 = (d2 + d4) & 255;
    g->x = d1; g->y = d2;
    top = g->ch == 1 || g->ch == 4;
    g->bdy = s8(check_block(g, d1 + 3, top ? d2 : d2 + 6, g->bdy));
    g->x += d3;
    if (!g->changed) {
        cg_s32 px = g->ch == 1 || g->ch == 2 ? g->x + 6 : g->x;
        g->bdx = s8(check_block(g, px, g->y + 3, g->bdx));
    }
    d1 = g->x; d2 = g->y;
    if (d1 <= 160 && g->changed) {   /* random push after a hit */
        switch (g->ch) {
        case 1: if (rnd(g) & 1) d1++; break;
        case 2: if (d1 >= 79 && (rnd(g) & 1)) d2--; break;
        case 3: if (d1 <= 150 && (rnd(g) & 1)) d1++; break;
        default: if (d2 <= 180 && !(rnd(g) & 1)) d2++; break;
        }
    }
    if ((d1 & 255) <= 79) { if (neg8(g->bdx & 255)) { g->bdx = s8(-g->bdx); sfx(g, CG_SND_WALL, 2, 1); } }
    else if ((d1 & 255) >= 159) { if (!neg8(g->bdx & 255)) { g->bdx = s8(-g->bdx); sfx(g, CG_SND_WALL, 2, 1); } }
    if (neg8(g->bdy & 255) && (d2 & 255) <= 53) { g->bdy = s8(-g->bdy); sfx(g, CG_SND_WALL, 2, 1); }
    g->bx = d1 & 255; g->by = d2 & 255;
    if (g->by > 250) {
        if (!g->twoball) g->lost = 1;
        else {
            g->twoball = 0;
            if (n == 1) { g->bx = g->b2x; g->by = g->b2y; g->bdx = g->b2dx; g->bdy = g->b2dy; }
        }
    }
    check_ball(g);
    if (g->changed) g->by = (g->by + 1) & 255;
    if (g->lost) { g->lost = 0; die(g); }
}
static void ball_step(CgGame *g)
{
    move_ball(g, 1);
    if (g->twoball && !g->kept) { swap_balls(g); move_ball(g, 2); swap_balls(g); }
}

/* ---------------------------------------------------------------- laser (DoLaser + MoveShoot) */
static void laser_step(CgGame *g)
{
    cg_u8 save_ch; cg_s32 save_y; int hit = 0, k;
    static const cg_s32 OFF[2] = {73, 81};
    if (g->laser) g->size = 5;
    if (g->laser && g->size == 5 && g->btn && g->shot_v == 0) {
        g->shot_v = 224; g->shot_e = 229; g->shot_h = (((g->mous_x & 255) >> 1) + 84) & 255;
        g->power_soll += 5;
        sfx(g, CG_SND_SHOT, 13, 3);
    }
    if (g->shot_v == 0) return;
    g->shot_v -= 6; g->shot_e -= 6;
    if (g->shot_v < 54) { g->shot_v = 0; return; }
    save_ch = g->changed; save_y = g->y;
    for (k = 0; k < 2; k++) {
        check_block2(g, (g->shot_h - OFF[k]) >> 3, (g->shot_v - 50) >> 3, 0);
        if (g->changed) { hit = 1; break; }
    }
    g->changed = save_ch; g->y = save_y;
    if (hit) g->shot_v = 0;
}

/* ---------------------------------------------------------------- enemies (DoLoch / DrawLoch / MoveF2Spr / CheckColl) */
static void do_loch(CgGame *g)
{
    if (!g->away && g->loch_dir == 0 && (rnd(g) & 0x7f) == 4 && (rnd(g) & 3) == 0) g->loch_dir = 1;
    if (g->loch_cnt == 10) {
        cg_s32 k = rnd(g) & 15, ti = ekind(g, k, rnd(g) & 7);
        const cg_u8 *t = etype(g, ti);
        g->en_c1 = ET_C1(t); g->en_c2 = ET_C2(t); g->en_col_on = 1;   /* fsprcol: also picture colours 21/22 */
        g->en.v = ET_Y(t); g->en.h = ET_X(t); g->en.t = ti; g->en.path = epath(g, k); g->en.ps = 0; g->en.shapi = 1; g->en.scnt = 0;
        g->en_on = 1;
        g->away = 1;
        g->f2cnt = 0;
    }
    if (g->loch_dir != 0) {   /* DrawLoch */
        g->loch_cnt += g->loch_dir;
        if (g->loch_cnt == 10) g->loch_dir = -1;
        if (g->loch_cnt == 0) g->loch_dir = 0;
        g->hole_frame = g->loch_cnt;
    }
}
static void move_f2spr(CgGame *g)
{
    CgEnemy *e = &g->en;
    const cg_u8 *b, *t;
    cg_s32 h, next;
    if (!g->en_on || e->v == 0) return;
    g->f2cnt += 2;
    if (e->v >= 240) { g->en_on = 0; g->f2cnt = 4; g->away = 0; return; }
    b = g->a->bahn + e->path + g->f2cnt;
    e->v = (e->v + b[3] - b[1]) & 255;
    h = (e->h + b[2] - b[0]) & 255;
    if (h <= 75) h = 76;
    if (h >= 162) h = 161;
    e->h = h;
    t = etype(g, e->t);
    next = e->shapi;
    if (!next) { e->scnt = (e->scnt + 1) & 0xffff; next = e->scnt == (ET_SPEED(t) & 0xffff); }
    if (next) {
        cg_s32 key;
        e->scnt = 0; e->shapi = 0;
        if (++e->ps >= ET_NFRAMES(t)) e->ps = 0;
        key = e->t * 64 + e->ps;
        if (key != g->old_shap) { g->en_data_on = 1; g->en_data_t = e->t; g->en_data_f = e->ps; g->old_shap = key; }
    }
    if (e->v > ET_YTEST1(t) && e->v <= ET_YTEST2(t)) {   /* over the paddle line: MousX, then MousX2 */
        cg_s32 p1 = (((g->mous_x & 255) >> 1) + 74) & 255, p2 = (((pad2(g, g->mous_x) & 255) >> 1) + 74) & 255;
        int on1 = e->h > p1 && e->h <= p1 + TAB2[g->size], on2 = e->h > p2 && e->h <= p2 + TAB2[g->size];
        if (on1 || (g->twoschl && on2)) {
            g->power_soll += 30;
            g->en_on = 0;
            g->away = 0;
            sfx_period(g, CG_SND_PLOPP, 8, 2, 120);   /* SoundOn6 */
            clear_bonus(g);
        }
    }
}
/* CLXDAT bit 9: a ball pixel on an enemy pixel (inside the display window). One mask test per ball row instead of
 * enemy_pix per pixel: the enemy (hstart clamped to 76..161, screen x 23..193) always lies inside the window
 * horizontally, so only the rows are clipped (same result as the pixel test of the Rust core). */
static int enemy_hit(const CgGame *g)
{
    const cg_u8 *td, *fr;
    cg_s32 ex, ey, h, hd;
    int n, r;
    if (!g->en_on || g->en.v == 0 || !g->en_data_on) return 0;
    td = etype(g, g->en_data_t);
    h = ET_HEIGHT(etype(g, g->en.t));
    hd = ET_HEIGHT(td);
    if (hd < h) h = hd;
    fr = g->a->enemy + ET_FRAMES(td) + g->en_data_f * hd * 4;
    ex = 2 * g->en.h - 129;
    ey = g->en.v - 44;
    for (n = 0; n < (g->twoball ? 2 : 1); n++) {
        cg_s32 sx = 2 * (n ? g->b2x : g->bx) - 129, sy = (n ? g->b2y : g->by) - 44, d = sx - ex;
        if (d <= -16 || d >= 16) continue;
        for (r = 0; r < 7; r++) {
            cg_s32 py = sy + r, er = py - ey;
            cg_u32 bm, em;
            if (py < 0 || py >= 200 || er < 0 || er >= h) continue;
            bm = (cg_u32)(BALL[r][0] | BALL[r][1]);
            bm = d >= 0 ? bm >> d : (bm << -d) & 0xffff;   /* ball row in enemy columns (bit 15 = column 0) */
            em = (cg_u32)(rdu16(fr + er * 4) | rdu16(fr + er * 4 + 2));
            if (bm & em) return 1;
        }
    }
    return 0;
}
static void check_coll(CgGame *g)
{   /* Zitter (both balls get dx,dy from shake_table[Rnd&7]), SoundOn4, enemy gone */
    cg_s32 k = rnd(g) & 7;
    g->bdx = SHAKE[k][0]; g->bdy = SHAKE[k][1];
    k = rnd(g) & 7;
    g->b2dx = SHAKE[k][0]; g->b2dy = SHAKE[k][1];
    sfx(g, CG_SND_PLOPP, 15, 2);
    g->en_on = 0;
    g->away = 0;
}

/* ---------------------------------------------------------------- lives, quit */
static void die(CgGame *g)
{
    if (g->phase != CG_PLAY || g->game_paused) return;
    sfx(g, CG_SND_EXPLOSION, 16, 0);
    sfx(g, CG_SND_EXPLOSION, 16, 1);
    g->fh = 0; g->fv = 0; g->shot_v = 0;
    g->en_on = 0;   /* Explosion: clr.l fspr2 (Away stays set until WaitStart) */
    clear_bonus(g);
    g->ext = 0; g->power = 0; g->phase = CG_EXPLODE; g->exp_k = 0; g->exp_x = g->mous_x; g->size = 4;
}
static void quit_game(CgGame *g)
{
    if (g->quitting || g->phase == CG_FADE || g->phase == CG_BLACK || g->phase == CG_GAMEOVER) return;
    if (g->phase == CG_CCNBONUS) score_sound(g, 0);
    g->quitting = 1; g->game_paused = 0; g->phase = CG_FADE; g->fade_n = 0;
}
static void drops(CgGame *g)
{
    cg_s32 d0 = 0;
    if (!g->door) { d0 = --g->lcnt; if (d0 < 0) { g->lcnt = 32; d0 = 32; } }
    g->cur_d0 = d0;
    compose(g);
}
static int bricks_left(const CgGame *g)
{
    int i;
    for (i = 14; i < 190; i++) if (g->z[i] != 0 && (g->z[i] & 31) != 8) return 1;
    return 0;
}

/* ---------------------------------------------------------------- one 50 Hz frame */
void cg_step(CgGame *g)
{
    cycle(g);
    update_score(g);
    switch (g->phase) {
    case CG_PLAY:
        if (g->game_paused) { compose(g); break; }
        handle_schlaeger(g);
        g->pad_x = g->mous_x;
        g->dist = g->prev_m - g->mous_x;
        g->prev_m = g->mous_x;
        if (g->pending_next) {
            if (!g->btn) { g->pending_next = 0; level_change(g, 1, 0); } else compose(g);
            break;
        }
        flash_step(g);
        if ((g->demo || g->autop) && !g->kept) auto_paddle(g);
        if (!g->demo) laser_step(g);
        if (g->kept) { ready_step(g); compose(g); }
        else {
            int hit_e = enemy_hit(g);   /* CheckColl reads the collision of the frame just shown */
            ball_step(g);
            if (hit_e && g->en_on && g->phase == CG_PLAY) check_coll(g);
            move_fspr(g);
            move_f2spr(g);
            do_loch(g);
            drops(g);
            power_step(g);
        }
        if (!g->cleared && !bricks_left(g)) { g->cleared = 1; g->pending_next = 1; }
        break;
    case CG_EXPLODE:
        compose(g);
        if (++g->exp_k >= 18) {
            g->lives--;
            if (g->lives < 0) {
                if (g->cheat && !g->demo) { g->lives = 0; start_restore(g, 1); }
                else { g->phase = CG_GAMEOVER; g->go_wait = 25; g->by_lives = 1; }
            } else start_restore(g, 1);
        }
        break;
    case CG_SLIDE:
        compose(g);
        g->slide_k++;
        g->slide_x += g->slide_dir;
        if (g->slide_k >= (g->slide_dir < 0 ? 32 : 33)) level_change(g, g->slide_dir, 1);
        break;
    case CG_FLASHALL:
        flash_step(g);
        compose(g);
        if (++g->fa_k >= 8) {
            int i;
            for (i = 0; i < 176; i++) g->fl[i] = 0;
            g->fl_any = 0;
            g->phase = CG_PLAY;
            g->pad_x = g->mous_x;
            start_ready(g);
        }
        break;
    case CG_PDOWN:
        g->power += 2;
        g->score++;
        if (g->power <= 230) { cg_s32 d0 = div10(g->power), k; for (k = 0; k <= mini(d0, 24); k++) g->pw_col[k] = GREY; }
        g->pw_d0 = -1;
        compose(g);
        if (g->power > 230) { g->phase = CG_LFADE; g->fade_n = 0; }
        break;
    case CG_PRESTORE:
        g->pad_x = g->mous_x;
        if (g->kept) { g->bx = ((g->mous_x >> 1) + 82) & 255; g->by = 218; }
        g->pw_col[23 - g->rp_k] = ORG[23 - g->rp_k];
        g->pw_d0 = -1;
        compose(g);
        if (++g->rp_k >= 24) {
            if (g->rp_next == 1) start_flash_all(g);
            else { g->phase = CG_PLAY; g->pad_x = g->mous_x; }
        }
        break;
    case CG_COCONUT: break;   /* the flow runs the coconut game */
    case CG_CCNBONUS: step_ccn_bonus(g); break;
    case CG_LFADE:
        compose(g);
        if (++g->fade_n >= 16) apply_level_change(g);
        break;
    case CG_HELL:
        g->pad_x = g->mous_x;
        if (g->kept && !g->demo) ready_step(g);
        compose(g);
        if (--g->fade_n <= 0) { g->fade_n = 0; start_restore(g, 0); }
        break;
    case CG_GAMEOVER:
        compose(g);
        if (--g->go_wait <= 0) { g->phase = CG_FADE; g->fade_n = 0; }
        break;
    case CG_FADE:
        compose(g);
        if (++g->fade_n >= 16) { g->phase = CG_BLACK; g->black_wait = 0; }
        break;
    case CG_BLACK:   /* Esc: the application exits; game over / finished: a new game after a short black pause */
        if (!g->quitting && ++g->black_wait >= 50) restart(g);
        break;
    }
    g->frame++;
}

/* ---------------------------------------------------------------- public interface */
void cg_init(CgGame *g, const CgAssets *a, const CgOptions *o)
{
    unsigned char *p = (unsigned char *)g;
    unsigned int i;
    for (i = 0; i < sizeof(*g); i++) p[i] = 0;
    g->a = a;
    g->opt = *o;
    for (i = 0; i < 100; i++) g->hi[i] = a->hiscore[i];
    i = (unsigned char)(o->stage - 'A');
    g->stage = i > 14 ? 14 : (cg_s32)i;
    g->level_no = mini(32, maxi(1, o->level));
    g->pic_no = mini(8, maxi(1, o->pic));
    g->lgame_cnt = o->lgame;
    g->size = 4; g->mous_x = 60; g->raw_x = 60 * CG_FIX; g->gx = 120 * CG_FIX; g->pad_x = 60;
    g->bx = 82; g->by = 218; g->bdx = 1; g->bdy = -3; g->kept = 1;
    g->demo = o->demo; g->fdir = 1;
    g->hole_frame = -1; g->old_shap = -1;
    g->phase = CG_PLAY;
    g->cheat = o->cheat && !o->demo;
    g->lives = o->demo ? 0 : 2;
    g->hi_score = g->hi[0];
    for (i = 0; i < 25; i++) g->pw_col[i] = ORG[i];
    g->pw_d0 = -1;
    g->pos_score = -1;
    g->seed = o->seed;
    g->sound_on = 1;
    load_level(g);
    start_ready(g);
    compose(g);
}
void cg_pointer(CgGame *g, cg_s32 gx)
{
    if (g->demo || g->autop) return;   /* demo / Auto: the mouse is ignored */
    g->gx = gx;
    set_raw(g, rv(g, home(g)));
}
void cg_pointer_rel(CgGame *g, cg_s32 dx)
{
    cg_s32 v;
    if (g->demo || g->autop) return;
    v = g->raw_x + (g->revers ? -dx : dx);
    v = maxi(-CG_FIX, mini(v, (TAB[g->size] + 1) * CG_FIX));
    set_raw(g, v);
}
void cg_button(CgGame *g, int down)
{
    if (g->demo) { if (down) quit_game(g); return; }   /* demo: a mouse button / Enter ends it */
    if (down) { g->btn = 1; g->pressed = 1; g->autop = 0; if (g->game_paused) g->game_paused = 0; }
    else g->btn = 0;
}
void cg_key(CgGame *g, int k)
{
    switch (k) {
    case CG_KEY_QUIT: quit_game(g); break;
    case CG_KEY_ENEMY: if (!g->away && g->loch_dir == 0) g->loch_dir = 1; break;
    case CG_KEY_PAUSE: g->game_paused = !g->game_paused; break;
    case CG_KEY_LOSELIFE: die(g); break;
    case CG_KEY_ENLARGE: g->ext = 1; break;
    case CG_KEY_NORMAL: g->ext = -1; break;
    case CG_KEY_RESTART: restart(g); break;
    case CG_KEY_SOUND: g->sound_on = !g->sound_on; score_sound(g, 0); break;
    case CG_KEY_DOOR: g->door = !g->door; set_raw(g, g->raw_x); break;
    case CG_KEY_CHEAT: g->cheat = !g->cheat; break;
    case CG_KEY_NEXTLEVEL: if (g->cheat && g->phase == CG_PLAY && !g->game_paused) start_slide(g, 1); break;
    case CG_KEY_PREVLEVEL: if (g->cheat && g->phase == CG_PLAY && !g->game_paused) start_slide(g, -1); break;
    default:
        if (k >= CG_KEY_SIZE0 && k <= CG_KEY_SIZE5) { g->size = k - CG_KEY_SIZE0; g->ext = 0; set_raw(g, g->raw_x); }
        break;
    }
}
int cg_result(const CgGame *g, cg_s32 *score, int *finished, cg_s32 *hi_level)
{
    *score = g->score * 10;
    *finished = g->finished;
    *hi_level = g->by_lives ? g->level_no : 0;
    if (g->phase != CG_BLACK) return CG_END_NONE;
    if (g->demo) return CG_END_DEMO;
    if (g->cheat) return CG_END_QUIT;
    return CG_END_OVER;
}
#if CG_VIEW
void cg_view(const CgGame *g, CgView *v)
{
    int i;
    v->phase = g->phase; v->lv_slide = g->lv_slide; v->slide_x = g->slide_x; v->pad_x = g->pad_x; v->size = g->size;
    v->twoschl = g->twoschl; v->fall = g->fall; v->fh = g->fh; v->fv = g->fv; v->fcnt = g->fcnt;
    v->shot_v = g->shot_v; v->shot_h = g->shot_h;
    v->en_on = g->en_on; v->en_v = g->en.v; v->en_h = g->en.h; v->en_t = g->en.t;
    v->en_data_on = g->en_data_on; v->en_data_t = g->en_data_t; v->en_data_f = g->en_data_f;
    v->bx = g->bx; v->by = g->by; v->twoball = g->twoball; v->b2x = g->b2x; v->b2y = g->b2y;
    v->exp_k = g->exp_k; v->exp_x = g->exp_x; v->lives = g->lives; v->game_paused = g->game_paused;
    v->cur_d0 = g->cur_d0; v->hole_frame = g->hole_frame;
    v->points = g->points; v->score = g->score; v->hi_score = g->hi_score; v->place = g->place;
    v->level_no = g->level_no; v->pic_no = g->pic_no;
    for (i = 0; i < 176; i++) { v->z[i] = g->z[14 + i]; v->fkeep[i] = g->fkeep[i]; }
}
#endif
cg_s32 cg_take_sounds(CgGame *g, CgSound *out, cg_s32 max)
{
    cg_s32 n = mini(g->nsnd, max), i;
    for (i = 0; i < n; i++) out[i] = g->snd[i];
    g->nsnd = 0;
    return n;
}
