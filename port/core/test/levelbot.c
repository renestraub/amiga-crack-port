/* The level bot (v2, René 2026-12-29): plays every level of the stages as a player would, to rate the levels'
 * difficulty and find the ones that cannot be cleared in reasonable time. Each run is a new game at one level (the
 * start lives of the difficulty); it ends when the level is cleared, left through the door, at the game over or at the
 * time cap. The bot only uses the inputs of a mouse player (cg_pointer, cg_button) and reads only what a player sees
 * (where the balls, the bricks and the falling bonuses are); the core is not changed.
 *
 * Two players:
 *   human    sees the balls REACT frames late (it plans from where they were), moves the hand with a top speed and
 *            acceleration, places the paddle with an error, shakes a little every frame (tremor), and aims only some
 *            of the bounces, with an error in the sweep. Late correction (2026-12-30, fitted to René's play): the
 *            error of the place is a far one (with the wall error), then over LATE frames before the sweep it shrinks
 *            to a near one (the player corrects as the ball comes close); with time to spare it starts a move a
 *            little later (an extra wait per turn, exponential with mean TAIL frames, never when it would be late)
 *   normal   (--normal) a second human player with its own parameters: the level report's "normal player", made
 *            from the fitted one (port/tools/levels/level_report.py)
 *   perfect  no delay, no error, aims every bounce: the lower bound of the time to clear (cannot clear = stuck)
 * Aiming: the v2 paddle mirrors the ball and bends it by the hand's speed over the last 4 frames (cg_game.c
 * check_pad: d = 2 angle steps per px/frame, k_out = k_in - d; docs/BALL_MODEL.md). Before a bounce the bot traces the
 * ball's way up for each sweep it can make (walls mirrored, an indestructible brick turns it once or twice) and takes
 * a sweep whose first brick is a breakable one; with few bricks left only those count.
 *
 *   levelbot [--stages ABCDEF] [--levels 1-32 (up to the stage's levels)] [--diffs 012] [--seeds 10] [--pseeds 3] [--seed0 S] [--bots hp] [--cap FRAMES]
 *            [--human react=12,vmax=8,acc=1.5,gain=0.35,off=3,wall=4,tremor=0.6,sweep=0.5,aim=0.7,lapse=0.015,lapse_sd=20,
 *                     launch_lo=25,launch_hi=100,bonus=0.85,late=20,tail=4] [--normal (the same names)] [--trace FILE]
 *   --bots: h human, n normal, p perfect
 * prints one CSV line per run (header first): stage,level,difficulty,seed,bot,result,frames,lives_lost,bricks0,
 * bricks_left,max_idle,nudges,paddle_hits,aimed,aim_hits,shots,max_nohit,nohit_long
 *   result: clear | door | over | timeout; max_idle: the longest stretch of play (frames) without a brick change;
 *   max_nohit: the longest stretch of play (frames; the ball waiting on the paddle ends it) without a paddle hit, the
 *   ball out of the player's hands; nohit_long: the frames of play in such stretches longer than NOHIT_LONG (10 s);
 *   nudges: turns of the core's loop breaker; aimed / aim_hits: bounces aimed at a brick / the first brick changed after
 *   it was the one aimed at (or next to it)
 * Built by port/scripts/ctool.sh levelbot; port/scripts/levels.py runs it per stage and writes the report. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "cg_game.h"
#include "assets_embed.h"
#include "frame_csv.h"

/* the core's geometry (cg_game.c, static there) */
enum { FIELD_L = 32, FIELD_R = 208, FIELD_T = 6, PAD_TOP = 176, PAD_Y0 = 178, PAD_Y1 = 181, BALL = 6, K_MIN = 2,
       SPIN_MAX = 12 };
static const int TAB[6] = {140, 142, 144, 146, 148, 148};   /* the paddle's max MousX per size */
static const int PW[6] = {36, 34, 32, 30, 28, 28};          /* paddle widths */
#define BALL_X_MAX ((double)(FIELD_R - BALL))                /* the ball's left pixel at the right wall */
#define NOHIT_LONG 500                                       /* frames: a stretch without a paddle hit counted long */

/* ---------------------------------------------------------------- the player */
typedef struct {
    const char *name;
    int react;          /* frames: the bot sees the balls as they were this long ago */
    double vmax, acc;   /* the hand: px per frame, px per frame per frame */
    double gain;        /* the hand towards its target point: share of the distance per frame */
    double off_sd;      /* px: error of the paddle's place under the ball, per approach */
    double wall_sd;     /* px: more of it per side wall on the way (harder to judge) */
    double tremor_sd;   /* px: shake of every frame */
    double sweep_sd;    /* px per frame: error of the sweep */
    double p_aim;       /* share of the bounces it aims */
    double lapse, lapse_sd;   /* share of the approaches with a lapse (attention), and its error (px) */
    int dmax;           /* the largest bend it tries (angle steps; 2 per px/frame of sweep) */
    int sweep;          /* frames of the sweep through the hit */
    int launch_lo, launch_hi;   /* frames it waits before it launches a waiting ball */
    double p_bonus;     /* share of the falling bonuses it goes for (when there is time) */
    int late;           /* frames before the hit over which the far error shrinks to the near one (0: no correction) */
    double tail;        /* frames: mean of the extra wait before a move when there is time (0: none) */
} Player;
static Player HUMAN = {"human", 12, 8.0, 1.5, 0.35, 3.0, 4.0, 0.6, 0.5, 0.7, 0.015, 20.0, 6, 6, 25, 100, 0.85, 20, 4.0};
static Player NORMAL = {"normal", 12, 8.0, 1.5, 0.35, 3.0, 4.0, 0.6, 0.5, 0.7, 0.015, 20.0, 6, 6, 25, 100, 0.85, 20, 4.0};
static const Player PERFECT = {"perfect", 0, 12.0, 4.0, 0.6, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 8, 6, 5, 60, 1.0, 0, 0.0};   /* the
 * launch at a random frame: the v2 game uses few random numbers, the same launch would play the same game */

/* --trace FILE: every step of every run as the frame CSV (frame_csv.h; game = the run's number, 1 = the first result
 * line), for port/tools/levels/fit_player.py */
static FILE *trace_fp;
static int trace_game;

/* the bot's own random numbers (the game's rnd() sequence is the core's) */
static unsigned long long rs;
static double urand(void)
{
    rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17;
    return (double)(rs >> 11) / 9007199254740992.0;
}
static double nrand(double sd)
{
    double u = urand(), v = urand();
    if (sd == 0.0) return 0.0;
    if (u < 1e-12) u = 1e-12;
    return sd * sqrt(-2.0 * log(u)) * cos(6.283185307179586 * v);
}

/* ---------------------------------------------------------------- what the bot sees */
#define HIST 64
#define NB (1 + CG_XBALLS)
typedef struct { double x, y, fx, fy; int vx, on; } Seen;   /* a ball: top-left px, movement per frame, vx (sub-step) */
static Seen hist[HIST][NB];

static void see(const CgGame *g, long f)
{
    Seen *s = hist[f % HIST];
    int i;
    for (i = 0; i < NB; i++) {
        const CgXBall *b = i == 0 ? &g->b : &g->xb[i - 1];
        double k = g->ball_sub * (8.0 - b->slow) / 8.0 / CG_FIX;
        s[i].on = i == 0 ? (g->phase == CG_PLAY && !g->kept) : i <= g->xballs;
        s[i].x = (double)b->x / CG_FIX; s[i].y = (double)b->y / CG_FIX;
        s[i].fx = b->vx * k; s[i].fy = b->vy * k; s[i].vx = b->vx;
    }
}
/* the signed angle index of a sub-step vx (cg_game.c ball_k) */
static int ball_k(const CgGame *g, int vx)
{
    int a = vx < 0 ? -vx : vx, k = 0;
    while (k < 24 && g->vel[k][0] < a) k++;
    return vx < 0 ? -k : k;
}
static int min_angle(int k, int side)
{
    if (k >= K_MIN || k <= -K_MIN) return k;
    return k > 0 || (k == 0 && side > 0) ? K_MIN : -K_MIN;
}
/* a ball seen falling: frames from the seen frame until its top reaches the paddle line, its x then, the direction it
 * lands with (+1 right) and the side walls on the way; -1: not falling, or already past */
static double land(const Seen *s, double *lx, int *dir, int *walls)
{
    double t, u, w = BALL_X_MAX - FIELD_L;
    int n = 0;
    if (!s->on || s->fy <= 0.01 || s->y > PAD_Y1) return -1;
    t = (PAD_Y0 - s->y) / s->fy;
    if (t < 0) t = 0;
    u = s->x - FIELD_L + s->fx * t;
    *dir = s->fx >= 0 ? 1 : -1;
    while (u < 0 || u > w) {
        if (u < 0) u = -u; else u = w + w - u;
        *dir = -*dir; n++;
    }
    *lx = u + FIELD_L; *walls = n;
    return t;
}

/* frames from the seen frame until a ball can be back at the paddle line at the soonest: falling, its landing; flying
 * up, turned at the lowest brick row (low) at the soonest; -1 not in play */
static double back_in(const Seen *s, int low)
{
    double fy = s->fy < 0 ? -s->fy : s->fy;
    if (!s->on || fy < 0.01) return -1;
    if (s->fy > 0 || s->y <= low) return (PAD_Y0 - s->y) / fy > 0 ? (PAD_Y0 - s->y) / fy : 0;
    return (s->y - low) / fy + (PAD_Y0 - low) / fy;
}

/* ---------------------------------------------------------------- the level */
static int cell(const CgGame *g, int r, int c) { return g->z[14 + r * 11 + c]; }
static int breakable(int v) { return v != 0 && (v & 31) != 8; }
static int bricks(const CgGame *g)
{
    int i, n = 0;
    for (i = 14; i < 190; i++) if (breakable(g->z[i])) n++;
    return n;
}
static int lowest_row(const CgGame *g)   /* the bottom y of the lowest row with a brick (FIELD_T: none) */
{
    int r, c;
    for (r = 15; r >= 0; r--) for (c = 0; c < 11; c++) if (cell(g, r, c)) return FIELD_T + 8 * r + 8;
    return FIELD_T;
}
/* the first cell a ball box at (x, y) touches, -1 none */
static int touch(const CgGame *g, double x, double y)
{
    static const int OX[4] = {0, BALL - 1, 0, BALL - 1}, OY[4] = {0, 0, BALL - 1, BALL - 1};
    int i;
    for (i = 0; i < 4; i++) {
        int px = (int)floor(x) + OX[i], py = (int)floor(y) + OY[i], c = (px - FIELD_L) >> 4, r = (py - FIELD_T) >> 3;
        if (px < FIELD_L || py < FIELD_T || c > 10 || r > 15) continue;
        if (cell(g, r, c)) return r * 11 + c;
    }
    return -1;
}
/* the way of a ball leaving the paddle at (x, PAD_TOP) with sub-step velocity (vx, -vy): the first breakable brick
 * it hits (cell, -1: none before it comes back below the bricks). Walls mirror it, indestructible bricks turn it (at
 * most 2). */
static int trace(const CgGame *g, double x, int vx, int vy)
{
    double m = fabs((double)vx) > fabs((double)vy) ? fabs((double)vx) : fabs((double)vy);
    double dx = vx / m, dy = -vy / m, y = PAD_TOP;
    int low = lowest_row(g), turns = 0, i;
    for (i = 0; i < 1200; i++) {
        double nx = x + dx, ny = y + dy;
        int c;
        if (nx < FIELD_L) { nx = 2 * FIELD_L - nx; dx = -dx; }
        if (nx > BALL_X_MAX) { nx = 2 * BALL_X_MAX - nx; dx = -dx; }
        if (ny < FIELD_T) { ny = 2 * FIELD_T - ny; dy = -dy; }
        c = touch(g, nx, ny);
        if (c >= 0) {
            if (breakable(g->z[14 + c])) return c;
            if (++turns > 2) return -1;
            if (touch(g, nx, y) >= 0) dx = -dx; else dy = -dy;   /* entered from the side, else from above / below */
            continue;
        }
        x = nx; y = ny;
        if (dy > 0 && y > low + 2) return -1;   /* back below the bricks */
    }
    return -1;
}
static double cell_value(const CgGame *g, int c, int few)
{
    int v = g->z[14 + c], t = v & 31, h = v >> 5;
    double s = 1.0;
    if (c < 0) return 0.0;
    if (t == 7) s = (h == 0 || h > 2) ? 0.6 : 0.8;   /* a grey brick: worth less, the more hits it still needs */
    if (CG_IS_BONUS(t)) s = 1.3;
    return few ? 3.0 : s;
}

/* ---------------------------------------------------------------- one run */
typedef struct {
    const char *result;
    long frames;
    int lives_lost, bricks0, bricks_left, max_idle, nudges, paddle_hits, aimed, aim_hits, shots;
    long max_nohit, nohit_long;
} Run;

typedef struct {
    int on, ball, cell;
    long hit_f;          /* the frame the ball reaches the paddle line */
    double px, s;        /* the paddle's MousX in the hit frame, the sweep (px per frame, > 0 right) */
    double lx;           /* the landing x it was planned for */
    double base;         /* px without the error */
    double e_far, e_near;   /* the error of the place: far from the hit, and at it (late correction) */
    long go_f;           /* the frame the move starts (the extra wait) */
} Plan;
/* the place to aim for now: the far error, shrinking to the near one over LATE frames that end before the sweep (a
 * correction during the sweep would bend the ball) */
static double plan_px(const Player *p, const Plan *pl, long f)
{
    long t = pl->hit_f - f - p->sweep - 2;
    double w = 1.0;
    if (p->late > 0 && t < p->late) w = t > 0 ? (double)t / p->late : 0.0;
    return pl->base + pl->e_near + w * (pl->e_far - pl->e_near);
}

static void plan_aim(const CgGame *g, const Player *p, Plan *pl, double lx, int dir, int walls, const Seen *s)
{
    int kin = ball_k(g, s->vx), d, best_d = 0, n = 0, few = bricks(g) <= 8, ds[2 * SPIN_MAX + 1], cs[2 * SPIN_MAX + 1];
    double best = 0.0, sc[2 * SPIN_MAX + 1], pick, sum = 0.0;
    if ((kin < 0) != (dir < 0)) kin = -kin;   /* a side wall on the way */
    pl->cell = -1;
    pl->s = 0.0;
    pl->base = lx + 3 - FIELD_L - PW[g->size] / 2.0;
    pl->e_far = nrand(p->off_sd + p->wall_sd * walls);
    pl->e_near = p->late > 0 ? nrand(p->off_sd) : pl->e_far;
    if (p->lapse > 0.0 && urand() < p->lapse) {   /* a lapse stays to the end */
        double e = nrand(p->lapse_sd);
        pl->e_far += e;
        pl->e_near += e;
    }
    pl->px = pl->base + pl->e_far;
    if (urand() >= p->p_aim) return;
    for (d = -p->dmax; d <= p->dmax; d++) {
        int k = min_angle(kin - d, d ? -d : kin), a = k < 0 ? -k : k, vx, c;
        if (a > 24) a = 24;
        vx = k < 0 ? -g->vel[a][0] : g->vel[a][0];
        c = trace(g, lx, vx, g->vel[a][1]);
        ds[n] = d; cs[n] = c;
        sc[n] = cell_value(g, c, few) * (1.0 - 0.04 * abs(d));   /* a small sweep is easier */
        if (sc[n] > best) { best = sc[n]; best_d = d; }
        n++;
    }
    if (best <= 0.0) return;
    /* the human picks among the good ones (score within 15 % of the best), the perfect player the best */
    for (d = 0; d < n; d++) if (sc[d] >= best * 0.85) sum += sc[d];
    pick = p->p_aim < 1.0 ? urand() * sum : -1.0;
    for (d = 0; d < n && pick >= 0.0; d++) {
        if (sc[d] < best * 0.85) continue;
        pick -= sc[d];
        if (pick < 0.0) { best_d = ds[d]; break; }
    }
    for (d = 0; d < n; d++) if (ds[d] == best_d) pl->cell = cs[d];
    pl->s = best_d / 2.0 + nrand(p->sweep_sd);
}

static Run play(const CgAssets *a, char stage, int level, int diff, unsigned seed, const Player *p, long cap)
{
    static CgGame g;
    CgOptions o;
    Run run;
    Plan pl;
    CgSound snd[CG_MAXSND];
    cg_u8 zprev[176];
    double h = 60.0, v = 0.0;
    long f, launch_at = -1, idle = 0, btn_up = -1, nohit = 0;
    int prev_phase = -1, prev_loop = 0, target = -1, i, n;
    int coin_h[CG_FALLS] = {0}, coin_go[CG_FALLS] = {0};   /* per falling bonus: its x (identity) and whether to go for it */
    cg_u8 ign[CG_FOE_N][1 + CG_XBALLS];
    memset(ign, 0, sizeof ign);
    trace_game++;
    memset(&o, 0, sizeof o);
    o.stage = stage; o.level = level; o.pic = 1; o.seed = seed; o.difficulty = (cg_u8)diff;
    cg_init(&g, a, &o);
    memset(&run, 0, sizeof run);
    memset(&pl, 0, sizeof pl);
    rs = 0x9E3779B97F4A7C15ull ^ ((unsigned long long)seed << 20) ^ ((unsigned long long)level << 8) ^
         (unsigned long long)(stage * 3 + diff) ^ (p == &PERFECT ? 0x5555ull : p == &NORMAL ? 0xAAAAull : 0);
    run.bricks0 = bricks(&g);
    memcpy(zprev, g.z + 14, 176);
    for (f = 0; f < cap; f++) {
        int play_on = g.phase == CG_PLAY && !g.game_paused, hi = TAB[g.size];
        double tx = h, tv = 0.0, gain = p->gain, vd;
        see(&g, f);
        if (play_on && g.kept) {   /* the ball waits: launch it after a while */
            pl.on = 0;
            if (launch_at < 0) launch_at = f + p->launch_lo + (long)(urand() * (p->launch_hi - p->launch_lo + 1));
            if (f == launch_at) { cg_button(&g, 1); btn_up = f + 2; }
        } else launch_at = -1;
        if (play_on && !g.kept) {
            long seen_f = f - p->react < 0 ? 0 : f - p->react;
            const Seen *s = hist[seen_f % HIST];
            long best_f = -1;
            int bb = -1, bdir = 1, bwalls = 0;
            double blx = 0.0;
            for (i = 0; i < NB; i++) {   /* the ball that lands first, as seen */
                double lx, t;
                int dir, walls;
                t = land(&s[i], &lx, &dir, &walls);
                if (t < 0) continue;
                if (best_f < 0 || seen_f + (long)t < best_f) { best_f = seen_f + (long)t; bb = i; blx = lx; bdir = dir; bwalls = walls; }
            }
            if (bb >= 0 && best_f >= f - 1) {
                /* a new plan: none yet, another ball, or the landing moved (a brick turned it) */
                if (!pl.on || pl.ball != bb || labs(best_f - pl.hit_f) > 2 || fabs(blx - pl.lx) > 6.0) {
                    double wait = p->tail > 0.0 ? -p->tail * log(1.0 - urand()) : 0.0, need;
                    pl.on = 1; pl.ball = bb; pl.hit_f = best_f; pl.lx = blx;
                    plan_aim(&g, p, &pl, blx, bdir, bwalls, &s[bb]);
                    /* the extra wait only with time to spare: the move and the sweep still fit after it */
                    need = fabs(pl.px - h) / p->vmax + p->sweep + 6;
                    if (wait > (double)(best_f - f) - need) wait = (double)(best_f - f) - need;
                    pl.go_f = wait > 0.0 ? f + (long)wait : f;
                }
            } else if (bb < 0) pl.on = 0;
            if (pl.on) {
                long t = pl.hit_f - f;
                double sw = t < p->sweep ? (t > 0 ? t : 0) : p->sweep;
                pl.px = plan_px(p, &pl, f);
                tx = pl.px - pl.s * sw;
                tv = t <= p->sweep ? pl.s : 0.0;
                if (f < pl.go_f) { tx = h; tv = 0.0; }   /* not yet: the hand stays */
            } else {   /* the balls fly up: drift under ball 1 (as seen) */
                const Seen *b = &s[0];
                if (b->on) { tx = b->x + 3 - FIELD_L - PW[g.size] / 2.0; gain = 0.08; }
            }
            {
                /* free: frames from now until the first ball can be back (as seen) */
                double free = -1.0;
                int low = lowest_row(&g), c;
                for (i = 0; i < NB; i++) {
                    double t = back_in(&s[i], low);
                    if (t >= 0 && (free < 0 || seen_f + t - f < free)) free = seen_f + t - f;
                }
                if (free < 0) free = 0;
                /* a falling bonus: go for it if the hand gets there in its catch window and back in time for the ball
                 * (its landing, or flying up anywhere: 80 px); the human goes for p_bonus of them */
                for (c = 0; c < CG_FALLS; c++) {
                    const CgFall *fl = &g.fall[c];
                    double cx, tc, tw, way, back;
                    if (fl->type == 0 || fl->dy <= 0 || fl->v > 234) { coin_h[c] = 0; continue; }
                    if (coin_h[c] != fl->h) { coin_h[c] = fl->h; coin_go[c] = urand() < p->p_bonus; }
                    if (!coin_go[c]) continue;
                    cx = CG_FALL_X(fl->h) + 8 - FIELD_L - PW[g.size] / 2.0;
                    tc = (210.0 * 64 - fl->y) / fl->dy;   /* frames until its bottom reaches the paddle (FALL_V0) */
                    tw = (234.0 * 64 - fl->y) / fl->dy;   /* ... and until it is below it (FALL_V1) */
                    way = fabs(cx - h) / p->vmax + 4;
                    if (way > tw) continue;
                    if (tc < way) tc = way;
                    back = pl.on ? fabs(pl.px - cx) / p->vmax : 80.0 / p->vmax;
                    if (free < tc + back + p->sweep + 8) continue;
                    tx = cx; tv = 0.0; gain = 0.5;
                    break;
                }
                /* the gate is open (bonus 15): through it to the next level, as a player would, unless a ball can
                 * be back before the hand is there (the gate at the right end, MousX TAB) */
                if (g.door_k == CG_DOOR_OPEN && free > (hi - h) / p->vmax + 10) { tx = hi + 4; tv = 0.0; gain = 1.0; }
            }
        }
        if (play_on && g.laser && !g.kept && f % 15 == 0 && btn_up < 0) { cg_button(&g, 1); btn_up = f + 1; run.shots++; }
        if (f == btn_up) { cg_button(&g, 0); btn_up = -1; }
        /* the hand: towards the target point at its speed, within its top speed and acceleration */
        vd = tv + (tx - h) * gain;
        if (vd > p->vmax) vd = p->vmax;
        if (vd < -p->vmax) vd = -p->vmax;
        if (vd > v + p->acc) v += p->acc; else if (vd < v - p->acc) v -= p->acc; else v = vd;
        h += v;
        if (h < 1.0) { h = 1.0; v = 0.0; }
        if (h > hi) { h = hi; v = 0.0; }   /* (at hi with the gate open: through it) */
        {
            double out = h + nrand(p->tremor_sd);
            if (out > hi) out = hi;
            if (g.door_k != CG_DOOR_OPEN && out > hi - 0.5) out = hi - 0.5;
            cg_pointer(&g, (cg_s32)((out + FIELD_L + PW[g.pad_base] / 2.0) * CG_FIX));
        }
        cg_step(&g);
        n = cg_take_sounds(&g, snd, CG_MAXSND);
        if (trace_fp) {
            char ev[64];
            fc_events(&g, snd, n, ign, ev);
            fc_line(trace_fp, &g, (unsigned long)f + 1, trace_game, ev);
        }
        if (g.phase == CG_PLAY && !g.game_paused) {   /* stretches without a paddle hit (the waiting ball ends one) */
            int hit = 0;
            for (i = 0; i < n; i++) if (snd[i].snd == CG_SND_PADDLE) hit = 1;
            if (hit || g.kept) {
                if (nohit > run.max_nohit) run.max_nohit = nohit;
                if (nohit > NOHIT_LONG) run.nohit_long += nohit;
                nohit = 0;
            } else nohit++;
        }
        for (i = 0; i < n; i++) if (snd[i].snd == CG_SND_PADDLE) {
            run.paddle_hits++;
            target = -1;
            if (pl.on && pl.cell >= 0) { run.aimed++; target = pl.cell; }
            pl.on = 0;
        }
        if (memcmp(zprev, g.z + 14, 176) != 0) {
            for (i = 0; i < 176 && target >= 0; i++) {   /* the first brick changed after an aimed bounce */
                if (zprev[i] == g.z[14 + i]) continue;
                if (abs(i / 11 - target / 11) <= 1 && abs(i % 11 - target % 11) <= 1) run.aim_hits++;
                target = -1;
            }
            memcpy(zprev, g.z + 14, 176);
            idle = 0;
        } else if (g.phase == CG_PLAY && !g.kept && !g.game_paused) {
            if (++idle > run.max_idle) run.max_idle = (int)idle;
        }
        if (g.loop_n > prev_loop) run.nudges += g.loop_n - prev_loop;
        prev_loop = g.loop_n;
        if (g.phase == CG_EXPLODE && prev_phase != CG_EXPLODE) { run.lives_lost++; target = -1; pl.on = 0; }
        prev_phase = g.phase;
        if (g.cleared) { run.result = "clear"; break; }
        if (g.phase == CG_SLIDE) { run.result = "door"; break; }
        if (g.phase == CG_GAMEOVER) { run.result = "over"; break; }
    }
    if (nohit > run.max_nohit) run.max_nohit = nohit;
    if (nohit > NOHIT_LONG) run.nohit_long += nohit;
    if (!run.result) run.result = "timeout";
    run.frames = f;
    run.bricks_left = bricks(&g);
    return run;
}

/* --human / --normal: a player's parameters, name=value,... */
static int player_args(Player *pp, const char *v, const char *opt)
{
    char buf[512], *t;
    strncpy(buf, v, sizeof buf - 1); buf[sizeof buf - 1] = 0;
    for (t = strtok(buf, ","); t; t = strtok(0, ",")) {
        char *e = strchr(t, '=');
        double x;
        if (!e) { fprintf(stderr, "levelbot: %s %s: name=value\n", opt, t); return 2; }
        *e = 0; x = atof(e + 1);
        if (!strcmp(t, "react")) {
            pp->react = (int)x;
            if (pp->react < 0 || pp->react > HIST - 2) { fprintf(stderr, "levelbot: react 0..%d\n", HIST - 2); return 2; }
        }
        else if (!strcmp(t, "vmax")) pp->vmax = x;
        else if (!strcmp(t, "acc")) pp->acc = x;
        else if (!strcmp(t, "off")) pp->off_sd = x;
        else if (!strcmp(t, "wall")) pp->wall_sd = x;
        else if (!strcmp(t, "tremor")) pp->tremor_sd = x;
        else if (!strcmp(t, "sweep")) pp->sweep_sd = x;
        else if (!strcmp(t, "aim")) pp->p_aim = x;
        else if (!strcmp(t, "lapse")) pp->lapse = x;
        else if (!strcmp(t, "lapse_sd")) pp->lapse_sd = x;
        else if (!strcmp(t, "gain")) pp->gain = x;
        else if (!strcmp(t, "launch_lo")) pp->launch_lo = (int)x;
        else if (!strcmp(t, "launch_hi")) pp->launch_hi = (int)x;
        else if (!strcmp(t, "bonus")) pp->p_bonus = x;
        else if (!strcmp(t, "late")) pp->late = (int)x;
        else if (!strcmp(t, "tail")) pp->tail = x;
        else { fprintf(stderr, "levelbot: %s: unknown %s\n", opt, t); return 2; }
    }
    if (pp->late < 0) pp->late = 0;
    if (pp->tail < 0.0) pp->tail = 0.0;
    if (pp->launch_lo < 1) pp->launch_lo = 1;
    if (pp->launch_hi < pp->launch_lo) pp->launch_hi = pp->launch_lo;
    return 0;
}

int main(int argc, char **argv)
{
    static CgAssets a;
    static cg_s32 hi[100];
    const char *stages = "ABCDEF", *bots = "hp", *diffs = "012";
    int lv0 = 1, lv1 = 32, seeds = 10, pseeds = 3, i;
    unsigned seed0 = 1;
    long cap = 30000;   /* 10 minutes of play */
    const char *s, *d, *b;
    for (i = 1; i + 1 < argc; i += 2) {
        const char *k = argv[i], *v = argv[i + 1];
        if (!strcmp(k, "--stages")) stages = v;
        else if (!strcmp(k, "--levels")) { if (sscanf(v, "%d-%d", &lv0, &lv1) < 2) lv1 = lv0; }
        else if (!strcmp(k, "--diffs")) diffs = v;
        else if (!strcmp(k, "--seeds")) seeds = atoi(v);
        else if (!strcmp(k, "--pseeds")) pseeds = atoi(v);
        else if (!strcmp(k, "--seed0")) seed0 = (unsigned)atol(v);
        else if (!strcmp(k, "--bots")) bots = v;
        else if (!strcmp(k, "--cap")) cap = atol(v);
        else if (!strcmp(k, "--trace")) {
            if (!(trace_fp = fopen(v, "w"))) { fprintf(stderr, "levelbot: cannot write %s\n", v); return 2; }
            fc_header(trace_fp);
        }
        else if (!strcmp(k, "--human")) { if (player_args(&HUMAN, v, k) != 0) return 2; }
        else if (!strcmp(k, "--normal")) { if (player_args(&NORMAL, v, k) != 0) return 2; }
        else { fprintf(stderr, "levelbot: unknown option %s\n", k); return 2; }
    }
    for (i = 0; i < CG_STAGES; i++) a.stages[i] = asset_data[STAGE_ASSET(i)];
    a.bahn = asset_data[A_BAHN]; a.enemy = asset_data[A_ENEMY]; a.hiscore = hi; a.demo = asset_data[A_DEMO];
    printf("stage,level,difficulty,seed,bot,result,frames,lives_lost,bricks0,bricks_left,max_idle,nudges,paddle_hits,"
           "aimed,aim_hits,shots,max_nohit,nohit_long\n");
    for (s = stages; *s; s++) {
        int lv, last;
        if (*s < 'A' || *s > CG_STAGE_LAST) { fprintf(stderr, "levelbot: no stage %c\n", *s); return 2; }
        last = cg_stage_levels(a.stages[*s - 'A']);   /* v2: Stage F has 16 */
        for (lv = lv0; lv <= lv1 && lv <= last; lv++)
            for (d = diffs; *d; d++)
                for (b = bots; *b; b++) {
                    const Player *p = *b == 'p' ? &PERFECT : *b == 'n' ? &NORMAL : &HUMAN;
                    int k, n = *b == 'p' ? pseeds : seeds;
                    for (k = 0; k < n; k++) {
                        unsigned sd = seed0 + (unsigned)k;
                        Run r = play(&a, *s, lv, *d - '0', sd, p, cap);
                        printf("%c,%d,%c,%u,%s,%s,%ld,%d,%d,%d,%d,%d,%d,%d,%d,%d,%ld,%ld\n", *s, lv, "ENH"[*d - '0'], sd,
                               p->name, r.result, r.frames, r.lives_lost, r.bricks0, r.bricks_left, r.max_idle, r.nudges,
                               r.paddle_hits, r.aimed, r.aim_hits, r.shots, r.max_nohit, r.nohit_long);
                        fflush(stdout);
                    }
                }
    }
    if (trace_fp) fclose(trace_fp);
    return 0;
}
