/* Crack game core: the game screen logic. Port of port/rust/crack-core/src/game.rs (same function names and
 * order, so a change there can be found here); drawing (compose, render) is left to the platform. */
#include "cg_game.h"

static const cg_s32 TAB[6] = {140, 142, 144, 146, 148, 148};   /* tabelle: max MousX per paddle size */
#define TILES (CG_CRACK_TILE + CG_CRACK_PATS * CG_CRACK_STAGES)   /* brick tiles in the gfx data (make_game.py section 6: 10 + 3 + 10 bonus symbols + 4 x 7) */
static const cg_s32 PW[6] = {36, 34, 32, 30, 28, 28};          /* paddle widths in pixels */
/* v2 ball model (docs/BALL_MODEL.md): the velocity per sub-step (1/256 px, at most 1 px) for the angle k * 2.5 deg
 * from vertical, k = 0..24 (0..60 deg): {round(256 sin a), round(256 cos a)}; the signs give the direction. The
 * speed (CG_BALL_SUB px per frame) is the same at every angle; reflections only negate a component. Made by
 *   python3 -c "import math; print([(round(256*math.sin(math.radians(k*2.5))), round(256*math.cos(math.radians(k*2.5)))) for k in range(25)])" */
static const cg_s16 VEL[25][2] = {
    {0, 256}, {11, 256}, {22, 255}, {33, 254}, {44, 252}, {55, 250}, {66, 247}, {77, 244}, {88, 241}, {98, 237},
    {108, 232}, {118, 227}, {128, 222}, {138, 216}, {147, 210}, {156, 203}, {165, 196}, {173, 189}, {181, 181},
    {189, 173}, {196, 165}, {203, 156}, {210, 147}, {216, 138}, {222, 128}};
/* v2 difficulty HARD: the same angles at 0.85 px per sub-step (218 / 256), 4 sub-steps (3.4 px per frame); the x
 * components stay distinct and rising (ball_k). Made as VEL with 218 for 256 */
static const cg_s16 VEL85[25][2] = {
    {0, 218}, {10, 218}, {19, 217}, {28, 216}, {38, 215}, {47, 213}, {56, 211}, {66, 208}, {75, 205}, {83, 201},
    {92, 198}, {101, 193}, {109, 189}, {117, 184}, {125, 179}, {133, 173}, {140, 167}, {147, 161}, {154, 154},
    {161, 147}, {167, 140}, {173, 133}, {179, 125}, {184, 117}, {189, 109}};
enum {
    FIELD_L = 32, FIELD_R = 208, FIELD_T = 6,   /* walls: the field x 32..207, the top wall at y 6 (top of the picture) */
    /* bricks: 11 columns of 16 px from x 32, 16 rows of 8 px from y BRICK_T. v2 (René 2026-12-31): y 7, where every
     * target draws them (cg_render.c, the Amiga game.c); before, the logic's rows started at y 6, 1 px above the
     * drawn bricks: a ball from below turned with its top row on the brick's bottom row, a ball from above 1 px
     * early, and a side hit counted 1 px above the brick and missed its bottom row */
    BRICK_T = 7, BRICK_ROWS = 16,
    /* v2 (René 2026-12-11): the paddle 2 px lower than the original's (y 181 instead of 179: a little more time to
     * react; its shadow then ends at y 190, just above the life icons), all paddle heights below + 2 */
    PAD_TOP = 176,                              /* ball top after a paddle hit (the original's y 217 + 2) */
    PAD_Y0 = 177, PAD_Y1 = 181,                 /* ball top range of a paddle hit, moving down (original y 219..222;
                                                 * v2, René 2026-12-31: from 177, the ball's bottom on the paddle's top
                                                 * row 182; from 178 a ball ended frames 1 px inside the paddle) */
    PAD_Y1_EASY = 183,                          /* v2 EASY: 2 px more (a ball 2 px into the paddle still counts) */
    /* v2 EASY (René 2026-12-21): the paddle pulls towards a ball that would just miss it (pull_step). To tune: how
     * many frames before the landing it looks, the most px it pulls (1 px per frame), the frames per px back */
    PULL_AHEAD = 6, PULL_MAX = 4, PULL_BACK = 1,   /* PULL_BACK: frame mask, 1 = back 1 px every 2nd frame */
    /* v2 EASY / NORMAL (René 2026-12-21): a ball turned towards the paddle low in the field is slowed so that it needs
     * at least SLOW_T_* frames to the paddle line, by at most SLOW_MAX_* eighths of a sub-step per frame (EASY 8 of 24
     * = 2 px per frame, NORMAL 4 of 24 = 2.5 px); back to full speed by 1 eighth per frame while it flies up */
    SLOW_T_EASY = 24, SLOW_MAX_EASY = 8, SLOW_T_NORMAL = 18, SLOW_MAX_NORMAL = 4,
    BALL_REST = 177,                            /* ball top while it waits on the paddle (original y 218 + 2) */
    BALL_LOST = 200,                            /* ball top at which it is lost (below the picture) */
    LAUNCH_K = 13,                              /* launch: 32.5 deg right of vertical (the original's dx 1, dy -3) */
    K_MIN = 2,                                  /* v2: never steeper than 5 deg from vertical (min_angle) */
    GRAZE_K = 4,                                /* v2: a side hit steeper than 10 deg only reflects (BALL_SUB_STEP) */
    AIM_MAX = 20,                               /* start aim: up to 50 deg either side of vertical */
    AIM_RATE = 2,                               /* start aim: frames per 2.5 deg step (a side to side swing 1.6 s) */
    WAIT_AUTO = 750,                            /* start: the ball leaves by itself after 15 s without paddle movement
                                                 * (v2, René 2026-12-24: all difficulties; was 5 s, EASY 10 s) */
    CONT_N = 9, CONT_F = 50,                    /* v2 item 23: the continue countdown 9..0, 1 s per digit */
    PAD_EASY = 2,                               /* difficulty EASY: the normal paddle size (32 px) */
    PAD_NORMAL = 3,                             /* difficulty NORMAL: 30 px (HARD: 4, the original's 28 px) */
    SPIN_MAX = 12,                              /* paddle speed: 2 angle steps per px/frame, at most 12 (30 deg) */
    PAD_TOL = 2,                                /* paddle hit: px beyond each end that still count */
    DEMO_T = 6000,                              /* v2 (René 2026-12-24): the demo ends after 120 s */
    /* v2: a falling bonus is caught from the first touch (its bottom row, y + 15, on the paddle's top row 181) until it
     * is below the paddle; sprite y = screen y + 44. The original: only the last 6 frames */
    FALL_V0 = 210, FALL_V1 = 234,
    FALL_W = 16, FALL_TOL = 3,                  /* the bonus picture's width; px beyond each paddle end that still count */
    LOOP_T = 750,                               /* loop breaker fallback: 15 s of play without progress, then ... */
    LOOP_GAP = 50,                              /* ... at most one turn per second */
    NUDGE_MAX = 4,                              /* a turn: up to 4 angle steps (10 deg), growing every 4 turns */
    SPARE_MAX = 4,                              /* v2 item 57: at most 5 lives = 4 spare ones (life icons) */
    SPARE_START = 2,                            /* a game starts with 3 lives, */
    SPARE_EASY = SPARE_MAX,                     /* v2 item 63: on EASY with 5 */
    /* v2 item 60: NORMAL and HARD limit the enlarged paddle; the power tower shows the time left. BIG_EMPTY = the
     * power level that darkens the last box (the bottom two boxes share it), reached in BIG_STEPS steps when the time
     * is up. To tune: frames per step (136 = 2.7 s, 22 steps = 60 s) */
    BIG_EMPTY = 23, BIG_STEPS = 22, BIG_BAND_F = 136,
    LEVEL_END_F = 69,                           /* v2 (René 2026-12-31): the level end, as long as the fanfare
                                                 * (Harve 26978 bytes at period 180: 1.37 s), then the fade */
    LEVEL_SCORE_F = 23, LEVEL_SCORE = 5,        /* the level's bonus: 5 a frame while the tower fills (115 = 1,150
                                                 * points, as the original's 115 frames of 1) */
    FILL_PER0 = 214, FILL_PER_STEP = 3,         /* the fill sound: ScoreSound, one stroke per 2 boxes, its period
                                                 * 214 - 3 * boxes lit (higher as it fills; 180 = the sample) */
    FILL_GAIN = 160, FILL_F = 2,                /* its gain (256 = 1.0) and frames per stroke */
    AUTO_F = 45 * 50,                           /* v2 (René 2026-12-30): the auto bonus's time, all difficulties
                                                 * (René 2027-01-01: 45 s, was 30 s) */
    SLOW_F = 30 * 50,                           /* v2 (René 2027-01-01): the slow ball's time (EASY: the tower's 60 s) */
    SLOW_STEP_F = 12,                           /* then back to full speed: an eighth every 12 frames (NORMAL 1.7 s, HARD 2.4) */
    /* v2: the last 8 s of a timed bonus tick like a grandfather clock (tick, tock, boom: art/clock_tick.wav, blocks
     * of WARN_BLOCK bytes, the boom at 2 * WARN_BLOCK, cut after WARN_*_F frames) and the boxes still lit blink off for WARN_OFF_F frames
     * with each tick. The ticks come faster and a little higher (WARN_AT / WARN_PER). The other effects get quieter
     * (duck_gain, René 2026-12-23): from the first tick 256 - WARN_DUCK0, then WARN_DUCK less with every tick (96 .. 48 of
     * 256); after the boom (WARN_BOOM_F) they come back by DUCK_IN per frame (208 / 9: 23 frames, under 0.5 s). To tune:
     * the two tables, these numbers */
    WARN_N = 25, WARN_BLOCK = 2800, WARN_TICK_F = 5, WARN_TOCK_F = 6, WARN_BOOM_F = 45, WARN_OFF_F = 6,
    WARN_DUCK0 = 160, WARN_DUCK = 2, DUCK_IN = 9
};
static const cg_s32 SHIPTABLE[8] = {2500, 5000, 10000, 25000, 100000, 250000, 0x7fffffff, 0x7fffffff};
static const cg_s32 ORG[25] = {0x0f0, 0x2f0, 0x3f0, 0x4f0, 0x5f0, 0x6f0, 0x7f0, 0x8f0, 0x9f0, 0xaf0, 0xbf0, 0xce0, 0xdd0,
                               0xed0, 0xfc0, 0xfb0, 0xfa0, 0xf90, 0xf80, 0xf70, 0xf60, 0xf50, 0xf30, 0xf00, 0xf00};
/* v2 (René 2027-01-01): an empty band is its own colour at 5/8 brightness (was one grey 0xa9b for all) */
static const cg_s32 DARK[25] = {0x090, 0x190, 0x190, 0x290, 0x390, 0x390, 0x490, 0x590, 0x590, 0x690, 0x690, 0x780, 0x880,
                                0x880, 0x970, 0x960, 0x960, 0x950, 0x950, 0x940, 0x930, 0x930, 0x910, 0x900, 0x900};
#if !CG_ENEMY2   /* the ball sprite's rows, for the original enemy's collision (enemy_hit) */
static const cg_u16 BALL[7][2] = {{0, 0}, {0x38, 0x04}, {0x7C, 0x02}, {0x78, 0x06}, {0x78, 0x06}, {0x70, 0x0E}, {0x00, 0x3C}};
#endif

static cg_s32 mini(cg_s32 a, cg_s32 b) { return a < b ? a : b; }
static cg_s32 maxi(cg_s32 a, cg_s32 b) { return a > b ? a : b; }
static cg_s32 rd16(const cg_u8 *p) { return (cg_s16)((p[0] << 8) | p[1]); }
static cg_s32 rdu16(const cg_u8 *p) { return (p[0] << 8) | p[1]; }
int cg_stage_levels(const cg_u8 *stage)
{
    const cg_u8 *h = stage + CG_STG2_AT;
    cg_s32 n;
    if (h[0] != 'S' || h[1] != 'T' || h[2] != 'G' || h[3] != '2') return 32;
    n = rdu16(h + 4);
    return n < 1 || n > 32 ? 32 : (int)n;
}
/* the levels of the game's stage */
static cg_s32 stage_levels(const CgGame *g) { return cg_stage_levels(g->a->stages[g->stage]); }
/* round half away from zero (f64::round of the Rust core) for CG_FIX values */
static cg_s32 fround(cg_s32 v) { return v >= 0 ? (v + CG_FIX / 2) >> 8 : -((-v + CG_FIX / 2) >> 8); }   /* CG_FIX = 256 */

/* ---- enemy data (enemy.bin) */
#define ETYPE(e, t) ((e) + 2 + 32 + 128 + 20 * (t))   /* type t's 20 bytes */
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
#if !CG_ENEMY2   /* the original's enemies (CG_ENEMY2 0) */
static const cg_u8 *etype(const CgGame *g, cg_s32 t) { return ETYPE(g->a->enemy, t); }
static cg_s32 epath(const CgGame *g, cg_s32 k) { return rdu16(g->a->enemy + 2 + 2 * k); }
static cg_s32 ekind(const CgGame *g, cg_s32 k, cg_s32 i) { return g->a->enemy[2 + 32 + 8 * k + i]; }
#endif

/* drawing is the platform's job; at the points where the Rust core composed its picture, the snapshot for the
 * software renderer (CgView, cg_render.c) */
#if CG_VIEW
/* item 40: the snapshot of the step before is kept for the blended drawing (cg_render_at), moved on once per step */
static void compose_view(CgGame *g)
{
    if (g->view_frame != g->frame + 1) {
        g->prev = g->view; g->prev_frame = g->view_frame; g->view_frame = g->frame + 1;
    }
    cg_view(g, &g->view);
}
#define compose(g) compose_view(g)
#else
#define compose(g)
#endif
static void die(CgGame *g);
/* v2 (René 2027-01-01): ball b's slowing with the slow ball's floor (move_ball; the predictions of demo_land, pull_step) */
#define BALL_SLOW(g, b) ((b)->slow > (g)->slo ? (cg_s32)(b)->slow : (cg_s32)(g)->slo)
static void start_slide(CgGame *g);
static void set_raw(CgGame *g, cg_s32 v);
static void loop_reset(CgGame *g);
static void start_ready(CgGame *g);
static void aim_start(CgGame *g, cg_s32 k);
static void aim_trace(CgGame *g);
static void load_level(CgGame *g);
static void quit_game(CgGame *g);
static void restart(CgGame *g);
static void level_change(CgGame *g, cg_s32 dir, int after_slide);
static void clear_bonus(CgGame *g);
static void no_fall(CgGame *g);
#if CG_ENEMY2
enum { FOE_MOVE = 1, FOE_ARC, FOE_HOVER, FOE_PATROL, FOE_SHADOW, FOE_JUMP, FOE_LEAVE, FOE_AIM, FOE_WISP, FOE_BUILD, FOE_MAGNET };
enum {
    FOE_GATE_X = 120 * 16, FOE_GATE_Y = -6 * 16,   /* where an enemy comes in and leaves (the hole in the top border) */
    FOE_PEEK = 25,                                  /* frames it peeks (a ghost) before it flies */
    FOE_IGNORE = 8,                                 /* frames a ball ignores an enemy it hit */
    FOE_AGAIN = 50,                                 /* a test level's next one after 1 s */
    FOE_GAP_N = 2750, FOE_GAP_H = 1500,             /* the gap (René 2026-12-31): NORMAL 55 .. 65 s, HARD 30 .. 40 s, */
                                                    /* + foe_rnd * 2 (0 .. 510); also the first one after the launch */
    FOE_LOOP_WAIT = 200,                            /* the loop breaker: frames the nudge waits for the bat (4 s) */
    FOE_FLASH = 4, FOE_BREAK_F = 12,                /* the white flash after a hit, the break */
    FOE_SHADOW_T = 8, FOE_SHADOW_STOP = 25, FOE_SHADOW_NEAR = 24 * 16,   /* the boulder's guard (5.1) */
    FOE_BALL_R = 64,                                /* the reach past the body: the ball's radius 3 px + 1 px (René
                                                       2026-12-28: they were a bit hard to catch) */
    FOE_BUILD_MAX = 3, FOE_BUILD_MIN = 10           /* the mason beetle: bricks per level, only while more are left */
};
static void foe_ball(CgGame *g, CgXBall *b);
static int foe_loop(CgGame *g, const CgXBall *b);
static int foe_shot(CgGame *g, cg_s32 h, cg_s32 v);
static void foe_step(CgGame *g);
static void foe_clear(CgGame *g);
static void foe_union(CgGame *g);
/* ball b's centre (as foe_ball) inside the union of the enemies' boxes (foe_union) */
#define FOE_NEAR(g, b) (((b)->x >> 4) + 40 >= (g)->foe_ux0 && ((b)->x >> 4) + 40 <= (g)->foe_ux1 && \
                        ((b)->y >> 4) + 40 >= (g)->foe_uy0 && ((b)->y >> 4) + 40 <= (g)->foe_uy1)
static void foe_level(CgGame *g);
static int foe_test_diff(const CgGame *g, const CgOptions *o);
#endif

/* ---------------------------------------------------------------- display model: changed brick cells */
static void dirty(CgGame *g, int cell)
{
    g->cell_chg = 1;
    if (g->bb_state == 2) g->bb_state = 1;   /* the brick box: shrink it (ball_step) */
    if (g->dirty_n < CG_MAXDIRTY) g->dirty[g->dirty_n++] = (cg_s16)cell;
    else { g->dirty_all = 1; if (g->bb_state != 0) g->bb_state = 3; }   /* (3: nbrk right; 0 stays: a count is due) */
}
/* v2 (René 2026-12-31): a cell value with a brick that can go (CgGame.nbrk counts them: type 8 is indestructible) */
#define CAN_GO(v) ((v) != 0 && ((v) & 31) != 8)
/* every write of the core to a cell (z: g->z + 14 + the cell) goes through here: nbrk stays right */
static void cell_put(CgGame *g, cg_u8 *z, cg_u8 v)
{
    if (CAN_GO(*z)) g->nbrk--;
    if (CAN_GO(v)) g->nbrk++;
    *z = v;
}
/* the bricks that can go in rows t..b (brick_box from the whole field, cg_valid) */
static int brick_count(const CgGame *g, cg_s32 t, cg_s32 b)
{
    const cg_u8 *z, *e;
    int n = 0;
    if (t > b) return 0;
    e = g->z + 14 + (b << 3) + (b << 1) + b + 11;
    for (z = g->z + 14 + (t << 3) + (t << 1) + t; z < e; z++) if (CAN_GO(*z)) n++;
    return n;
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
    s->gain = (cg_s16)gain; s->period = (cg_s16)period; s->looped = (cg_s16)looped; s->pan = -1;
}
static cg_s32 duck_gain(const CgGame *g);   /* v2: the effects get quieter while a timed bonus ticks */
/* v2 (René 2026-12-21): an effect placed at screen x (pixels): pan 0 (left) .. 256 (right) over the field (176 px,
 * * 93 >> 6 instead of a division); the channel stays the original one (it decides which effect restarts which) */
static void sfx_at(CgGame *g, int snd, int frames, int chan, int period, cg_s32 x)
{
    int n = g->nsnd;
    if (!g->sound_on) return;
    sound(g, snd, frames, chan, 0, duck_gain(g), period, -1);
    if (g->nsnd == n) return;
    x = ((x - FIELD_L) * 93) >> 6;
    if (x < 0) x = 0;
    if (x > 256) x = 256;
    g->snd[n].pan = (cg_s16)x;
}
#define BX(b) ((cg_s32)((b)->x >> 8))                                      /* whole pixels of any ball (CG_BALL_X: ball 1) */
#define BY(b) ((cg_s32)((b)->y >> 8))
#define PAD_MID(g) (2 * ((((g)->mous_x & 255) >> 1) + 84) - 129)          /* the paddle's centre (the laser shot) */
#define COL_MID(c) (FIELD_L + 8 + ((c) << 4))                             /* brick column c's centre */
static void sound_level_end(CgGame *g)
{   /* NextLevel: Harve on all 4 channels (ch0/ch3 from byte 2000), one pass, gain 0.5 */
    if (!g->sound_on) return;
    sound(g, CG_SND_FANFARE, 0, 0, 2000, 128, 180, -1);
    sound(g, CG_SND_FANFARE, 0, 1, 0, 128, 180, -1);
    sound(g, CG_SND_FANFARE, 0, 2, 0, 128, 180, -1);
    sound(g, CG_SND_FANFARE, 0, 3, 2000, 128, 180, -1);
}
static cg_s32 home(const CgGame *g) { return g->gx - 32 * CG_FIX - ((PW[g->pad_base] * CG_FIX) >> 1); }   /* gx - 32 - PW/2 (the normal paddle) */

/* ---------------------------------------------------------------- colour cycling (ColorCycle1): counters only */
static void cycle(CgGame *g)
{
    if (g->c1cnt == 0) g->c1cnt = 178;
    g->c1cnt -= 2;
    if (g->c2cnt == 0) g->c2cnt = 182;
    g->c2cnt -= 2;
}

/* ---------------------------------------------------------------- level */
/* v2: the white flash of a hit on a grey brick (cg_game.h CG_HIT_N): the face (x 1..14, y 1..6) all white, half, a quarter */
const cg_u16 cg_hit_mask[CG_HIT_N + 1][8] = {
    { 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000 },
    { 0x0000, 0x7ffe, 0x7ffe, 0x7ffe, 0x7ffe, 0x7ffe, 0x7ffe, 0x0000 },
    { 0x0000, 0x5554, 0x2aaa, 0x5554, 0x2aaa, 0x5554, 0x2aaa, 0x0000 },
    { 0x0000, 0x4444, 0x1110, 0x4444, 0x1110, 0x4444, 0x1110, 0x0000 }
};
/* v2: the crack stage of a grey brick after a hit, [hits in all][hits taken] = round(taken * 7 / (all - 1)): the last stage
 * (CG_CRACK_STAGES) at 1 hit left; up to 8 hits every hit shows a new stage */
static const cg_u8 CRACK_ST[9][8] = {
    { 0, 0, 0, 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0, 0, 0, 0 }, { 0, 7, 0, 0, 0, 0, 0, 0 },
    { 0, 4, 7, 0, 0, 0, 0, 0 }, { 0, 2, 5, 7, 0, 0, 0, 0 }, { 0, 2, 4, 5, 7, 0, 0, 0 },
    { 0, 1, 3, 4, 6, 7, 0, 0 }, { 0, 1, 2, 4, 5, 6, 7, 0 }, { 0, 1, 2, 3, 4, 5, 6, 7 }
};
/* the tile before the first stage of the crack pattern of a grey brick at column col, row row */
static int crack_base(const CgGame *g, cg_s32 col, cg_s32 row)
{
    static const cg_u8 BASE[CG_CRACK_PATS] = { CG_CRACK_TILE - 1, CG_CRACK_TILE + CG_CRACK_STAGES - 1,
                                               CG_CRACK_TILE + 2 * CG_CRACK_STAGES - 1, CG_CRACK_TILE + 3 * CG_CRACK_STAGES - 1 };
    return BASE[(col + (row << 1) + g->level_no) & (CG_CRACK_PATS - 1)];
}
const cg_u16 cg_fade_mask[5][8] = {   /* levels f = 1..5 at [f - 1]: a random order of the 128 pixels (ranks < 24 * f are kept) */
    { 0x1004, 0x2201, 0x0840, 0x4000, 0x2010, 0xb4a1, 0x5002, 0xa009 },
    { 0x1335, 0xa215, 0x0850, 0x6100, 0x601b, 0xbca1, 0xdc1a, 0xa519 },
    { 0x1735, 0xa7d5, 0x6a58, 0xe1a2, 0xe23b, 0xbea1, 0xfd9b, 0xa57b },
    { 0xf73f, 0xa7fd, 0xeb59, 0xeffe, 0xe23f, 0xfea3, 0xfddf, 0xaf7b },
    { 0xffff, 0xffff, 0xebfb, 0xffff, 0xe7ff, 0xffff, 0xffdf, 0xff7b }
};
const cg_u16 cg_glint_mask[CG_GLINT_N + 1][8] = {   /* a band of 3 pixels, leaning, moving right */
    { 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000 },
    { 0x0000, 0x3800, 0x7000, 0x7000, 0x6000, 0x6000, 0x4000, 0x0000 },
    { 0x0000, 0x0700, 0x0e00, 0x0e00, 0x1c00, 0x1c00, 0x3800, 0x0000 },
    { 0x0000, 0x00e0, 0x01c0, 0x01c0, 0x0380, 0x0380, 0x0700, 0x0000 },
    { 0x0000, 0x001c, 0x0038, 0x0038, 0x0070, 0x0070, 0x00e0, 0x0000 },
    { 0x0000, 0x0002, 0x0006, 0x0006, 0x000e, 0x000e, 0x001c, 0x0000 },
    { 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0002, 0x0000 }
};
static void load_level(CgGame *g)
{
    /* v2 (René 2026-12-23): the demo always plays the demo level (art/demo_level.json), also after clearing it */
    const cg_u8 *lv = g->demo && g->a->demo ? g->a->demo : g->a->stages[g->stage] + (g->level_no - 1) * 190;
    cg_u8 *d = g->z, *k = g->fkeep, *f;
    int i;
    /* pointers and 10 bytes a pass (v2 2027-01-01, the Amiga's frame time: the plain index loops of this function ran
     * 263 raster lines, a lost frame at every level start) */
    for (i = 19; i; i--, d += 10, lv += 10) {
        d[0] = lv[0]; d[1] = lv[1]; d[2] = lv[2]; d[3] = lv[3]; d[4] = lv[4];
        d[5] = lv[5]; d[6] = lv[6]; d[7] = lv[7]; d[8] = lv[8]; d[9] = lv[9];
    }
    for (i = 61; i; i--, d += 10) {   /* z[190..799] */
        d[0] = 0; d[1] = 0; d[2] = 0; d[3] = 0; d[4] = 0; d[5] = 0; d[6] = 0; d[7] = 0; d[8] = 0; d[9] = 0;
    }
    if (g->opt.difficulty == CG_DIFF_EASY) {
        /* v2 (René 2026-12-20): EASY halves the hits of a grey brick (type 7), rounded up, at least 2 (the cell's
         * bits 5..7 count the hits, 0 = 8; each hit subtracts 32, see brick_hit) */
        for (i = 14; i < 190; i++) {
            if ((g->z[i] & 31) == 7) {
                int h = g->z[i] >> 5;
                if (h == 0) h = 8;
                if (h > 2) {
                    h = (h + 1) >> 1;
                    if (h < 2) h = 2;
                    g->z[i] = (cg_u8)(7 + ((h & 7) << 5));
                }
            }
        }
    }
    g->glint_n = 0;
    for (i = 0, d = g->z + 14, f = g->fl; i < 176; i++, d++) {   /* one pass over the cells */
        *f++ = 0; *k++ = 0;
        if (*d != 0) {
            int t = *d & 31;
            if (t == 7) d[352] = 7;   /* v2: the grey bricks' tiles: intact */
            else if (CG_IS_BONUS(t)) { g->glint_last[g->glint_n] = 0; g->glint_c[g->glint_n++] = (cg_u8)i; }
        }
    }
    g->en_col_on = 0;   /* the picture palette again (also colours 21/22) */
#if CG_ENEMY2
    foe_level(g);
#endif
    g->fl_any = 0;
    g->bfade_n = 0;
    g->hit_n = 0;
    g->rub.on = 0;
    g->glint_k = g->glint_t = 0; g->glint_i = 0;
    g->glint_now = g->glint_prev = 0; g->glint_at = CG_GLINT_MIN;   /* the first glint a second after the start */
    g->bricks_dirty = 1;
    g->dirty_all = 1;
    g->bb_state = 0;
    g->cleared = 0;
}
/* v2: the fade of the destroyed bricks, at the end of every step: counts down, redraws at every other count (the dither level
 * changes) and at the end. A redraw waits for a step in which no other brick changed, so there is one per frame at most and
 * never one on top of a hit (the Amiga's drawing time); the oldest fade goes first. */
static void fade_step(CgGame *g)
{
    const cg_u8 *c = g->fade_c;
    cg_u8 *d = g->fade_c;
    int n, left = 0;
    for (n = g->bfade_n; n; n--, c++) {
        int i = *c;
        cg_u8 *f = g->z + 542 + i;
        if (!(*f & 1)) --*f;
        else if (!g->cell_chg) { --*f; g->bricks_dirty = 1; dirty(g, i); }
        if (*f) { *d++ = (cg_u8)i; left++; }
    }
    g->bfade_n = (cg_u8)left;
}
/* v2: the white flash of a hit on a grey brick (cg_game.h CG_HIT_N), at the end of every step: the next step after
 * CG_HIT_F frames, but only in a step in which no other brick changed (as fade_step); cell = the brick's cell 0..175
 * (z[14 + cell]), as kept in hit_c */
static void hit_start(CgGame *g, int cell)
{
    int k;
    /* hit_c[k] is read only with k < hit_n <= CG_HIT_MAX (hit_n grows only below, at most to CG_HIT_MAX; hit_step
     * only shrinks it; state check BAD(hit_n > CG_HIT_MAX)): cppcheck does not know that bound */
    /* cppcheck-suppress arrayIndexOutOfBoundsCond */
    for (k = 0; k < g->hit_n && g->hit_c[k] != cell; k++) {}
    if (k == g->hit_n) {
        if (k == CG_HIT_MAX) return;   /* no flash: the crack is drawn all the same */
        g->hit_c[g->hit_n++] = (cg_u8)cell;
    }
    g->hit_t[k] = 0;
    g->fkeep[cell] = 1;
}
static void hit_step(CgGame *g)
{
    int k, n = 0;
    for (k = 0; k < g->hit_n; k++) {
        int cell = g->hit_c[k];
        cg_u8 t = g->hit_t[k];
        if (g->z[14 + cell] == 0) { g->fkeep[cell] = 0; continue; }   /* gone (it fades, the rubble took it): nothing to draw */
        if (t < CG_HIT_F) t++;
        if (t >= CG_HIT_F && !g->cell_chg) {
            t = 0;
            g->fkeep[cell] = (cg_u8)(g->fkeep[cell] == CG_HIT_N ? 0 : g->fkeep[cell] + 1);
            g->bricks_dirty = 1;
            dirty(g, cell);
            if (!g->fkeep[cell]) continue;
        }
        g->hit_c[n] = (cg_u8)cell; g->hit_t[n++] = t;
    }
    g->hit_n = (cg_u8)n;
}
/* ---- v2 item 39: the falling rubble of a cleared row (cg_game.h CgRubble) */
int cg_row_clear(CgGame *g, int row, int col)
{
    CgRubble *r = &g->rub;
    CgPiece *p;
    cg_u8 *z = g->z + 14 + (row << 3) + (row << 1) + row, *st = r->st, *nx = r->nx, *tile = r->tile;
    int c, n;
    if (r->on) return 0;
    r->on = 1; r->row = (cg_u8)row; r->hit = (cg_u8)col; r->h = 0; r->nchg = 0; r->snd = 0; r->turn = 0; r->air = 0;
    /* v2 (René 2026-12-24, the Amiga's frame time): pointers instead of indices (vbcc: 32-bit index arithmetic), the tile
     * as brick_tile inline, the next frame 2 * the distance from the hit counted down to it and up after it */
    for (c = 0, n = col << 1; c < 11; c++, z++, st++, nx++, tile++) {
        int v = *z, tt = v & 31;
        *tile = (cg_u8)(tt <= 6 ? tt : tt == 7 ? z[352] : CG_IS_BONUS(tt) ? tt + CG_BONUS_TILE : 9);
        *nx = (cg_u8)n;
        if (c < col) n -= 2; else n += 2;
        if (v == 0 || v == 8) *st = CG_RUB_GONE;
        else { *st = CG_RUB_WAIT; cell_put(g, z, 1); }   /* neutral: no glint, no bonus, no hits */
    }
    for (c = CG_RUB_N, p = r->p; c; c--, p++) { p->live = 0; p->n = 0; }
    return 1;
}
/* the next place of a piece in column c, and what is visible of it */
static void piece_move(CgGame *g, CgPiece *p, int c)
{
    cg_s16 y = (cg_s16)(p->y + p->v), cy;
    cg_u8 n = 4, skip = 0;
    p->y = y; p->v = (cg_s16)(p->v + p->a);
    y >>= 7;
    cy = (cg_s16)(y - 7);
    if (y >= CG_RUB_END) { n = 0; p->live = 0; g->rub.air--; }
    else if (cy < 0) { skip = (cg_u8)-cy; n = (cg_u8)(4 + cy); }   /* the hop of the top row: behind the frame */
    else if (cy < 16 * 8) {   /* the brick area: not over a brick, nor over one fading out */
        cg_u16 i = (cg_u16)(cy >> 3), k = (cg_u16)(8 - (cy & 7));
        const cg_u8 *z = g->z + 14 + (cg_u16)((i << 3) + (i << 1) + i + c);
        if (k < 4) {   /* it lies in two cells */
            if (i < 15 && (z[11] || z[539])) n = (cg_u8)k;
            if (z[0] || z[528]) { skip = (cg_u8)k; n = (cg_u8)(n - k); }
        } else if (z[0] || z[528]) n = 0;
    }
    p->top = (cg_u8)(y + skip); p->skip = skip; p->n = n;
}
/* column c breaks: the cell is empty now, its pieces start where the brick was */
static void row_break(CgGame *g, int c)
{
    static const cg_u8 ACC[4] = {0, 8, 16, 24};   /* every brick's halves fall a little differently */
    CgRubble *r = &g->rub;
    CgPiece *p = r->p + c * CG_RUB_PER;
    int n, ci = 14 + (r->row << 3) + (r->row << 1) + r->row + c, y = 7 + (r->row << 3);
    cell_put(g, g->z + ci, 0);
    g->fkeep[ci - 14] = 0;
    r->air += CG_RUB_PER;
    for (n = 0; n < CG_RUB_PER; n++, p++) {
        int up = CG_RUB_UP(n) != 0, a = 133 + ACC[((c << 2) + c + n + CG_RUB_RIGHT(n)) & 3] + (up ? 0 : 36);   /* the upper ones never overtake the lower ones */
        p->top = (cg_u8)(up ? y : y + 4); p->n = 4; p->skip = 0; p->live = 1;
        p->y = (cg_s16)(p->top << 7);
#if CG_RUB_WIDE   /* the same fall in steps of 3 frames: a * 9 / 4, the hop * 3 / 2 */
        p->a = (cg_s16)((a << 1) + (a >> 2));
        p->v = (cg_s16)((p->a >> 1) - (up ? 268 : 0));
#else
        p->a = (cg_s16)a;
        p->v = (cg_s16)((a >> 1) - (up ? 179 : 0));   /* and hop up first */
#endif
    }
}
/* one frame of the effect, at the start of the step: first the pieces, then the bricks. v2 (René 2026-12-24, the Amiga's frame
 * time): pointers instead of indices (vbcc: 32-bit index arithmetic), CG_RUB_WIDE only the columns whose turn it is, the
 * bricks from the hit outwards with a pointer to each side, done after the second change (busy is then set: what the
 * other columns could still do) */
static void row_step(CgGame *g)
{
    CgRubble *r = &g->rub;
    CgPiece *p;
    cg_u8 *sr, *nr, *sl, *nl;
    int c, d, h, hit = r->hit, busy = r->air;
    h = ++r->h;
    if (++r->turn == CG_RUB_EVERY) r->turn = 0;
    if (busy) {
#if CG_RUB_WIDE   /* the columns c with c % CG_RUB_EVERY == turn, both pieces */
        for (c = r->turn, p = r->p + (c << 1); c < 11; c += CG_RUB_EVERY, p += CG_RUB_EVERY * CG_RUB_PER) {
            if (p[0].live) piece_move(g, p, c);
            if (p[1].live) piece_move(g, p + 1, c);
        }
#else
        int n, k = 0;
        for (c = 0, p = r->p; c < 11; c++, p += CG_RUB_PER) {   /* k = c % CG_RUB_EVERY */
            for (n = 0; n < CG_RUB_PER; n++) if (p[n].live && ((n + k) & 1) == r->turn) piece_move(g, p + n, c);
            if (++k == CG_RUB_EVERY) k = 0;
        }
#endif
    }
    r->nchg = 0;
    /* column c (its state at s, its next frame at x), distance d from the hit: as before, one column after the other */
#define ROW_COL(s, x, cc) do { \
        if (*(s) != CG_RUB_GONE) { \
            busy = 1; \
            if (*(x) <= h) { \
                r->chg[r->nchg++] = (cg_u8)(cc); \
                *(x) = (cg_u8)(h + 2); \
                if (++*(s) == CG_RUB_GONE) row_break(g, (cc)); \
                else if (*(s) == CG_RUB_WHITE && d > r->snd) {   /* the brick sound, lower with the distance, channels 0 and 1 in turn */ \
                    r->snd = (cg_u8)d; \
                    sfx_at(g, CG_SND_BRICK, 8, d & 1, 180 + (d << 4), COL_MID(cc)); \
                } \
            } \
        } } while (0)
    sr = sl = r->st + hit;
    nr = nl = r->nx + hit;
    for (d = 0; d < 11; d++, sr++, nr++, sl--, nl--) {   /* from the hit brick outwards: right, then left */
        if (hit + d > 10 && hit - d < 0) break;   /* both sides past the row */
        if (hit + d <= 10) { ROW_COL(sr, nr, hit + d); if (r->nchg == 2) break; }
        if (d && hit - d >= 0) { ROW_COL(sl, nl, hit - d); if (r->nchg == 2) break; }
    }
#undef ROW_COL
    if (!busy) r->on = 0;
}
/* z index ci: the brick of type tt is destroyed and fades out */
static void fade_start(CgGame *g, cg_s32 ci, cg_s32 tt)
{
    if (g->bfade_n >= CG_FADE_MAX) return;
    if (tt != 7) g->z[ci + 352] = (cg_u8)(tt <= 6 ? tt : CG_IS_BONUS(tt) ? tt + CG_BONUS_TILE : 9);   /* grey: set by brick_hit */
    g->z[ci + 528] = CG_FADE_F;
    g->fade_c[g->bfade_n++] = (cg_u8)(ci - 14);
}
/* v2: the glint over the bonus bricks, at the end of every step. A step in which another brick changes is waited for, so that the
 * glint never adds to the redraw of a hit. Its clock runs only during the play (not while paused, not between two balls). No rnd(). */
static void glint_set(CgGame *g, int k)
{
    int c = g->glint_c[g->glint_i];
    g->glint_k = (cg_u8)k; g->glint_t = 0;
    g->fkeep[c] = (cg_u8)k;
    g->bricks_dirty = 1;
    dirty(g, c);
}
/* the bricks that are gone leave the list; glint_i = the next brick after glint_i that is left */
static void glint_next(CgGame *g)
{
    const cg_u8 *c = g->glint_c, *z = g->z + 14;
    const cg_u16 *l = g->glint_last;
    cg_u8 *cd = g->glint_c;
    cg_u16 *ld = g->glint_last;
    int k, n = 0, next = 0, i = g->glint_i;
    for (k = g->glint_n; k; k--, c++, l++, i--) {
        int t = z[*c] & 31;
        if (CG_IS_BONUS(t)) { *cd++ = *c; *ld++ = *l; n++; if (i >= 0) next = n; }
    }
    g->glint_n = (cg_s16)n;
    g->glint_i = (cg_s16)(next >= n ? 0 : next);
}
/* a glint is over: when the next one starts. Evenly spread over the period for the number of bricks left, but not later than the
 * period after that brick's last glint (when many bricks went at once the wait would grow), and never closer than CG_GLINT_MIN. */
static void glint_plan(CgGame *g)
{
    static const cg_u16 GAP[11] = {500, 500, 250, 167, 125, 100, 83, 71, 63, 56, 50};   /* CG_GLINT_PERIOD / bricks (no division) */
    cg_u16 at, due;
    glint_next(g);
    if (!g->glint_n) return;
    at = (cg_u16)(g->glint_prev + (g->glint_n > 10 ? CG_GLINT_MIN : GAP[g->glint_n]));
    due = (cg_u16)(g->glint_last[g->glint_i] + CG_GLINT_PERIOD);
    if ((cg_s16)(cg_u16)(due - at) < 0) at = due;
    due = (cg_u16)(g->glint_prev + CG_GLINT_MIN);
    if ((cg_s16)(cg_u16)(at - due) < 0) at = due;
    g->glint_at = at;
}
static void glint_step(CgGame *g)
{
    int t;
    if (!g->glint_n) return;
    if (g->glint_k) {
        int c = g->glint_c[g->glint_i];
        if (g->phase == CG_PLAY) g->glint_now++;
        t = g->z[14 + c] & 31;
        if (!CG_IS_BONUS(t)) { g->fkeep[c] = 0; g->glint_k = g->glint_t = 0; glint_plan(g); return; }   /* hit: already drawn */
        if (g->phase != CG_PLAY) { glint_set(g, 0); glint_plan(g); return; }
        if (g->glint_t < CG_GLINT_F) g->glint_t++;
        if (g->glint_t < CG_GLINT_F || g->cell_chg) return;
        glint_set(g, g->glint_k == CG_GLINT_N ? 0 : g->glint_k + 1);
        if (!g->glint_k) glint_plan(g);
        return;
    }
    if (g->phase != CG_PLAY) return;
    g->glint_now++;
    if ((cg_s16)(cg_u16)(g->glint_now - g->glint_at) < 0 || g->cell_chg) return;   /* most frames end here */
    t = g->z[14 + g->glint_c[g->glint_i]] & 31;
    if (!CG_IS_BONUS(t)) { glint_next(g); if (!g->glint_n) return; }   /* hit meanwhile: the next one takes its turn */
    g->glint_prev = g->glint_last[g->glint_i] = g->glint_now;
    glint_set(g, 1);
}
/* v2 (René 2026-12-23): the shine of the brown bricks (create_flash) runs as a wave, one brick more per frame in
 * row order, so that at most 8 shine at a time (the Amiga drew 30 and more in one frame too late: most of them never
 * showed). fl SHINE_WAIT + d: the brick starts in d frames (then 149, as a single flash) */
#define SHINE_WAIT 160
static void flash_step(CgGame *g)
{
    cg_u8 *f = g->fl, *e = g->fl + 176;
    int any = 0;
    if (!g->fl_any) return;   /* nothing flashes: the loop would change nothing */
    for (; f < e; f++) {   /* pointers (vbcc: no index arithmetic for the many empty cells) */
        cg_u8 v = *f;
        int i;
        if (!v) continue;
        any = 1;   /* stays set while a flash waits under an empty cell (z = 0 skips it, as in Rust) */
        i = (int)(f - g->fl);
        if (v >= SHINE_WAIT) {   /* waiting for its turn in the wave (gone meanwhile: no shine) */
            if (g->z[14 + i] == 0) *f = 0;
            else { v--; *f = v < SHINE_WAIT ? 149 : v; }
            continue;
        }
        if (g->z[14 + i] == 0) continue;
        v++;
        if (v == 9 || v == 157) { *f = 0; continue; }
        *f = v; g->fkeep[i] = v;
        g->bricks_dirty = 1;
        dirty(g, i);
    }
    g->fl_any = (cg_u8)any;
}
static void create_flash(CgGame *g)
{
    int i, k = 0;
    for (i = 0; i < 176; i++) {
        int n = g->z[14 + i] & 15;
        if (n == 8) {   /* v2: only the indestructible brick shines (the grey one shows cracks); as a wave (flash_step) */
            g->fl[i] = (cg_u8)(k == 0 ? 149 : k > 255 - SHINE_WAIT + 1 ? 255 : SHINE_WAIT - 1 + k);
            g->fl_any = 1;
            k++;
        }
    }
}
static void level_change(CgGame *g, cg_s32 dir, int after_slide)
{
    if (g->phase != CG_PLAY && g->phase != CG_SLIDE) return;
    g->lv_dir = dir;
    g->lv_slide = (cg_u8)after_slide;
    g->phase = CG_PDOWN;
    g->fade_n = 0;
    g->big_n = 0; g->door_n = 0; g->las_n = 0; g->auto_n = 0; g->duck = 0; g->duck_hold = 0;   /* the tower fills with the countdown (tower_show) */
    g->slo_n = 0; g->slo_f = 0; g->slo = 0;
    sound_level_end(g);
}
static void finish_level_change(CgGame *g)
{
    g->size = g->pad_base; g->ext = 0; g->ex_cnt = 0; g->door = 0; g->door_k = 0; g->smash = 0; g->hold = 0; g->laser = 0; g->autop = 0;
    g->shot_n = 0; g->shot_t = 255; no_fall(g);
    g->big_n = 0; g->las_n = 0; g->auto_n = 0;
    g->slo_n = 0; g->slo_f = 0; g->slo = 0;
    load_level(g);
    start_ready(g);
    g->pad_x = g->mous_x;
    g->phase = CG_HELL;
    g->fade_n = 16; g->hell_play = 0;
}
static void apply_level_change(CgGame *g)
{
    cg_s32 nl = g->level_no + g->lv_dir;
    if (g->lv_dir > 0 && nl > stage_levels(g)) { g->phase = CG_BLACK; g->finished = 1; return; }   /* EndGame */
    g->level_no = maxi(1, nl);   /* v2: no coconut game (the original: every 3rd change, LGameCnt, the picture stays) */
    g->pic_no = CG_NEXT_PIC(g->pic_no);
    finish_level_change(g);
}
static void score_sound(CgGame *g, cg_s32 period)
{   /* CountIt: ScoreSound on channels 0 (whole sample) and 1 (from byte 500), both looping; period 0 = stop */
    if (g->sound_on || period == 0) {
        sound(g, CG_SND_SCORE, 0, 0, 0, 128, 180, period);
        sound(g, CG_SND_SCORE, 0, 1, 500, 128, 180, period);
    }
}
static cg_s16 start_lives(const CgGame *g)   /* the spare lives of a new game */
{
    if (g->opt.demo) return 0;
    return g->opt.difficulty == CG_DIFF_EASY ? SPARE_EASY : SPARE_START;
}
static void restart(CgGame *g)
{
    int k;
    g->quitting = 0; g->hole_frame = -1; g->finished = 0; g->by_lives = 0; g->stc = 0;
    g->level_no = mini(stage_levels(g), maxi(1, g->opt.level));
    g->pic_no = mini(CG_PICS, maxi(1, g->opt.pic));
    score_sound(g, 0);
    g->pending_next = 0;
    g->lives = start_lives(g);
    g->score = 0; g->frozen = 0; g->power = 0; g->demo_t = 0;
    for (k = 0; k < 25; k++) g->pw_col[k] = k <= BIG_EMPTY ? DARK[k] : ORG[k];   /* v2: empty (tower_empty) */
    g->pw_d0 = BIG_EMPTY;
    no_fall(g);
    g->door = 0; g->door_k = 0; g->door_n = 0;
    load_level(g);
    start_ready(g);
    /* v2 (René 2026-12-18): a game starts with the fade in of a level change (CG_HELL, 16 frames; then straight into the
     * play: the tower and the field are fresh) */
    g->phase = CG_HELL; g->fade_n = 16; g->hell_play = 1; g->game_paused = 0; g->size = g->pad_base; g->ext = 0; g->big_n = 0;
    g->duck = 0; g->duck_hold = 0;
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
/* v2 (Amiga frame time): the same place for a score that went up from the one of place d (1..100, 0 = below the
 * list): the list falls, so the place only climbs; step up from d instead of searching from place 1 (a low score
 * walked the whole list, ~4,000 cycles per brick hit). A pointer, no index math (vbcc). */
static cg_s32 position_up(const CgGame *g, cg_s32 d, cg_s32 sc)
{
    const cg_s32 *h;
    if (d == 0) d = 101;
    h = g->hi + (d - 1);   /* h[-1] = place d - 1 */
    while (d > 1 && !(h[-1] > sc)) { d--; h--; }
    return d == 101 ? 0 : d;
}
/* v2 (René 2026-12-23): after a continue the score stays (g->frozen): the hall of fame gets the score of the first
 * game over, the HUD shows it in grey */
static void add_score(CgGame *g, cg_s32 n) { if (!g->frozen) g->score += n; }
static void add_life(CgGame *g)
{
    if (g->lives < SPARE_MAX) { g->lives++; g->life_move = CG_LIFE_F; }
}

static void update_score(CgGame *g)
{
    if (g->score != g->pos_score) {   /* place and points depend only on the score (the list does not change) */
        if (g->pos_score >= 0 && g->score > g->pos_score) g->place = position_up(g, g->place, g->score);
        else g->place = get_position(g, g->score);   /* the first time, or a lower score (a continue) */
        g->pos_score = g->score;
        if (g->place == 1) g->points = 0;
        else g->points = g->hi[(g->place == 0 ? 100 : g->place) - 2] - g->score;
    }
    if (g->score >= g->hi_score) g->hi_score = g->score;
    if (g->score >= SHIPTABLE[g->stc]) { if (!g->demo) add_life(g); g->stc++; }
}

/* ---------------------------------------------------------------- power tower */
/* v2 (René 2026-12-24): the tower shows only the time left of a timed bonus (enlarge, door, laser on NORMAL / HARD, the
 * auto paddle everywhere: the clock in the last 8 s, the gong at the end); nothing else fills it in play (the original:
 * the enemy touch and the laser, past 240 the paddle blew up). v2 (René 2026-12-31): empty (all dark) at rest; a catch
 * fills it to the time it gives, one box per frame with the fill sound; the level end fills it up.
 * Bands 0..d0 dark (used up), the others in their colours; called every frame. v2 item 60: fewer dark bands than
 * shown come back one band per frame (the enlarge time ends or starts: no jump) */
static void tower_show(CgGame *g, cg_s32 d0)
{
    int k;
    if (d0 == g->pw_d0) return;   /* pw_col already shows this level */
    if (d0 < g->pw_d0) { g->pw_col[g->pw_d0] = ORG[g->pw_d0]; g->pw_d0--; return; }
    for (k = 0; k < 25; k++) g->pw_col[k] = k <= d0 ? DARK[k] : ORG[k];
    g->pw_d0 = d0;
}
static void tower_empty(CgGame *g) { g->pw_d0 = -1; tower_show(g, BIG_EMPTY); }   /* at once */
/* the start of a timed bonus of `full` frames: tower steps left and frames of the first one. A shorter time (the auto
 * bonus's 30 s, the test time bonus_s: the shorter one) starts partway down the tower, so its end is the same as
 * after 60 s */
static void timer_start(const CgGame *g, cg_s16 *n, cg_s16 *f, cg_s16 full)
{
    cg_s16 left = (cg_s16)(g->opt.bonus_s * 50), k = 1;
    if (left == 0 || left > full) left = full;
    if (left >= BIG_STEPS * BIG_BAND_F) { *n = BIG_STEPS; *f = BIG_BAND_F; return; }
    while (left > BIG_BAND_F) { left -= BIG_BAND_F; k++; }
    *n = k; *f = left;
}
/* bonus 11 (and the E key): grow the paddle, on NORMAL / HARD for a limited time (again = the full time) */
static void enlarge(CgGame *g)
{
    g->ext = 1;
    if (g->opt.difficulty != CG_DIFF_EASY) { timer_start(g, &g->big_n, &g->big_f, BIG_STEPS * BIG_BAND_F); }
}
/* bonus 15 (and the L key): open the door, on NORMAL / HARD for the same limited time (again = the full time) */
static void open_door(CgGame *g)
{
    g->door = 1;
    if (g->opt.difficulty != CG_DIFF_EASY) { timer_start(g, &g->door_n, &g->door_f, BIG_STEPS * BIG_BAND_F); }
}
/* bonus 9 (and the cheat's laser key): the laser, cold, on NORMAL / HARD for the same limited time */
static void laser_on(CgGame *g)
{
    g->laser = 1; g->las_heat = 0;
    if (g->opt.difficulty != CG_DIFF_EASY) { timer_start(g, &g->las_n, &g->las_f, BIG_STEPS * BIG_BAND_F); }
}
/* v2 (René 2027-01-01): the slow ball's time is up, or another bonus ends it: back to full speed, an eighth of slowing
 * every SLOW_STEP_F frames (big_step) */
static void slow_end(CgGame *g)
{
    if (g->slo_n == 0) return;
    g->slo_n = 0;
    g->slo_f = SLOW_STEP_F;
}
/* The ticks by the frames left (8 s = 400 on): the pause shrinks from 25 to 9 frames; the Paula period falls from 180
 * (the sample as it is) to 133 (a third higher) */
static const cg_s16 WARN_AT[WARN_N] = {400, 375, 351, 328, 306, 285, 264, 245, 226, 208, 191, 174, 158, 143, 128, 114,
                                       100, 87, 75, 63, 51, 40, 30, 19, 10};
static const cg_s16 WARN_PER[WARN_N] = {180, 177, 174, 172, 169, 166, 164, 162, 160, 157, 155, 153, 152, 150, 148, 146,
                                        145, 143, 142, 140, 139, 138, 137, 135, 134};
/* frames left of the running timer (the door's ends first, see power_step), -1 = none or more than 3 steps */
static cg_s32 warn_left(const CgGame *g)
{
    cg_s32 n = g->door_n ? g->door_n : g->big_n ? g->big_n : g->las_n ? g->las_n : g->auto_n ? g->auto_n : g->slo_n,
           f = g->door_n ? g->door_f : g->big_n ? g->big_f : g->las_n ? g->las_f : g->auto_n ? g->auto_f : g->slo_f;
    if (n < 1 || n > 3) return -1;   /* WARN_AT[0] <= 2 * BIG_BAND_F + 1 */
    return n == 3 ? 2 * BIG_BAND_F + f : n == 2 ? BIG_BAND_F + f : f;
}
/* the last tick that has come (0..WARN_N - 1), -1 = none yet */
static int warn_idx(cg_s32 left)
{
    int k = 0;
    if (left < 0) return -1;
    while (k < WARN_N && left <= WARN_AT[k]) k++;
    return k - 1;
}
/* the tick whose first `len` frames the running timer is in, -1 = none */
static int warn_tick(const CgGame *g, cg_s32 len)
{
    cg_s32 left = warn_left(g);
    int i = warn_idx(left);
    return i >= 0 && left > WARN_AT[i] - len ? i : -1;
}
/* gain of the other effects: 256 less the ducking of big_step (never 128: the Amiga plays 128 at full volume, that is
 * the desktop's mix-down of the level fanfare) */
static cg_s32 duck_gain(const CgGame *g)
{
    return g->duck == 128 ? 127 : 256 - g->duck;
}
static void auto_end(CgGame *g);
static void big_step(CgGame *g)
{
    int i, boom = 0;
    if (g->big_n && !--g->big_f) {
        g->big_f = BIG_BAND_F;
        if (--g->big_n == 0) { g->ext = -1; boom = 1; }   /* time is up: shrink back to the normal size */
    }
    if (g->door_n && !--g->door_f) {
        g->door_f = BIG_BAND_F;
        if (--g->door_n == 0) { g->door = 0; boom = 1; }   /* time is up: the gate closes */
    }
    if (g->las_n && !--g->las_f) {
        g->las_f = BIG_BAND_F;
        if (--g->las_n == 0) { g->laser = 0; boom = 1; }   /* the laser is off */
    }
    if (g->auto_n && !--g->auto_f) {
        g->auto_f = BIG_BAND_F;
        if (--g->auto_n == 0) { auto_end(g); boom = 1; }   /* the paddle is the player's again */
    }
    if (g->slo_n != 0) {   /* the slow ball */
        if (--g->slo_f == 0) {
            g->slo_f = BIG_BAND_F;
            if (--g->slo_n == 0) { g->slo_f = SLOW_STEP_F; boom = 1; }   /* time is up: speeding up (below) */
        }
    } else if (g->slo != 0 && --g->slo_f == 0) {   /* back to full speed, an eighth a step */
        g->slo--;
        g->slo_f = SLOW_STEP_F;
    }
    i = warn_tick(g, 1);
    if (i >= 0 && g->sound_on)   /* tick, tock, tick ...: the two halves of the sample, at their own pitch */
        sound(g, CG_SND_CLOCK, i & 1 ? WARN_TOCK_F : WARN_TICK_F, 3, i & 1 ? WARN_BLOCK : 0, 256, WARN_PER[i], -1);
    if (boom && g->sound_on) sound(g, CG_SND_CLOCK, WARN_BOOM_F, 3, 2 * WARN_BLOCK, 256, 180, -1);   /* ... BOOM */
    /* the ducking of the other effects (duck_gain): set by the ticks, held while the boom sounds, then faded out (also
     * when the timer stops without a boom: a lost life, the keys) */
    i = warn_idx(warn_left(g));
    if (i >= 0) { g->duck = (cg_s16)(WARN_DUCK0 + WARN_DUCK * i); g->duck_hold = 0; }
    else if (boom) g->duck_hold = WARN_BOOM_F;
    else if (g->duck_hold) g->duck_hold--;
    else if (g->duck > DUCK_IN) g->duck -= DUCK_IN;
    else g->duck = 0;
}
static void power_step(CgGame *g)
{
    cg_s32 d0 = g->pw_d0;
    if (warn_tick(g, WARN_OFF_F) >= 0) {   /* v2: the boxes still lit blink off with each tick */
        int k;
        for (k = 0; k < 25; k++) g->pw_col[k] = DARK[k];
        g->pw_d0 = -1;   /* tower_show redraws it at once */
        return;
    }
    /* v2: the door's time (with another one running it ends first: catching the door ends the enlargement and the
     * laser, they can only be caught after it), else the enlarge or the laser time (never both: catching one ends
     * the other), else the auto bonus's (it ends the enlargement and the laser too), else the slow ball's (v2
     * 2027-01-01; the same), else empty */
    tower_show(g, g->door_n ? BIG_EMPTY - g->door_n : g->big_n ? BIG_EMPTY - g->big_n :
                  g->las_n ? BIG_EMPTY - g->las_n : g->auto_n ? BIG_EMPTY - g->auto_n :
                  g->slo_n ? BIG_EMPTY - g->slo_n : BIG_EMPTY);
    if (g->pw_d0 < d0 && (g->pw_d0 & 1) == 0 && g->sound_on)   /* a box more: the fill sound, every second one */
        sound(g, CG_SND_SCORE, FILL_F, 3, 0, FILL_GAIN, FILL_PER0 - FILL_PER_STEP * (BIG_EMPTY - g->pw_d0), -1);
}
static void start_restore(CgGame *g, int flash_all)
{
    g->power = 0; g->phase = CG_PRESTORE; g->rp_k = 0; g->rp_next = flash_all;
    tower_empty(g);   /* v2 (René 2026-12-31): a new level or life starts with an empty tower */
    g->mark[0] = -1;   /* v2 item 71: the paddle may move meanwhile (no trace before the next ready_step) */
    g->mark[1] = -1;
    g->mk_ok = 0;
}
static void start_flash_all(CgGame *g) { g->phase = CG_FLASHALL; g->fa_k = 0; create_flash(g); }

/* ---------------------------------------------------------------- ball direction and rest position */
/* the velocity of angle k (-24..24, negative = left), upward or downward, from the difficulty's table (g->vel) */
static void ball_dir(const CgGame *g, cg_s16 *vx, cg_s16 *vy, cg_s32 k, int up)
{
    cg_s32 a = k < 0 ? -k : k;
    if (a > 24) a = 24;
    *vx = (cg_s16)(k < 0 ? -g->vel[a][0] : g->vel[a][0]);
    *vy = (cg_s16)(up ? -g->vel[a][1] : g->vel[a][1]);
}
/* v2 (René 2026-12-12): the ball never goes (nearly) straight up or down: a ball at 0 deg is turned by no wall and
 * mirrored straight back by a still paddle. An angle index under K_MIN keeps its side, 0 goes to side (> 0 = right). */
static cg_s32 min_angle(cg_s32 k, cg_s32 side)
{
    if (k >= K_MIN || k <= -K_MIN) return k;
    return k > 0 || (k == 0 && side > 0) ? K_MIN : -K_MIN;
}
/* the start aim pointer: dots at 6, 10, 14, 18 px from the ball's centre, {dx, dy} per angle index 0..AIM_MAX. Made by
 *   python3 -c "import math; print([[(round(d*math.sin(math.radians(k*2.5))), round(d*math.cos(math.radians(k*2.5)))) for d in (6,10,14,18)] for k in range(21)])" */
static const cg_s8 AIM[AIM_MAX + 1][CG_AIM_DOTS][2] = {
    {{0, 6}, {0, 10}, {0, 14}, {0, 18}}, {{0, 6}, {0, 10}, {1, 14}, {1, 18}}, {{1, 6}, {1, 10}, {1, 14}, {2, 18}},
    {{1, 6}, {1, 10}, {2, 14}, {2, 18}}, {{1, 6}, {2, 10}, {2, 14}, {3, 18}}, {{1, 6}, {2, 10}, {3, 14}, {4, 18}},
    {{2, 6}, {3, 10}, {4, 14}, {5, 17}}, {{2, 6}, {3, 10}, {4, 13}, {5, 17}}, {{2, 6}, {3, 9}, {5, 13}, {6, 17}},
    {{2, 6}, {4, 9}, {5, 13}, {7, 17}}, {{3, 5}, {4, 9}, {6, 13}, {8, 16}}, {{3, 5}, {5, 9}, {6, 12}, {8, 16}},
    {{3, 5}, {5, 9}, {7, 12}, {9, 16}}, {{3, 5}, {5, 8}, {8, 12}, {10, 15}}, {{3, 5}, {6, 8}, {8, 11}, {10, 15}},
    {{4, 5}, {6, 8}, {9, 11}, {11, 14}}, {{4, 5}, {6, 8}, {9, 11}, {12, 14}}, {{4, 4}, {7, 7}, {9, 10}, {12, 13}},
    {{4, 4}, {7, 7}, {10, 10}, {13, 13}}, {{4, 4}, {7, 7}, {10, 9}, {13, 12}}, {{5, 4}, {8, 6}, {11, 9}, {14, 12}}};
void cg_aim_dots(cg_s32 k, cg_s16 dx[CG_AIM_DOTS], cg_s16 dy[CG_AIM_DOTS])
{
    cg_s32 a = k < 0 ? -k : k, i;
    if (a > AIM_MAX) a = AIM_MAX;
    for (i = 0; i < CG_AIM_DOTS; i++) { dx[i] = (cg_s16)(k < 0 ? -AIM[a][i][0] : AIM[a][i][0]); dy[i] = AIM[a][i][1]; }
}
/* the signed angle index k of a velocity (vx is always an entry of g->vel) */
static cg_s32 ball_k(const CgGame *g, cg_s32 vx)
{
    cg_s32 a = vx < 0 ? -vx : vx, k = 0;
    while (k < 24 && g->vel[k][0] < a) k++;
    return vx < 0 ? -k : k;
}
/* the waiting ball's x on the paddle (the original's (MousX >> 1) + 82 in sprite units) */
static cg_s32 rest_x(const CgGame *g) { return (cg_s32)((g->mous_x & ~1) + 44) * CG_FIX; }

/* ---------------------------------------------------------------- paddle */
static cg_s32 ball_land(const CgGame *g, cg_s32 x, cg_s32 y, cg_s32 vx, cg_s32 vy, cg_s32 slow, cg_s32 ahead,
                        cg_s32 *lx, cg_s32 *ly, cg_s32 *lvx);
/* v2 (René 2026-12-22/23): the demo paddle steers the angle. Following the ball, it bent every bounce steeper (the
 * sticky bend, check_pad) until the ball flew nearly straight up and down; holding still, the bounce mirrored and the
 * demo flew at the launch angle all the time; moving only in the last frames and jumping back under the ball in the
 * hit frame looked jumpy (René 2026-12-23). Now it moves smoothly, with a speed of its own (demo_pv, CG_FIX per frame)
 * that changes by at most DEMO_ACC per frame, up to DEMO_VMAX:
 * - the ball flying up (or not falling towards the paddle within DEMO_AHEAD frames): it follows the ball;
 * - the ball falling: it goes to where the ball lands (ball_land: the side walls mirror it), DEMO_LINE frames of a
 *   sweep before it, and waits there; the last DEMO_LINE frames it sweeps through the landing point at s px per frame,
 *   so it is under the ball in the hit frame. The bend counts its movement over the last 4 frames: s px per frame
 *   against the ball turns it 2 s steps flatter (s < 0: with it, steeper). s steers towards a target angle that
 *   sweeps 8..20 steps (20..50 deg from vertical) and back every 32 << DEMO_T_SHIFT frames (from the frame counter:
 *   no rnd() call), at most DEMO_STEER_MAX; a steep ball (within DEMO_STEEP steps of vertical) at least DEMO_STEER
 *   flatter, a flat one (DEMO_FLAT steps or more) at least DEMO_STEER steeper.
 * The bonus auto paddle (13) and the ball waiting on the paddle: centred under the ball as before. */
enum {
    DEMO_STEER = 2, DEMO_STEER_MAX = 3,         /* px per frame: 2 steps (5 deg) each */
    DEMO_STEEP = 6, DEMO_FLAT = 22,             /* 15 deg from vertical; 55 deg (35 from horizontal) */
    DEMO_T_MIN = 8, DEMO_T_SHIFT = 5,           /* target 8..20 steps; 32 frames per target step (a sweep 20 s) */
    DEMO_AHEAD = 100, DEMO_LINE = 10,           /* frames: looking ahead; the sweep through the hit */
    DEMO_VMAX = 5 * CG_FIX, DEMO_ACC = 3 * CG_FIX / 4,  /* paddle speed and its change per frame */
    DEMO_VBONUS = 3 * CG_FIX                    /* at most this fast going for a bonus */
};
static cg_s32 demo_steer(const CgGame *g, cg_s32 k)
{   /* px per frame against the ball (< 0: with it) for the ball at angle index k */
    cg_s32 p = (cg_s32)(g->frame >> DEMO_T_SHIFT) & 31, c, s;
    if (p >= 16) p = 31 - p;                    /* triangle 0..15 */
    if (k < 0) k = -k;
    c = DEMO_T_MIN + p - (p >> 2) - k;          /* steps to the target (8..20) */
    s = c >= 0 ? (c + 1) >> 1 : -((1 - c) >> 1);
    if (s > DEMO_STEER_MAX) s = DEMO_STEER_MAX;
    if (s < -DEMO_STEER_MAX) s = -DEMO_STEER_MAX;
    if (k <= DEMO_STEEP && s < DEMO_STEER) s = DEMO_STEER;
    if (k >= DEMO_FLAT && s > -DEMO_STEER) s = -DEMO_STEER;
    return s;
}
static void pad_at(CgGame *g, cg_s32 v)
{   /* the self-steered paddle at raw position v (CG_FIX), within the field */
    if (v < CG_FIX) v = CG_FIX;
    if (v > TAB[g->size] * CG_FIX) v = TAB[g->size] * CG_FIX;
    g->raw_x = v;
    g->mous_x = (cg_s16)fround(v);
    g->hand_x = g->mous_x; g->pull = 0;
}
/* v2 (René 2026-12-23): where the demo's ball lands and when is computed, not stepped (on the 68000, stepping it up
 * to 250 frames ahead cost up to 200 raster lines in a frame with a falling bonus): between bounces the ball flies
 * straight, the side walls fold its x. */
static cg_s32 frames_for(cg_s32 d, cg_s32 v)
{   /* the frames to cover d at v > 0 per frame, rounded up, at most 1024 (shift and subtract: no division) */
    cg_s32 t = 0, a = 0, j;
    if (d <= 0) return 0;
    for (j = 9; j >= 0; j--) if (a + (v << j) < d) { a += v << j; t += 1 << j; }
    return t + 1;
}
static cg_s32 times(cg_s32 t, cg_s32 v)
{   /* t * v for t >= 0 (shift and add: no multiplication) */
    cg_s32 r = 0;
    for (; t; t >>= 1, v += v) if (t & 1) r += v;
    return r;
}
static cg_s32 udiv(cg_s32 n, cg_s32 d)
{   /* n / d for 0 <= n, 0 < d, a quotient below 65536 (shift and subtract: no runtime division) */
    cg_s32 q = 0, j;
    for (j = 15; j >= 0; j--) if ((d << j) <= n) { n -= d << j; q += 1 << j; }
    return q;
}
static void ball_frame(const CgGame *g, cg_s32 vx, cg_s32 vy, cg_s32 slow, cg_s32 *fx, cg_s32 *fy)
{   /* a ball's movement per frame, less its slowing (as ball_land) */
    cg_s32 sx = 0, sy = 0, s;
    *fx = 0; *fy = 0;
    for (s = 0; s < g->ball_sub; s++) { *fx += vx; *fy += vy; }
    for (s = 0; s < slow; s++) { sx += vx; sy += vy; }
    *fx -= sx < 0 ? -((-sx) >> 3) : sx >> 3; *fy -= sy >> 3;
}
static cg_s32 demo_land(const CgGame *g, cg_s32 *lx, cg_s32 *lvx)
{   /* ball 1 falling: the frames until its top reaches PAD_Y0 (-1: not falling); *lx its x then, *lvx its vx then */
    cg_s32 fx, fy, t, u, w = (FIELD_R - 6 - FIELD_L) << 8, vx = g->b.vx;
    if (g->b.vy <= 0) return -1;
    ball_frame(g, g->b.vx, g->b.vy, BALL_SLOW(g, &g->b), &fx, &fy);
    if (fy <= 0) return -1;
    t = frames_for((PAD_Y0 << 8) - g->b.y, fy);
    u = g->b.x - (FIELD_L << 8) + times(t, fx);   /* x from the left wall, as if there were no walls */
    while (u >= w + w) u -= w + w;               /* two reflections: the same direction */
    while (u < 0) u += w + w;
    if (u > w) { u = w + w - u; vx = -vx; }      /* one more */
    *lx = u + (FIELD_L << 8); *lvx = vx;
    return t;
}
/* v2 (René 2026-12-23): the demo goes for a falling enlarge bonus (11) when it can, without hurrying: it reaches the
 * bonus at DEMO_VBONUS px per frame or less, and from there the ball's landing point in time for the sweep (DEMO_LINE
 * frames), again at DEMO_VBONUS. Where the ball lands (t, lx of demo_land) is known for a ball falling below the
 * lowest brick row; otherwise (flying up, or still among the bricks) only about when it is back (flying up: turned at
 * the first brick in its way or the top wall, followed one brick row at a time, ball_turn; among the bricks: straight
 * down at the soonest), which must leave time to cross to the far end of the field. */
static cg_s32 ball_turn(const CgGame *g, cg_s32 fx, cg_s32 fy)
{   /* ball 1 flying up (fy > 0: its speed up per frame): the y (CG_FIX) where it turns, at the bottom of the first
     * brick row with a brick under its centre, or the top wall; one row (8 px) a step */
    cg_s32 x = g->b.x + (3 << 8), y = g->b.y, q = udiv((fx < 0 ? -fx : fx) << 11, fy), r;
    const cg_s32 lo = (FIELD_L + 3) << 8, hi = (FIELD_R - 3) << 8;
    if (fx < 0) q = -q;                            /* x per row */
    for (r = ((y >> 8) - BRICK_T) >> 3; r > 0; r--) {
        x += q;
        if (x < lo) { x = lo + lo - x; q = -q; } else if (x > hi) { x = hi + hi - x; q = -q; }
        if (r <= 16 && g->z[14 + ((r - 1) << 3) + ((r - 1) << 1) + (r - 1) + (((x >> 8) - FIELD_L) >> 4)])
            return (cg_s32)(BRICK_T + (r << 3)) << 8;   /* just below row r - 1 */
    }
    return (cg_s32)FIELD_T << 8;
}
static cg_s32 at_vbonus(cg_s32 n) { return n <= 0 ? -1 : (n << 9) + (n << 8); }   /* n frames at DEMO_VBONUS (3 px) */
static int demo_bonus(const CgGame *g, cg_s32 off, cg_s32 t, cg_s32 lx, cg_s32 *tx)
{
    const CgFall *f, *b = 0;
    cg_s32 tb = 0, n, need = -1, low = 0, r, c, tgt, fx, fy, y;
    const cg_u8 *z;
    for (f = g->fall; f < g->fall + CG_FALLS; f++) {   /* the enlarge bonus caught first */
        if (f->type != 11 || f->v > FALL_V1 || f->dy <= 0) continue;
        n = frames_for((FALL_V0 << 6) - f->y, f->dy);
        if (!b || n < tb) { b = f; tb = n; }
    }
    if (!b) return 0;
    tgt = (cg_s32)(CG_FALL_X(b->h) - FIELD_L + (FALL_W >> 1) - (PW[g->size] >> 1)) << 8;   /* the paddle centred under it */
    if (tgt < CG_FIX) tgt = CG_FIX;
    if (tgt > (TAB[g->size] << 8)) tgt = TAB[g->size] << 8;
    n = tgt - g->raw_x;
    if ((n < 0 ? -n : n) > at_vbonus(tb)) return 0;
    for (r = 15, z = g->z + 14 + 165; r >= 0 && !low; r--, z -= 11)   /* the bottom of the lowest brick row */
        for (c = 0; c < 11; c++) if (z[c]) { low = BRICK_T + (r << 3) + 8; break; }
    low <<= 8;
    if (t >= 0 && g->b.y >= low) { n = lx + off - tgt; need = n < 0 ? -n : n; }
    else {
        ball_frame(g, g->b.vx, g->b.vy < 0 ? -g->b.vy : g->b.vy, 0, &fx, &fy);
        if (fy <= 0) return 0;
        y = g->b.y; t = 0;
        if (g->b.vy < 0) { n = ball_turn(g, fx, fy); t = frames_for(y - n, fy); y = n; }
        t += frames_for((PAD_Y0 << 8) - y, fy);
        need = tgt > (TAB[g->size] << 7) ? tgt - CG_FIX : (TAB[g->size] << 8) - tgt;   /* to the far end */
    }
    if (at_vbonus(t - DEMO_LINE - 2 - tb) < need) return 0;
    *tx = tgt;
    return 1;
}
static void demo_paddle(CgGame *g)
{
    cg_s32 off = (3 - FIELD_L - (PW[g->size] >> 1)) * CG_FIX;   /* ball x -> the paddle centred under it */
    cg_s32 tx = g->b.x + off, tv = 0, t, lx = 0, lvx = 0, k, s, vs, i, vd, pv = g->demo_pv, vmax = DEMO_VMAX;
    for (i = 0; i < g->ball_sub; i++) tv += g->b.vx;   /* following: the ball's speed per frame */
    t = demo_land(g, &lx, &lvx);
    if (g->demo && demo_bonus(g, off, t, lx, &tx)) { tv = 0; vmax = DEMO_VBONUS; }   /* (the auto bonus: a catch ends it) */
    else if (t >= 1 && t < DEMO_AHEAD) {
        k = ball_k(g, g->b.vx);
        if ((k < 0) != (lvx < 0)) k = -k;          /* the direction it lands with (a side wall on the way) */
        s = demo_steer(g, k);
        vs = s < 0 ? -((-s) << 8) : s << 8;        /* CG_FIX px per frame against the ball */
        if (k > 0) vs = -vs;                       /* screen direction */
        tx = lx + off; tv = 0;
        for (i = 1; i < t && i <= DEMO_LINE; i++) tx -= vs;   /* the point of the sweep now (t - 1 frames before the hit) */
        if (t <= DEMO_LINE + 1) tv = vs;
    }
    vd = tv + ((tx - g->raw_x) >> 2);             /* towards the target point, at its speed */
    if (vd > vmax) vd = vmax;
    if (vd < -vmax) vd = -vmax;
    {   /* brake in time before the field's edge (the way to stop at DEMO_ACC per frame) */
        cg_s32 room = pv > 0 ? TAB[g->size] * CG_FIX - g->raw_x : g->raw_x - CG_FIX, u = (pv < 0 ? -pv : pv) + DEMO_ACC, d = 0;   /* this frame may still speed up */
        for (; u > 0; u -= DEMO_ACC) d += u;
        if (d >= room) { if (pv > 0 && vd > pv - DEMO_ACC) vd = pv - DEMO_ACC; if (pv < 0 && vd < pv + DEMO_ACC) vd = pv + DEMO_ACC; }
    }
    if (vd > pv + DEMO_ACC) pv += DEMO_ACC; else if (vd < pv - DEMO_ACC) pv -= DEMO_ACC; else pv = vd;
    t = g->raw_x + pv;
    if (t < CG_FIX || t > TAB[g->size] * CG_FIX) pv = 0;   /* at the field's edge */
    g->demo_pv = (cg_s16)pv;
    pad_at(g, t);
}
/* v2 (René 2026-12-23): the glide to target tx (CG_FIX, within the field): a quarter of the distance per frame, at
 * least GLIDE_MIN, at most GLIDE_VMAX, speeding up by at most GLIDE_ACC per frame (the quarter slows it down near the
 * target). When ball 1 falls, at least fast enough to get there in half the frames the ball needs to the paddle line.
 * Returns 1 when there (the paddle at tx). */
enum { GLIDE_MIN = 3 * CG_FIX, GLIDE_VMAX = 12 * CG_FIX, GLIDE_ACC = 3 * CG_FIX / 2 };
static int glide_to(CgGame *g, cg_s32 tx)
{
    cg_s32 d = tx - g->raw_x, a = d < 0 ? -d : d, v = d < 0 ? -g->glide_v : g->glide_v, vd, t, lx, lvx, n;
    if (v < 0) v = 0;                           /* the speed towards the target (none if it turned) */
    vd = a >> 2;
    if (vd < GLIDE_MIN) vd = GLIDE_MIN;
    if (vd > GLIDE_VMAX) vd = GLIDE_VMAX;
    if (vd > v + GLIDE_ACC) vd = v + GLIDE_ACC;   /* speeding up */
    if (g->b.y < (PAD_Y0 << 8)) {
        t = demo_land(g, &lx, &lvx);
        if (t > 0) {
            n = udiv(a, (t >> 1) + 1) + 1;
            if (vd < n) vd = n;
        }
    }
    if (vd >= a) { g->glide_v = 0; pad_at(g, tx); return 1; }
    g->glide_v = (cg_s16)(vd > GLIDE_VMAX ? GLIDE_VMAX : vd);   /* (the ball's minimum can be more: cg_s16) */
    if (d < 0) { vd = -vd; g->glide_v = (cg_s16)-g->glide_v; }
    pad_at(g, g->raw_x + vd);
    return 0;
}
static void auto_paddle(CgGame *g)
{   /* the paddle centred under the ball (the demo: demo_paddle while the ball flies; the auto bonus: gliding there first,
     * then as the demo while the ball flies) */
    cg_s32 v = CG_BALL_X(g) + 3 - FIELD_L - (PW[g->size] >> 1);
    if (g->demo && !g->kept) { demo_paddle(g); return; }
    if (g->glide == 1) {
        if (glide_to(g, (v <= 0 ? 1 : v >= TAB[g->size] ? TAB[g->size] : v) * CG_FIX)) { g->glide = 0; g->demo_pv = 0; }
        return;
    }
    /* v2 (René 2027-01-01): the auto bonus steers as the demo's paddle (it bends the angle, not only centred under
     * the ball), without going for the enlarge bonus */
    if (!g->kept) { demo_paddle(g); return; }
    g->demo_pv = 0;
    g->raw_x = v * CG_FIX;
    g->mous_x = v <= 0 ? 1 : v >= TAB[g->size] ? TAB[g->size] : v;
    g->hand_x = g->mous_x; g->pull = 0;
}
/* the paddle at hand position m with pull p (v2 EASY, pull_step): within the field */
static cg_s32 pulled(const CgGame *g, cg_s32 m, cg_s32 p)
{
    if (!p) return m;
    m += p;
    return m < 1 ? 1 : m > TAB[g->size] ? TAB[g->size] : m;
}
static void set_raw(CgGame *g, cg_s32 v)
{
    g->raw_x = v;
    if (v <= 0) g->hand_x = 1;
    else if (v >= TAB[g->size] * CG_FIX) {
        g->hand_x = (cg_s16)TAB[g->size];
        /* v2 (item 46): through the door on the right once the gate is fully open (no door on the left); not while
         * the paddle steers itself */
        if (g->door_k == CG_DOOR_OPEN && !g->autop && !g->demo && g->phase == CG_PLAY && !g->game_paused) start_slide(g);
    } else g->hand_x = (cg_s16)fround(v);
    g->mous_x = (cg_s16)pulled(g, g->hand_x, g->pull);
    compose(g);
}
/* the paddle (MousX) one frame ago: the hand then, with the pull then (the sweep of check_pad and the falling bonus) */
static cg_s32 pad_prev(const CgGame *g) { return pulled(g, g->mhist[(g->mh_i - 2) & 3], g->pull_prev); }
/* v2 (René 2026-12-23): glide 2, the paddle back under the absolute pointer after a click ended the auto bonus; once
 * there, set_raw takes over again (the door too) */
static void hand_glide(CgGame *g)
{
    cg_s32 h = home(g), t = h < CG_FIX ? CG_FIX : h > TAB[g->size] * CG_FIX ? TAB[g->size] * CG_FIX : h;
    if (glide_to(g, t)) { g->glide = 0; set_raw(g, h); }
}
/* v2 keyboard play (René 2026-12-24, cg_game.h cg_keys): once per play frame, before the paddle is taken for the step.
 * Held towards its movement (or from standing): KEY_SLOW frames at 1 px per frame (the precise short moves: a tap of
 * 100 ms = 5 px), then 0.5 px per frame more up to 6 px per frame (after 16 frames; the field in about 0.65 s; the ball
 * flies 3.0 / 3.4 px). Released, both held or the other one: braking by 3 px per frame (from full speed 2 frames, 3 px),
 * then the other way. René 2026-12-24 after the first test drive: was 1 px rising by 0.75, braking by 1.5 (short
 * moves overshot). Moves as cg_pointer_rel (the door, the paddle-speed bend of the ball); at the field's edge it stops. */
enum { KEY_V0 = CG_FIX, KEY_SLOW = 6, KEY_ACC = CG_FIX / 2, KEY_VMAX = 6 * CG_FIX, KEY_BRAKE = 3 * CG_FIX };
static void key_paddle(CgGame *g)
{
    cg_s32 v = g->key_v, x, hi;
    int dir = 0;
    if (g->demo || g->autop) { g->key_v = 0; return; }
    if (g->keys == CG_KEYS_LEFT) dir = -1;
    else if (g->keys == CG_KEYS_RIGHT) dir = 1;
    if (dir == 0 || (dir > 0 && v < 0) || (dir < 0 && v > 0)) {   /* braking */
        g->key_t = 0;
        if (v > KEY_BRAKE) v -= KEY_BRAKE;
        else if (v < -KEY_BRAKE) v += KEY_BRAKE;
        else v = 0;
    } else if (v == 0) { v = dir > 0 ? KEY_V0 : -KEY_V0; g->key_t = 1; }
    else if (g->key_t < KEY_SLOW) g->key_t++;   /* the precision frames: 1 px each */
    else if (v > 0) v = mini(v + KEY_ACC, KEY_VMAX);
    else v = maxi(v - KEY_ACC, -KEY_VMAX);
    g->key_v = (cg_s16)v;
    if (v == 0) return;
    g->abs_ptr = 0;
    g->key_moved = 1;
    if (g->glide) { g->glide = 0; g->glide_v = 0; }   /* on from where the paddle is */
    x = g->raw_x + v;
    hi = (TAB[g->size] + 1) * CG_FIX;
    if (x <= -CG_FIX) { x = -CG_FIX; g->key_v = 0; }
    else if (x >= hi) { x = hi; g->key_v = 0; }
    set_raw(g, x);
}
/* the auto bonus ends (click, another bonus, its time is up): with an absolute pointer the paddle glides back under it */
static void auto_end(CgGame *g)
{
    g->auto_n = 0;
    if (!g->autop) return;
    g->autop = 0;
    if (g->abs_ptr) g->glide = 2;
    else { g->glide = 0; g->glide_v = 0; }
}

/* v2 EASY (René 2026-12-21: a little help to hit the ball, without a wider paddle): when a ball falling towards the
 * paddle reaches the paddle line within PULL_AHEAD frames (of several balls the one that lands first) and would miss
 * it by at most PULL_MAX px, the paddle moves towards it by 1 px per frame (at most PULL_MAX px from the hand); with no
 * ball coming it goes back under the hand by 1 px every (PULL_BACK + 1) frames. Not in the demo or with the auto
 * paddle. The pull does not count as paddle movement (dist: the hand only), so it never bends the ball. */
/* one ball at x, y (CG_FIX), velocity vx, vy per sub-step: the frames until its top reaches PAD_Y0 (0..ahead - 1),
 * or -1 (not falling, too far, already past the paddle); *lx, *ly where it gets there, *lvx its vx then. The side
 * walls mirror it; bricks are not looked at; the slowing stays as it is now. */
static cg_s32 ball_land(const CgGame *g, cg_s32 x, cg_s32 y, cg_s32 vx, cg_s32 vy, cg_s32 slow, cg_s32 ahead,
                        cg_s32 *lx, cg_s32 *ly, cg_s32 *lvx)
{
    cg_s32 fx = 0, fy = 0, sx = 0, sy = 0, s, t, px;
    if (vy <= 0) return -1;
    for (s = 0; s < g->ball_sub; s++) { fx += vx; fy += vy; }   /* one frame's movement (no multiplication) */
    for (s = 0; s < slow; s++) { sx += vx; sy += vy; }           /* less the slowing (low_slow), in eighths */
    fx -= sx < 0 ? -((-sx) >> 3) : sx >> 3; fy -= sy >> 3;
    for (t = 0; (y >> 8) < PAD_Y0; t++) {
        if (t >= ahead) return -1;
        x += fx; y += fy;
        px = x >> 8;
        if (px < FIELD_L) { x = 2 * FIELD_L * CG_FIX - x; fx = -fx; vx = -vx; }
        else if (px + 5 >= FIELD_R) { x = 2 * (FIELD_R - 6) * CG_FIX - x; fx = -fx; vx = -vx; }
    }
    *lx = x; *ly = y; *lvx = vx;
    return t;
}
/* the same within PULL_AHEAD frames, landing on the paddle line; *need = px the paddle must move to hit it (0 = it hits) */
static cg_s32 pull_ball(const CgGame *g, cg_s32 x, cg_s32 y, cg_s32 vx, cg_s32 vy, cg_s32 slow, cg_s32 *need)
{
    cg_s32 t = ball_land(g, x, y, vx, vy, slow, PULL_AHEAD, &x, &y, &vx), px, lo, hi;
    if (t < 0 || (y >> 8) > PAD_Y1_EASY) return -1;
    px = x >> 8;
    lo = FIELD_L + g->mous_x - PAD_TOL;                         /* as pad_hit, the paddle now */
    hi = FIELD_L + g->mous_x + PW[g->size] - 1 + PAD_TOL;
    *need = px + 5 < lo ? px + 5 - lo : px > hi ? px - hi : 0;
    return t;
}
static void pull_step(CgGame *g)
{
    cg_s32 p = g->pull, t = -1, t2, need = 0, n2 = 0;
    const CgXBall *b;
    if (g->opt.difficulty != CG_DIFF_EASY || g->demo || g->autop || g->glide) p = 0;
    else {
        if (!g->kept) t = pull_ball(g, g->b.x, g->b.y, g->b.vx, g->b.vy, BALL_SLOW(g, &g->b), &need);
        for (b = g->xb; b < g->xb + g->xballs; b++) {   /* the ball that lands first */
            t2 = pull_ball(g, b->x, b->y, b->vx, b->vy, BALL_SLOW(g, b), &n2);
            if (t2 >= 0 && (t < 0 || t2 < t)) { t = t2; need = n2; }
        }
        if (t >= 0) {   /* a ball coming: pull if it would just miss, else hold */
            if (need > 0 && need <= PULL_MAX && p < PULL_MAX) p++;
            else if (need < 0 && need >= -PULL_MAX && p > -PULL_MAX) p--;
        } else if (p && !(g->frame & PULL_BACK)) p += p > 0 ? -1 : 1;
    }
    if (p != g->pull) { g->pull = (cg_s16)p; set_raw(g, g->raw_x); }
}
static void start_slide(CgGame *g)
{   /* out to the right, at the paddle's current size */
    g->phase = CG_SLIDE; g->slide_k = 0; g->slide_x = (cg_s16)(FIELD_R - PW[g->size]);
}
/* v2 (item 46): the gate in the right bamboo opens one row each way every 2 frames and closes twice as fast; a paddle
 * already at the right edge leaves as soon as it is open */
static void gate_step(CgGame *g)
{
    if (!g->door) g->door_k = (cg_s16)maxi(0, g->door_k - 2);
    else if (g->door_k < CG_DOOR_OPEN && ++g->door_k == CG_DOOR_OPEN) set_raw(g, g->raw_x);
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
        if (g->size >= g->pad_base) { g->size = g->pad_base; g->ext = 0; }
        set_raw(g, g->raw_x);
    }
}

/* ---------------------------------------------------------------- ball start / wait */
static void start_ready(CgGame *g)
{
    g->away = 0; g->en_on = 0;                 /* WaitStart: ClearSpr, clr Away */
    g->demo_rnd = rnd(g) & 63;                 /* the demo launches the ball after 0..63 frames */
    g->xballs = 0; g->held = 0; g->kept = 1; g->waiter = 0; g->pressed = 0;
    g->raw_x = 0; g->mous_x = 1; g->hand_x = 1; g->pull = 0; g->pull_prev = 0;
    g->glide = 0; g->glide_v = 0;
    g->b.slow = 0; g->b.acc = 0; g->b.base = 0; g->launch_n = 0; g->launch_w = 0;
    g->b.x = rest_x(g); g->b.y = BALL_REST * CG_FIX; ball_dir(g, &g->b.vx, &g->b.vy, LAUNCH_K, 1);
    g->lost = 0;
    set_raw(g, home(g));
    g->pad_x = g->mous_x;
    g->b.x = rest_x(g);
    g->dist = 0; g->mh_i = 0; g->mhist[0] = g->mhist[1] = g->mhist[2] = g->mhist[3] = g->hand_x;
    aim_start(g, LAUNCH_K);
    loop_reset(g);
    g->pad_k = -1;   /* no paddle hit yet: the first one is progress */
}
/* v2 (beta tester, René 2026-12-11): the player picks the start angle. A pointer above the waiting ball swings from
 * side to side; the click launches the ball at its angle (frozen while the button is held). Not the demo / Auto
 * paddle (LAUNCH_K). Also a ball held by the hold bonus (René 2026-12-11; before: it left as it came): the pointer
 * starts at the angle the ball would leave at. */
static int aiming(const CgGame *g) { return g->kept && !g->demo && !g->autop; }
/* shown in play; hidden while laser shots still fly (it can, when the hold bonus replaced the laser), which has
 * the same sprite on the Amiga */
/* v2 (René 2026-12-23): hidden while paused (it lay over "ESC TO QUIT") */
cg_s32 cg_aim(const CgGame *g) { return g->phase == CG_PLAY && aiming(g) && !g->shot_n && !g->game_paused ? g->aim_k : CG_AIM_OFF; }
/* v2 (item 50, René 2026-12-11/12): the hold bonus is armed, i.e. it would catch a ball meeting the paddle now (as
 * check_pad: on, button held, no ball held by it); shown in play only. Touch (iOS): a second finger on the magnet zone holds the button.
 * While armed the paddle's ends pulse (mag_t, counted at the end of cg_step): a triangle of 32 frames (0.64 s) from
 * the brightest (8, at once when the button goes down) to 2 and back; 0 = the plain ends. */
static int magnet_armed(const CgGame *g) { return g->phase == CG_PLAY && !g->game_paused && g->hold && !g->kept && g->btn; }
cg_s32 cg_magnet_glow(const CgGame *g)
{
    cg_s32 p, d;
    if (!g->mag_t) return 0;
    p = (g->mag_t - 1) & 31;
    d = p < 16 ? p : 32 - p;                  /* 0..16 */
    return 8 - (((d << 1) + d) >> 3);         /* 8..2 */
}
cg_s32 cg_mix_col(cg_s32 a, cg_s32 b, cg_s32 t)
{
    cg_s32 r = (((a >> 8) & 15) * (8 - t) + ((b >> 8) & 15) * t + 4) >> 3;
    cg_s32 gg = (((a >> 4) & 15) * (8 - t) + ((b >> 4) & 15) * t + 4) >> 3;
    cg_s32 bl = ((a & 15) * (8 - t) + (b & 15) * t + 4) >> 3;
    return (r << 8) | (gg << 4) | bl;
}
/* the pointer from angle index k on, swinging towards vertical first */
static void aim_start(CgGame *g, cg_s32 k)
{
    g->aim_k = (cg_s16)min_angle(maxi(-AIM_MAX, mini(AIM_MAX, k)), 1); g->aim_d = g->aim_k > 0 ? -1 : 1; g->aim_t = 0;
    g->aim_mx = g->mous_x;
    g->mark[0] = -1;   /* v2 item 71: no mark until the next trace (ready_step) */
    g->mark[1] = -1;
    g->mk_ok = 0;
}
/* v2 (René 2026-12-27): the gentle launch, as the wake but a bit quicker (the field was never hidden): ball 1 leaving the
 * paddle goes from half its speed to the full one in LAUNCH_F frames (launch_w, ball 1 only: at a magnet release the
 * other balls keep their speed) */
enum { LAUNCH_F = 20 };
static void launch_step(CgGame *g)
{
    if (!g->launch_n) { g->launch_w = 0; return; }
    /* half of the eighths, falling linearly with the frames left: * launch_n / LAUNCH_F as * 205 >> 12 (no division) */
    g->launch_w = (cg_u8)((((cg_s32)g->ball_sub * 4) * g->launch_n * 205) >> 12);
    g->launch_n--;
}
static void ready_step(CgGame *g)
{
    if (g->demo || g->autop) auto_paddle(g);
    else if (g->glide == 2) hand_glide(g);
    /* v2 (René 2026-12-11): the ball (and the aim pointer) stays on the paddle while the button is held; the press
     * only freezes the angle. The original: the ball stopped where it was while the button was down. */
    g->b.x = rest_x(g);
    if (!g->held) g->b.y = BALL_REST * CG_FIX;
    /* v2 (René 2026-12-11): the auto launch counts on while the button is held (the angle locked), and launches
     * then too; the original waited for the release */
    g->waiter++;
    if (aiming(g)) {
        if (!g->pressed && ++g->aim_t >= AIM_RATE) {
            g->aim_t = 0;
            if (g->aim_k + g->aim_d > AIM_MAX || g->aim_k + g->aim_d < -AIM_MAX) g->aim_d = (cg_s16)-g->aim_d;
            g->aim_k = (cg_s16)(g->aim_k + g->aim_d);
            if (g->aim_k > -K_MIN && g->aim_k < K_MIN) g->aim_k = (cg_s16)(g->aim_d * K_MIN);   /* over the middle */
        }
        if (!g->pressed) ball_dir(g, &g->b.vx, &g->b.vy, g->aim_k, 1);
        if (g->mous_x != g->aim_mx) { g->aim_mx = g->mous_x; g->waiter = 0; }   /* moving: no auto launch */
    }
    if (g->demo && g->waiter >= g->demo_rnd) g->kept = 0;   /* demo: launch after DemoRnd frames */
    if ((g->pressed && !g->btn) || g->waiter > g->wait_auto) g->kept = 0;
    if (!g->kept) g->launch_n = LAUNCH_F;   /* v2: the gentle launch, from the next frame (ball 1 stays in this one) */
    if (g->kept && g->opt.difficulty == CG_DIFF_EASY && aiming(g)) aim_trace(g);   /* v2 item 71: the brick it would hit */
}

/* ---------------------------------------------------------------- falling bonuses */
static void no_fall(CgGame *g)
{
    int i;
    for (i = 0; i < CG_FALLS; i++) g->fall[i].type = 0;
}
/* v2 (item 3): at half the vertical speed of the ball now (vy: of the ball that hits, g->mb; a laser shot: ball 1; 1/256 px
 * per sub-step), 0.75 .. 1.7 px per frame; the original: always 2 px, about as fast as the ball. A third bonus is lost, as
 * the original's second */
static void begin(CgGame *g, cg_s32 col, cg_s32 row, cg_s32 tt)
{
    CgFall *f = g->fall;
    const CgXBall *b = g->mb ? g->mb : &g->b;
    cg_s16 vy = (cg_s16)(b->vy < 0 ? -b->vy : b->vy);
    if (f->type) f++;
    if (f->type) return;
    f->type = (cg_s16)tt; f->h = (cg_s16)(col * 8 + 81); f->v = (cg_s16)(row * 8 + 50);
    f->y = (cg_s16)(f->v << 6); f->dy = (cg_s16)((vy * g->ball_sub) >> 3); f->t = 0;
}
static void clear_bonus(CgGame *g)
{   /* v2 (René 2026-12-23): the balls in play stay (the original: ball 2 was gone) */
    g->smash = 0; g->hold = 0; g->ext = -1; g->laser = 0;   /* v2 (item 46): an open door stays */ auto_end(g);
    g->big_n = 0; g->las_n = 0;
    slow_end(g);   /* v2 (René 2027-01-01): the slow ball too (back to full speed step by step) */
}
/* v2 (René 2026-12-23): the multi-ball bonuses end the other bonuses, not the laser (v2 2027-01-01: nor the slow ball) */
static void keep_laser(CgGame *g)
{
    cg_u8 l = g->laser, so = g->slo;
    cg_s16 n = g->las_n, sn = g->slo_n, sf = g->slo_f;
    clear_bonus(g);
    g->laser = l; g->las_n = n;
    g->slo = so; g->slo_n = sn; g->slo_f = sf;
}
static void cfall(CgGame *g) { add_score(g, 10); sfx_at(g, CG_SND_FANFARE, 35, 2, 170, PAD_MID(g)); }   /* SoundOn7 */
/* v2 (René 2026-12-23): n more balls (16: two, 17: one), up to three in all, each at ball 1's place, upward,
 * 10..47.5 deg from vertical: the first to the other side than ball 1, the second to its side (the original's bonus
 * 16: one second ball, as the first) */
/* v2 (René 2026-12-23: three balls were hard to keep): with more than one ball they are slower and come down apart:
 * 90, 80 and 70 % of the speed (a slowing of eighths of the frame's sub-steps, the floor of slow: NORMAL's 24 eighths
 * 2, 5, 7; HARD's 32: 3, 6, 10). Ball 1 at full speed slows to 90 %; a new ball gets the fastest of the three not in
 * use. The last ball left gets its full speed back (ball_step) */
static cg_u8 ball_base(const CgGame *g, int k)
{   /* speed k (0 = 90 %, 1 = 80 %, 2 = 70 %) as eighths slower, rounded: 10, 20, 30 % of ball_sub * 8 */
    static const cg_u8 PART[3] = {26, 51, 77};   /* 256ths */
    return (cg_u8)((((cg_s32)g->ball_sub << 3) * PART[k] + 128) >> 8);
}
static cg_u8 free_base(const CgGame *g)
{   /* the fastest of the three speeds that no ball has */
    int k, i, used;
    for (k = 0; k < 3; k++) {
        cg_u8 v = ball_base(g, k);
        used = g->b.base == v;
        for (i = 0; i < g->xballs; i++) if (g->xb[i].base == v) used = 1;
        if (!used) return v;
    }
    return ball_base(g, 2);
}
static void add_balls(CgGame *g, int n)
{
    if (n > 0 && g->xballs < CG_XBALLS && !g->b.base) {   /* ball 1 slows to 90 % */
        g->b.base = ball_base(g, 0);
        if (g->b.slow < g->b.base) g->b.slow = g->b.base;
    }
    for (; n > 0 && g->xballs < CG_XBALLS; n--) {
        CgXBall *b = &g->xb[g->xballs];
        cg_s32 k = 4 + (rnd(g) & 15);
        int other = g->xballs == 0;
        b->base = free_base(g);
        b->x = g->b.x; b->y = g->b.y; b->slow = g->b.slow > b->base ? g->b.slow : b->base; b->acc = 0;
        b->dent = 0;
        ball_dir(g, &b->vx, &b->vy, (g->b.vx > 0) == other ? -k : k, 1);
        g->xballs++;
    }
}
/* v2 (René 2027-01-01): bonus 18, the slow ball: every ball at 70 % of its speed (the slowing ball_base(g, 2) as the
 * floor in move_ball, as wake; with several balls the slower floor counts) for 30 s, on EASY 60 s (the tower shows
 * the time, the clock ticks at its end), then back to full speed step by step (slow_end). Another bonus ends it the
 * same way (clear_bonus; not the extra life, nor the multi-balls: keep_laser), a lost life or the next level at once */
static void slow_on(CgGame *g)
{
    timer_start(g, &g->slo_n, &g->slo_f, g->opt.difficulty == CG_DIFF_EASY ? BIG_STEPS * BIG_BAND_F : SLOW_F);
    g->slo = ball_base(g, 2);
}
/* v2: every catch counts; one without a use (more balls with three in play) changes nothing and only scores (the
 * original: it fell through the paddle) */
static void catch_bonus(CgGame *g, int type)
{
    switch (type) {
    case 11: clear_bonus(g); enlarge(g); cfall(g); break;   /* v2 (item 59): never shrinks */
    case 15: clear_bonus(g); open_door(g); cfall(g); break;   /* the gate opens (gate_step) */
    case 16: if (g->xballs < CG_XBALLS) { keep_laser(g); add_balls(g, 2); } cfall(g); break;   /* v2: three balls */
    case 17: if (g->xballs < CG_XBALLS) { keep_laser(g); add_balls(g, 1); } cfall(g); break;   /* v2: one more ball (was the second paddle, item 32) */
    case 10: add_life(g); cfall(g); break;   /* v2 (item 61): the active bonus stays */
    case 12: clear_bonus(g); g->hold = 1; cfall(g); break;
    case 13:   /* v2: glides to the ball; for 30 s (René 2026-12-30: else it could play a whole level alone) */
        clear_bonus(g); g->autop = 1; if (!g->demo) g->glide = 1;
        timer_start(g, &g->auto_n, &g->auto_f, AUTO_F);
        cfall(g); break;
    case 9: clear_bonus(g); laser_on(g); cfall(g); break;
    case 18: clear_bonus(g); slow_on(g); cfall(g); break;   /* v2 (René 2027-01-01): the slow ball */
    default: clear_bonus(g); cfall(g); break;
    }
}
static void swap_balls(CgGame *g, CgXBall *b)
{   /* ball 1 and the other ball b change places (v2: only when one really becomes ball 1: ball 1 lost, the magnet caught
     * another ball) */
    CgXBall t = g->b;
    g->b = *b;
    *b = t;
}
static void drop_ball(CgGame *g, CgXBall *b)
{   /* the other ball b is gone: the last one takes its place */
    *b = g->xb[--g->xballs];
}
/* v2: the falling bonus touches a paddle that moved from MousX m0 to m1 since the last frame (any place it swept, as
 * pad_hit), in screen pixels. The original compared half pixels, off-centre: up to 10 px of overlap at the right end missed */
static int fall_hit(const CgGame *g, const CgFall *f, cg_s32 m0, cg_s32 m1)
{
    cg_s32 x = CG_FALL_X(f->h) - FIELD_L;
    return x + FALL_W - 1 >= mini(m0, m1) - FALL_TOL && x <= maxi(m0, m1) + PW[g->size] - 1 + FALL_TOL;
}
int cg_fall_pic(const CgFall *f)
{
    /* the width 16 * cos(angle), 4.5 deg per frame up to the edge, as a picture: 0 = 16 px, 1 = 14 .. 7 = 2 px */
    static const cg_u8 LEVEL[CG_FALL_HALF / 2 + 1] = {0, 0, 0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 4, 4, 5, 6, 6, 7, 7, 7};
    int t = f->t, k, n = f->type - 9;
    if (t > CG_FALL_HALF / 2) t = CG_FALL_HALF - t;
    k = LEVEL[t];
    return k < 5 ? (n << 2) + n + k : (CG_BONUS_LAST - 9) * 5 + k;   /* the narrow ones after all types' */
}
static void move_fspr(CgGame *g)
{
    CgFall *f;
    for (f = g->fall; f < g->fall + CG_FALLS; f++) {
        if (!f->type) continue;
        f->y = (cg_s16)(f->y + f->dy); f->v = (cg_s16)(f->y >> 6);
        if (++f->t >= CG_FALL_HALF) f->t = 0;
        /* v2 (René 2026-12-23): the demo catches the enlarge bonus (11) only; the others fall through as before */
        if ((!g->demo || f->type == 11) && f->v >= FALL_V0 && f->v <= FALL_V1) {
            cg_s32 m0 = pad_prev(g);   /* MousX one frame ago, as check_pad */
            if (fall_hit(g, f, m0, g->mous_x)) {
                int type = f->type;
                f->type = 0;
                catch_bonus(g, type);
                continue;
            }
        }
        if (f->v > 240) f->type = 0;
    }
}

/* ---------------------------------------------------------------- bricks and ball (v2 ball model, docs/BALL_MODEL.md) */
/* the z index of the brick at cell (col, row) that a ball or a shot meets there, 0 = none (no cell, empty, or v2: in a
 * cleared row whose bricks are about to break); brick_hit and the aim trace (aim_trace) */
static cg_s32 brick_ci(const CgGame *g, cg_s32 col, cg_s32 row)
{
    cg_s32 ci;
    if (col < 0 || col > 10 || row < 0 || row >= BRICK_ROWS) return 0;
    ci = 14 + col + (row << 3) + (row << 1) + row;   /* row * 11 */
    if ((g->z[ci] & 31) == 0) return 0;
    if (g->rub.on && row == g->rub.row && g->rub.st[col] != CG_RUB_GONE) return 0;
    return ci;
}
/* a brick cell hit by the ball or the laser shot (the effects of CheckBlock2): 0 = empty, 1 = hit (the ball
 * reflects), 2 = destroyed while smash is on (the ball flies on) */
static int brick_hit(CgGame *g, cg_s32 col, cg_s32 row)
{
    cg_s32 ci = brick_ci(g, col, row), cell, tt;
    int destroy = 0;
    if (!ci) return 0;
    cell = g->z[ci];
    tt = cell & 31;
    if (tt == 8) ;
    else if (tt <= 6) destroy = 1;
    else if (tt == 14) {
        int k;
        add_score(g, 10);
        if (cg_row_clear(g, (int)row, (int)col)) {   /* v2 item 39: the rubble, from the next step on */
            loop_reset(g);
            add_score(g, 5);
            if (g->smash) return 2;
            sfx_at(g, CG_SND_BRICK, 4, 0, 180, COL_MID(col));
            return 1;
        }
        /* a second row during the effect: at once, as the original */
        for (k = 0; k < 11; k++) {
            cg_s32 j = ci - col + k;
            if (g->z[j] != 8 && g->z[j] != 0) { cell_put(g, g->z + j, 0); dirty(g, j - 14); }
        }
        g->bricks_dirty = 1;
        destroy = 1;
    } else if (CG_IS_BONUS(tt)) { begin(g, col, row, tt); destroy = 1; }
    else if (tt == 7) {
        cg_s32 v = (cell - 32) & 255;
        cell_put(g, g->z + ci, (cg_u8)v);   /* (a grey brick stays type 7: the count stays) */
        dirty(g, ci - 14);
        if (v == 7) { g->z[ci + 352] = (cg_u8)(crack_base(g, col, row) + CG_CRACK_STAGES); destroy = 1; }   /* it fades as the last stage */
        else {   /* v2: the crack stage by the share of the hits taken (z[ci + 176]), and the white flash */
            cg_s32 left = v >> 5, n = ++g->z[ci + 176];
            g->z[ci + 352] = (cg_u8)(crack_base(g, col, row) + CRACK_ST[n + left][n]);
            hit_start(g, (int)(ci - 14));
            g->bricks_dirty = 1;   /* the Amiga draws the dirty cells only when this is set */
        }
    } else destroy = 1;
    if (tt != 8) loop_reset(g);   /* a brick changed (not an indestructible one): no loop */
    if (destroy) {
        if (tt != 14) fade_start(g, ci, tt);   /* v2: the brick fades out (a cleared row: the rubble) */
        cell_put(g, g->z + ci, 0);
        dirty(g, ci - 14);
        add_score(g, 5);
        g->bricks_dirty = 1;
        if (g->smash) return 2;
        sfx_at(g, CG_SND_BRICK, 4, 0, 180, COL_MID(col));
        return 1;
    }
    if (tt == 8) { g->fl[ci - 14] = 149; g->fl_any = 1; }   /* not destroyed: the indestructible brick flashes (v2: the grey one does not) */
    sfx_at(g, CG_SND_WALL, 2, 1, 180, COL_MID(col));
    return 1;
}
/* v2 loop breaker (René 2026-12-11: the ball could loop for ever between walls and indestructible bricks; only an
 * enemy hit changed its angle, and the enemies may go). René 2026-12-21: the first version turned every reflection
 * after 20 without a brick change, in levels full of indestructible bricks (10-20 reflections per second) after 1-2 s,
 * although the ball was in no loop. Now:
 * - a real loop: the v2 ball model is exact (fixed point), so a loop repeats the ball's state (position, velocity)
 *   exactly. The states at the last CG_LOOP_RING wall / brick reflections are kept; one seen again = a loop: one turn.
 * - the time fallback (a loop longer than the ring, a long hunt): after LOOP_T frames of play without progress, at
 *   most one turn every LOOP_GAP frames.
 * Progress (loop_reset): a brick changed (destroyed, a multi-hit brick hit, a row clear; not an indestructible one), a
 * paddle hit that sent the ball off at another angle than the last one (the player aimed), a start. A turn: 1..a angle
 * steps (2.5 deg each), left or right at random, a = 1 growing every 4 turns since the progress up to NUDGE_MAX; never
 * at the paddle (the player's aim stays). One rnd() call per turn, none otherwise. */
/* the ring emptied. 68000 (vbcc -O=1): an indexed loop costs ~70 cycles per entry (32-bit index arithmetic) and *p++
 * becomes move + addq (vbcc makes no (An)+); 4 entries per pass at constant offsets ~23 (CG_LOOP_RING a multiple of 4) */
#if (CG_LOOP_RING & 3) != 0
#error "CG_LOOP_RING: a multiple of 4 (loop_clear, loop_seen)"
#endif
static void loop_clear(CgGame *g)
{
    cg_u32 *p = g->loop_h;
    cg_u32 *e = p + CG_LOOP_RING;
    cg_u32 z = 0;   /* in a register: move.l d0,(4,a1) */
    do {
        p[0] = z;
        p[1] = z;
        p[2] = z;
        p[3] = z;
        p += 4;
    } while (p < e);
}
static void loop_reset(CgGame *g)
{
    g->loop_t = 0; g->loop_w = 0; g->loop_n = 0; g->loop_i = 0;
    loop_clear(g);
#if CG_ENEMY2
    g->foe_lw = 0; g->foe_lt = 0;   /* a new loop may call the bat again */
#endif
}
/* the ball's state as one number (shifts and xor: no multiplication on the 68000); a rare false match only turns the
 * ball once */
static cg_u32 loop_hash(const CgXBall *b)
{
    cg_u32 h = (cg_u32)b->x ^ ((cg_u32)b->y << 15) ^ ((cg_u32)(cg_u16)b->vx << 7) ^ ((cg_u32)(cg_u16)b->vy << 22);
    return h ? h : 1;
}
/* the state h was seen at one of the last CG_LOOP_RING reflections (loop_turn, the aim trace) */
static int loop_seen(const CgGame *g, cg_u32 h)
{   /* 4 entries per pass at constant offsets, out at the first match (as loop_clear: ~35 cycles per entry, was ~80) */
    const cg_u32 *p = g->loop_h;
    const cg_u32 *e = p + CG_LOOP_RING;
    do {
        if (p[0] == h) return 1;
        if (p[1] == h) return 1;
        if (p[2] == h) return 1;
        if (p[3] == h) return 1;
        p += 4;
    } while (p < e);
    return 0;
}
/* after a wall / brick reflection (the component negated) */
static void loop_turn(CgGame *g, CgXBall *b)
{
    cg_s32 k, a, r;
    cg_u32 h = loop_hash(b);
    int turn = loop_seen(g, h);
    if (!turn && g->loop_t >= LOOP_T && g->loop_w == 0) { turn = 1; g->loop_w = LOOP_GAP; }
    if (!turn) {
#if CG_ENEMY2
        {   /* v2 enemies: where the ball was, for the bat (foe_loop) */
            cg_s32 x = BX(b);
            g->loop_x[g->loop_i] = (cg_s16)(x + 3); g->loop_y[g->loop_i] = (cg_s16)(BY(b) + 3);
            g->loop_vx[g->loop_i] = b->vx; g->loop_vy[g->loop_i] = b->vy;
            g->loop_wall[g->loop_i] = (cg_u8)(x <= FIELD_L || x + 6 >= FIELD_R || BY(b) <= FIELD_T);
        }
#endif
        g->loop_h[g->loop_i] = h;
        g->loop_i = (cg_u8)((g->loop_i + 1) & (CG_LOOP_RING - 1));
        return;
    }
#if CG_ENEMY2
    /* v2 enemies (5.1): a bat flies into the loop; the nudge waits for it (FOE_LOOP_WAIT), and acts when the loop
     * still runs after that, when the bat cannot come (no enemies, the whole loop low) or was tried for this loop */
    if (g->foe_lw) return;
    if (!g->foe_lt && foe_loop(g, b)) { g->foe_lt = 1; g->foe_lw = FOE_LOOP_WAIT; return; }
#endif
    loop_clear(g);   /* a new path: watch it anew */
    a = 1 + (g->loop_n >> 2);   /* the largest step: 1, growing by 1 every 4 turns, NUDGE_MAX */
    if (a > NUDGE_MAX) a = NUDGE_MAX;
    if (g->loop_n < 255) g->loop_n++;
    r = rnd(g);
    k = (r >> 1) & 3;                        /* the step: 1..a (no division on the 68000) */
    if (k >= a) k = a - 1;
    k = ball_k(g, b->vx) + ((r & 1) ? k + 1 : -(k + 1));
    if (k > 24) k = 23;
    if (k < -24) k = -23;
    k = min_angle(k, (r & 1) ? 1 : -1);
    ball_dir(g, &b->vx, &b->vy, k, b->vy < 0);
}
/* v2 EASY / NORMAL (René 2026-12-21: a ball falling from a low brick leaves very little time to catch it): after a
 * brick reflection that leaves the ball moving down (not a wall: a ball coming down along the side wall is easy to
 * catch, the paddle stops at the wall, René 2026-12-21; a slowing it has stays), it is slowed so that it needs at least SLOW_T frames to the paddle line
 * (PAD_Y0), by at most SLOW_MAX eighths of a sub-step per frame; a slowing it already has is kept if larger. A flat
 * ball or one turned high up needs no slowing. Speed per frame = (ball_sub * 8 - slow) / 8 sub-steps (move_ball);
 * no division: the slowing grows one eighth at a time until the time is reached. */
static void low_slow(CgGame *g, CgXBall *b)
{
    cg_s32 t, m, e, dy, need, tb, s;
    if (b->vy <= 0 || g->opt.difficulty == CG_DIFF_HARD) return;
    t = g->opt.difficulty == CG_DIFF_EASY ? SLOW_T_EASY : SLOW_T_NORMAL;
    m = g->opt.difficulty == CG_DIFF_EASY ? SLOW_MAX_EASY : SLOW_MAX_NORMAL;
    dy = PAD_Y0 * CG_FIX - b->y;   /* to the paddle line, 1/256 px */
    if (dy <= 0) return;
    need = dy << 3;                 /* frames at e eighths: dy * 8 / (bvy * e); enough when dy * 8 >= t * bvy * e */
    tb = 0;
    for (s = 0; s < t; s++) tb += b->vy;
    e = g->ball_sub << 3;
    for (s = 0; s < e; s++) need -= tb;   /* need = dy * 8 - t * bvy * e */
    for (s = 0; s < m && need < 0; s++) need += tb;   /* one eighth less */
    if (s > b->slow) b->slow = (cg_u8)s;
}
static void bounced(CgGame *g, CgXBall *b) { loop_turn(g, b); low_slow(g, b); }   /* after a brick reflection (walls: loop_turn) */
/* v2 (René 2026-12-31): the ball dent (cg_game.h CG_DENT). Light from the top left as the round ball (0 black, 1 $FFF,
 * 2 $DDD, 3 $CCC, 7 $777: colours that are the same in every level and not changed by the copper); the ellipses are the
 * round ball less its rows 2, 3 (6 x 4) or its columns 2, 3 (4 x 6), then less row 3 (6 x 5) or column 2 (5 x 6), on the
 * side of the box that hit */
const cg_u8 cg_ball_col[CG_DENTS][6][6] = {
    {{0xff, 2, 1, 1, 2, 0xff}, {2, 1, 1, 2, 3, 7}, {1, 1, 2, 3, 3, 7},
     {2, 2, 3, 3, 7, 7}, {3, 3, 3, 7, 7, 0}, {0xff, 7, 7, 7, 0, 0xff}},
    {{0xff, 2, 1, 1, 2, 0xff}, {2, 1, 1, 2, 3, 7}, {3, 3, 3, 7, 7, 0}, {0xff, 7, 7, 7, 0, 0xff},   /* hit on the top: rows 0..3 */
     {0xff, 0xff, 0xff, 0xff, 0xff, 0xff}, {0xff, 0xff, 0xff, 0xff, 0xff, 0xff}},
    {{0xff, 0xff, 0xff, 0xff, 0xff, 0xff}, {0xff, 0xff, 0xff, 0xff, 0xff, 0xff},                  /* hit on the bottom: rows 2..5 */
     {0xff, 2, 1, 1, 2, 0xff}, {2, 1, 1, 2, 3, 7}, {3, 3, 3, 7, 7, 0}, {0xff, 7, 7, 7, 0, 0xff}},
    {{0xff, 2, 2, 0xff, 0xff, 0xff}, {2, 1, 3, 7, 0xff, 0xff}, {1, 1, 3, 7, 0xff, 0xff},            /* hit on the left: columns 0..3 */
     {2, 2, 7, 7, 0xff, 0xff}, {3, 3, 7, 0, 0xff, 0xff}, {0xff, 7, 0, 0xff, 0xff, 0xff}},
    {{0xff, 0xff, 0xff, 2, 2, 0xff}, {0xff, 0xff, 2, 1, 3, 7}, {0xff, 0xff, 1, 1, 3, 7},            /* hit on the right: columns 2..5 */
     {0xff, 0xff, 2, 2, 7, 7}, {0xff, 0xff, 3, 3, 7, 0}, {0xff, 0xff, 0xff, 7, 0, 0xff}},
    {{0xff, 2, 1, 1, 2, 0xff}, {2, 1, 1, 2, 3, 7}, {1, 1, 2, 3, 3, 7},                          /* mild, top: rows 0..4 */
     {3, 3, 3, 7, 7, 0}, {0xff, 7, 7, 7, 0, 0xff}, {0xff, 0xff, 0xff, 0xff, 0xff, 0xff}},
    {{0xff, 0xff, 0xff, 0xff, 0xff, 0xff}, {0xff, 2, 1, 1, 2, 0xff},                           /* mild, bottom: rows 1..5 */
     {2, 1, 1, 2, 3, 7}, {1, 1, 2, 3, 3, 7}, {3, 3, 3, 7, 7, 0}, {0xff, 7, 7, 7, 0, 0xff}},
    {{0xff, 2, 1, 2, 0xff, 0xff}, {2, 1, 2, 3, 7, 0xff}, {1, 1, 3, 3, 7, 0xff},                /* mild, left: columns 0..4 */
     {2, 2, 3, 7, 7, 0xff}, {3, 3, 7, 7, 0, 0xff}, {0xff, 7, 7, 0, 0xff, 0xff}},
    {{0xff, 0xff, 2, 1, 2, 0xff}, {0xff, 2, 1, 2, 3, 7}, {0xff, 1, 1, 3, 3, 7},                /* mild, right: columns 1..5 */
     {0xff, 2, 2, 3, 7, 7}, {0xff, 3, 3, 7, 7, 0}, {0xff, 0xff, 7, 7, 0, 0xff}}};
/* The drawn position of a dented ball at (x, y), the visible ball's top-left: against the brick it hit. The ball reflects
 * in a sub-step and moves on in the frame's later ones (up to 7 px), so at the drawing it is away from the brick; the
 * contact line is a cell edge (rows of 8 px from BRICK_T, columns of 16 px from FIELD_L), so the distance is the
 * position within the cell (shapes inside their 6 x 6 box, see cg_ball_col). The paddle: its hit puts the ball at
 * PAD_TOP (check_pad). */
void cg_ball_dent_at(int shape, int *x, int *y)
{
    if (shape == CG_DENT_TOP) *y -= (*y - BRICK_T) & 7;                /* the top at a row's first line */
    else if (shape == CG_DENT_BOTTOM) {
        if (*y > PAD_Y0 - 16) *y = PAD_TOP;                             /* the paddle (below the bricks: y < 135) */
        else *y += (BRICK_T - 6 - *y) & 7;                              /* the bottom (y + 5) at a row's last line */
    }
    else if (shape == CG_DENT_LEFT) *x -= (*x - FIELD_L) & 15;         /* the left side at a column's first pixel */
    else if (shape == CG_DENT_RIGHT) *x += (FIELD_L - 6 - *x) & 15;    /* the right side (x + 5) at its last pixel */
}
static void brick_dent(CgXBall *b, cg_s16 vy0)
{   /* after b's brick reflection in a sub-step that began with vy0: vy turned = the top or the bottom hit, else a side */
    int side;
    if ((b->vy < 0) != (vy0 < 0)) side = b->vy > 0 ? CG_DENT_TOP : CG_DENT_BOTTOM;
    else side = b->vx > 0 ? CG_DENT_LEFT : CG_DENT_RIGHT;
    b->dent = (cg_u8)CG_DENT_HIT(side);
}
/* v2: one frame of a ball dent less (cg_game.h CG_DENT_HIT): the shape switches to the mild one, then to round */
static void dent_tick(CgXBall *b)
{
    int d = b->dent;
    if (d == 0) return;
    d -= 16;
    if (d < 16) d = 0;
    else if ((d >> 4) == CG_DENT_MILD_T) d += CG_DENT_MILD;
    b->dent = (cg_u8)d;
}
/* the ball's leading side from screen pixel (x0, y0) to (x1, y1) entered the bricks there: both cells are hit when
 * the side spans two (the second end only in another cell: a brick is hit once); 1 = the ball reflects. Field
 * coordinates first, so only values >= 0 are shifted; brick_hit rejects right of the field and below the rows. */
static int side_hit(CgGame *g, cg_s32 x0, cg_s32 y0, cg_s32 x1, cg_s32 y1)
{
    int r, r2 = 0;
    x0 -= FIELD_L;
    y0 -= BRICK_T;
    x1 -= FIELD_L;
    y1 -= BRICK_T;
    if (x0 < 0 || x1 < 0) return 0;   /* never: BALL_SUB_STEP tests the walls first */
    if (y1 < 0) return 0;             /* above the bricks (y 6, at the top wall) */
    if (y0 < 0) y0 = 0;               /* a side from y 6: its top end above the bricks, the other end in row 0 */
    r = brick_hit(g, x0 >> 4, y0 >> 3);
    if ((x0 >> 4) != (x1 >> 4) || (y0 >> 3) != (y1 >> 3)) r2 = brick_hit(g, x1 >> 4, y1 >> 3);
    return r == 1 || r2 == 1;
}
/* v2 (René 2026-12-30/31): a grazing hit does not count. 1 = a brick at either end of the leading side from screen
 * pixel (x0, y0) to (x1, y1), as side_hit finds it, but nothing changes (no hit, no effect): BALL_SUB_STEP reflects
 * the ball as off a wall. */
static int side_any(const CgGame *g, cg_s32 x0, cg_s32 y0, cg_s32 x1, cg_s32 y1)
{
    x0 -= FIELD_L;
    y0 -= BRICK_T;   /* v2 (René 2026-12-31): the brick rows from y 7, as side_hit (before: FIELD_T, 1 px high) */
    x1 -= FIELD_L;
    y1 -= BRICK_T;
    if (x0 < 0 || x1 < 0) return 0;   /* never: BALL_SUB_STEP tests the walls first */
    if (y1 < 0) return 0;             /* above the bricks (y 6, at the top wall) */
    if (y0 < 0) y0 = 0;               /* a side from y 6: its top end above the bricks, the other end in row 0 */
    return brick_ci(g, x0 >> 4, y0 >> 3) != 0 || brick_ci(g, x1 >> 4, y1 >> 3) != 0;
}
/* v2 (René 2026-12-11: in vAmiga the ball was sometimes hard to hit): a paddle that moved from screen x p0 to p1
 * since the last frame hits a ball touching any place it swept (a fast paddle no longer jumps over the ball), with
 * PAD_TOL px more at both ends (any touch counts, plus a little). The original: the paddle now, at least 2 px
 * overlap. */
static int pad_hit(const CgGame *g, const CgXBall *b, cg_s32 p0, cg_s32 p1)
{
    cg_s32 x = BX(b), lo = mini(p0, p1), hi = maxi(p0, p1);
    return x + 5 >= lo - PAD_TOL && x <= hi + PW[g->size] - 1 + PAD_TOL;
}
/* the ball moved down into the paddle line: 0 = no hit, 1 = bounced, 2 = caught (hold bonus). The bounce mirrors
 * the ball's angle (out = in, upward) wherever it hits (René 2026-12-11), bent against the paddle's movement
 * ("sticky", René 2026-12-12: moving with the ball makes it steeper, against it flatter): 2 angle steps (5 deg) per px/frame of its average speed over the last 4 frames, at most SPIN_MAX steps, within
 * 60 deg of vertical (the original: any movement in the frame changes dy by a step, 10..30 deg). */
static int check_pad(CgGame *g, CgXBall *b)
{
    cg_s32 y = BY(b), d = 0, m0, k;
    int hit;
    if (b->vy <= 0 || y < PAD_Y0 || y > (g->opt.difficulty == CG_DIFF_EASY ? PAD_Y1_EASY : PAD_Y1)) return 0;
    m0 = pad_prev(g);   /* MousX one frame ago (the newest mhist entry is the hand now, see cg_step) */
    hit = pad_hit(g, b, FIELD_L + m0, FIELD_L + g->mous_x);
    if (!hit) return 0;
    d = g->dist < 0 ? -((-g->dist) >> 1) : g->dist >> 1;   /* 2 steps per px/frame (dist: 4 frames) */
    if (d > SPIN_MAX) d = SPIN_MAX;
    if (d < -SPIN_MAX) d = -SPIN_MAX;
    b->y = PAD_TOP * CG_FIX;
    b->dent = (cg_u8)CG_DENT_HIT(CG_DENT_BOTTOM);   /* v2: the ball dent (René 2026-12-31: also on the paddle) */
    k = ball_k(g, b->vx);
    k = min_angle(k - d, d ? -d : k);   /* d > 0 = paddle moving right: turns left */
    ball_dir(g, &b->vx, &b->vy, k, 1);
#if CG_ENEMY2
    g->foe_tx = (cg_s16)(BX(b) + 3); g->foe_tnew = 1;   /* v2 enemies: the boulder's guard looks there (5.1) */
#endif
    /* the loop breaker (loop_turn), never turned here. René 2026-12-21: a paddle hit that sends the ball off at another
     * angle (size, the sign is only the direction) than the last paddle hit is progress: the player aimed. A paddle
     * standing still under a looping ball gives the same angle again: the loop stays watched. */
    if (k < 0) k = -k;
    if (k != g->pad_k) { loop_reset(g); g->pad_k = (cg_s16)k; }
    sfx_at(g, CG_SND_PADDLE, 4, 0, 180, BX(b) + 3);
    /* v2: the hold bonus catches only while the button is held (René 2026-12-11: otherwise the ball bounces as
     * usual); the held ball is aimed as at the start, the pointer from the angle it would leave at, and leaves with
     * the next click (pressed = 0: the button still down from the catch does not count). A second ball meeting the
     * paddle while one is held bounces. */
    if (g->hold && !g->kept && g->btn) {
        g->kept = 1; g->waiter = 0; g->held = 1; g->pressed = 0; aim_start(g, ball_k(g, b->vx)); return 2;
    }
    return 1;
}
/* One sub-step of ball b from its pixel position (x, y), carried from sub-step to sub-step: x, then y; the leading side
 * entering a wall or a brick undoes that axis' move and negates its velocity. v2 item 71: shared by move_ball and the
 * aim trace (aim_trace), so that the trace takes exactly the path the ball will take. The hooks: WALL after a wall
 * reflection (axis x or the top); SIDE(g, x0, y0, x1, y1) = the leading side from (x0, y0) to (x1, y1) entered bricks
 * there (1 = the ball reflects); BRICK after a brick reflection; PAD when the ball's top moved on the y axis to the
 * paddle line or below it (PAD_Y0). A block, not a do-while: PAD may break the caller's loop.
 * v2 (René 2026-12-30/31): a grazing hit does not count. A side hit (axis x) of a ball steeper than angle step GRAZE_K
 * (|vx| below the table's x component there) only reflects the ball, as a wall does (WALL, no SIDE, no BRICK): no
 * brick is hit, whatever its type. A top / bottom hit (axis y) always counts: the flattest angle (60 deg) still has
 * half the speed downwards. */
#define BALL_SUB_STEP(g, b, x, y, WALL, SIDE, BRICK, PAD) { \
        cg_s32 x0 = x, y0 = y; \
        b->x += b->vx; \
        x = BX(b); \
        if (x != x0) { \
            cg_s32 px = b->vx > 0 ? x + 5 : x, pc = (px ^ (px - x + x0)) >> 4;   /* another column (FIELD_L = 32: 16-aligned) */ \
            if (x < FIELD_L || x + 5 >= FIELD_R) { b->x -= b->vx; b->vx = (cg_s16)-b->vx; WALL; } \
            else if (pc && px >= g->bb_x0 && px <= g->bb_x1 && y0 + 5 >= g->bb_y0 && y0 <= g->bb_y1) { \
                cg_s32 gv = g->vel[GRAZE_K][0]; \
                if (b->vx < gv && b->vx > -gv) { \
                    if (side_any(g, px, y0, px, y0 + 5)) { b->x -= b->vx; b->vx = (cg_s16)-b->vx; WALL; }   /* grazing */ \
                } \
                else if (SIDE(g, px, y0, px, y0 + 5)) { b->x -= b->vx; b->vx = (cg_s16)-b->vx; BRICK; } \
            } \
            x = BX(b); \
        } \
        b->y += b->vy; \
        y = BY(b); \
        if (y != y0) { \
            cg_s32 py = b->vy > 0 ? y + 5 : y, pr = ((py - BRICK_T) ^ (py - y + y0 - BRICK_T)) >> 3;   /* another row */ \
            if (y < FIELD_T) { b->y -= b->vy; b->vy = (cg_s16)-b->vy; WALL; } \
            else if (pr && py >= g->bb_y0 && py <= g->bb_y1 && x + 5 >= g->bb_x0 && x <= g->bb_x1 && SIDE(g, x, py, x + 5, py)) { b->y -= b->vy; b->vy = (cg_s16)-b->vy; BRICK; } \
            else if (y >= PAD_Y0) { PAD; }   /* (check_pad's first test: no call above the paddle) */ \
            y = BY(b);   /* after a reflection or the paddle (PAD_TOP) */ \
        } \
    }
/* one frame of ball b (ball 1 = &g->b, or one of xb; v2: through the pointer, before the others were swapped into ball 1's
 * fields and back): g->ball_sub sub-steps of at most 1 px (v2: fewer while the ball is slowed, low_slow: (ball_sub * 8 -
 * slow) / 8 on average, the eighths carried over in acc), x and y apart; the leading side entering a brick or a wall
 * undoes that axis' move and negates its velocity. v2 (René 2026-12-24): the bricks are tested only when the leading side
 * enters another column (x) / row (y): the cells the ball covers hold no brick it could hit (it reflects when it would
 * enter one; smash returns 2 only for a brick that is gone, a cleared row's cells return 0), and bricks never appear
 * during play, so a side still in the cells it was in finds nothing (the same result, fewer side_hit calls) */
static int move_ball(CgGame *g, CgXBall *b)
{   /* returns 1 if the ball is lost (below the paddle) */
    int s, steps;
    cg_s32 x = BX(b), y = BY(b);   /* the pixel position, carried from sub-step to sub-step */
    g->mb = b;
    if (b->slow > b->base && b->vy < 0) b->slow--;   /* v2: flying up: back to full speed (low_slow; a new ball: to its own) */
    s = b->slow > g->wake ? b->slow : g->wake;   /* v2: wake after a pause */
    if (g->slo > s) s = g->slo;                  /* v2: the slow ball (slow_on) */
    if (b == &g->b && g->launch_w > s) s = g->launch_w;   /* v2: the gentle launch (ball 1) */
    steps = (g->ball_sub << 3) - s + b->acc;
    b->acc = (cg_u8)(steps & 7);
    steps >>= 3;
    for (s = 0; s < steps; s++)
    {
        cg_s16 vy0 = b->vy;   /* v2: the ball dent's axis (brick_dent, before loop_turn may turn the ball) */
        BALL_SUB_STEP(g, b, x, y, sfx_at(g, CG_SND_WALL, 2, 1, 180, BX(b) + 3); loop_turn(g, b), side_hit,
                      brick_dent(b, vy0); bounced(g, b),
                      if (check_pad(g, b) == 2) break)
#if CG_ENEMY2
        if (g->foes && FOE_NEAR(g, b)) foe_ball(g, b);   /* v2 enemies */
#endif
    }
    g->mb = 0;
    return BY(b) >= BALL_LOST;
}
/* v2 item 71 (René 2026-12-24/25): on EASY, while a ball waits for its launch (the aim pointer shows), the brick it
 * would hit first if launched now at the pointer's angle is marked (cg_aim_mark: darkened, a white outline). The trace follows
 * the ball's path with BALL_SUB_STEP, the same code as move_ball, on a copy of ball 1: the same speed, walls and swept
 * collision, the bricks found by brick_ci (as brick_hit) and nothing changed (no effects, no rnd() call). A side
 * entering two bricks marks both (both are hit). No mark when the ball comes back to the paddle line first, when a wall
 * reflection may turn it (the loop breaker, loop_turn: its state seen in the ring, or the time fallback near), or after
 * TRACE_MAX sub-steps (from the paddle to the top and back is at most ~540 at 1 px). Where nothing can happen for the
 * next 32 or 8 sub-steps (trace_jump) the trace takes them at once: the same result (no event changes the ball there),
 * less work. */
enum { TRACE_MAX = 1024 };
static void brick_box(CgGame *g);
static cg_s32 cell_ci(const CgGame *g, cg_s32 x, cg_s32 y)
{   /* the brick at screen pixel (x, y), its index in z (0: none); brick_ci rejects right of the field and below the rows */
    x -= FIELD_L;
    y -= BRICK_T;
    if (x < 0 || y < 0) return 0;   /* y < 0: above the bricks (y 6, at the top wall) */
    return brick_ci(g, x >> 4, y >> 3);
}
static int trace_side(CgGame *g, cg_s32 x0, cg_s32 y0, cg_s32 x1, cg_s32 y1)
{   /* as side_hit, for the trace: the bricks at the side's two ends into mark[] (1 = found) */
    cg_s32 c0 = cell_ci(g, x0, y0);
    cg_s32 c1 = cell_ci(g, x1, y1);
    if (c1 == c0) c1 = 0;                       /* both ends in the same brick: marked once */
    if (c0 == 0 && c1 == 0) return 0;           /* no brick */
    if (c0 != 0) {
        g->mark[0] = (cg_s16)(c0 - 14);
        g->mark[1] = (cg_s16)(c1 != 0 ? c1 - 14 : -1);
    } else {
        g->mark[0] = (cg_s16)(c1 - 14);
        g->mark[1] = -1;
    }
    return 1;
}
static int cells_empty(const CgGame *g, cg_s32 x0, cg_s32 y0, cg_s32 x1, cg_s32 y1)
{   /* no brick a ball could meet in the pixel box (x0, y0) .. (x1, y1), inside the walls (at most 2 x 3 cells) */
    cg_s32 r, r1, c, c0 = (x0 - FIELD_L) >> 4, c1 = (x1 - FIELD_L) >> 4;
    if (y1 < BRICK_T) return 1;       /* above the bricks */
    if (y0 < BRICK_T) y0 = BRICK_T;   /* from y 6 (the top wall): row 0 */
    r = (y0 - BRICK_T) >> 3;
    r1 = (y1 - BRICK_T) >> 3;
    if (r1 >= BRICK_ROWS) r1 = BRICK_ROWS - 1;
    for (; r <= r1; r++)
        for (c = c0; c <= c1; c++) if (brick_ci(g, c, r)) return 0;
    return 1;
}
/* 1 << sh sub-steps of b at once (1 = done) where none of them can meet anything: the walls and (moving down) the
 * paddle line out of reach, and no brick where the ball passes: the brick box out of reach, or (cells: the short
 * jump) the cells it passes empty. Positions move monotonically, so the two ends decide. */
static int trace_jump(const CgGame *g, CgXBall *b, int sh, int cells)
{
    cg_s32 ex = b->x + (cg_s32)((cg_u32)(cg_s32)b->vx << sh), ey = b->y + (cg_s32)((cg_u32)(cg_s32)b->vy << sh);
    cg_s32 x = BX(b), y = BY(b), x1 = ex >> 8, y1 = ey >> 8, t;
    if (x1 < x) { t = x; x = x1; x1 = t; }   /* x .. x1, y .. y1: the range passed */
    if (y1 < y) { t = y; y = y1; y1 = t; }
    if (x < FIELD_L || x1 + 5 >= FIELD_R || y < FIELD_T || (b->vy > 0 && y1 >= PAD_Y0)) return 0;
    if (!(y > g->bb_y1 || y1 + 5 < g->bb_y0 || x1 + 5 < g->bb_x0 || x > g->bb_x1)
        && !(cells && cells_empty(g, x, y, x1 + 5, y1 + 5))) return 0;
    b->x = ex;
    b->y = ey;
    return 1;
}
static void aim_trace(CgGame *g)
{
    CgXBall t = g->b, *b = &t;
    cg_s32 x, y, n, w32, w8;
    /* the last result holds while nothing it depends on changed: the ball (place, angle), the bricks (no cell changed,
     * no rubble, no shot), and the game stands still (no held ball: the other balls and the loop breaker move on) */
    if (g->mk_ok && !g->held && !g->cell_chg && !g->rub.on && !g->shot_n && g->b.x == g->mk_x && g->b.vx == g->mk_vx
        && g->b.vy == g->mk_vy) return;
    g->mk_ok = 1; g->mk_x = g->b.x; g->mk_vx = g->b.vx; g->mk_vy = g->b.vy;
    g->mark[0] = -1;
    g->mark[1] = -1;
    if (g->bb_state != 2) brick_box(g);   /* (only a cache: ball_step would make the same box) */
    x = BX(b);
    y = BY(b);
    /* a failed long jump is not tried again for the next 32 sub-steps (w32), a failed short one for the next 4 (w8):
     * near a wall or a brick most tries would fail */
    w32 = 0;
    w8 = 0;
    for (n = 0; n < TRACE_MAX; n++) {
        if (w32 <= n && trace_jump(g, b, 5, 0)) n += 31;   /* 32 sub-steps in the open */
        else if (w8 <= n && trace_jump(g, b, 3, 1)) { n += 7; if (w32 <= n) w32 = n + 32; }
        else {
            if (w32 <= n) w32 = n + 32;
            if (w8 <= n) w8 = n + 4;
            BALL_SUB_STEP(g, b, x, y, if (loop_seen(g, loop_hash(b)) || g->loop_t + 3 + (n >> 1) + (g->wake_n ? n + n : 0) >= LOOP_T) return,
                          trace_side, return, if (b->vy > 0) return)
            continue;
        }
        x = BX(b);
        y = BY(b);
    }
}
cg_s32 cg_aim_mark(const CgGame *g, int i)
{
    if (g->mark[i] < 0 || cg_aim(g) == CG_AIM_OFF) return -1;   /* (no blinking, René 2026-12-25) */
    return g->mark[i];
}
/* held: ball 1 is held on the paddle (only the others move). v2: when the hold bonus catches another ball, it becomes
 * ball 1 (the held one) and ball 1 flies on in its place (before: the game stopped with ball 2 frozen in the air); the
 * balls after it wait for the next frame. A lost ball is gone; the last one costs a life */
/* v2 (René 2026-12-23, three balls on the Amiga): the box around the remaining bricks (bb_*), so that move_ball tests
 * no bricks outside it (v2 2026-12-31: from the whole field at bb_state 0 it counts nbrk too). Before the balls move,
 * after a change: the edges move in while their row / column is empty (bricks only go during play: exact); from the
 * whole field after a new level or a dirty_all. A brick destroyed later in the frame leaves it too big until the next
 * frame: more tests, the same result. Rows: the 11 cells OR-ed; columns: a pointer down the rows (vbcc: no index
 * arithmetic) */
static int row_empty(const CgGame *g, cg_s32 r)
{
    const cg_u8 *z = g->z + 14 + (r << 3) + (r << 1) + r;
    return !(z[0] | z[1] | z[2] | z[3] | z[4] | z[5] | z[6] | z[7] | z[8] | z[9] | z[10]);
}
static int col_empty(const CgGame *g, cg_s32 c)
{
    const cg_u8 *z = g->z + 14 + (g->bb_t << 3) + (g->bb_t << 1) + g->bb_t + c, *e = g->z + 14 + (g->bb_b << 3) + (g->bb_b << 1) + g->bb_b + c;
    for (; z <= e; z += 11) if (*z) return 0;
    return 1;
}
static void brick_box(CgGame *g)
{
    int whole = g->bb_state == 0 || g->bb_state == 3;
    if (whole) { g->bb_t = 0; g->bb_b = BRICK_ROWS - 1; g->bb_l = 0; g->bb_r = 10; }
    while (g->bb_t <= g->bb_b && row_empty(g, g->bb_t)) g->bb_t++;
    while (g->bb_b >= g->bb_t && row_empty(g, g->bb_b)) g->bb_b--;
    /* v2 (René 2026-12-31): bb_state 0 (a new level, z written directly) the count too, in the box's rows (every
     * brick is in them); 3 (the core's own changes, through cell_put) only the box */
    if (g->bb_state == 0) g->nbrk = (cg_u8)brick_count(g, g->bb_t, g->bb_b);
    if (g->bb_t > g->bb_b) { g->bb_y0 = 1; g->bb_y1 = 0; g->bb_x0 = 1; g->bb_x1 = 0; g->bb_state = 2; return; }   /* none */
    while (g->bb_l < g->bb_r && col_empty(g, g->bb_l)) g->bb_l++;
    while (g->bb_r > g->bb_l && col_empty(g, g->bb_r)) g->bb_r--;
    g->bb_y0 = (cg_s16)(BRICK_T + (g->bb_t << 3)); g->bb_y1 = (cg_s16)(BRICK_T + (g->bb_b << 3) + 7);
    g->bb_x0 = (cg_s16)(FIELD_L + (g->bb_l << 4)); g->bb_x1 = (cg_s16)(FIELD_L + (g->bb_r << 4) + 15);
    g->bb_state = 2;
}
/* v2 (René 2026-12-23): back from the pause box the balls were hard to find (the box had hidden them): the game stands
 * still RESUME_F frames (only the paddle moves), then the balls go from a quarter of their speed to the full one in
 * WAKE_F frames (wake: the slowing in eighths of the frame's sub-steps every ball has at least, see move_ball) */
enum { RESUME_F = 25, WAKE_F = 25 };
static void wake_step(CgGame *g)
{
    if (!g->wake_n) { g->wake = 0; return; }
    /* 3/4 of the eighths, falling linearly with the frames left: * wake_n / WAKE_F as * 41 >> 10 (no division) */
    g->wake = (cg_u8)((((cg_s32)g->ball_sub * 6) * g->wake_n * 41) >> 10);
    g->wake_n--;
}
static void ball_step(CgGame *g, int held)
{
    CgXBall *b = g->xb;
    if (g->bb_state != 2) brick_box(g);
    if (g->loop_t < 65535) g->loop_t++;   /* the loop breaker's clock (loop_turn) */
    if (g->loop_w) g->loop_w--;
    {   /* v2: the ball dents end (a hit in this frame shows CG_DENT_T frames, this one included) */
        CgXBall *d;
        dent_tick(&g->b);
        for (d = g->xb; d < g->xb + g->xballs; d++) dent_tick(d);
    }
    if (!held && move_ball(g, &g->b)) {
        if (!g->xballs) { die(g); return; }
        swap_balls(g, &g->xb[g->xballs - 1]);   /* the last other ball becomes ball 1 (it moves next frame) */
        g->launch_n = 0; g->launch_w = 0;   /* (the launch slowing was the lost ball's) */
        g->xballs--;
    }
    while (b < g->xb + g->xballs && (held || !g->kept)) {
        if (move_ball(g, b)) { drop_ball(g, b); continue; }   /* the next one now in b */
        if (g->kept && !held) swap_balls(g, b);   /* caught by the magnet: it becomes ball 1 */
        b++;
    }
    if (!g->xballs) g->b.base = 0;   /* v2: the last ball left speeds up again (one eighth per frame flying up) */
}

/* ---------------------------------------------------------------- laser (DoLaser + MoveShoot) */
/* v2 (René 2026-12-31): a 4 x 5 px bolt of a laser shot (rows 0 and 4 only its 2 middle pixels): its middle in
 * column cm (never over two columns: the bolts start at odd screen x, the columns at even ones) from brick row `row`,
 * its edges from the row below, row1; at 2 of 8 positions an edge is over the next column, ce (else ce = cm). 1 = it
 * hit a brick (the shot ends); a brick destroyed under smash (2): on to the other column. */
static int bolt_hit(CgGame *g, cg_s32 cm, cg_s32 ce, cg_s32 row, cg_s32 row1)
{
    if (brick_hit(g, cm, row) == 1) return 1;
    if (ce != cm && brick_hit(g, ce, row1) == 1) return 1;
    return 0;
}
/* the column under bolt pixel a or b (the bolt's edges), whichever is not cm (the middle) */
static cg_s32 bolt_edge(cg_s32 cm, cg_s32 a, cg_s32 b) { return a != cm ? a : b; }
/* v2 (René 2027-01-01): the frames from shot to shot: CG_SHOT_GAP below CG_LASER_KNEE, then linear in the temperature
 * (d 0..63: + d + (d + 1) >> 5, shifts only: vbcc) up to CG_LASER_GAP_MAX at 255 */
static cg_s16 laser_gap(const CgGame *g)
{
    cg_s16 d = (cg_s16)((g->las_heat >> 8) - CG_LASER_KNEE);
    if (d < 0) return CG_SHOT_GAP;
    return (cg_s16)(CG_SHOT_GAP + d + ((d + 1) >> 5));
}
/* v2 (René 2026-12-23): the paddle keeps its width (the original: the 28 px laser paddle, size 5, narrower than EASY's
 * and NORMAL's); its ends show the laser (cg_laser_flash). Up to CG_SHOTS shots fly at once: held button, one every
 * laser_gap frames (the original: one shot, a new one when it was gone, about every 29 frames; +5 power each, v2:
 * the temperature). Each shot as the original's: its two bolts test the brick under
 * each, the first hit ends it */
static void laser_step(CgGame *g)
{
    CgShot *s = g->shot, *d = g->shot, *e;
    cg_s16 low, gap = laser_gap(g);
    if (g->shot_t < 255) g->shot_t++;
    if (g->laser && g->btn && g->shot_n < CG_SHOTS && g->shot_t >= gap) {
        CgShot *n = g->shot + g->shot_n;
        n->v = 226;   /* v2: + 2, the paddle 2 px lower */
        n->h = (cg_s16)((((g->mous_x & 255) >> 1) + 84) & 255);
        g->shot_n++;
        g->shot_t = 0;
        /* v2 (René 2027-01-01): each shot heats it (up to 255); EASY: no heat */
        if (g->opt.difficulty != CG_DIFF_EASY) {
            if (g->las_heat < CG_LASER_MAX - CG_LASER_SHOT) g->las_heat = (cg_u16)(g->las_heat + CG_LASER_SHOT);
            else g->las_heat = CG_LASER_MAX;
        }
        sfx_at(g, CG_SND_SHOT, 13, 3, 180, PAD_MID(g));
    } else if (g->shot_t >= gap) {
        /* v2 (René 2027-01-01): ready but no shot: it cools (255 to 0 in 10 s); the wait for a shot does not */
        if (g->las_heat > CG_LASER_COOL) g->las_heat = (cg_u16)(g->las_heat - CG_LASER_COOL);
        else g->las_heat = 0;
    }
    /* the lowest brick row: below it every cell is empty (the brick box only shrinks in a level), brick_hit would
     * return 0 without doing anything (the Amiga: most shots fly in the empty field, two calls a shot cost) */
    low = g->bb_state != 2 ? BRICK_ROWS - 1 : g->bb_t > g->bb_b ? -1 : g->bb_b;
    for (e = s + g->shot_n; s < e; s++) {   /* oldest first; the ones left stay in order (pointers: vbcc) */
        cg_s16 v = (cg_s16)(s->v - 6), row = (cg_s16)((v - 51) >> 3), row1 = (cg_s16)((v - 50) >> 3), h = s->h;
        /* v2 (René 2026-12-24): dropped above row 0's top, not at 54 as the original: from v 226 (+ 2) the shots
         * pass 58 and 52 (both row 0), which the 54 dropped untested (the top row stayed). v2 (René 2026-12-31): the
         * shot's top pixel (screen y v - 44) in the drawn brick rows (from y 7, BRICK_T: v 51); before, the rows from
         * y 6, 1 px high: a shot flew on with its top row on a brick's bottom row */
        if (v < 51) continue;
        /* the original's units (sprite x, y), its two bolts, the right one first (screen x 2 h - 129 + 12 .. 15 and
         * 2 h - 129 .. + 3). v2 (René 2026-12-31): each bolt tests the brick under its middle and, over two columns,
         * under its other edge (before only under its outer pixel, (h - 73) >> 3 and (h - 81) >> 3: a bolt over two
         * columns hit with 1 px while 3 px flew through the brick beside) */
        if (row <= low && (bolt_hit(g, (h - 74) >> 3, bolt_edge((h - 74) >> 3, (h - 75) >> 3, (h - 73) >> 3), row, row1) == 1 ||
                           bolt_hit(g, (h - 80) >> 3, bolt_edge((h - 80) >> 3, (h - 81) >> 3, (h - 79) >> 3), row, row1) == 1)) continue;
#if CG_ENEMY2
        if (g->foes && foe_shot(g, s->h, v)) continue;   /* v2 enemies: a hit point */
#endif
        d->v = v; d->h = s->h; d++;
    }
    g->shot_n = (cg_u8)(d - g->shot);
}
/* the laser paddle's ends: steady, at each shot a flash (8, the brightest) that fades in 4 frames */
cg_s32 cg_laser_flash(const CgGame *g) { return g->laser && g->shot_t < 4 ? 8 - 2 * g->shot_t : 0; }

/* ---------------------------------------------------------------- enemies (DoLoch / DrawLoch / MoveF2Spr / CheckColl) */
static void do_loch(CgGame *g)
{
    /* v2: enemies only on HARD (g->enemies); the rnd() calls stay the same (the test key CG_KEY_ENEMY still opens the hole) */
    if (!g->away && g->loch_dir == 0 && (rnd(g) & 0x7f) == 4 && (rnd(g) & 3) == 0 && g->enemies) g->loch_dir = 1;
#if !CG_ENEMY2   /* v2 enemies (CG_ENEMY2): the gate only opens for them */
    if (g->loch_cnt == 10) {
        cg_s32 k = rnd(g) & 15, ti = ekind(g, k, rnd(g) & 7);
        const cg_u8 *t = etype(g, ti);
        g->en_c1 = ET_C1(t); g->en_c2 = ET_C2(t); g->en_col_on = 1;   /* fsprcol: also picture colours 21/22 */
        g->en.v = ET_Y(t); g->en.h = ET_X(t); g->en.t = ti; g->en.path = epath(g, k); g->en.ps = 0; g->en.shapi = 1; g->en.scnt = 0;
        g->en_on = 1;
        g->away = 1;
        g->f2cnt = 0;
    }
#endif
    if (g->loch_dir != 0) {   /* DrawLoch */
        g->loch_cnt += g->loch_dir;
        if (g->loch_cnt == 10) g->loch_dir = -1;
        if (g->loch_cnt == 0) g->loch_dir = 0;
        g->hole_frame = g->loch_cnt;
    }
}
#if !CG_ENEMY2   /* the original's enemy: its flight and collision (v2: foe_*) */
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
    /* v2 (René 2026-12-24): an enemy on the paddle line does nothing (the original: +30 power, the falling bonus
     * cleared, the enemy gone with a plopp); a ball it hits turns (check_coll) */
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
    for (n = 0; n <= g->xballs; n++) {   /* every ball in play */
        cg_s32 sx = ((n ? g->xb[n - 1].x : g->b.x) >> 8) - 9, sy = ((n ? g->xb[n - 1].y : g->b.y) >> 8) - 1, d = sx - ex;   /* sprite */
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
{   /* Zitter: the balls get a random upward direction (v2: 10..47.5 deg left or right of vertical), SoundOn4,
     * enemy gone. The original's second rnd() (for ball 2) is drawn always, a third one with three balls */
    cg_s32 r = rnd(g), k = 4 + ((r >> 1) & 15);
    int n;
    ball_dir(g, &g->b.vx, &g->b.vy, r & 1 ? -k : k, 1);
    for (n = 0; n < CG_XBALLS; n++) {
        if (n && n >= g->xballs) break;
        r = rnd(g); k = 4 + ((r >> 1) & 15);
        if (n < g->xballs) ball_dir(g, &g->xb[n].vx, &g->xb[n].vy, r & 1 ? -k : k, 1);
    }
    sfx_at(g, CG_SND_PLOPP, 15, 2, 180, 2 * g->en.h - 121);   /* the enemy's centre */
    g->en_on = 0;
    g->away = 0;
}
#endif

#if CG_ENEMY2
/* ---------------------------------------------------------------- v2 enemies (docs/ENEMIES_V2.md, René 2026-12-26)
 * A cast per difficulty (tools/assets/enemies.json): EASY none but the loop breaker, NORMAL friendly ones, HARD the
 * challengers. An enemy comes through the gate (the hole of the original, a peek of FOE_PEEK frames), flies its path
 * of segments and leaves through the gate. It collides only while its centre is above CG_FOE_SOLID_Y (rule 4); a ball
 * that hits it is reflected on the contact normal and snapped to the velocity table, and never sent down (rule 3:
 * a ball flying up into its underside glances off sideways, foe_bounce). Each hit costs a hit point (+50, shown 500);
 * the last one breaks it (+250). The laser hits them too. Positions in 1/16 px; the enemies draw their own random
 * numbers (foe_rnd), so the game's rnd() sequence is the same as without them. */
/* the v2 block: at the end of the original types' frames (make_game.py foe_block); found once when the assets are
 * attached (cg_init, cg_relink: its offset in foe_bo, 0 = none, an old enemy.bin), as it is read many times a frame
 * (per ball sub-step; the search multiplies: 32-bit library calls on the 68000) */
static cg_u32 foe_bo_of(const cg_u8 *e)
{
    const cg_u8 *t, *b;
    cg_s32 n;
    if (!e) return 0;
    n = rdu16(e);
    if (n <= 0) return 0;
    t = ETYPE(e, n - 1);
    b = e + ET_FRAMES(t) + ET_NFRAMES(t) * ET_HEIGHT(t) * 4;
    return b[0] == 'F' && b[1] == 'O' && b[2] == 'E' && b[3] == '3' ? (cg_u32)(b - e) : 0;   /* v2 2026-12-30: FOE2 (the helper); 2026-12-31: FOE3 (per difficulty) */
}
static void foe_find(CgGame *g) { g->foe_bo = foe_bo_of(g->a->enemy); }
static const cg_u8 *foe_blk(const CgGame *g) { return g->foe_bo ? g->a->enemy + g->foe_bo : 0; }
const cg_u8 *cg_foe_type(const CgGame *g, int type)
{
    const cg_u8 *b = foe_blk(g);
    if (!b || type < 0 || type >= rdu16(b + 4)) return 0;
    return b + rdu16(b + 8) + (type << 4) + (type << 3) + (type << 1);   /* 26 bytes a type (no multiplication) */
}
/* the fields read in place (no call: they are read per frame and enemy; flags: the low byte of word 8) */
#define FT_U16(t, o) ((cg_s32)(((t)[o] << 8) | (t)[(o) + 1]))
#define FT_W(t) FT_U16(t, 0)
#define FT_H(t) FT_U16(t, 2)
#define FT_NF(t) FT_U16(t, 4)
#define FT_ANIM(t) FT_U16(t, 6)
#define FT_HP(t) FT_U16(t, 8)
#define FT_E(t) FT_U16(t, 10)
#define FT_R(t) FT_U16(t, 12)
#define FT_SPEED(t) FT_U16(t, 14)
#define FT_LOOP(t) ((t)[17] & 1)
#define FT_CRACKS(t) ((t)[17] & 2)   /* a roller (the boulder): 4 frames, a crack picture per hit point; all three times: straight, looking left, right */
#define FT_POSES(t) ((t)[17] & 4)    /* 5 poses: glide 1, 2, wind-up, its flash, swoop (the hawk) */
#define FT_PULL(t) ((t)[17] & 8)     /* the pull: 4 flicker frames, 2 of the wide halo (the wisp) */
#define FT_MASON(t) ((t)[17] & 32)   /* the mason: walk 1, 2, work 1, 2, the same facing left (the beetle) */
#define FOE_SPEED_MAX 255   /* 1/16 px per frame (16 px; the types: 12..24): foe_toward's |dx| * sp stays in 32 bits */
/* enemy.bin of len bytes (cg_flow_init, code review L5): the original types and their frames, and the v2 block's
 * tables (make_game.py foe_block), each inside the file; the indices in them are checked where they are read
 * (cg_foe_type, foe_segp) */
/* (the Amiga too, after loading its game block: game.c game_data_ok, code review L20) */
/* IN: n bytes from offset o inside; FITS: n bytes from the start (IN(0, n)); INSIDE: offset o at most the end (IN(o,
 * 0)). Separate, as IN with a 0 compares an unsigned value with 0, always true (GCC -Wtype-limits) */
#define IN(o, n) ((cg_u32)(o) <= len && len - (cg_u32)(o) >= (cg_u32)(n))
#define FITS(n) (len >= (cg_u32)(n))
#define INSIDE(o) ((cg_u32)(o) <= len)
int cg_enemy_ok(const cg_u8 *e, cg_u32 len)
{
    const cg_u8 *t, *b;
    cg_u32 n, bo, nt, np, i, k, o;
    if (!e || len < 2) return 0;
    n = (cg_u32)rdu16(e);
    if (!n || !FITS(2 + 32 + 128 + 20 * n)) return 0;
    t = ETYPE(e, n - 1);
    o = (cg_u32)ET_FRAMES(t) + (cg_u32)ET_NFRAMES(t) * (cg_u32)ET_HEIGHT(t) * 4;
    if (!IN(o, 4) || !(bo = foe_bo_of(e))) return INSIDE(o);   /* no v2 block (an old file): its frames inside */
    b = e + bo;
    len -= bo;   /* from here: offsets in the block */
    if (!FITS(36)) return 0;
    nt = (cg_u32)rdu16(b + 4); np = (cg_u32)rdu16(b + 6);
    if (rdu16(b + 20) != 0xffff && ((cg_u32)rdu16(b + 20) >= nt || (cg_u32)rdu16(b + 22) >= np)) return 0;   /* the helper (foe_helper) */
    if ((cg_u32)rdu16(b + 16) >= nt || (cg_u32)rdu16(b + 18) >= np) return 0;   /* the loop breaker (foe_loop) */
    if (!IN(rdu16(b + 8), 26 * nt) || !IN(rdu16(b + 10), 2 * np)) return 0;
    for (i = 0; i < nt; i++) {   /* a type's frames */
        const cg_u8 *ty = b + rdu16(b + 8) + 26 * i;
        if (!IN(rdu16(ty + 24), (cg_u32)FT_NF(ty) * (cg_u32)((FT_W(ty) + 15) >> 4) * (cg_u32)FT_H(ty) * 4)) return 0;
        if (FT_SPEED(ty) > FOE_SPEED_MAX) return 0;   /* foe_toward (code review L21) */
    }
    for (i = 0; i < np; i++) {   /* a path's segments */
        o = (cg_u32)rdu16(b + rdu16(b + 10) + 2 * i);
        if (!IN(o, 2) || !IN(o + 2, 14 * (cg_u32)rdu16(b + o))) return 0;
    }
    for (o = (cg_u32)rdu16(b + 12), k = 0; k < 3; k++) {   /* the casts of EASY, NORMAL, HARD */
        if (!IN(o, 2) || !IN(o + 2, 2 * (cg_u32)rdu16(b + o))) return 0;
        o += 2 + 2 * (cg_u32)rdu16(b + o);
    }
    o = (cg_u32)rdu16(b + 14);   /* the test levels: difficulty, count, then entries of 6 + 4 per enemy */
    if (!IN(o, 4)) return 0;
    for (k = (cg_u32)rdu16(b + o + 2), o += 4; k; k--) {
        cg_u32 ne;
        if (!IN(o, 6)) return 0;
        ne = (cg_u32)rdu16(b + o + 2);
        o += 6 + (ne == 0xffff ? 0 : 4 * ne);
        if (!INSIDE(o)) return 0;
    }
    return 1;
}
#undef IN
#undef FITS
#undef INSIDE
const cg_u8 *cg_foe_pic(const CgGame *g, int type, int pic)
{
    const cg_u8 *b = foe_blk(g), *t = cg_foe_type(g, type);
    if (!t || pic < 0 || pic >= FT_NF(t)) return 0;
    return b + rdu16(t + 24) + pic * ((FT_W(t) + 15) >> 4) * FT_H(t) * 4;
}
/* segment i of path p (14 bytes: op, 0, 6 words), 0 = past its end */
static const cg_u8 *foe_segp(const CgGame *g, int p, int i)
{
    const cg_u8 *b = foe_blk(g), *pp;
    if (!b || p < 0 || p >= rdu16(b + 6)) return 0;
    pp = b + rdu16(b + rdu16(b + 10) + 2 * p);
    return i >= 0 && i < rdu16(pp) ? pp + 2 + (i << 4) - (i << 1) : 0;   /* 14 bytes a segment */
}
#define FS_OP(s) ((s)[0])
#define FS_A(s, k) ((cg_s32)(cg_s16)(((s)[2 + 2 * (k)] << 8) | (s)[3 + 2 * (k)]))   /* in place (no call) */
static cg_s32 foe_rnd(CgGame *g)
{
    g->foe_seed = g->foe_seed * 1664525u + 1013904223u;
    return (cg_s32)(g->foe_seed >> 24);
}
static cg_s32 absi(cg_s32 v) { return v < 0 ? -v : v; }
/* the octagon distance (no multiplication, no root: within 8 % of the true one) */
static cg_s32 oct_dist(cg_s32 dx, cg_s32 dy)
{
    dx = absi(dx); dy = absi(dy);
    return dx > dy ? dx + (dy >> 1) : dy + (dx >> 1);
}
/* sin(k * 2.5 deg) * 256, k = 0..36 (cos = SIN25[36 - k]); made by
 *   python3 -c "import math; print([round(256*math.sin(math.radians(k*2.5))) for k in range(37)])" */
static const cg_s16 SIN25[37] = {0, 11, 22, 33, 44, 55, 66, 77, 88, 98, 108, 118, 128, 138, 147, 156, 165, 173, 181,
                                 189, 196, 203, 210, 216, 222, 228, 232, 237, 241, 244, 247, 250, 252, 254, 255, 256, 256};
/* sin of a quarter turn in 64 steps * 16384 (the ARC's 4096 per turn: 256 steps a turn, 16 sub-steps between); made by
 *   python3 -c "import math; print([round(16384*math.sin(math.radians(i*90/64))) for i in range(65)])" */
static const cg_s16 SINQ[65] = {0, 402, 804, 1205, 1606, 2006, 2404, 2801, 3196, 3590, 3981, 4370, 4756, 5139, 5520, 5897,
                                6270, 6639, 7005, 7366, 7723, 8076, 8423, 8765, 9102, 9434, 9760, 10080, 10394, 10702,
                                11003, 11297, 11585, 11866, 12140, 12406, 12665, 12916, 13160, 13395, 13623, 13842, 14053,
                                14256, 14449, 14635, 14811, 14978, 15137, 15286, 15426, 15557, 15679, 15791, 15893, 15986,
                                16069, 16143, 16207, 16261, 16305, 16340, 16364, 16379, 16384};
static cg_s32 sin4096(cg_s32 a)   /* a: 4096 per turn -> sin * 16384 */
{
    cg_s32 i = (a >> 4) & 255, f = a & 15, q = i >> 6, j = i & 63, s0, s1;
    if (q & 1) { s0 = SINQ[64 - j]; s1 = SINQ[63 - j < 0 ? 0 : 63 - j]; }
    else { s0 = SINQ[j]; s1 = SINQ[j + 1]; }
    s0 += ((s1 - s0) * f) >> 4;
    return q & 2 ? -s0 : s0;
}
/* the angle of vector (x, y) in steps of 2.5 deg, 0 = up (-y), clockwise on the screen, 0..143 */
static cg_s32 vec_ang(cg_s32 x, cg_s32 y)
{
    cg_s32 ax = absi(x), ay = absi(y), k = 0;
    while (k < 36 && SIN25[k] * ay < SIN25[36 - k] * ax) k++;   /* the first angle from vertical at or past the vector */
    if (k > 0 && absi(SIN25[k - 1] * ay - SIN25[37 - k] * ax) < absi(SIN25[k] * ay - SIN25[36 - k] * ax)) k--;
    if (y <= 0) return x >= 0 ? k : (144 - k) % 144;
    return x >= 0 ? 72 - k : 72 + k;
}
/* solid: flying above the line (rule 4) */
static int foe_solid(const CgFoe *f) { return f->on == CG_FOE_FLY && f->y < CG_FOE_SOLID_Y * 16; }
/* how enemy i looks now (CG_LOOK_*: off, solid, a ghost while peeking / leaving / below the line, white after a hit
 * and blinking while it breaks) and the mason beetle's scaffold: its cell (-1 none) and stage 0..2 (a third of the
 * build each; no division: the Amiga). For cg_view and the Amiga's sprites. */
int cg_foe_look(const CgGame *g, int i, int *bcell, int *bstage)
{
    const CgFoe *f = &g->foe[i];
    *bcell = -1; *bstage = 0;
    if (!f->on) return CG_LOOK_NONE;
    if (f->on == CG_FOE_FLY && f->st == 3) {   /* the beetle at work */
        const cg_u8 *s = foe_segp(g, f->path, f->seg);
        if (s && FS_OP(s) == FOE_BUILD && FS_A(s, 0) > 0) {
            cg_s32 t3 = (cg_s32)f->t + f->t + f->t, a = FS_A(s, 0);
            *bcell = f->rate;
            *bstage = t3 >= a + a ? 2 : t3 >= a ? 1 : 0;
        }
    }
    if (f->on == CG_FOE_BREAK) return (f->t & 2) ? CG_LOOK_WHITE : CG_LOOK_SOLID;
    return f->flash ? CG_LOOK_WHITE : foe_solid(f) ? CG_LOOK_SOLID : CG_LOOK_GHOST;
}
/* ball b hit an enemy: (dx, dy) from the contact point on the body to the ball's centre. The reflection on that
 * normal, in angles (out = 2 normal - in + half a turn), snapped to the table (at most 60 deg from vertical, not
 * steeper than K_MIN). Rule 3, never down: a result pointing down (a ball flying up into the underside, or falling
 * past the side) glances off up, away from the centre, at the angle between the normal and straight down (30..60
 * deg): near the middle steep, at the edge flat. */
static void foe_bounce(CgGame *g, CgXBall *b, cg_s32 dx, cg_s32 dy)
{
    cg_s32 an = vec_ang(dx, dy), ai = vec_ang(b->vx, b->vy), ao = (2 * an - ai + 72 + 288) % 144, k;
    if (ao > 36 && ao < 108) {   /* down: glance off up */
        k = absi(72 - an);
        if (k < 12) k = 12;
        if (k > 24) k = 24;
        if (an > 72 || (an == 72 && b->vx < 0)) k = -k;   /* the ball left of the centre: to the left */
    } else {
        k = ao <= 36 ? ao : -(144 - ao);
        if (k > 24) k = 24;
        if (k < -24) k = -24;
        k = min_angle(k, dx >= 0 ? 1 : -1);
    }
    ball_dir(g, &b->vx, &b->vy, k, 1);
}
/* the frames until the next enemy: the difficulty's gap (FOE_GAP_N / _H) or a test level's FOE_AGAIN */
static cg_s16 foe_next_wait(CgGame *g, int again)
{
    cg_s32 base = g->opt.difficulty == CG_DIFF_HARD ? FOE_GAP_H : FOE_GAP_N;
    if (again) return FOE_AGAIN;
    return (cg_s16)(base + (foe_rnd(g) << 1));
}
static void foe_gone(CgGame *g, CgFoe *f)
{
    f->on = CG_FOE_OFF;
    g->foe_wait = foe_next_wait(g, f->always);
}
/* a hit by a ball or a laser shot: a hit point, +50 (shown 500); the last one breaks it, +250 */
static void foe_hit(CgGame *g, CgFoe *f)
{
    if (!FT_HP(cg_foe_type(g, f->type))) {   /* v2 (René 2026-12-28): unbreakable (hp 0, the wisp): a plopp, no points */
        sfx_at(g, CG_SND_PLOPP, 15, 2, 180, f->x >> 4);
        return;
    }
    f->flash = FOE_FLASH;
    if (f->hp > 1) {
        f->hp--;
        add_score(g, 50);
        sfx_at(g, CG_SND_PLOPP, 15, 2, 180, f->x >> 4);
    } else {
        f->hp = 0;
        add_score(g, 250);
        f->on = CG_FOE_BREAK; f->t = 0;
        sfx_at(g, CG_SND_BRICK, 8, 2, 230, f->x >> 4);
    }
}
/* the box of foe_ball: the body's axis (x +- e) widened by the reach (r + the ball's radius); the octagon distance is at
 * least the larger of |dx| and |dy|, so a centre outside it never touches */
static void foe_box(CgFoe *f, const cg_u8 *t)
{
    cg_s32 e = FT_E(t) << 4, r = (FT_R(t) << 4) + FOE_BALL_R;
    f->bx0 = (cg_s16)(f->x - e - r); f->bx1 = (cg_s16)(f->x + e + r);
    f->by0 = (cg_s16)(f->y - r); f->by1 = (cg_s16)(f->y + r);
}
/* the union of the flying enemies' boxes (FOE_NEAR, per ball sub-step inline: no call while the ball is far from all
 * of them); empty (x0 > x1) when none flies */
static void foe_union(CgGame *g)
{
    int i;
    g->foe_ux0 = 32767; g->foe_ux1 = -32768; g->foe_uy0 = 32767; g->foe_uy1 = -32768;
    for (i = 0; i < CG_FOE_N; i++) {
        const CgFoe *f = &g->foe[i];
        if (f->on != CG_FOE_FLY) continue;
        if (f->bx0 < g->foe_ux0) g->foe_ux0 = f->bx0;
        if (f->bx1 > g->foe_ux1) g->foe_ux1 = f->bx1;
        if (f->by0 < g->foe_uy0) g->foe_uy0 = f->by0;
        if (f->by1 > g->foe_uy1) g->foe_uy1 = f->by1;
    }
}
/* one ball sub-step (move_ball): ball b against every solid enemy */
static void foe_ball(CgGame *g, CgXBall *b)
{
    int i, bi;
    cg_s32 bx = (b->x >> 4) + 40, by = (b->y >> 4) + 40;   /* the ball's centre (2.5 px into it), 1/16 px */
    for (i = 0; i < CG_FOE_N; i++) {
        CgFoe *f = &g->foe[i];
        const cg_u8 *t;
        cg_s32 e, px, dx, dy;
        /* far from it (its box, foe_step: holds every point the test below can accept): the quick way out, as this
         * runs per ball and sub-step (on the 68000 the calls below cost several lines a frame) */
        if (f->on != CG_FOE_FLY || bx < f->bx0 || bx > f->bx1 || by < f->by0 || by > f->by1) continue;
        bi = b == &g->b ? 0 : 1 + (int)(b - g->xb);
        /* v2 (René 2026-12-31): the helper wisp sitting on its brick (sit) lets the ball through to the brick */
        if (!foe_solid(f) || f->sit != 0 || f->ign[bi] || !(t = cg_foe_type(g, f->type))) continue;
        e = FT_E(t) << 4;
        px = bx < f->x - e ? f->x - e : bx > f->x + e ? f->x + e : bx;   /* the nearest point of the body's axis */
        dx = bx - px; dy = by - f->y;
        if (oct_dist(dx, dy) > (FT_R(t) << 4) + FOE_BALL_R) continue;
        /* moving away from it already: no contact, unless the hawk's swoop caught up with it (a hit, the ball keeps its
         * way; reflected, it would turn back into the hawk) */
        if (b->vx * dx + b->vy * dy >= 0) { if (!f->swoop) continue; }
        else foe_bounce(g, b, dx, dy);
        f->ign[bi] = FOE_IGNORE;
        if (f->swoop) { f->swoop = 0; f->st = 2; }   /* the strike is done: back up (never through the ball) */
        foe_hit(g, f);
        loop_reset(g);   /* a new path: progress for the loop breaker */
    }
}
/* a laser shot (sprite h, top v) against the solid enemies: 1 = it hit one (the shot is gone) */
static int foe_shot(CgGame *g, cg_s32 h, cg_s32 v)
{
    int i;
    /* v2 (René 2026-12-31): the bolts at x + 0..3 and + 12..15 (as drawn, bolt_hit), 5 rows: their middles x + 1.5
     * and + 13.5, 1.5 px to each side; before, the 3 px bolts of before 2026-12-24 (x + 1..3, + 13..15: x + 2, + 14,
     * 1 px). Rows 0 and 4 have only the middle 2 px: not tested (under 1 px against a round body) */
    cg_s32 sx = (2 * h - 129) << 4, sy = (v - 44 + 2) << 4;
    for (i = 0; i < CG_FOE_N; i++) {
        CgFoe *f = &g->foe[i];
        const cg_u8 *t;
        cg_s32 w;
        if (!foe_solid(f) || !(t = cg_foe_type(g, f->type)) || !FT_HP(t)) continue;   /* an unbreakable one: through it */
        w = (FT_E(t) + FT_R(t)) << 4;
        if (absi(sy - f->y) > (FT_R(t) + 3) << 4) continue;
        if (absi(sx + 24 - f->x) > w + 24 && absi(sx + 216 - f->x) > w + 24) continue;
        foe_hit(g, f);
        return 1;
    }
    return 0;
}
/* n / d for n < 65536 * d, 1 <= d <= 65535 (the quotient below 65536): on the Amiga one divu.w in place (code review
 * L21: no call of runtime.s __divs, ~250 cycles less); elsewhere C's division. divu.w gives garbage when the quotient
 * does not fit 16 bits: each use states why it does */
#if defined(__VBCC__) && defined(__M68000)
cg_u16 cg_divu16(__reg("d0") cg_u32 n, __reg("d1") cg_u16 d) = "\tdivu.w\td1,d0";
#else
#define cg_divu16(n, d) ((cg_u16)((cg_u32)(n) / (cg_u16)(d)))
#endif
/* towards (tx, ty) at sp (1/16 px per frame), slower in the last 8 px; 1 = there. The steps dx * sp / d, rounded towards
 * zero as C's division: |dx|, |dy| <= d (oct_dist), so each quotient <= sp <= 318 (FOE_SPEED_MAX + 25 % on HARD);
 * d above 65535 (only with damaged data) divides as C */
static int foe_toward(CgFoe *f, cg_s32 tx, cg_s32 ty, cg_s32 sp)
{
    cg_s32 dx = tx - f->x, dy = ty - f->y, d = oct_dist(dx, dy), qx, qy;
    if (d <= sp || d <= 0) { f->x = (cg_s16)tx; f->y = (cg_s16)ty; return 1; }   /* (d <= 0: only with damaged data) */
    if (d < 8 * 16 && sp > 8) sp = (sp + 8) >> 1;
    if (d > 0xffff) {
        qx = absi(dx) * sp / d;
        qy = absi(dy) * sp / d;
    } else {
        qx = cg_divu16((cg_u32)(absi(dx) * sp), (cg_u16)d);
        qy = cg_divu16((cg_u32)(absi(dy) * sp), (cg_u16)d);
    }
    f->x = (cg_s16)(f->x + (dx < 0 ? -qx : qx));
    f->y = (cg_s16)(f->y + (dy < 0 ? -qy : qy));
    return 0;
}
/* a roller (PATROL, SHADOW: the boulder) along x to tx, at most vmax (1/16 px per frame), its speed (signed, in rate)
 * changing by 1 per frame: it speeds up, brakes so that it stops at tx, and brakes to a stop first when tx is behind it
 * (René 2026-12-26). halt: brake to a stop where it is. 1 = at tx, standing */
static int foe_roll(CgFoe *f, cg_s32 tx, cg_s32 vmax, int halt)
{
    cg_s32 d = tx - f->x, ad = absi(d), v = f->rate, av = absi(v), s;
    if (halt || (v > 0 && d < 0) || (v < 0 && d > 0)) s = av - 1;   /* brake to a stop (it rolls the wrong way) */
    else if (av < vmax && ad >= (((av + 1) * (av + 2)) >> 1)) s = av + 1;   /* room to stop from one faster: speed up */
    else if (av <= vmax && ad >= ((av * (av + 1)) >> 1)) s = av;   /* room to stop from this speed (s + .. + 1) */
    else s = av - 1;
    if (s < 0) s = 0;
    if (!halt && s == 0 && ad) s = 1;   /* creeping the last 1/16 px */
    v = v != 0 && s ? (v > 0 ? s : -s) : (d > 0 ? s : -s);
    if (halt && f->rate != 0) v = f->rate > 0 ? s : -s;
    if (!halt && ad <= s) { f->x = (cg_s16)tx; f->rate = 0; return 1; }
    f->x = (cg_s16)(f->x + v);
    f->rate = (cg_s16)v;
    return 0;
}
/* a brick the wisp drifts to or pulls towards: any but the indestructible one (type 8) */
static int foe_brick(const CgGame *g, int i) { int t = g->z[14 + i] & 31; return t != 0 && t != 8; }
/* the first cell of row r of the bricks (r * 11 without a multiplication) */
#define ROW_Z(g, r) ((g)->z + 14 + ((r) << 3) + ((r) << 1) + (r))
/* the wisp's next spot: below a brick picked at random of those left (clamped to y 24..120); 0 = none left. v2
 * (2026-12-30): only the brick box's rows (no brick outside them), a pointer instead of foe_brick per cell and no
 * division: the same pick, on the 68000 ~50,000 cycles less with a full field (the helper comes with few bricks) */
static int foe_wisp_to(CgGame *g, CgFoe *f, cg_s32 below)
{
    const cg_u8 *z, *e;
    int n = 0, k, r, c = 11, t;
    cg_s32 y;
    if (g->bb_state != 2) brick_box(g);   /* (only a cache: ball_step would make the same box) */
    if (g->bb_t > g->bb_b) return 0;
    e = ROW_Z(g, g->bb_b) + 11;
    for (z = ROW_Z(g, g->bb_t); z < e; z++) {
        t = *z & 31;
        if (t != 0 && t != 8) n++;
    }
    if (n == 0) return 0;
    k = (int)(foe_rnd(g) % n);
    z = ROW_Z(g, g->bb_t);
    for (r = g->bb_t; r <= g->bb_b; r++) {
        for (c = 0; c < 11; c++, z++) {
            t = *z & 31;
            if (t != 0 && t != 8) {
                if (k == 0) break;
                k--;
            }
        }
        if (c < 11) break;   /* found: row r, column c */
    }
    y = (14 + (r << 3)) * 16 + below;   /* the brick's bottom edge + below */
    f->tx = (cg_s16)((40 + (c << 4)) * 16);
    f->ty = (cg_s16)(y < 24 * 16 ? 24 * 16 : y > 120 * 16 ? 120 * 16 : y);
    return 1;
}
/* v2 (René 2026-12-31): the helper wisp's brick (MAGNET): the lowest row with a breakable brick, in it the brick nearest
 * to the paddle's centre (of two as near the left one); its cell into cell, its centre into tx, ty (1/16 px). 0 = none
 * left. No rnd() call; the rows of the brick box from the bottom, a pointer, no multiplication (the 68000) */
enum { MAG_SIT = 3 * 16, MAG_STEP = 41 };   /* the circle on the brick: 3 px, a turn in 100 frames (2 s) */
static int foe_magnet_to(CgGame *g, CgFoe *f)
{
    const cg_u8 *z, *hit = 0;
    cg_s32 pc, d, best = 0x7fffffff, x, y = 0;
    int r, c, t;
    if (g->bb_state != 2) brick_box(g);   /* (only a cache: ball_step would make the same box) */
    if (g->bb_t > g->bb_b) return 0;
    pc = FIELD_L + g->mous_x + (PW[g->size] >> 1);   /* the paddle's centre, screen px */
    for (r = g->bb_b; r >= g->bb_t && hit == 0; r--) {
        z = ROW_Z(g, r);
        for (c = 0, x = 40; c < 11; c++, z++, x += 16) {   /* x: the brick's centre */
            t = *z & 31;
            if (t == 0 || t == 8) continue;
            d = absi(x - pc);
            if (d < best) { best = d; hit = z; f->tx = (cg_s16)(x << 4); y = BRICK_T + 4 + (r << 3); }
        }
    }
    if (hit == 0) return 0;
    f->cell = (cg_u8)(hit - (g->z + 14));
    f->ty = (cg_s16)(y << 4);
    return 1;
}
/* the wisp's pull (section 4): each rising ball within 32 px (above the line, rule 4) turns one step (2.5 deg) towards
 * the brick nearest to it, at most 60 deg from vertical (rule 3: it stays rising); the wide halo shows for 16 frames
 * after a pull (ang). v2 (René 2026-12-28): a step every frame (was every 4th); the nearest brick (a scan of all cells,
 * the costly part on the 68000) is still looked for every 4th frame and when a ball comes into reach, its angle kept
 * per ball (pkd) in between. v2 (René 2026-12-30): not a ball that hits a breakable brick anyway (path_brick) */
#define PULL_NONE 127
/* v2 (René 2026-12-30): the wisp never turns a ball off a brick it would hit anyway. Ball b's path traced as the aim
 * trace does (aim_trace: BALL_SUB_STEP on a copy, the walls, the swept bricks, trace_jump) up to the first brick it
 * meets; 1 = a breakable one (foe_brick; either of two met at once). 0: an indestructible brick, back at the paddle
 * line, or TRACE_MAX sub-steps. The loop breaker's turn at a wall is not foreseen (it only turns a looping ball).
 * Nothing changes: the EASY aim mark (mark[], which trace_side writes) is put back. */
static int path_brick(CgGame *g, const CgXBall *ball)
{
    CgXBall t = *ball, *b = &t;
    cg_s16 m0 = g->mark[0], m1 = g->mark[1];
    cg_s32 x, y, n, w32, w8;
    int hit = 0;
    if (g->bb_state != 2) brick_box(g);   /* (only a cache: ball_step would make the same box) */
    x = BX(b);
    y = BY(b);
    w32 = 0;
    w8 = 0;
    for (n = 0; n < TRACE_MAX; n++) {
        /* falling with its top below the brick box: no brick before the paddle line (v2 2026-12-30: the helper's
         * last bricks; the way down to the paddle was most of the trace, over a frame on the 68000 with the pull) */
        if (b->vy > 0 && y > g->bb_y1) break;
        if (w32 <= n && trace_jump(g, b, 5, 0)) n += 31;   /* 32 sub-steps in the open */
        else if (w8 <= n && trace_jump(g, b, 3, 1)) { n += 7; if (w32 <= n) w32 = n + 32; }
        else {
            if (w32 <= n) w32 = n + 32;
            if (w8 <= n) w8 = n + 4;
            BALL_SUB_STEP(g, b, x, y, , trace_side, hit = 1; break, if (b->vy > 0) break)
            continue;
        }
        x = BX(b);
        y = BY(b);
    }
    if (hit != 0) hit = foe_brick(g, g->mark[0]) || (g->mark[1] >= 0 && foe_brick(g, g->mark[1]));
    g->mark[0] = m0;
    g->mark[1] = m1;
    return hit;
}
/* v2 (René 2026-12-31): the helper wisp's pull (MAGNET) as a magnet: towards its brick (tx, ty), within MAG_R2, stronger
 * when nearer (a step every frame within MAG_R0, every 2nd within MAG_R1, every 4th within MAG_R2; 1/16 px) */
enum { MAG_R0 = 24 * 16, MAG_R1 = 48 * 16, MAG_R2 = 64 * 16 };
/* magnet 0: the drifting wisp (WISP), towards the brick nearest to the ball; 1: the helper (MAGNET), towards its brick */
static void foe_pull(CgGame *g, CgFoe *f, int magnet)
{
    int n, i, scan = !(f->left & 3), fresh;
    if (f->ang) f->ang--;
    if (!foe_solid(f)) return;
    for (n = 0; n <= g->xballs; n++) {
        CgXBall *b = n ? &g->xb[n - 1] : &g->b;
        cg_s32 bx = (b->x >> 4) + 40, by = (b->y >> 4) + 40, k, kd, d;
        if (b->vy >= 0 || by >= CG_FOE_SOLID_Y * 16) { f->pkd[n] = PULL_NONE; continue; }
        if (magnet != 0) {
            d = oct_dist(f->tx - bx, f->ty - by);
            if (d > MAG_R2) { f->pkd[n] = PULL_NONE; continue; }
            if (d > MAG_R1 && (f->left & 3) != 0) continue;   /* far: every 4th frame */
            if (d > MAG_R0 && (f->left & 1) != 0) continue;   /* nearer: every 2nd frame */
        } else if (oct_dist(bx - f->x, by - f->y) > 32 * 16) { f->pkd[n] = PULL_NONE; continue; }
        fresh = scan || f->pkd[n] == PULL_NONE;
        if (g->cell_chg || g->rub.on) f->pvy[n] = 0;   /* the path below is traced again (a rising ball: vy < 0) */
        if (fresh && magnet != 0) {   /* the angle towards its brick */
            cg_s32 a = vec_ang(f->tx - bx, f->ty - by);   /* 0 = up, clockwise */
            f->pkd[n] = (cg_s8)(a <= 72 ? (a > 24 ? 24 : a) : (a < 120 ? -24 : a - 144));
        } else if (fresh) {   /* the cells in order, row by row (no division: the 68000); v2 2026-12-30: only the brick
                               * box's rows, a pointer (as foe_wisp_to) */
            cg_s32 cx, cy, d, best = 0x7fffffff, tx = 0, ty = 0, a;
            const cg_u8 *z;
            int c, t;
            if (g->bb_state != 2) brick_box(g);
            z = ROW_Z(g, g->bb_t);
            for (i = g->bb_t, cy = (10 + (g->bb_t << 3)) * 16; i <= g->bb_b; i++, cy += 8 * 16)
                for (c = 0, cx = 40 * 16; c < 11; c++, z++, cx += 16 * 16) {
                    t = *z & 31;
                    if (t == 0 || t == 8) continue;
                    d = oct_dist(cx - bx, cy - by);
                    if (d < best) { best = d; tx = cx; ty = cy; }
                }
            if (best == 0x7fffffff) { f->pkd[n] = PULL_NONE; continue; }
            a = vec_ang(tx - bx, ty - by);   /* 0 = up, clockwise */
            f->pkd[n] = (cg_s8)(a <= 72 ? (a > 24 ? 24 : a) : (a < 120 ? -24 : a - 144));
        }
        kd = f->pkd[n];
        k = ball_k(g, b->vx);
        if (kd < K_MIN && kd > -K_MIN) kd = k > 0 ? K_MIN : -K_MIN;   /* straight up: as near as a ball may fly */
        if (kd == k) continue;
        /* a ball whose path hits a breakable brick is left alone (only asked when it would be turned). The path is
         * traced again when it may have changed: another velocity (a wall, a turn, an enemy), a brick changed or the
         * rubble (pvy 0 above), the ball came into reach, and with the scan (every 4th frame: the balls may have
         * changed places, swap_balls) */
        if (fresh || b->vx != f->pvx[n] || b->vy != f->pvy[n]) {
            f->pvx[n] = b->vx;
            f->pvy[n] = b->vy;
            f->phit[n] = (cg_u8)path_brick(g, b);
        }
        if (f->phit[n] != 0) continue;   /* it hits a brick anyway */
        k += kd > k ? 1 : -1;
        /* through vertical in one step (-K_MIN to K_MIN; min_angle turned it back, so a ball could not be pulled over to
         * the other side) */
        if (k < K_MIN && k > -K_MIN) k = kd > 0 ? K_MIN : -K_MIN;
        ball_dir(g, &b->vx, &b->vy, k, 1);
        f->ang = 16;
    }
}
/* cell i's column and row without a division (the 68000: a call of ~1000 cycles each; the scans over all cells count
 * them in their loops instead) */
static int cell_row(int i) { int r = 0; while (i >= 11) { i -= 11; r++; } return r; }
static int cell_col(int i) { while (i >= 11) i -= 11; return i; }
/* a ball in cell (c, r), with 3 px around it (the mason beetle's gap: it waits; foe_ball_cells the same for the scan) */
static int foe_ball_in(const CgGame *g, int c, int r)
{
    int n;
    cg_s32 x0 = (32 + (c << 4) - 3) * 16, y0 = (BRICK_T + (r << 3) - 3) * 16;
    for (n = 0; n <= g->xballs; n++) {
        const CgXBall *b = n ? &g->xb[n - 1] : &g->b;
        cg_s32 bx = (b->x >> 4) + 40, by = (b->y >> 4) + 40;
        if (bx >= x0 && bx < x0 + 22 * 16 && by >= y0 && by < y0 + 14 * 16) return 1;
    }
    return 0;
}
/* foe_ball_in for all cells at once (the gap scan, foe_gaps): ball k is in cell (c, r) when c0 <= c <= c1 and
 * r0 <= r <= r1, the same box; the bias 4096 keeps the shifts on positive values (a ball from 255 px left / up) */
typedef struct { cg_s16 c0, c1, r0, r1; } FoeBallCells;
static FoeBallCells *foe_ball_cells(const CgGame *g, FoeBallCells *e)
{
    const CgXBall *b = &g->b;
    int n;
    for (n = 0; n <= g->xballs; n++, e++) {
        cg_s32 u = (b->x >> 4) + 40 - 464 + 4096, v = (b->y >> 4) + 40 - 64 + 4096;   /* x0 = 464 + 256 c, y0 = 64 + 128 r */
        e->c1 = (cg_s16)((u >> 8) - 16);
        e->c0 = (cg_s16)(((u - 22 * 16) >> 8) - 15);
        e->r1 = (cg_s16)((v >> 7) - 32);
        e->r0 = (cg_s16)(((v - 14 * 16) >> 7) - 31);
        b = &g->xb[n];
    }
    return e;
}
/* the gaps the mason beetle may fill: empty, next to a brick (any, the indestructible too), with a free spot to stand
 * (foe_build_to: a free cell left or right of it, else the one above), not fading out, not in the row being cleared, no
 * ball in it. list = 0: 1 at the first one (whether there is one), else 0; otherwise their
 * cells into list (in cell order) and their number. One pass with pointers and no division (the 68000: foe_gap per
 * cell, counting and then picking, ran ~100,000 cycles in a spawn frame) */
static int foe_gaps(const CgGame *g, cg_u8 *list)
{
    FoeBallCells bc[1 + CG_XBALLS];
    const FoeBallCells *e, *be = foe_ball_cells(g, bc);
    const cg_u8 *p = g->z + 14, *f, *fe = g->fade_c + g->bfade_n;
    cg_u8 *l = list;
    int c, r, i = 0, rr = g->rub.on ? g->rub.row : -1;
    for (r = 0; r < 16; r++)
        for (c = 0; c < 11; c++, p++, i++) {
            if (*p) continue;
            if (!((c > 0 && p[-1]) || (c < 10 && p[1]) || (r > 0 && p[-11]) || (r < 15 && p[11])))
                continue;   /* (first: most empty cells have no brick next to them) */
            if (!((c > 0 && !p[-1]) || (c < 10 && !p[1]) || (r > 0 && !p[-11])))
                continue;   /* v2 (René 2026-12-28): nowhere to stand (on top of it, it overlapped the brick above) */
            if (r == rr) continue;
            for (f = g->fade_c; f < fe && *f != i; f++) {}
            if (f < fe) continue;
            for (e = bc; e < be && !(c >= e->c0 && c <= e->c1 && r >= e->r0 && r <= e->r1); e++) {}
            if (e < be) continue;
            if (!l) return 1;
            *l++ = (cg_u8)i;
        }
    return l ? (int)(l - list) : 0;
}
/* the mason beetle may build now: under its limits (at most FOE_BUILD_MAX per level, not in a test level's enemy list,
 * René 2026-12-28; only while more than FOE_BUILD_MIN bricks are left) and a gap for it; list as foe_gaps (0: whether it may, else the gaps into list and their number) */
static int foe_build_ok(const CgGame *g, cg_u8 *list)
{
    const cg_u8 *p = g->z + 14, *e = p + 176;
    int n = 0, t;
    if (g->foe_built >= FOE_BUILD_MAX && g->foe_force < 0) return 0;
    for (; p < e; p++)   /* the bricks as foe_brick; it stops once there are enough */
        if ((t = *p & 31) != 0 && t != 8 && ++n > FOE_BUILD_MIN) return foe_gaps(g, list);
    return 0;
}
/* the mason beetle's next gap (a random one): rate = its cell, (tx, ty) where it stands (the free side, else on top
 * of it), bounce = its facing there */
static int foe_build_to(CgGame *g, CgFoe *f)
{
    cg_u8 gap[176];
    int i, n = foe_build_ok(g, gap), c, r;
    if (!n) return 0;
    i = gap[(int)(foe_rnd(g) % n)];
    r = cell_row(i);
    c = cell_col(i);
    f->rate = (cg_s16)i;
    f->ty = (cg_s16)((10 + 8 * r - 1) * 16);   /* its feet on the cell's bottom */
    if (c > 0 && !g->z[13 + i]) { f->tx = (cg_s16)((24 + 16 * c) * 16); f->bounce = 0; }   /* left of it, facing right */
    else if (c < 10 && !g->z[15 + i]) { f->tx = (cg_s16)((56 + 16 * c) * 16); f->bounce = 1; }
    else { f->tx = (cg_s16)((40 + 16 * c) * 16); f->ty = (cg_s16)(f->ty - 8 * 16); f->bounce = 0; }   /* on top */
    return 1;
}
/* the beetle's brick: the colour of a coloured neighbour (else colour 1), 1 hit; the brick box from the whole field */
static void foe_build(CgGame *g, int i)
{
    static const int NB[4] = {-1, 1, -11, 11};
    int k, col = 1;
    for (k = 0; k < 4; k++) {
        int j = i + NB[k], t;
        if (j < 0 || j >= 176 || (k < 2 && cell_row(j) != cell_row(i))) continue;
        t = g->z[14 + j] & 31;
        if (t >= 1 && t <= 6) { col = t; break; }
    }
    cell_put(g, g->z + 14 + i, (cg_u8)col);
    g->fl[i] = 0; g->fkeep[i] = 0;
    dirty(g, i);
    if (g->bb_state != 0) g->bb_state = 3;   /* the box may grow: from the whole field (nbrk: cell_put; 0 stays) */
    g->bricks_dirty = 1;
    g->foe_built++;
    sfx_at(g, CG_SND_PLOPP, 10, 2, 240, 40 + (cell_col(i) << 4));
}
/* the next segment (seg already moved on) */
static void foe_begin(CgGame *g, CgFoe *f)
{
    const cg_u8 *s = foe_segp(g, f->path, f->seg), *t = cg_foe_type(g, f->type);
    f->st = 0; f->t = 0;
    if (!s || !t || FS_OP(s) == FOE_LEAVE) { f->on = CG_FOE_LEAVE; return; }
    switch (FS_OP(s)) {
    case FOE_MOVE: f->tx = (cg_s16)FS_A(s, 0); f->ty = (cg_s16)FS_A(s, 1); break;
    case FOE_ARC: {
        cg_s32 r = FS_A(s, 2), da = FS_A(s, 4), rate = r > 0 ? (FT_SPEED(t) * 163) / (r << 2) : 64;   /* 4096 / (2 pi r) */
        if (rate < 1) rate = 1;
        f->ang = (cg_s16)FS_A(s, 3);
        f->rate = (cg_s16)(da < 0 ? -rate : rate);
        f->left = (cg_s16)absi(da);
        f->tx = (cg_s16)(FS_A(s, 0) + ((r * sin4096(f->ang + 1024)) >> 10));   /* the start point (cos = sin + 90 deg) */
        f->ty = (cg_s16)(FS_A(s, 1) + ((r * sin4096(f->ang)) >> 10));
        break;
    }
    case FOE_HOVER: f->left = (cg_s16)FS_A(s, 0); f->tx = f->x; f->ty = f->y; break;
    case FOE_PATROL: f->left = (cg_s16)FS_A(s, 4); f->tx = (cg_s16)FS_A(s, 0); f->ty = (cg_s16)FS_A(s, 2); f->rate = 0; break;
    case FOE_SHADOW: {
        cg_s32 x = f->x < FS_A(s, 0) ? FS_A(s, 0) : f->x > FS_A(s, 1) ? FS_A(s, 1) : f->x;
        f->left = (cg_s16)FS_A(s, 3); f->tx = (cg_s16)x; f->ty = (cg_s16)FS_A(s, 2); f->rate = 0;
        break;
    }
    case FOE_WISP:
        f->left = (cg_s16)FS_A(s, 0); f->ang = 0;
        if (!foe_wisp_to(g, f, FS_A(s, 1))) { f->tx = f->x; f->ty = f->y; }
        break;
    case FOE_MAGNET:
        f->left = (cg_s16)FS_A(s, 0); f->ang = 0; f->st = 0; f->sit = 0;
        if (!foe_magnet_to(g, f)) { f->tx = f->x; f->ty = f->y; f->cell = CG_FOE_NO_CELL; }   /* none left: the next segment */
        break;
    case FOE_BUILD: f->tx = f->x; f->ty = f->y; break;   /* it picks its gap in its first frame (foe_seg) */
    case FOE_AIM: f->tx = f->x; f->ty = f->y; f->ang = f->x; f->left = f->y; break;   /* ang, left: where it starts */
    case FOE_JUMP:
        if (!f->rep) f->rep = (cg_u8)(1 + FS_A(s, 1) + (FS_A(s, 2) > FS_A(s, 1) ? foe_rnd(g) % (FS_A(s, 2) - FS_A(s, 1) + 1) : 0));
        if (--f->rep) f->seg = (cg_u8)FS_A(s, 0); else f->seg++;
        foe_begin(g, f);
        break;
    default: f->on = CG_FOE_LEAVE; break;
    }
}
/* any ball within d (1/16 px) of the enemy's centre */
static int foe_near(const CgGame *g, const CgFoe *f, cg_s32 d)
{
    int n;
    for (n = 0; n <= g->xballs; n++) {
        const CgXBall *b = n ? &g->xb[n - 1] : &g->b;
        if (oct_dist((b->x >> 4) + 40 - f->x, (b->y >> 4) + 40 - f->y) <= d) return 1;
    }
    return 0;
}
/* one frame of the segment flown */
static void foe_seg(CgGame *g, CgFoe *f)
{
    const cg_u8 *s = foe_segp(g, f->path, f->seg), *t = cg_foe_type(g, f->type);
    cg_s32 sp;
    if (!s || !t) { f->on = CG_FOE_LEAVE; return; }
    sp = FT_SPEED(t);
    if (g->opt.difficulty == CG_DIFF_HARD && g->level_no > 16) sp += sp >> 2;   /* the second half of a stage: + 25 % */
    switch (FS_OP(s)) {
    case FOE_MOVE:
        if (foe_toward(f, f->tx, f->ty, sp)) { f->seg++; foe_begin(g, f); }
        break;
    case FOE_ARC:
        if (f->st == 0) { if (foe_toward(f, f->tx, f->ty, sp)) f->st = 1; break; }
        f->ang = (cg_s16)((f->ang + f->rate) & 4095);
        f->left = (cg_s16)(f->left - absi(f->rate));
        f->x = (cg_s16)(FS_A(s, 0) + ((FS_A(s, 2) * sin4096(f->ang + 1024)) >> 10));
        f->y = (cg_s16)(FS_A(s, 1) + ((FS_A(s, 2) * sin4096(f->ang)) >> 10));
        if (f->left <= 0) { f->seg++; foe_begin(g, f); }
        break;
    case FOE_HOVER:
        f->t++;
        f->y = (cg_s16)(f->ty + ((2 * sin4096(f->t << 6)) >> 10));   /* a bob of 2 px, once in 64 frames */
        if (--f->left <= 0) { f->y = f->ty; f->seg++; foe_begin(g, f); }
        break;
    case FOE_PATROL:
        if (--f->left <= 0) { f->seg++; foe_begin(g, f); break; }
        if (f->st == 0) { if (foe_toward(f, f->tx, f->ty, sp)) f->st = 1; break; }   /* to the line */
        if (f->st == 2) { if (--f->t <= 0) f->st = 1; break; }   /* the stop at an end */
        if (foe_roll(f, f->tx, sp, 0)) {
            f->tx = (cg_s16)(f->tx == FS_A(s, 0) ? FS_A(s, 1) : FS_A(s, 0));
            f->st = 2; f->t = (cg_s16)FS_A(s, 3);
        }
        break;
    case FOE_SHADOW:   /* the boulder's guard (5.1): to the x of the last paddle hit, slower than the ball */
        if (--f->left <= 0) { f->seg++; foe_begin(g, f); break; }
        if (f->st == 0) { if (foe_toward(f, f->tx, f->ty, sp)) f->st = 2; break; }
        if (g->foe_tnew) {
            cg_s32 x = g->foe_tx << 4;
            f->tx = (cg_s16)(x < FS_A(s, 0) ? FS_A(s, 0) : x > FS_A(s, 1) ? FS_A(s, 1) : x);
            f->st = 1; f->t = FOE_SHADOW_T;   /* it looks, then rolls */
        }
        if (foe_near(g, f, FOE_SHADOW_NEAR) || f->t > 0 || f->st != 1) {   /* a ball close by, looking, stopped: it brakes */
            if (f->t > 0 && !foe_near(g, f, FOE_SHADOW_NEAR)) f->t--;
            foe_roll(f, f->x, sp, 1);
            break;
        }
        if (foe_roll(f, f->tx, sp, 0)) { f->st = 2; f->t = FOE_SHADOW_STOP; }
        break;
    case FOE_WISP:   /* the will-o'-wisp: to a spot below a brick, a rest of 0.8 s, the next; the pull meanwhile */
        if (--f->left <= 0) { f->seg++; foe_begin(g, f); break; }
        foe_pull(g, f, 0);
        if (f->st == 0) { if (foe_toward(f, f->tx, f->ty, sp)) { f->st = 1; f->t = 40; } break; }
        if (--f->t <= 0) {
            if (!foe_wisp_to(g, f, FS_A(s, 1))) { f->seg++; foe_begin(g, f); break; }
            f->st = 0;
        }
        break;
    case FOE_MAGNET: {   /* the helper wisp: to its brick, sits on it (a circle) and pulls; the next when it is gone */
        cg_s32 c;
        if (--f->left <= 0) { f->sit = 0; f->seg++; foe_begin(g, f); break; }
        if (f->cell == CG_FOE_NO_CELL || !foe_brick(g, f->cell)) {   /* its brick is gone (or none was left) */
            f->st = 0;
            f->sit = 0;
            if (!foe_magnet_to(g, f)) { f->seg++; foe_begin(g, f); break; }
        }
        foe_pull(g, f, 1);
        if (f->st == 0) {   /* to the circle's start: MAG_SIT right of the brick's centre */
            if (foe_toward(f, f->tx + MAG_SIT, f->ty, sp)) { f->st = 1; f->sit = 1; f->t = 0; }
            break;
        }
        /* on its brick: a circle of MAG_SIT around its centre, MAG_STEP of 4096 per frame: a turn in 2 s */
        f->t = (cg_s16)((f->t + MAG_STEP) & 4095);
        c = sin4096(f->t + 1024);   /* cos */
        f->x = (cg_s16)(f->tx + ((c + c + c) >> 10));   /* MAG_SIT (3 px = 48) * c / 16384, no multiplication */
        c = sin4096(f->t);
        f->y = (cg_s16)(f->ty + ((c + c + c) >> 10));
        break;
    }
    case FOE_BUILD:   /* the mason beetle: a gap, down to its row, along it, the scaffold, the brick */
        if (f->st == 0) {
            if (!foe_build_to(g, f)) { f->seg++; foe_begin(g, f); break; }
            f->st = 1;
        }
        if (f->st == 1) { if (foe_toward(f, f->x, f->ty, sp)) f->st = 2; break; }
        if (f->st == 2) { if (foe_toward(f, f->tx, f->ty, sp)) { f->st = 3; f->t = 0; } break; }
        if (g->z[14 + f->rate]) { f->seg++; foe_begin(g, f); break; }
        if (++f->t < FS_A(s, 0)) break;
        if (foe_ball_in(g, cell_col(f->rate), cell_row(f->rate))) { f->t--; break; }   /* a ball in the cell: it waits */
        foe_build(g, f->rate);
        f->seg++; foe_begin(g, f);
        break;
    case FOE_AIM:   /* the hawk: the wind-up (it hangs still), the swoop at the ball's position then, back up */
        if (f->st == 0) {
            if (++f->t < FS_A(s, 0)) break;
            {
                cg_s32 x = (g->b.x >> 4) + 40, y = (g->b.y >> 4) + 40;   /* ball 1's centre */
                if (y > FS_A(s, 2)) y = FS_A(s, 2);   /* never below the line (rule 4) */
                if (x < 40 * 16) x = 40 * 16;
                if (x > 199 * 16) x = 199 * 16;
                f->tx = (cg_s16)x; f->ty = (cg_s16)y; f->st = 1; f->swoop = 1;
            }
            break;
        }
        if (f->st == 1) {   /* the swoop (a ball reached ends it early, foe_ball: st 2) */
            if (foe_toward(f, f->tx, f->ty, FS_A(s, 1))) { f->st = 2; f->swoop = 0; }
            break;
        }
        if (foe_toward(f, f->ang, f->left, sp)) { f->seg++; foe_begin(g, f); }
        break;
    default: f->on = CG_FOE_LEAVE; break;
    }
}
static void foe_start(CgGame *g, CgFoe *f, int type, int path, int always)
{
    const cg_u8 *t = cg_foe_type(g, type);
    int i;
    if (!t) return;
    f->on = CG_FOE_PEEK; f->type = (cg_u8)type; f->path = (cg_u8)path; f->seg = 0;
    f->hp = (cg_u8)FT_HP(t); f->pic = 0; f->anim = 0; f->flash = 0;
    for (i = 0; i <= CG_XBALLS; i++) { f->ign[i] = 0; f->pkd[i] = PULL_NONE; f->phit[i] = 0; f->pvx[i] = 0; f->pvy[i] = 0; }
    f->rep = 0; f->loop = 0; f->always = (cg_u8)always; f->st = 0;
    f->x = FOE_GATE_X; f->y = FOE_GATE_Y; f->tx = f->x; f->ty = f->y;
    f->t = 0; f->ang = 0; f->rate = 0; f->left = 0;
    f->bounce = 0; f->swoop = 0; f->sit = 0; f->cell = CG_FOE_NO_CELL;
    if (g->loch_dir == 0 && g->loch_cnt == 0) g->loch_dir = 1;   /* the gate opens (DrawLoch) */
}
static CgFoe *foe_free(CgGame *g)
{
    int i, n = 0;
    for (i = 0; i < CG_FOE_N; i++) if (g->foe[i].on) n++;
    if (n >= CG_FOE_N) return 0;
    for (i = 0; i < CG_FOE_N; i++) if (!g->foe[i].on) return &g->foe[i];
    return 0;
}
/* an enemy of this type may join the ones out (René 2026-12-26, the Amiga's sprites 2 + 3 share colours 21..23 and a
 * wide enemy needs both): with one out only a narrow one (16 px) of the same type; on every target, the same game */
static int foe_pair_t(const CgGame *g, int type, const cg_u8 *t)   /* foe_pair_ok with its type t = cg_foe_type */
{
    int i;
    for (i = 0; i < CG_FOE_N; i++)
        if (g->foe[i].on && (g->foe[i].type != type || !t || FT_W(t) > 16)) return 0;
    return 1;
}
static int foe_pair_ok(const CgGame *g, int type) { return foe_pair_t(g, type, cg_foe_type(g, type)); }
/* an enemy of this type may come now: the mason beetle only when it can build (René 2026-12-26: past its limit it
 * flashed at the gate and left at once); it fits the ones out (foe_pair_ok). *build: foe_build_ok, -1 = not known yet
 * (worked out at most once per spawn: the scan is the dearest part of it) */
static int foe_can(const CgGame *g, int type, int *build)
{
    const cg_u8 *t = cg_foe_type(g, type);
    if (!t) return 0;
    if (FT_MASON(t)) {
        if (*build < 0) *build = foe_build_ok(g, 0);
        if (!*build) return 0;
    }
    return foe_pair_t(g, type, t);
}
/* a test entry's flags (make_game.py foe_block): the loop breaker due from the launch; the list is the level's own cast
 * for its difficulties (v2, René 2027-01-01: the start stage; picked at random, the difficulty's gap and number at
 * once, the helper as with the cast; else a test list: each enemy of it at once, FOE_AGAIN, no helper); the
 * difficulties it is for (EASY << difficulty; none = all); bits 8..15: its first enemy's wait in seconds (0: the gap) */
enum { FOE_T_LOOP = 1, FOE_T_CAST = 2, FOE_T_EASY = 16, FOE_T_DIFFS = 0x70 };
/* the level's own cast (its test entry's count word, then flags and the entries) for this difficulty, else 0 */
static const cg_u8 *foe_own_cast(const CgGame *g, const cg_u8 *b)
{
    if (b == 0 || g->foe_force >= 0 || g->foe_tofs == 0) return 0;
    if ((rdu16(b + g->foe_tofs - 2) & FOE_T_CAST) == 0) return 0;
    return b + g->foe_tofs - 4;
}
/* the next enemy: a test level's list (the first one not out that can come), or one of the cast (of those that can;
 * which ones: a bit each in can, from the counting pass, for the first 16 of the cast) */
static void foe_spawn(CgGame *g)
{
    const cg_u8 *b = foe_blk(g), *c, *s, *e;
    CgFoe *f;
    int i, j, n, k, step, build = -1;
    cg_u16 can = 0, bit;
    if (!b || !(f = foe_free(g))) return;
    if (g->foe_force >= 0) {
        const cg_u8 *l = b + g->foe_tofs;
        for (i = 0; i < g->foe_force; i++) {
            int out = 0;
            for (j = 0; j < CG_FOE_N; j++)
                if (g->foe[j].on && g->foe[j].type == l[4 * i] && g->foe[j].path == l[4 * i + 1]) out = 1;
            if (!out && foe_can(g, l[4 * i], &build)) { foe_start(g, f, l[4 * i], l[4 * i + 1], l[4 * i + 2]); return; }
        }
        return;
    }
    c = foe_own_cast(g, b);
    if (c != 0) {   /* the level's own cast for this difficulty (a test set): entries of 4 bytes */
        s = c + 4;
        e = s + 4 * rdu16(c);
        step = 4;
    } else {
        c = b + rdu16(b + 12);
        for (i = 0; i < g->opt.difficulty && i < CG_DIFF_HARD; i++) c += 2 + 2 * rdu16(c);
        s = c + 2;
        e = s + 2 * rdu16(c);
        step = 2;
    }
    n = 0;
    for (c = s, bit = 1; c < e; c += step, bit <<= 1)
        if (foe_can(g, c[0], &build)) { n++; can |= bit; }   /* (bit 0 past the 16th: can stays) */
    if (n <= 0) return;
    k = (int)(foe_rnd(g) % n);
    for (c = s, bit = 1; c < e; c += step, bit <<= 1)
        if ((bit ? (can & bit) != 0 : foe_can(g, c[0], &build)) && k-- == 0) break;
    foe_start(g, f, c[0], c[1], 0);
}
/* the loop breaker (5.1): the ball repeats its path (loop_turn). A bat flies to the highest reflection of the loop
 * above the enemies' line (a brick's before a wall's; none kept yet: where ball b is now), 12 px out on the ball's
 * way, and hovers there for up to FOE_LOOP_WAIT frames; if none is out, one comes (path "loop": hover, leave). 1 = a
 * bat is on its way. */
static int foe_loop(CgGame *g, const CgXBall *bl)
{
    const cg_u8 *b = foe_blk(g);
    CgFoe *f = 0;
    int i, best = -1, bw = 1, lt;
    cg_s32 tx, ty;
    if (!b || !g->foes || g->phase != CG_PLAY) return 0;
    lt = rdu16(b + 16);
    for (i = 0; i < CG_LOOP_RING; i++) {
        int w = g->loop_wall[i];
        if (!g->loop_h[i] || g->loop_y[i] >= CG_FOE_SOLID_Y - 10) continue;
        if (best < 0 || w < bw || (w == bw && g->loop_y[i] < g->loop_y[best])) { best = i; bw = w; }
    }
    if (best >= 0) {
        tx = g->loop_x[best] + ((g->loop_vx[best] * 12) >> 8);
        ty = g->loop_y[best] + ((g->loop_vy[best] * 12) >> 8);
    } else if (BY(bl) + 3 < CG_FOE_SOLID_Y - 10) {
        tx = BX(bl) + 3 + ((bl->vx * 12) >> 8);
        ty = BY(bl) + 3 + ((bl->vy * 12) >> 8);
    } else return 0;
    tx = tx < 40 ? 40 : tx > 200 ? 200 : tx;
    ty = ty < 16 ? 16 : ty > CG_FOE_SOLID_Y - 10 ? CG_FOE_SOLID_Y - 10 : ty;
    for (i = 0; i < CG_FOE_N && !f; i++)
        if ((g->foe[i].on == CG_FOE_FLY || g->foe[i].on == CG_FOE_PEEK) && g->foe[i].type == lt) f = &g->foe[i];
    if (!f) {   /* a new bat only next to bats (foe_pair_ok): else the nudge acts alone */
        if (!foe_pair_ok(g, lt) || !(f = foe_free(g))) return 0;
        foe_start(g, f, lt, rdu16(b + 18), 0);
    }
    f->loop = 1; f->tx = (cg_s16)(tx << 4); f->ty = (cg_s16)(ty << 4); f->left = FOE_LOOP_WAIT;
    return 1;
}
/* v2 (René 2026-12-30): the helper (enemies.json "helper": the wisp, MAGNET) comes when no more than its
 * bricks breakable bricks are left (the indestructible ones do not count), after its wait in frames of play, and stays
 * until the level is cleared (its path never leaves). A lost life clears it with the others: it comes back after the
 * next launch. Block words 20 .. 34: type, path, then bricks, wait for EASY, NORMAL, HARD (bricks 0: no helper; v2
 * 2026-12-31: HARD 2 bricks, 20 s). */
enum { HELP_COUNT = -2, HELP_MORE = -1 };
/* no more than max breakable bricks left (a waiting cell of a row being cleared counts); v2 (René 2026-12-31): the
 * count nbrk, before a scan of the brick box's rows */
static int foe_few(CgGame *g, int max)
{
    if (g->bb_state == 0) brick_box(g);   /* a count due (z written directly); else nbrk is right. (Before, the box
                                           * here whenever it was not right: a second one in a frame with hits) */
    return g->nbrk <= max;
}
static void foe_helper(CgGame *g, const cg_u8 *b)
{
    CgFoe *f;
    int i, type = rdu16(b + 20), build = -1;
    for (i = 0; i < CG_FOE_N; i++) if (g->foe[i].on != CG_FOE_OFF && g->foe[i].type == type) return;   /* out */
    f = foe_free(g);
    if (f == 0 || !foe_can(g, type, &build)) return;   /* both places taken, or not next to the one out */
    foe_start(g, f, type, rdu16(b + 22), 0);
}
/* one frame of the enemies (cg_step, in play) */
static void foe_step(CgGame *g)
{
    int i, n = 0;
    if (g->foe_lw) g->foe_lw--;
    for (i = 0; i < CG_FOE_N; i++) {
        CgFoe *f = &g->foe[i];
        const cg_u8 *t, *s;
        int k, moved;
        cg_s32 ox = f->x, oy = f->y;
        if (!f->on) continue;
        if (!(t = cg_foe_type(g, f->type))) { f->on = CG_FOE_OFF; continue; }
        n++;
        for (k = 0; k <= CG_XBALLS; k++) if (f->ign[k]) f->ign[k]--;
        if (f->flash) f->flash--;
        switch (f->on) {
        case CG_FOE_PEEK:
            f->y = (cg_s16)(f->y + 9);
            if (++f->t >= FOE_PEEK) {
                f->on = CG_FOE_FLY;
                if (!f->loop) foe_begin(g, f);   /* the loop breaker flies to the loop first (its path after it) */
            }
            break;
        case CG_FOE_FLY:
            if (f->loop == 1) { if (foe_toward(f, f->tx, f->ty, FT_SPEED(t) + (FT_SPEED(t) >> 1))) { f->loop = 2; f->t = 0; } }
            else if (f->loop == 2) {
                f->t++;
                f->y = (cg_s16)(f->ty + ((sin4096(f->t << 6)) >> 10));
                if (--f->left <= 0) {
                    const cg_u8 *b = foe_blk(g);
                    f->loop = 0;
                    if (b && f->path == rdu16(b + 18)) f->on = CG_FOE_LEAVE; else foe_begin(g, f);
                }
            } else foe_seg(g, f);
            break;
        case CG_FOE_LEAVE:   /* to the gate */
            if (foe_toward(f, FOE_GATE_X, FOE_GATE_Y, FT_SPEED(t) << 1)) { foe_gone(g, f); n--; }
            break;
        case CG_FOE_BREAK:
            if (++f->t >= FOE_BREAK_F) { foe_gone(g, f); n--; }
            break;
        }
        /* the picture: the boulder's cracks (the pictures after its frames) and eyes, the hawk's poses in its AIM
         * (the wind-up: wings up, the second half flashing every 4 frames; the swoop), else the animation (the
         * boulder only while it moves; the hawk's glide: frames 0, 1) */
        moved = f->x != ox || f->y != oy;
        if (FT_CRACKS(t)) {
            int np = 4 + (int)FT_HP(t);   /* pictures per look */
            if (f->hp < FT_HP(t)) {
                k = np - f->hp - 1 + (f->on == CG_FOE_BREAK);
                if (k >= np) k = np - 1;
            } else {
                k = f->pic;
                while (k >= np) k -= np;
                if (moved && ++f->anim >= FT_ANIM(t)) { f->anim = 0; k = (k + 1) & 3; }
            }
            /* the telegraph (René 2026-12-27): the eyes turn to the target before it rolls and stay there until it
             * arrives (st 1 of PATROL and SHADOW, its only segments on a line; less than 1 px: straight) */
            if (f->on == CG_FOE_FLY && !f->loop && f->st == 1) {
                cg_s32 d = f->tx - f->x;
                if (d <= -16) k += np;
                else if (d >= 16) k += np + np;
            }
            f->pic = (cg_u8)k;
        } else if (FT_POSES(t) && f->on == CG_FOE_FLY && !f->loop && f->st < 2 &&
                   (s = foe_segp(g, f->path, f->seg)) != 0 && FS_OP(s) == FOE_AIM) {
            f->pic = (cg_u8)(f->st == 1 ? 4 : 2 + (2 * f->t >= FS_A(s, 0) && (f->t & 4)));
            f->anim = 0;
        } else if (FT_MASON(t)) {   /* the beetle: walk 1, 2 while it moves, work 1, 2 at the scaffold, facing its way */
            int work = f->on == CG_FOE_FLY && f->st == 3 && (s = foe_segp(g, f->path, f->seg)) != 0 && FS_OP(s) == FOE_BUILD;
            if (f->x != ox) f->ang = f->x < ox;
            if (work) f->pic = (cg_u8)(2 + ((f->t >> 3) & 1) + (f->bounce ? 4 : 0));
            else {
                k = f->pic & 3;
                if (k > 1) k = 0;
                if (moved && ++f->anim >= FT_ANIM(t)) { f->anim = 0; k ^= 1; }
                f->pic = (cg_u8)(k + (f->ang ? 4 : 0));
            }
        } else if (FT_PULL(t)) {   /* the wisp: flicker 0..3 every 8 frames, the wide halo 4, 5 after a pull */
            f->rate = (cg_s16)((f->rate + 1) & 0x3fff);
            f->pic = (cg_u8)(f->ang && f->on == CG_FOE_FLY ? 4 + ((f->rate >> 2) & 1) : (f->rate >> 3) & 3);
        } else if (++f->anim >= FT_ANIM(t)) {
            f->anim = 0;
            f->pic = (cg_u8)(FT_POSES(t) ? f->pic == 0 : (f->pic + 1) & 3);
            if (f->pic >= FT_NF(t)) f->pic = 0;
        } else if (FT_POSES(t) && f->pic > 1) f->pic = 0;
        foe_box(f, t);
    }
    foe_union(g);
    g->foe_tnew = 0;
    /* a test level's "loop": the loop breaker due again whenever no enemy is out (its next reflection calls the bat) */
    if (g->foe_tloop && !n && !g->kept && !g->foe_lw) { g->loop_t = LOOP_T; g->loop_w = 0; g->foe_lt = 0; }
    if (g->foe_help && g->foe_hc < 0 && (g->foe_hc == HELP_COUNT || g->cell_chg)) {   /* the helper: armed? */
        const cg_u8 *b = foe_blk(g);
        const cg_u8 *h = b + 24 + (g->opt.difficulty << 2);   /* this difficulty's bricks and wait */
        g->foe_hc = foe_few(g, rdu16(h)) ? (cg_s16)rdu16(h + 2) : HELP_MORE;
    }
    /* the next one: in play while a ball flies, not at the level's end */
    if (!g->foes || g->kept || g->cleared || g->pending_next) return;
    if (g->foe_help && g->foe_hc > 0) g->foe_hc--;
    else if (g->foe_help && g->foe_hc == 0) foe_helper(g, foe_blk(g));
    if (g->foe_wait > 0) { g->foe_wait--; return; }
    if (n < (g->foe_force >= 0 ? g->foe_force : g->foe_max)) {
        foe_spawn(g);
        g->foe_wait = foe_next_wait(g, g->foe_force >= 0);
    }
}
static void foe_clear(CgGame *g)
{
    const cg_u8 *c = foe_own_cast(g, foe_blk(g));
    int i, first = c != 0 ? rdu16(c + 2) >> 8 : 0;   /* a level's own cast: its first wait in seconds (0: the gap) */
    for (i = 0; i < CG_FOE_N; i++) g->foe[i].on = CG_FOE_OFF;
    foe_union(g);
    if (first != 0) g->foe_wait = (cg_s16)(first * 50);
    else g->foe_wait = foe_next_wait(g, g->foe_force >= 0);   /* the first one: a whole gap (René 2026-12-31; was 8 s) */
    g->foe_lw = 0; g->foe_lt = 0; g->foe_tnew = 0;
}
/* a test level / test set (CRACK_TEST_LEVEL, Stage A) or the start stage (Stage F, v2 2027-01-01): this level's entry
 * in the v2 block b (foe_level; cg_valid; its level word = stage << 8 | level), the first one of the level for this
 * difficulty (flags FOE_T_DIFFS: the difficulties it is for, none = all) */
static void foe_entry(const CgGame *g, const cg_u8 *b, cg_s8 *force, cg_u8 *tloop, cg_u16 *tofs)
{
    *force = -1; *tloop = 0; *tofs = 0;
    if (b && !g->demo) {
        cg_u16 o = (cg_u16)(rdu16(b + 14) + 4);
        int k, ne, fl, cnt = rdu16(b + rdu16(b + 14) + 2);
        cg_s32 lw = (g->stage << 8) | g->level_no;
        for (k = 0; k < cnt; k++) {
            ne = rdu16(b + o + 2);
            fl = rdu16(b + o + 4);
            if (rdu16(b + o) == lw
                && ((fl & FOE_T_DIFFS) == 0 || (fl & (FOE_T_EASY << g->opt.difficulty)) != 0)) {
                if (ne != 0xffff && (fl & FOE_T_CAST) == 0) *force = (cg_s8)(ne > CG_FOE_N ? CG_FOE_N : ne);
                *tloop = (cg_u8)(fl & FOE_T_LOOP);
                *tofs = (cg_u16)(o + 6);
                break;
            }
            o = (cg_u16)(o + 6 + (ne == 0xffff ? 0 : 4 * ne));
        }
    }
}
/* a new level (load_level): its enemies (a test level's list on Stage A level 1), how many at once, the random numbers */
static void foe_level(CgGame *g)
{
    const cg_u8 *b = foe_blk(g);
    g->foes = (cg_u8)(b && !g->demo);
    g->foe_built = 0;
    foe_entry(g, b, &g->foe_force, &g->foe_tloop, &g->foe_tofs);
    g->foe_max = (cg_u8)(g->opt.difficulty == CG_DIFF_HARD && g->level_no >= 5 ? 2 : 1);
    g->foe_seed = g->seed ^ ((cg_u32)g->level_no << 16) ^ 0x5eed;
    g->foe_help = (cg_u8)(g->foes && g->foe_force < 0 && rdu16(b + 20) != 0xffff
                          && rdu16(b + 24 + (g->opt.difficulty << 2)) != 0);   /* bricks 0: none on it */
    g->foe_hc = HELP_COUNT;
    foe_clear(g);
}
/* a test level's difficulty (Stage A level 1, not the demo): 0xffff = the menu's */
static int foe_test_diff(const CgGame *g, const CgOptions *o)
{
    const cg_u8 *b = foe_blk(g);
    cg_s32 d;
    if (!b || o->demo || o->stage != 'A' || o->level != 1) return -1;
    d = rdu16(b + rdu16(b + 14));
    return d <= CG_DIFF_HARD ? (int)d : -1;
}
#endif

/* ---------------------------------------------------------------- lives, quit */
static void die(CgGame *g)
{
    if (g->phase != CG_PLAY || g->game_paused) return;
    sfx_at(g, CG_SND_EXPLOSION, 16, 0, 180, PAD_MID(g));   /* the paddle explodes */
    sfx_at(g, CG_SND_EXPLOSION, 16, 1, 180, PAD_MID(g));
    no_fall(g); g->shot_n = 0;   /* v2: a falling bonus ends here (the original: only its sprite) */
    g->en_on = 0;   /* Explosion: clr.l fspr2 (Away stays set until WaitStart) */
#if CG_ENEMY2
    foe_clear(g);
#endif
    clear_bonus(g);
    g->slo_n = 0; g->slo_f = 0; g->slo = 0;   /* v2: the slow ball ends at once (the next ball starts at full speed) */
    g->door = 0; g->door_n = 0;   /* a lost life closes the gate */
    g->ext = 0; g->power = 0; g->phase = CG_EXPLODE; g->exp_k = 0; g->exp_x = g->mous_x; g->size = g->pad_base;
}
/* v2 item 23 (René 2026-12-13, as arcade machines): after the last life, EASY and NORMAL offer to continue at the
 * level reached (its bricks as they are) with 3 lives. v2 (René 2026-12-23): the score stays as it is and grows no
 * more (frozen, shown grey), so continuing or declining takes the same score to the hall of fame. Not on HARD, not in
 * the demo or cheat mode. */
static int can_continue(const CgGame *g) { return !g->demo && !g->cheat && g->opt.difficulty != CG_DIFF_HARD; }
static void continue_game(CgGame *g)
{
    g->pressed = 0;
    g->lives = 2; g->life_move = 0; g->frozen = 1; g->by_lives = 0;
    start_restore(g, 1);   /* as after a lost life: the power tower, the field flashes, then the ball waits */
}
static void quit_game(CgGame *g)
{
    if (g->quitting || g->phase == CG_FADE || g->phase == CG_BLACK || g->phase == CG_GAMEOVER) return;
    g->quitting = 1; g->game_paused = 0; g->phase = CG_FADE; g->fade_n = 0;
}
static void drops(CgGame *g)
{
    cg_s32 d0 = 0;
    if (!g->door) { d0 = --g->lcnt; if (d0 < 0) { g->lcnt = 32; d0 = 32; } }
    g->cur_d0 = d0;
    compose(g);
}
/* v2 (René 2026-12-31): from the count (nbrk) instead of a scan of the field; a row being cleared does not count, its
 * cells still waiting (z = 1 until they break, row_break) are taken off */
static int bricks_left(CgGame *g)
{
    int n;
    if (g->bb_state == 0) brick_box(g);   /* a count due (z written directly); else nbrk is right */
    n = g->nbrk;
    if (g->rub.on) {
        const cg_u8 *z = ROW_Z(g, g->rub.row), *st = g->rub.st, *e = z + 11;
        for (; z < e; z++, st++) if (CAN_GO(*z) && *st != CG_RUB_GONE) n--;
    }
    return n > 0;
}

/* ---------------------------------------------------------------- one 50 Hz frame */
void cg_step(CgGame *g)
{
    g->cell_chg = 0;
    cycle(g);
    if (g->life_move && !(g->game_paused && g->phase == CG_PLAY)) g->life_move += g->life_move > 0 ? -1 : 1;
    update_score(g);
    if (!(g->game_paused && g->phase == CG_PLAY)) {
        if (g->rub.on) row_step(g);   /* v2 item 39: in every phase (a ball lost meanwhile) */
        gate_step(g);
    }
    if (g->phase != CG_PLAY || g->game_paused) g->key_v = 0;   /* v2 keyboard play: from standing after it */
    /* v2 (René 2026-12-24): the demo ends after DEMO_T frames (the original: when its power ran out), as by itself
     * (by_lives: the flow takes the level reached), at the next frame of play (not in a level change) */
    if (g->demo && g->demo_t < DEMO_T) g->demo_t++;
    if (g->demo && g->demo_t >= DEMO_T && g->phase == CG_PLAY) { g->by_lives = 1; quit_game(g); }
    switch (g->phase) {
    case CG_PLAY:
        if (g->game_paused) { g->was_paused = 1; compose(g); break; }
        if (g->was_paused) {   /* v2: the first step after the pause: stand still, then speed up (resume_step) */
            g->was_paused = 0;
            if (!g->kept) g->resume_t = RESUME_F;   /* (a ball held on the paddle must follow it: only the speed-up) */
            g->wake_n = WAKE_F;
        }
        if (g->keys | g->key_v) key_paddle(g);   /* v2 keyboard play: as a pointer input, before the paddle is taken
                                                  * for the step (no call without a key: the Amiga's logic time) */
        if (CG_RUB_HALT(g)) { compose(g); break; }   /* v2 item 39: the last row: no ball can be lost any more */
        handle_schlaeger(g);
        g->pull_prev = g->pull;
        pull_step(g);   /* v2 EASY: before the paddle is taken for the step */
        g->pad_x = g->mous_x;
        g->dist = (cg_s16)(g->hand_x - g->mhist[g->mh_i]);   /* the hand's movement over the last 4 frames */
        g->mhist[g->mh_i] = g->hand_x;
        g->mh_i = (g->mh_i + 1) & 3;
        if (g->pending_next) {
            if (!g->btn) { g->pending_next = 0; level_change(g, 1, 0); } else compose(g);
            break;
        }
        if (g->resume_t) { g->resume_t--; compose(g); break; }   /* v2: after the pause only the paddle moves */
        wake_step(g);
        if (!g->kept) launch_step(g);   /* (ready_step starts it at the launch) */
        flash_step(g);
        if ((g->demo || g->autop) && !g->kept) auto_paddle(g);
        else if (g->glide == 2 && !(g->kept && !g->held)) hand_glide(g);   /* ready_step does it while waiting */
        if (!g->demo) laser_step(g);
        /* v2 (René 2026-12-11): while the hold bonus holds the ball, the game runs on (enemies, falling bonus, hole,
         * power, a second ball); the enemy does not collide then (it would turn the held ball). The start wait still
         * stops everything, as the original's WaitStart. */
        if (g->kept && !g->held) { ready_step(g); compose(g); }
        else {
            int held = g->kept;
#if !CG_ENEMY2
            int hit_e = held ? 0 : enemy_hit(g);   /* CheckColl reads the frame just shown */
#endif
            if (held) ready_step(g);
            ball_step(g, held);
#if !CG_ENEMY2
            if (hit_e && g->en_on && g->phase == CG_PLAY) check_coll(g);
#endif
            if (held) compose(g);
            move_fspr(g);
#if CG_ENEMY2
            foe_step(g);
#else
            move_f2spr(g);
#endif
            do_loch(g);
            drops(g);
            big_step(g);
            power_step(g);
        }
        if (!g->cleared && !bricks_left(g)) { g->cleared = 1; g->pending_next = 1; }
        break;
    case CG_EXPLODE:
        compose(g);
        if (++g->exp_k >= 18) {
            if (g->cheat && !g->demo) {   /* v2 (René 2026-12-11): cheat keeps at least the 3 lives of the start */
                if (g->lives < 2) g->lives = 2;
                g->life_move = 0;
                start_restore(g, 1);
            } else {
                g->life_move = 0;
                if (--g->lives < 0) { g->phase = CG_GAMEOVER; g->go_wait = 25; g->by_lives = 1; }
                else { g->life_move = -CG_LIFE_F; start_restore(g, 1); }
            }
        }
        break;
    case CG_SLIDE:
        compose(g);
        g->slide_k++;
        g->slide_x++;
        if (g->slide_k >= 5 + PW[g->size]) level_change(g, 1, 1);
        break;
    case CG_FLASHALL:
        flash_step(g);
        compose(g);
        if (++g->fa_k >= 8) {   /* v2: the shine's wave goes on while the ball waits (it ran 8 frames: all at once) */
            g->phase = CG_PLAY;
            g->pad_x = g->mous_x;
            start_ready(g);
        }
        break;
    case CG_PDOWN:   /* v2 (René 2026-12-31): the tower fills up (one box per frame), held until the fanfare ends */
        if (g->power < LEVEL_SCORE_F) add_score(g, LEVEL_SCORE);
        tower_show(g, -1);
        compose(g);
        if (++g->power >= LEVEL_END_F) { g->phase = CG_LFADE; g->fade_n = 0; }
        break;
    case CG_PRESTORE:
        g->pad_x = g->mous_x;
        if (g->kept) { g->b.x = rest_x(g); g->b.y = BALL_REST * CG_FIX; }
        compose(g);
        if (++g->rp_k >= 24) {   /* the original refilled the tower here, a box per frame (v2: it stays empty) */
            if (g->rp_next == 1) start_flash_all(g);
            else { g->phase = CG_PLAY; g->pad_x = g->mous_x; create_flash(g); }   /* v2: a level's start: the brown bricks shine */
        }
        break;
    case CG_LFADE:
        compose(g);
        /* v2 (René 2026-12-23): a cleared demo level ends the demo (after the fanfare, the countdown and the fade) */
        if (++g->fade_n >= 16) { if (g->demo) { g->phase = CG_BLACK; g->black_wait = 0; } else apply_level_change(g); }
        break;
    case CG_HELL:
        g->pad_x = g->mous_x;
        if (g->kept && !g->demo && !g->hell_play) ready_step(g);   /* (v2: not during the game's start) */
        compose(g);
        if (--g->fade_n <= 0) {
            g->fade_n = 0;
            if (g->hell_play) { g->hell_play = 0; g->phase = CG_PLAY; g->pad_x = g->mous_x; create_flash(g); }   /* v2: the game's start (the brown bricks shine) */
            else start_restore(g, 0);
        }
        break;
    case CG_GAMEOVER:
        compose(g);
        if (--g->go_wait <= 0) {
            if (can_continue(g)) { g->phase = CG_CONTINUE; g->cont_n = CONT_N; g->cont_f = CONT_F; g->pressed = 0; }
            else { g->phase = CG_FADE; g->fade_n = 0; }
        }
        break;
    case CG_CONTINUE:   /* v2 item 23: a click continues; after the countdown (or Esc: quit_game) the game ends */
        compose(g);
        if (g->pressed) continue_game(g);
        else if (--g->cont_f <= 0) {
            g->cont_f = CONT_F;
            if (--g->cont_n < 0) { g->cont_n = 0; g->phase = CG_FADE; g->fade_n = 0; }
        }
        break;
    case CG_FADE:
        compose(g);
        if (++g->fade_n >= 16) { g->phase = CG_BLACK; g->black_wait = 0; }
        break;
    case CG_BLACK:   /* Esc: the application exits; game over / finished: a new game after a short black pause */
        if (!g->quitting && ++g->black_wait >= 50) restart(g);
        break;
    }
    if (!(g->game_paused && g->phase == CG_PLAY)) { fade_step(g); hit_step(g); glint_step(g); }
    g->mag_t = magnet_armed(g) ? (cg_u8)((g->mag_t & 31) + 1) : 0;   /* v2 item 50: the armed magnet's pulse */
    g->frame++;
}

/* ---------------------------------------------------------------- public interface */
/* v2 (René 2026-12-13): the menu's DIFFICULTY (cg_game.h CG_DIFF_*); out of range = NORMAL */
static void set_difficulty(CgGame *g, int d)
{
    if (d != CG_DIFF_EASY && d != CG_DIFF_HARD) d = CG_DIFF_NORMAL;
    g->opt.difficulty = (cg_u8)d;
    g->pad_base = d == CG_DIFF_EASY ? PAD_EASY : d == CG_DIFF_NORMAL ? PAD_NORMAL : 4;
    g->ball_sub = d == CG_DIFF_HARD ? 4 : CG_BALL_SUB;
    g->vel = d == CG_DIFF_HARD ? VEL85 : VEL;
    g->wait_auto = WAIT_AUTO;
    g->enemies = d == CG_DIFF_HARD && !CG_ENEMY2;   /* v2 enemies (CG_ENEMY2): foe_*, on every difficulty */
}
#if !CG_ENEMY2   /* the original's enemies only: the types' table inside the file */
int cg_enemy_ok(const cg_u8 *e, cg_u32 len) { return e && len >= 2 && len >= 2 + 32 + 128 + 20 * (cg_u32)rdu16(e); }
#endif
void cg_init(CgGame *g, const CgAssets *a, const CgOptions *o)
{
    unsigned char *p = (unsigned char *)g;
    unsigned int i;
    for (i = 0; i < sizeof(*g); i++) p[i] = 0;
    g->a = a;
#if CG_ENEMY2
    foe_find(g);
#endif
    g->opt = *o;
    set_difficulty(g, o->demo ? CG_DIFF_NORMAL : o->difficulty);   /* v2 (René 2026-12-23): the demo always NORMAL */
#if CG_ENEMY2
    if (foe_test_diff(g, o) >= 0) set_difficulty(g, foe_test_diff(g, o));   /* a test level's (tools/assets/levels.py) */
#endif
    for (i = 0; i < 100; i++) g->hi[i] = a->hiscore[i];
    i = (unsigned char)(o->stage - 'A');
    g->stage = i >= CG_STAGES ? CG_STAGES - 1 : (cg_s32)i;
    g->level_no = mini(stage_levels(g), maxi(1, o->level));
    g->pic_no = mini(CG_PICS, maxi(1, o->pic));
    g->shot_n = 0; g->shot_t = 255;
    g->size = g->pad_base; g->mous_x = 60; g->hand_x = 60; g->raw_x = 60 * CG_FIX; g->gx = 120 * CG_FIX; g->pad_x = 60;
    g->b.x = 44 * CG_FIX; g->b.y = BALL_REST * CG_FIX; ball_dir(g, &g->b.vx, &g->b.vy, LAUNCH_K, 1); g->kept = 1;
    g->demo = o->demo;
    g->hole_frame = -1; g->old_shap = -1;
    g->phase = CG_HELL; g->fade_n = 16; g->hell_play = 1;   /* v2: the fade in of a level change first (see restart) */
    g->cheat = o->cheat && !o->demo;
    g->lives = start_lives(g);
    g->life_move = 0;
    g->hi_score = g->hi[0];
    for (i = 0; i < 25; i++) g->pw_col[i] = i <= BIG_EMPTY ? DARK[i] : ORG[i];   /* v2: empty (tower_empty) */
    g->pw_d0 = BIG_EMPTY;
    g->pos_score = -1;
    g->seed = o->seed;
    g->sound_on = 1;
    load_level(g);
    start_ready(g);
    compose(g);
}
#if CG_SNAPSHOT
/* v2 item 24 (iOS save and resume): the pointers of a CgGame copied in as raw bytes, set again (cg_flow_restore) */
void cg_relink(CgGame *g, const CgAssets *a)
{
    g->a = a;
#if CG_ENEMY2
    foe_find(g);
#endif
    g->vel = g->opt.difficulty == CG_DIFF_HARD ? VEL85 : VEL;   /* as set_difficulty (opt.difficulty: the one in use) */
    g->mb = 0;
}
/* the fields of a snapshot's game (cg_flow_restore, before it is copied in) that index arrays or tables, in their
 * ranges: a snapshot passed its checksum, but the checksum can be made again for an edited file. Brick cells and
 * the rubble are checked in the game and in its picture (the renderer reads them as they are) */
#define BAD(c) do { if (c) return 0; } while (0)
/* a dent byte that no hit and countdown can make (CG_DENT_HIT, dent_tick): frames 0 with a shape, more than CG_DENT_T,
 * or a shape that does not fit the frames left (the squeeze before CG_DENT_MILD_T, the mild one from it on) */
static int dent_bad(int d)
{
    int t = d >> 4, s = d & 15;
    if (t == 0) return s != CG_DENT_NONE;
    if (t > CG_DENT_T) return 1;
    if (t > CG_DENT_MILD_T) return s == CG_DENT_NONE || s >= CG_DENT_SIDES;
    return s < CG_DENT_SIDES || s >= CG_DENTS;
}
static int cells_ok(const cg_u8 *z, const cg_u8 *fkeep, const cg_u8 *fade, const cg_u8 *fade_t)
{
    int i;
    for (i = 0; i < 176; i++) {
        int t = z[i] & 31, k = fkeep[i];
        BAD(t > CG_BONUS_LAST || fade[i] > CG_FADE_F || fade_t[i] >= TILES);
        if (t == 0) continue;   /* no brick: its fkeep is not read */
        if (t == 7) BAD(k > CG_HIT_N);
        else if (CG_IS_BONUS(t)) BAD(k > CG_GLINT_N);
        else BAD(k && !(k >= 2 && k <= 8) && !(k >= 150 && k <= 156));   /* a flash frame (cg_render.c draw_bricks) */
    }
    return 1;
}
static int rubble_ok(const CgRubble *r)
{
    int i;
    BAD(r->row >= 16 || r->hit > 10 || r->nchg > 2 || r->turn >= CG_RUB_EVERY || r->air > CG_RUB_N);
    for (i = 0; i < r->nchg; i++) BAD(r->chg[i] > 10);
    for (i = 0; i < 11; i++) BAD(r->st[i] > CG_RUB_GONE || r->tile[i] >= TILES);
    for (i = 0; i < CG_RUB_N; i++) BAD(r->p[i].n && (r->p[i].skip + r->p[i].n > 4 || r->p[i].top + r->p[i].n > 200));
    return 1;
}
#if CG_VIEW
static int view_ok(const CgView *v)
{
    int i;
    BAD(v->size < 0 || v->size > 5 || v->level_no < 1 || v->level_no > 32 || v->pic_no < 1 || v->pic_no > CG_PICS);
    BAD(v->shot_n > CG_SHOTS || v->xballs > CG_XBALLS || v->door_k < 0 || v->door_k > CG_DOOR_OPEN);
    BAD(v->bdent >= CG_DENTS);
    for (i = 0; i < CG_XBALLS; i++) BAD(v->xbdent[i] >= CG_DENTS);
    BAD(v->hole_frame < -1 || v->hole_frame > 10 || v->exp_k < 0 || v->cont_n < 0 || v->cont_n > 9);
#if CG_ENEMY2
    BAD(v->en_data_on);   /* the original's enemy: not in a v2 build (CG_ENEMY2 0 does not check its type) */
#endif
    for (i = 0; i < CG_FALLS; i++) BAD(v->fall[i].pic < 0 || v->fall[i].pic > (CG_BONUS_LAST - 8) * 5 + 2);   /* cg_fall_pic */
    return cells_ok(v->z, v->fkeep, v->fade, v->fade_t) && rubble_ok(&v->rub);
}
#endif
int cg_valid(const CgGame *g, const CgAssets *a)
{
    int i;
    BAD(g->opt.difficulty > CG_DIFF_HARD || g->pad_base > 5 || g->size < 0 || g->size > 5);
    BAD(g->ball_sub < 1 || g->ball_sub > 8 || g->demo);
    /* the scores (/ 10): cg_result and the views give them times 10 (2026-12-31, the edited saves of ios_bridge_test) */
    BAD(g->score < 0 || g->score > 0x7fffffff / 10 || g->hi_score < 0 || g->hi_score > 0x7fffffff / 10);
    BAD(g->stage < 0 || g->stage >= CG_STAGES || g->level_no < 1 || g->level_no > cg_stage_levels(a->stages[g->stage])
        || g->pic_no < 1 || g->pic_no > CG_PICS);
    BAD(g->phase < CG_PLAY || g->phase > CG_CONTINUE || g->stc < 0 || g->stc > 7 || g->pw_d0 < -1 || g->pw_d0 > 24);
    /* v2 (René 2026-12-31): the count of the bricks that can go (counted anew while bb_state is 0) */
    BAD(g->bb_state != 0 && g->nbrk != brick_count(g, 0, BRICK_ROWS - 1));
    BAD(g->dirty_n < 0 || g->dirty_n > CG_MAXDIRTY || g->bfade_n > CG_FADE_MAX || g->hit_n > CG_HIT_MAX);
    for (i = 0; i < g->dirty_n; i++) BAD(g->dirty[i] < 0 || g->dirty[i] >= 176);
    for (i = 0; i < g->bfade_n; i++) BAD(g->fade_c[i] >= 176);
    for (i = 0; i < g->hit_n; i++) BAD(g->hit_c[i] >= 176);
    BAD(g->glint_k > CG_GLINT_N || g->glint_n < 0 || g->glint_n > 176 || g->glint_i < 0);
    BAD(g->glint_n ? g->glint_i >= g->glint_n : g->glint_i != 0);
    for (i = 0; i < g->glint_n; i++) BAD(g->glint_c[i] >= 176);
    BAD(g->mh_i < 0 || g->mh_i > 3 || g->loop_i >= CG_LOOP_RING || g->mark[0] < -1 || g->mark[0] >= 176 || g->mark[1] < -1 || g->mark[1] >= 176);
    BAD(g->xballs > CG_XBALLS || g->shot_n > CG_SHOTS || g->nsnd < 0 || g->nsnd > CG_MAXSND);
    BAD(dent_bad(g->b.dent));   /* v2: the ball dent (CG_DENT_HIT) */
    for (i = 0; i < CG_XBALLS; i++) BAD(dent_bad(g->xb[i].dent));
    for (i = 0; i < g->nsnd; i++) BAD(g->snd[i].snd >= CG_SND_COUNT || g->snd[i].chan > 3);
    for (i = 0; i < CG_FALLS; i++) BAD((g->fall[i].type && !CG_IS_BONUS(g->fall[i].type)) || g->fall[i].t < 0 || g->fall[i].t > CG_FALL_HALF);
    BAD(g->hole_frame < -1 || g->hole_frame > 10 || g->exp_k < 0 || g->door_k < 0 || g->door_k > CG_DOOR_OPEN);
    /* the gate's opening (DrawLoch): the next step makes loch_cnt + loch_dir the hole frame (0..10) */
    BAD(g->loch_cnt < 0 || g->loch_cnt > 10 || g->loch_dir < -1 || g->loch_dir > 1);
    BAD((g->loch_dir == -1 && g->loch_cnt == 0) || (g->loch_dir == 1 && g->loch_cnt == 10));
    BAD(g->cont_n < 0 || g->cont_n > 9);
    /* the brick box (brick_box: rows bb_t .. bb_b, bb_t up to bb_b + 1 when none are left; columns bb_l .. bb_r):
     * bricks_left and foe_few index z by its rows */
    BAD(g->bb_state > 3 || g->bb_t < 0 || g->bb_t > BRICK_ROWS || g->bb_b < -1 || g->bb_b >= BRICK_ROWS
        || g->bb_l < 0 || g->bb_l > 10 || g->bb_r < 0 || g->bb_r > 10);
    /* the timed bonuses' tower steps left (timer_start: 1..BIG_STEPS, 0 = none): the band level tower_show indexes */
    BAD(g->door_n < 0 || g->door_n > BIG_STEPS || g->big_n < 0 || g->big_n > BIG_STEPS || g->las_n < 0 || g->las_n > BIG_STEPS);
    BAD(g->auto_n < 0 || g->auto_n > BIG_STEPS || (g->auto_n != 0 && g->autop == 0));
    BAD(g->las_heat > CG_LASER_MAX);   /* the laser's temperature (laser_step) */
    /* the slow ball (slow_on, big_step): its tower steps, the frames of the step (or of the speeding up), the floor */
    BAD(g->slo_n < 0 || g->slo_n > BIG_STEPS || g->slo_f < 0 || g->slo_f > BIG_BAND_F || g->slo > ball_base(g, 2)
        || (g->slo_n != 0 && g->slo != ball_base(g, 2)));
    for (i = 0; i < 176; i++) {   /* the flash counters (flash_step: 1..8 a flash, 149..156 a shine, SHINE_WAIT.. its wait) */
        int f = g->fl[i];
        BAD(f > 8 && f < 149);
        BAD(f > 156 && f < SHINE_WAIT);
        /* a grey brick: the hits taken (z[190 + i]) and left (bits 5..7) add up to its hits in all, at most 8: the
         * next hit indexes CRACK_ST by them (smash) */
        if ((g->z[14 + i] & 31) == 7) BAD(g->z[190 + i] + (g->z[14 + i] >> 5) > 8);
    }
    if (!cells_ok(g->z + 14, g->fkeep, g->z + 542, g->z + 366) || !rubble_ok(&g->rub)) return 0;
#if CG_ENEMY2
    {
        cg_u32 bo = foe_bo_of(a->enemy);
        cg_s8 force;
        cg_u8 tloop;
        cg_u16 tofs;
        BAD(g->en_on || g->en_data_on || g->foe_max > CG_FOE_N || g->foe_bo != bo);
        for (i = 0; i < CG_FOE_N; i++) BAD(g->foe[i].on > CG_FOE_BREAK);
        foe_entry(g, bo ? a->enemy + bo : 0, &force, &tloop, &tofs);   /* a test level's list: the one of this level */
        BAD(g->foe_force != force || g->foe_tofs != tofs);
        BAD(g->foe_help > 1 || (g->foe_help && bo == 0) || g->foe_hc < HELP_COUNT || g->foe_hc > 30000);   /* the helper */
    }
#else
    (void)a;
#endif
#if CG_VIEW
    if (!view_ok(&g->view)) return 0;   /* prev: only its positions are read (blend_view), the drawing clips them */
#endif
    return 1;
}
#undef BAD
/* v2 item 24: a restored game waits for the player (no rnd(), no sound) */
void cg_hold(CgGame *g)
{
    g->btn = 0;   /* no finger, button or key is down in the new process */
    g->keys = 0;
    g->key_v = 0;
    if (g->phase == CG_CONTINUE) {   /* the prompt is a box already: its countdown starts again */
        g->cont_n = CONT_N;
        g->cont_f = CONT_F;
        g->pressed = 0;
    } else if (g->phase != CG_GAMEOVER) {
        g->game_paused = 1;   /* as P: the pause box, in a level change or an explosion as soon as the play goes on */
    }
}
#endif
void cg_pointer(CgGame *g, cg_s32 gx)
{
    g->abs_ptr = 1;
    if (g->demo || g->autop) return;   /* demo / Auto: the mouse is ignored */
    g->gx = gx;
    /* v2 (René 2027-01-01): the pause box holds the paddle (the ball waiting on it stayed where it was and jumped on
     * after the pause); after it the paddle glides to the pointer as after keys */
    if (g->game_paused && g->phase == CG_PLAY) { g->key_moved = 0; g->glide = 2; g->glide_v = 0; return; }
    if (g->key_moved) { g->key_moved = 0; g->glide = 2; g->glide_v = 0; }   /* v2: after keys: glides back under it */
    if (g->glide) return;   /* v2: gliding back to it (hand_glide) */
    set_raw(g, home(g));
}
void cg_keys(CgGame *g, int held) { g->keys = (cg_u8)(held & (CG_KEYS_LEFT | CG_KEYS_RIGHT)); }
void cg_pointer_rel(CgGame *g, cg_s32 dx)
{
    cg_s32 v;
    g->abs_ptr = 0;
    g->key_moved = 0;
    if (g->demo || g->autop) return;
    if (g->game_paused && g->phase == CG_PLAY) return;   /* v2: the pause box holds the paddle (cg_pointer) */
    if (g->glide) { g->glide = 0; g->glide_v = 0; }   /* relative: on from where the paddle is */
    v = g->raw_x + dx;
    v = maxi(-CG_FIX, mini(v, (TAB[g->size] + 1) * CG_FIX));
    set_raw(g, v);
}
void cg_button(CgGame *g, int down)
{
    if (g->demo) { if (down) quit_game(g); return; }   /* demo: a mouse button / Enter ends it */
    /* v2 (René 2026-12-23): in the pause box the button only ends the pause (as any other key): no click, so it neither
     * ends the auto bonus nor starts an aim or a shot */
    if (down && cg_box_kind(g->phase, g->game_paused) == CG_BOX_PAUSE) { g->game_paused = 0; return; }
    if (down) { g->btn = 1; g->pressed = 1; auto_end(g); if (g->game_paused) g->game_paused = 0; }
    else g->btn = 0;
}
/* v2 (René 2026-12-23): the pause / continue box (cg_game.h CG_BOX_*) */
int cg_box_kind(int phase, int paused)
{
    if (phase == CG_PLAY && paused) return CG_BOX_PAUSE;
    return phase == CG_CONTINUE ? CG_BOX_CONTINUE : CG_BOX_NONE;
}
const char *cg_box_text(int kind, int line)
{
    static const char *const T[CG_BOX_LINES] = {"GAME PAUSED", "ESC TO QUIT", "ANY OTHER KEY", "TO CONTINUE"};
    if (line < 0 || line >= CG_BOX_LINES) return "";
    return kind == CG_BOX_CONTINUE && line == 0 ? "CONTINUE 9" : T[line];
}
int cg_box_line_x(int line) { return line == 2 ? 72 : 80; }   /* the lines centred on x 124 */
int cg_box_line_y(int line) { static const cg_s16 Y[CG_BOX_LINES] = {118, 131, 147, 160}; return line >= 0 && line < CG_BOX_LINES ? Y[line] : 0; }
int cg_box_key(CgGame *g)
{
    int kind = g->demo ? CG_BOX_NONE : cg_box_kind(g->phase, g->game_paused);
    if (kind == CG_BOX_PAUSE) g->game_paused = 0;
    else if (kind == CG_BOX_CONTINUE) g->pressed = 1;
    return kind != CG_BOX_NONE;
}
void cg_key(CgGame *g, int k)
{
    switch (k) {
    case CG_KEY_QUIT:   /* v2 (René 2026-12-23): asks first (cg_game.h) */
        if (g->demo || g->phase == CG_CONTINUE || (g->phase == CG_PLAY && g->game_paused)) quit_game(g);
        else if (g->phase == CG_PLAY) g->game_paused = 1;
        break;
    case CG_KEY_ENEMY:
#if CG_ENEMY2
        if (g->foes && g->phase == CG_PLAY) foe_spawn(g);   /* v2: one of the cast now (none on EASY) */
#else
        if (!g->away && g->loch_dir == 0) g->loch_dir = 1;
#endif
        break;
    case CG_KEY_PAUSE:   /* P (v2; was Space); not at the continue prompt */
        if (g->phase != CG_CONTINUE) g->game_paused = !g->game_paused;
        break;
    case CG_KEY_LOSELIFE: die(g); break;
    case CG_KEY_ENLARGE: enlarge(g); break;
    case CG_KEY_NORMAL: g->ext = -1; g->big_n = 0; break;
    case CG_KEY_RESTART: restart(g); break;
    case CG_KEY_SOUND: g->sound_on = !g->sound_on; score_sound(g, 0); break;
    case CG_KEY_DOOR: if (g->door) { g->door = 0; g->door_n = 0; } else open_door(g); break;
    case CG_KEY_CHEAT: g->cheat = !g->cheat; break;
    case CG_KEY_NEXTLEVEL: if (g->cheat && g->phase == CG_PLAY && !g->game_paused) start_slide(g); break;
    case CG_KEY_PREVLEVEL: if (g->cheat && g->phase == CG_PLAY && !g->game_paused) level_change(g, -1, 0); break;
    case CG_KEY_MAGNET:   /* v2 (René 2026-12-11, a test case): as catching bonus 12, without score and sound */
        if (g->cheat && !g->demo && g->phase == CG_PLAY && !g->game_paused) { clear_bonus(g); g->hold = 1; }
        break;
    case CG_KEY_LASER:   /* v2 (2026-12-23, a test case): as catching bonus 9, without score and sound */
        if (g->cheat && !g->demo && g->phase == CG_PLAY && !g->game_paused) { clear_bonus(g); laser_on(g); }
        break;
    case CG_KEY_BALLS:   /* v2 (René 2026-12-23): three balls, as catching bonus 16, without score and sound */
        if (g->cheat && !g->demo && g->phase == CG_PLAY && !g->game_paused && !g->kept) add_balls(g, CG_XBALLS);
        break;
    case CG_KEY_HISCORE:   /* v2 (René 2026-12-16, a test case): the score is at least one above place 99 of the hall of fame
                            * (the last one that counts: place 100 makes no entry); the end of this game (Esc) then goes to the
                            * name entry, also in cheat mode */
        if (g->cheat && !g->demo && g->phase == CG_PLAY && !g->game_paused) {
            if (g->score <= g->hi[98]) g->score = g->hi[98] + 1;
            g->score_cheat = 1;
            update_score(g);
        }
        break;
    default:
        if (k >= CG_KEY_SIZE0 && k <= CG_KEY_SIZE5) { g->size = k - CG_KEY_SIZE0; g->ext = 0; g->big_n = 0; set_raw(g, g->raw_x); }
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
    if (g->cheat && !g->score_cheat) return CG_END_QUIT;
    return CG_END_OVER;
}
#if CG_VIEW
void cg_view(const CgGame *g, CgView *v)
{
    int i;
    v->phase = g->phase; v->lv_slide = g->lv_slide; v->slide_x = g->slide_x; v->pad_x = g->pad_x; v->size = g->size;
    for (i = 0; i < CG_FALLS; i++) {
        const CgFall *f = &g->fall[i];
        v->fall[i].h = (cg_s16)(f->type ? f->h : 0); v->fall[i].v = f->v; v->fall[i].pic = (cg_s16)(f->type ? cg_fall_pic(f) : 0);
    }
    v->shot_n = g->shot_n;
    for (i = 0; i < CG_SHOTS; i++) v->shot[i] = g->shot[i];
    v->en_on = g->en_on; v->en_v = g->en.v; v->en_h = g->en.h; v->en_t = g->en.t;
    v->en_data_on = g->en_data_on; v->en_data_t = g->en_data_t; v->en_data_f = g->en_data_f;
    v->bx = (cg_s16)CG_BALL_X(g); v->by = (cg_s16)CG_BALL_Y(g); v->xballs = g->xballs;
    for (i = 0; i < CG_XBALLS; i++) { v->xbx[i] = (cg_s16)(g->xb[i].x >> 8); v->xby[i] = (cg_s16)(g->xb[i].y >> 8); }
    v->bdent = (cg_u8)CG_DENT(&g->b);
    v->dent_at = (cg_u8)(CG_DENT_AT(&g->b) ? 1 : 0);
    for (i = 0; i < CG_XBALLS; i++) {
        v->xbdent[i] = (cg_u8)CG_DENT(&g->xb[i]);
        if (CG_DENT_AT(&g->xb[i])) v->dent_at = (cg_u8)(v->dent_at | (2 << i));
    }
    v->exp_k = g->exp_k; v->exp_x = g->exp_x; v->lives = g->lives; v->game_paused = g->game_paused;
    v->cur_d0 = g->cur_d0; v->hole_frame = g->hole_frame;
    v->aim_k = (cg_s16)cg_aim(g);
    v->mark[0] = (cg_s16)cg_aim_mark(g, 0); v->mark[1] = (cg_s16)cg_aim_mark(g, 1);
    v->magnet = g->hold != 0; v->laser = g->laser != 0;
    v->kept = g->kept; v->door_k = g->door_k; v->cont_n = g->cont_n;
    v->points = g->points; v->score = g->score; v->frozen = g->frozen; v->hi_score = g->hi_score; v->place = g->place;
    v->level_no = g->level_no; v->pic_no = g->pic_no;
    for (i = 0; i < 176; i++) {
        v->z[i] = g->z[14 + i]; v->fkeep[i] = g->fkeep[i]; v->fade[i] = g->z[542 + i]; v->fade_t[i] = g->z[366 + i];
        if ((v->z[i] & 31) == 7) v->z[i] = (cg_u8)(7 | (g->z[190 + i] << 5));   /* the grey brick: the hits taken (its tile: fade_t), not the hits left */
    }
    v->rub = g->rub;
    for (i = 0; i < CG_FOE_N; i++) {   /* v2 enemies: solid, a ghost (the peek, leaving, below the line) or white */
        v->foe[i].look = CG_LOOK_NONE; v->foe[i].bcell = -1; v->foe[i].bstage = 0;
#if CG_ENEMY2
        {
            const CgFoe *f = &g->foe[i];
            int bc, bs;
            if (!f->on) continue;
            v->foe[i].x = (cg_s16)(f->x >> 4); v->foe[i].y = (cg_s16)(f->y >> 4);
            v->foe[i].type = f->type; v->foe[i].pic = f->pic;
            v->foe[i].look = (cg_u8)cg_foe_look(g, i, &bc, &bs);
            v->foe[i].bcell = (cg_s16)bc; v->foe[i].bstage = (cg_u8)bs;
        }
#endif
    }
}
#endif
cg_s32 cg_take_sounds(CgGame *g, CgSound *out, cg_s32 max)
{
    cg_s32 n = mini(g->nsnd, max), i;
    for (i = 0; i < n; i++) out[i] = g->snd[i];
    g->nsnd = 0;
    return n;
}

/* v2: the fade of one 4-bit colour component (see cg_game.h) */
int cg_fade_comp(int c, int up, int down)
{
    if (c > up) c = up;
    if (down > 0) c = c > down ? c - down : 0;
    return c;
}

cg_u32 cg_fade_rgb(cg_u32 rgb, int up, int down)
{
    cg_u32 r = (rgb >> 16) & 255, g = (rgb >> 8) & 255, b = rgb & 255;   /* c / 17 as (c * 241) >> 12: exact for the multiples of 17 */
    return (cg_u32)(cg_fade_comp((int)((r * 241) >> 12), up, down) * 17) << 16 | (cg_u32)(cg_fade_comp((int)((g * 241) >> 12), up, down) * 17) << 8 |
           (cg_u32)(cg_fade_comp((int)((b * 241) >> 12), up, down) * 17);
}
