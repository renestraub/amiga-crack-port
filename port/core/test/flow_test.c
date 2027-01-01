/* Tests of the screens and the flow on the host (the former Rust tests crack-core/tests/flow.rs and flow_screens.rs,
 * the same checks): how a game ends, menu results, the hall of fame name entry and drag, the demo, the touch
 * controls, v2 without the coconut game and intro 1, and the whole flow driven like a front end.
 *   port/scripts/ctool.sh flow_test --run      (make test) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cg_flow.h"
#include "cg_crt.h"
#include "cg_data.h"
#include "cg_info.h"
#include "assets_embed.h"
#include "flow_data.h"

static int fails, checks;
static const char *cur;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d (%s): %s: ", __FILE__, __LINE__, cur, #c); \
    printf(__VA_ARGS__); printf("\n"); } } while (0)

/* v2 (2027-01-01): a power tower band used up (empty): its own colour at 5/8 brightness, every channel <= 9 (lit ones
 * have one >= 0xc) */
static int band_dark(cg_s32 c) { return ((c >> 8) & 15) <= 9 && ((c >> 4) & 15) <= 9 && (c & 15) <= 9; }

/* v2 (2026-12-31): after every step of every test, the count of the bricks that can go (CgGame.nbrk) against the field
 * itself (not while bb_state is 0: then the next brick box counts it anew, as after the tests' own writes to z) */
static long nbrk_steps;
static void nbrk_check(const CgGame *x)
{
    int i, n = 0;
    nbrk_steps++;
    if (x->bb_state == 0) return;
    for (i = 14; i < 190; i++) if (x->z[i] != 0 && (x->z[i] & 31) != 8) n++;
    if (n != x->nbrk) CHECK(n == x->nbrk, "nbrk %d, the field %d (level %d, phase %d)", x->nbrk, n, x->level_no,
                            x->phase);
}
static void step_checked(CgGame *x) { cg_step(x); nbrk_check(x); }
static void flow_step_checked(CgFlow *x) { cg_flow_step(x); nbrk_check(&x->game); }
#define cg_step(x) step_checked(x)
#define cg_flow_step(x) flow_step_checked(x)

/* ---------------------------------------------------------------- data */
static CgAssets ga;
static cg_s32 hi_scores[100];
static CgHiEntry default_list[100];
static CgFlowData fd;

static void setup(void)
{
    const cg_u8 *dl = cg_hiscore_section(asset_data[A_HISCORE], 7);
    int i;
    for (i = 0; i < 100; i++) {
        memcpy(default_list[i].name, dl + 12 * i, 8);
        default_list[i].score = (cg_s32)((cg_u32)dl[12 * i + 8] << 24 | (cg_u32)dl[12 * i + 9] << 16 | (cg_u32)dl[12 * i + 10] << 8 | dl[12 * i + 11]);
        hi_scores[i] = default_list[i].score;
    }
    flow_data_embedded(&fd);
    for (i = 0; i < CG_STAGES; i++) ga.stages[i] = fd.stages[i];
    ga.bahn = fd.bahn; ga.enemy = fd.enemy; ga.hiscore = hi_scores;
    ga.demo = fd.demo;
}

static CgOptions opts(void)   /* the defaults of the former Rust Options */
{
    CgOptions o;
    memset(&o, 0, sizeof o);
    o.stage = 'A'; o.level = 1; o.pic = 1; o.seed = 0x12345678u; o.difficulty = CG_DIFF_NORMAL;
    return o;
}

/* ---------------------------------------------------------------- the game */
static CgGame g;
/* a new game, past the fade in it starts with (16 frames) */
static void game_new(const CgOptions *o) { int i; cg_init(&g, &ga, o); for (i = 0; i < 16; i++) cg_step(&g); }

typedef struct { int f, key; } KeyAt;
static int run_until_end(const KeyAt *keys, int nkeys, cg_s32 *score, int *finished, cg_s32 *hi_level)
{
    int f, i, r;
    for (f = 0; f < 5000; f++) {
        for (i = 0; i < nkeys; i++) if (keys[i].f == f) cg_key(&g, keys[i].key);
        cg_step(&g);
        if ((r = cg_result(&g, score, finished, hi_level)) != CG_END_NONE) return r;
    }
    return -1;
}

/* v2 (René 2026-12-18): a game starts with the fade in of a level change (CG_HELL, 16 frames), then plays at once */
static void game_starts_with_a_fade_in(void)
{
    CgOptions o = opts();
    int i;
    cg_init(&g, &ga, &o);
    CHECK(g.phase == CG_HELL && g.fade_n == 16, "starts black: phase %d fade %d", g.phase, g.fade_n);
    for (i = 0; i < 15; i++) cg_step(&g);
    CHECK(g.phase == CG_HELL && g.fade_n == 1, "fading in: phase %d fade %d", g.phase, g.fade_n);
    cg_step(&g);
    CHECK(g.phase == CG_PLAY && g.fade_n == 0, "then the play: phase %d fade %d", g.phase, g.fade_n);
    o.cheat = 1;
    game_new(&o);   /* past the start: a level change fades in as before and ends in the tower's restore, not in the play */
    cg_key(&g, CG_KEY_NEXTLEVEL);
    for (i = 0; i < 2000 && g.phase != CG_HELL; i++) cg_step(&g);
    CHECK(g.phase == CG_HELL && !g.hell_play, "level change: fade in without the start flag");
}

static void game_end_results(void)
{
    CgOptions o = opts();
    cg_s32 score, hl; int fin, r;
    /* v2 (René 2026-12-23): Esc asks first: the first (in the play, after the fade in) pauses, the second ends */
    KeyAt lose[3] = {{10, CG_KEY_LOSELIFE}, {100, CG_KEY_LOSELIFE}, {200, CG_KEY_LOSELIFE}},
          quit[2] = {{30, CG_KEY_QUIT}, {32, CG_KEY_QUIT}};
    /* all lives lost: game over with HiStufe */
    game_new(&o);
    r = run_until_end(lose, 3, &score, &fin, &hl);
    CHECK(r == CG_END_OVER && hl == 1 && !fin, "end %d hi_level %d finished %d", r, (int)hl, fin);
    /* Esc: game over without HiStufe */
    game_new(&o);
    r = run_until_end(quit, 2, &score, &fin, &hl);
    CHECK(r == CG_END_OVER && score == 0 && !fin && hl <= 0, "end %d score %d hi_level %d", r, (int)score, (int)hl);
    /* cheat mode: Esc goes back to the menu */
    o.cheat = 1;
    game_new(&o);
    r = run_until_end(quit, 2, &score, &fin, &hl);
    CHECK(r == CG_END_QUIT, "end %d", r);
    /* v2 test key H in cheat mode: the score makes a place of the hall of fame, the end (Esc) goes there */
    {   KeyAt hi[3] = {{10, CG_KEY_HISCORE}, {40, CG_KEY_QUIT}, {42, CG_KEY_QUIT}};
        game_new(&o);
        r = run_until_end(hi, 3, &score, &fin, &hl);
        CHECK(r == CG_END_OVER && cg_hiscore_qualifies(default_list, score), "H: end %d score %d", r, (int)score);
        o.cheat = 0;   /* not in normal mode: the key does nothing */
        game_new(&o);
        r = run_until_end(hi, 3, &score, &fin, &hl);
        CHECK(r == CG_END_OVER && score == 0, "H without cheat: end %d score %d", r, (int)score);
    }
}

static void demo_mode_ends(void)
{
    CgOptions o = opts();
    cg_s32 score, hl; int fin, r = CG_END_NONE, i;
    o.demo = 1; o.level = 3;
    o.seed = 0xdcecf7f9u;   /* a demo that does not clear its level before the time is up (2026-12-31: the brick rows from y 7) */
    /* by itself (v2: after 120 s, one ball): DemoEnd with the level reached */
    game_new(&o);
    CHECK(g.lives == 0, "lives %d", (int)g.lives);
    for (i = 0; i < 20000; i++) {
        cg_pointer(&g, 10 * CG_FIX);   /* ignored in the demo */
        cg_step(&g);
        if ((r = cg_result(&g, &score, &fin, &hl)) != CG_END_NONE) break;
    }
    CHECK(r == CG_END_DEMO && hl >= 3, "end %d hi_level %d", r, (int)hl);
    /* a click ends it at once (fade), without a level */
    game_new(&o);
    for (i = 0; i < 50; i++) cg_step(&g);
    cg_button(&g, 1);
    r = run_until_end(0, 0, &score, &fin, &hl);
    CHECK(r == CG_END_DEMO && hl <= 0, "end %d hi_level %d", r, (int)hl);
}

static int to_play(void)
{
    int f = 0;
    while (!(g.kept && g.phase == CG_PLAY)) { cg_step(&g); if (++f >= 500) return 0; }
    return 1;
}

/* what the iOS touch mapping relies on (ios/Crack/GameView.swift): dragging = pointer moves without the button, the
 * waiting ball follows the paddle; a tap = button down + up before the next frame launches the ball */
static void waiting_ball_follows_pointer_and_tap_launches(void)
{
    CgOptions o = opts();
    int xs[4], i;
    static const int GX[4] = {80, 120, 160, 200};
    game_new(&o);
    CHECK(to_play(), "level start not reached");
    for (i = 0; i < 4; i++) {
        cg_pointer(&g, GX[i] * CG_FIX);
        cg_step(&g);
        CHECK(g.kept, "ball still waiting");
        xs[i] = g.b.x;
    }
    CHECK(xs[0] < xs[1] && xs[1] < xs[2] && xs[2] < xs[3], "ball follows the paddle: %d %d %d %d", xs[0], xs[1], xs[2], xs[3]);
    cg_button(&g, 1); cg_button(&g, 0);
    cg_step(&g); cg_step(&g);
    CHECK(!g.kept, "tap launched the ball");
}

/* v2 EASY (René 2026-12-21): the paddle pulls towards a ball that would miss it by at most 4 px (beyond the 2 px
 * reach of its ends), the hand does not move; the pull is no paddle movement (dist) and goes back afterwards. A ball
 * 2 px deeper in the paddle still counts. NORMAL: neither. */
static int pull_try(int d, int miss, int y0)
{   /* a ball falling straight down at x = the paddle's right reach + miss px, top at y0: 1 = bounced, 0 = lost */
    static const int W[6] = {36, 34, 32, 30, 28, 28};
    CgOptions o = opts();
    int f;
    o.difficulty = (cg_u8)d;
    game_new(&o);
    if (!to_play()) return -1;
    cg_pointer(&g, 100 * CG_FIX); cg_step(&g);
    cg_button(&g, 1); cg_button(&g, 0);
    for (f = 0; f < 5; f++) cg_step(&g);   /* the hand's move to x 100 out of dist */
    g.b.x = (32 + g.mous_x + W[g.size] + 1 + miss) * CG_FIX; g.b.y = y0 * CG_FIX; g.b.vx = 0; g.b.vy = g.vel[0][1];
    for (f = 0; f < 40; f++) {
        cg_step(&g);
        if (g.b.vy < 0) {
            CHECK(g.dist == 0, "%d %d: the pull bent the ball (dist %d)", d, miss, g.dist);
            return 1;
        }
        if (g.phase != CG_PLAY) return 0;
    }
    return 0;
}
static void easy_paddle_pull(void)
{
    int f;
    CHECK(pull_try(CG_DIFF_EASY, 0, 150) == 1 && pull_try(CG_DIFF_NORMAL, 0, 150) == 1, "the reach of the ends");
    CHECK(pull_try(CG_DIFF_EASY, 4, 150) == 1, "EASY: a ball 4 px past the reach is pulled for");
    CHECK(g.pull == 4 && g.hand_x == g.mous_x - 4, "pull %d, hand %d, paddle %d", g.pull, g.hand_x, g.mous_x);
    for (f = 0; f < 12 && g.pull; f++) cg_step(&g);
    CHECK(!g.pull && g.mous_x == g.hand_x, "back under the hand after %d frames: pull %d", f, g.pull);
    CHECK(pull_try(CG_DIFF_NORMAL, 1, 150) == 0, "NORMAL: no pull");
    CHECK(pull_try(CG_DIFF_EASY, 6, 150) == 0 && g.pull == 0, "EASY: a ball 6 px past is lost, no pull");
    CHECK(pull_try(CG_DIFF_EASY, -8, 182) == 1 && pull_try(CG_DIFF_NORMAL, -8, 182) == 0, "EASY: 2 px deeper still hits");
}

/* v2 (René 2026-12-21): a ball turned towards the paddle low in the field by a brick is slowed (EASY to at least 24
 * frames to the paddle line, at most to 2 px per frame; NORMAL 18 frames, 2.5 px; HARD not), not by a side wall; it
 * gets its speed back flying up */
static int slow_try(int d, int row, int wall)
{   /* a steep ball (10 deg) turned down at the bottom of brick row `row` (column 5; wall: the left wall at that
     * height instead, no bricks), the paddle far right: frames from the turn to the paddle line */
    CgOptions o = opts();
    int f, y0 = 7 + 8 * row + 8;   /* just below the brick (the rows from y 7, cg_game.c BRICK_T) */
    o.difficulty = (cg_u8)d;
    game_new(&o);
    if (!to_play()) return -1;
    cg_pointer(&g, 200 * CG_FIX); cg_step(&g);
    cg_button(&g, 1); cg_button(&g, 0);
    for (f = 0; f < 5; f++) cg_step(&g);
    g.launch_n = 0;   /* v2: without the gentle launch (launch_is_gentle) */
    for (f = 0; f < 176; f++) g.z[14 + f] = 0;
    g.z[14 + 175] = 1;   /* one far brick keeps the level */
    if (wall) { g.b.x = 32 * CG_FIX; g.b.y = y0 * CG_FIX; g.b.vx = (cg_s16)-g.vel[4][0]; g.b.vy = g.vel[4][1]; }
    else {   /* just below the brick, flying up into it */
        g.z[14 + 11 * row + 5] = 1;
        g.b.x = (32 + 16 * 5 + 5) * CG_FIX; g.b.y = y0 * CG_FIX; g.b.vx = g.vel[4][0]; g.b.vy = (cg_s16)-g.vel[4][1];
    }
    g.bb_state = 0;   /* z written directly: the brick box from the whole field */
    for (f = 1; f < 200; f++) { cg_step(&g); if (CG_BALL_Y(&g) >= 178) return f; }
    return 0;
}
static void low_ball_slowed(void)
{
    int f, e = slow_try(CG_DIFF_EASY, 15, 0), n = slow_try(CG_DIFF_NORMAL, 15, 0), h = slow_try(CG_DIFF_HARD, 15, 0);
    CHECK(e >= 21 && e <= 23, "EASY: %d frames from the lowest row (2 px per frame)", e);
    CHECK(n >= 17 && n <= 19, "NORMAL: %d frames (2.5 px per frame)", n);
    CHECK(h >= 13 && h <= 14, "HARD: %d frames (not slowed)", h);
    f = slow_try(CG_DIFF_EASY, 15, 1);
    CHECK(f >= 14 && f <= 16 && !g.b.slow, "EASY: a side wall does not slow (%d frames, slow %d)", f, g.b.slow);
    slow_try(CG_DIFF_EASY, 15, 0);
    CHECK(g.b.slow == 8, "EASY: slowed by %d eighths", g.b.slow);
    g.b.y = 120 * CG_FIX; g.b.vy = (cg_s16)-g.b.vy;   /* flying up: back to full speed, 1 eighth per frame */
    for (f = 0; f < 10 && g.b.slow; f++) cg_step(&g);
    CHECK(!g.b.slow && f == 8, "full speed after %d frames (slow %d)", f, g.b.slow);
    f = slow_try(CG_DIFF_EASY, 2, 0);
    CHECK(f >= 51 && f <= 52 && !g.b.slow, "EASY: a ball turned high is not slowed (%d frames, slow %d)", f, g.b.slow);
}

/* v2 (René 2026-12-30/31): a grazing hit does not count. A ball steeper than 10 deg (angle step < 4) meeting a brick's
 * side only reflects; from 10 deg on the brick breaks */
static int graze_try(int k, int from_left, int tt)
{   /* the ball falling at angle step k beside the brick at column 5, row 8 (screen x 112..127, y 71..78), its leading
     * side 1 px off the brick and about to cross; 1 = the brick is still there and the ball turned back */
    CgOptions o = opts();
    int f;
    o.difficulty = CG_DIFF_NORMAL;
    game_new(&o);
    if (!to_play()) return -1;
    cg_pointer(&g, 200 * CG_FIX); cg_step(&g);
    cg_button(&g, 1); cg_button(&g, 0);
    for (f = 0; f < 5; f++) cg_step(&g);
    g.launch_n = 0;   /* v2: without the gentle launch (launch_is_gentle) */
    for (f = 0; f < 176; f++) g.z[14 + f] = 0;
    g.z[14 + 175] = 1;   /* one far brick keeps the level */
    g.z[14 + 11 * 8 + 5] = (cg_u8)tt;
    g.bb_state = 0;   /* z written directly: the brick box from the whole field */
    g.b.y = 71 * CG_FIX; g.b.vy = g.vel[k][1];
    if (from_left) { g.b.x = 106 * CG_FIX + 250; g.b.vx = g.vel[k][0]; }
    else { g.b.x = 128 * CG_FIX + 5; g.b.vx = (cg_s16)-g.vel[k][0]; }
    cg_step(&g);
    return g.z[14 + 11 * 8 + 5] == tt && (from_left ? g.b.vx < 0 : g.b.vx > 0);
}
/* v2 (René 2026-12-31): the grazing test at the brick's top and bottom edge (rows from y 7, BRICK_T): the ball at angle
 * step 2 from the left, its leading side about to enter column 5 with its top at screen y `y` (flying away from the
 * brick: up above it, down below it); 1 = it turned back (the brick of row 8 is drawn at y 71..78) */
static int graze_edge(int y)
{
    CgOptions o = opts();
    int f;
    o.difficulty = CG_DIFF_NORMAL;
    game_new(&o);
    if (!to_play()) return -1;
    cg_pointer(&g, 200 * CG_FIX); cg_step(&g);
    cg_button(&g, 1); cg_button(&g, 0);
    for (f = 0; f < 5; f++) cg_step(&g);
    g.launch_n = 0;
    for (f = 0; f < 176; f++) g.z[14 + f] = 0;
    g.z[14 + 175] = 1;
    g.z[14 + 11 * 8 + 5] = 1;
    g.bb_state = 0;
    g.b.y = y * CG_FIX;
    g.b.vy = y < 71 ? (cg_s16)-g.vel[2][1] : g.vel[2][1];
    g.b.x = 106 * CG_FIX + 250; g.b.vx = g.vel[2][0];
    cg_step(&g);
    return g.b.vx < 0;
}
static void grazing_hit_does_not_count(void)
{
    int k, side;
    CHECK(graze_edge(65) == 0, "grazing: a ball 1 px above the brick passes (%d)", graze_edge(65));
    CHECK(graze_edge(66) == 1, "grazing: a ball on the brick's top row turns (%d)", graze_edge(66));
    CHECK(graze_edge(78) == 1, "grazing: a ball on the brick's bottom row turns (%d)", graze_edge(78));
    CHECK(graze_edge(79) == 0, "grazing: a ball 1 px below the brick passes (%d)", graze_edge(79));
    for (side = 0; side <= 1; side++) {
        for (k = 2; k <= 3; k++) {
            CHECK(graze_try(k, side, 1) == 1, "angle step %d, from the %s: the ball reflects, the brick stays", k,
                  side ? "left" : "right");
            CHECK(graze_try(k, side, 8) == 1 && g.fl_any == 0, "angle step %d: an indestructible brick does not flash", k);
        }
        CHECK(graze_try(4, side, 1) == 0 && g.z[14 + 11 * 8 + 5] == 0, "angle step 4, from the %s: the brick breaks",
              side ? "left" : "right");
    }
}

/* relative paddle control (iOS touch): the paddle moves by the finger's movement; overshooting the edge has no dead
 * zone on the way back */
static void relative_paddle_movement(void)
{
    CgOptions o = opts();
    int x0, x1, left;
    game_new(&o);
    to_play();
    cg_pointer_rel(&g, 0); cg_step(&g); x0 = g.mous_x;
    cg_pointer_rel(&g, 20 * CG_FIX); cg_step(&g); x1 = g.mous_x;
    CHECK(x1 > x0, "moved right: %d -> %d", x0, x1);
    cg_pointer_rel(&g, -1000 * CG_FIX); cg_step(&g); left = g.mous_x;
    cg_pointer_rel(&g, 10 * CG_FIX); cg_step(&g);
    CHECK(g.mous_x > left, "moves right again right away");
}

/* v2 item 71 (EASY): the brick marked while the ball waits is the one the launched ball hits first. For every aim angle
 * at several paddle places in several levels, also in thinned-out fields (long paths with wall bounces) and with a ball
 * held by the magnet: the mark (g.mark), then the launch and the play until the first brick changes
 * or flashes (the hit) or the ball meets the paddle line (no mark). The test moves the launched ball one sub-step per
 * frame (ball_sub 1): the same path, the hits one by one. */
static int first_hit(int hit[4])
{   /* after the launch, one sub-step per frame: the cells hit in the first sub-step that hits bricks (up to 4: the x move
     * and then the y move of the same sub-step can hit), how many; 0 = the paddle line first, -1 = nothing for 1200 */
    static cg_u8 z0[176], f0[176];
    CgSound snd[CG_MAXSND];
    int f, i, n, k;
    for (f = 0; f < 1200; f++) {
        int rub0 = g.rub.on, nh = 0;
        memcpy(z0, g.z + 14, 176); memcpy(f0, g.fl, 176);
        cg_step(&g);
        n = (int)cg_take_sounds(&g, snd, CG_MAXSND);
        if (g.phase != CG_PLAY) return 0;
        for (i = 0; i < 176; i++) {
            if (g.z[14 + i] == z0[i] && !(g.fl[i] == 149 && f0[i] != 149)) continue;   /* changed, or the indestructible flash */
            if (!rub0 && g.rub.on && i / 11 == g.rub.row && i % 11 != g.rub.hit) continue;   /* a row clear: the cell hit */
            if (nh < 4) hit[nh++] = i;
        }
        if (nh) return nh;
        for (k = 0; k < n; k++) if (snd[k].snd == CG_SND_PADDLE) return 0;
        if (CG_BALL_Y(&g) >= 178 && g.b.vy > 0) return 0;
    }
    return -1;
}
static int in4(const int *h, int n, int c) { int i; for (i = 0; i < n; i++) if (h[i] == c) return 1; return 0; }
static void easy_aim_marks_the_brick_hit(void)
{
    static const int LV[6] = {1, 4, 8, 13, 17, 22}, GX[5] = {50, 90, 125, 160, 196};
    int lv, p, k, thin, cases = 0, marked = 0, none = 0, bad = 0, two = 0, held = 0, extra = 0;
    cg_u32 r = 12345;
    for (lv = 0; lv < 6; lv++)
        for (thin = 0; thin < 3; thin++)
            for (p = 0; p < 5; p++)
                for (k = -20; k <= 20; k++) {
                    CgOptions o = opts();
                    int m0, m1, h, hit[4], i, magnet = thin == 2 && (k & 1);
                    if (k > -2 && k < 2) continue;
                    o.difficulty = CG_DIFF_EASY; o.level = LV[lv]; o.cheat = 1;
                    game_new(&o);
                    if (!to_play()) { bad++; continue; }
                    if (thin) {   /* thinned out: 1 brick in 8 (thin 2: 1 in 16) stays */
                        for (i = 0; i < 176; i++) {
                            r = r * 1664525u + 1013904223u;
                            if ((r >> 24) & (thin == 1 ? 7 : 15)) g.z[14 + i] = 0;
                        }
                        g.z[14 + 0] = 1; g.z[14 + 10] = 1;   /* (two bricks that count: the level goes on) */
                        g.bb_state = 0;
                    }
                    cg_pointer(&g, GX[p] * CG_FIX);
                    for (i = 0; i < 3; i++) cg_step(&g);
                    for (i = 0; i < 400; i++) {   /* the start's shine over (a hit indestructible brick: fl 149) */
                        int c, on = 0;
                        for (c = 0; c < 176; c++) on |= g.fl[c];
                        if (!on) break;
                        cg_step(&g);
                    }
                    if (magnet) {   /* the hold bonus catches the ball straight above the paddle, then it is aimed */
                        cg_key(&g, CG_KEY_MAGNET);
                        cg_button(&g, 1); cg_button(&g, 0); cg_step(&g);
                        g.b.x = (cg_s32)(GX[p] - 3) * CG_FIX; g.b.y = 140 * CG_FIX; g.b.vx = g.vel[3][0]; g.b.vy = g.vel[3][1];
                        cg_button(&g, 1);
                        for (i = 0; i < 40 && !g.kept; i++) cg_step(&g);
                        cg_button(&g, 0);
                        if (!g.kept || !g.held) { bad++; printf("  no catch: level %d place %d k %d\n", LV[lv], GX[p], k); continue; }
                        held++;
                    }
                    g.aim_k = (cg_s16)k; g.aim_t = 0;
                    cg_step(&g);
                    m0 = g.mark[0]; m1 = g.mark[1];
                    CHECK(g.aim_k == k && g.kept, "aim %d kept %d", g.aim_k, g.kept);
                    cg_button(&g, 1); cg_button(&g, 0);
                    cg_step(&g);   /* the release launches */
                    /* one sub-step per frame from now on: the same path (the trace and move_ball share the sub-step), the
                     * hits seen one by one; the loop breaker's time fallback out of the way (the trace leaves a turn
                     * that may come unmarked) */
                    g.ball_sub = 1; g.loop_t = 0;
                    { CgSound sn[CG_MAXSND]; cg_take_sounds(&g, sn, CG_MAXSND); }   /* (the catch's paddle sound) */
                    h = first_hit(hit);
                    cases++;
                    if (m0 >= 0) marked++; else none++;
                    if (m1 >= 0) two++;
                    /* the mark = the bricks of the first contact: all hit in that sub-step (a y move after an x move
                     * that hit may add up to two more) */
                    if (h > 0 && h > (m0 >= 0) + (m1 >= 0)) extra++;
                    if (!(h == 0 && m0 < 0) && !(h > 0 && m0 >= 0 && in4(hit, h, m0) && (m1 < 0 || in4(hit, h, m1)))) {
                        bad++;
                        if (bad < 10) printf("  level %d thin %d place %d k %d%s: mark %d %d, hit %d: %d %d\n", LV[lv], thin, GX[p], k, magnet ? " held" : "", m0, m1, h, hit[0], hit[1]);
                    }
                }
    CHECK(!bad && cases == 6 * 3 * 5 * 38 && marked > cases / 2 && none > 20 && two > 20 && held > 100 && extra < cases / 100,
          "%d cases: %d marked (%d two bricks, %d more in that sub-step), %d none, %d held, %d wrong", cases, marked, two,
          extra, none, held, bad);
}

/* v2 (René 2026-12-12): the ball never leaves (nearly) straight up: at least K_MIN = 2 angle steps (5 deg) from
 * vertical, i.e. |vx| >= vel[2][0] per sub-step (22 on EASY / NORMAL, 19 on HARD); the aim pointer jumps over the
 * middle. The flight part runs in every difficulty. */
static int steep(cg_s32 vx) { return vx > -g.vel[2][0] && vx < g.vel[2][0]; }
static void ball_never_steeper_than_5_degrees(void)
{
    CgOptions o = opts();
    cg_s32 k;
    int i, bad = 0, flying = 0, lo = 0, hi = 0, t = 0, dir = 4, end_f;
    /* the aim pointer: 200 frames of swinging (no paddle movement, so no auto launch before 750) */
    game_new(&o);
    CHECK(to_play(), "level start not reached");
    for (i = 0; i < 200; i++) {
        cg_step(&g);
        k = cg_aim(&g);
        if (k == CG_AIM_OFF) break;
        if (k > -2 && k < 2) bad++;
        if (k < 0) lo = 1; else hi = 1;
    }
    CHECK(i == 200 && !bad && lo && hi, "aim: %d frames, %d steep, left %d right %d", i, bad, lo, hi);
    /* in flight: the demo (Auto paddle, loop nudges), then a game whose paddle follows the ball while swinging
     * around it by up to 24 px at 4 px per frame (strong bends both ways); cheat = no game over */
    for (i = 0; i < 6; i++) {
        int f;
        o = opts(); o.demo = (cg_u8)(!(i & 1)); o.cheat = (cg_u8)(i & 1); o.seed = 0x2468ace1u;
        o.difficulty = (cg_u8)((i >> 1) == 0 ? CG_DIFF_NORMAL : (i >> 1) == 1 ? CG_DIFF_EASY : CG_DIFF_HARD);
        game_new(&o);
        for (f = 0; f < 20000; f++) {
            if (i & 1) {
                t += dir; if (t >= 24 || t <= -24) dir = -dir;
                cg_pointer(&g, (CG_BALL_X(&g) + 3 + t) * CG_FIX);
                if (g.kept && g.phase == CG_PLAY) { cg_button(&g, 1); cg_button(&g, 0); }
            }
            cg_step(&g);
            if (cg_result(&g, &k, &end_f, &k) != CG_END_NONE) break;   /* the demo ends after 120 s */
            if (g.phase != CG_PLAY || g.kept) continue;
            flying++;
            if (steep(g.b.vx) || (g.xballs && steep(g.xb[0].vx))) bad++;
        }
    }
    CHECK(flying > 30000 && !bad, "in flight: %d frames, %d steep", flying, bad);
}

/* v2 (René 2026-12-22): the demo paddle steers the angle: no run of steep (within 15 deg of vertical) or flat (35 deg
 * or less from horizontal) paddle bounces, the angles vary (a changing target: at least 8 angles, none in more than a
 * quarter of the bounces; holding still, 300 of 335 left at the launch angle), the paddle moves smoothly (at most
 * 5 px per frame, its speed changing by at most 2 px from frame to frame; René 2026-12-23: a jump back under the ball
 * in the hit frame looked jumpy), and it still never misses the ball. René 2026-12-23: the demo plays the demo level,
 * ends after 120 s (René 2026-12-24: 6000 frames, a cleared level ends it earlier) and goes for the enlarge
 * bonus (2026-12-23: 31 of 38 caught; by luck alone 82 of 138 in longer runs) */
static int angle_k(cg_s32 vx)
{
    int k = 0;
    if (vx < 0) vx = -vx;
    while (k < 24 && g.vel[k][0] < vx) k++;
    return k;
}
static void demo_steers_the_angle(void)
{
    CgOptions o;
    cg_s32 k, pvy;
    int i, f, n = 0, steep_n = 0, flat_n = 0, run = 0, max_run = 0, lost = 0, ph, end_f, a, hist[25] = {0}, used = 0,
        most = 0, m1 = 0, m2 = 0, step = 0, pstep = 0, jerk = 0, flying = 0, pk = 1, ended = 0, longest = 0, caught = 0,
        missed = 0, q, pt[2], pv[2], diff_bad = 0, cleared = 0;
    for (i = 0; i < 15; i++) {   /* 5 seeds asking for each difficulty (the demo: always NORMAL); a demo ends after
                                  * 120 s, or before when it clears its level (then the fanfare and the fade may end
                                  * it a little after 120 s: not counted in longest) */
        o = opts(); o.demo = 1; o.seed = 0x13579bdfu + (cg_u32)i * 0x9e3779b9u;
        o.difficulty = (cg_u8)(i % 3 == 0 ? CG_DIFF_NORMAL : i % 3 == 1 ? CG_DIFF_EASY : CG_DIFF_HARD);
        game_new(&o);
        if (g.opt.difficulty != CG_DIFF_NORMAL || g.enemies || g.ball_sub != CG_BALL_SUB) diff_bad++;
        ph = g.phase; pvy = 0; run = 0; m1 = g.mous_x; pstep = 0; pt[0] = pt[1] = 0; pv[0] = pv[1] = 0;
        for (f = 0; f < 20000; f++) {
            cg_step(&g);
            if (g.phase == CG_PLAY && !g.kept && ph == CG_PLAY && !pk) {   /* smooth: paddle px per frame and its change */
                step = g.mous_x - m1; flying++;
                if (step < 0 ? -step > m2 : step > m2) m2 = step < 0 ? -step : step;
                if (step - pstep > jerk || pstep - step > jerk) jerk = step > pstep ? step - pstep : pstep - step;
                pstep = step;
            } else pstep = 0;
            m1 = g.mous_x; pk = g.kept;
            if (cg_result(&g, &k, &end_f, &k) != CG_END_NONE) {
                ended++;
                if (g.by_lives == 0) cleared++;
                else if (f > longest) longest = f;
                break;
            }
            if (ph == CG_PLAY && g.phase == CG_EXPLODE && CG_BALL_Y(&g) > 185) lost++;
            for (q = 0; q < CG_FALLS; q++) {   /* an enlarge bonus gone: caught in the catch rows, else fallen through */
                if (pt[q] == 11 && g.fall[q].type != 11) { if (pv[q] <= 236) caught++; else missed++; }
                pt[q] = g.fall[q].type; pv[q] = g.fall[q].v;
            }   /* below the paddle: missed */
            ph = g.phase;
            if (g.phase == CG_PLAY && !g.kept && pvy > 0 && g.b.vy < 0 && CG_BALL_Y(&g) >= 170) {   /* a paddle bounce */
                a = angle_k(g.b.vx);
                n++; hist[a]++;
                if (a <= 6) steep_n++;
                if (a >= 22) flat_n++;
                if (a <= 6 || a >= 22) { run++; if (run > max_run) max_run = run; } else run = 0;
            }
            pvy = g.b.vy;
        }
    }
    for (a = 0; a < 25; a++) { if (hist[a]) used++; if (hist[a] > most) most = hist[a]; }
    CHECK(n > 200 && max_run <= 2 && !lost, "demo: %d bounces, %d steep, %d flat, run %d, %d balls lost", n, steep_n,
          flat_n, max_run, lost);
    CHECK(used >= 8 && most * 4 <= n, "demo angles: %d used, the most frequent %d of %d bounces", used, most, n);
    CHECK(ended == 15 && cleared < 15 && longest > 6000 - 100 && longest <= 6000,
          "demo end: %d of 15 runs ended (%d by a level clear), the longest by time after %d frames", ended, cleared, longest);
    /* (v2, the gentle launch: 31 / 11 here, was 37 / 8; 45 runs: 93 / 35, was 107 / 27, the demo games shifted) */
    CHECK(caught > 20 && caught > 2 * missed, "demo enlarge bonus: %d caught, %d fallen through", caught, missed);
    CHECK(flying > 10000 && m2 <= 5 && jerk <= 2, "demo paddle: %d frames, at most %d px per frame, speed change %d px",
          flying, m2, jerk);
    CHECK(!diff_bad, "demo difficulty: %d of 15 runs not NORMAL", diff_bad);
}

/* v2 (Amiga frame time): the HUD's hall-of-fame place is stepped up from the last one while the score rises, searched
 * from place 1 only when it falls (a continue): the same place as a full search, at every list score -1 / = / +1
 * (ties included), above place 1, then after a drop to 0 and in big jumps */
static void hiscore_place_steps_up(void)
{
    CgOptions o = opts();
    cg_s32 sc[400];
    int i, j, n = 0, d2, bad = 0, changes = 0;
    cg_s32 pplace = -1;
    for (i = 99; i >= 0; i--) for (j = -1; j <= 1; j++) sc[n++] = hi_scores[i] + j;
    sc[n++] = hi_scores[0] + 1000;
    sc[n++] = 0;
    for (i = 99; i >= 0; i -= 17) sc[n++] = hi_scores[i] + 1;
    game_new(&o);
    for (i = 0; i < n; i++) {
        if (sc[i] < 0) continue;
        g.score = sc[i];
        cg_step(&g);
        for (d2 = 1; d2 <= 100 && g.hi[d2 - 1] > g.score; d2++) {}
        if (g.place != (d2 > 100 ? 0 : d2)) { bad++; if (bad < 4) printf("score %d: place %d, search %d\n", (int)g.score, (int)g.place, d2 > 100 ? 0 : d2); }
        if (g.place != pplace) { changes++; pplace = g.place; }
    }
    CHECK(!bad && changes > 50, "hall-of-fame place: %d of %d scores differ from a full search (%d place changes)", bad, n,
          changes);
}

/* v2 items 37 / 38: one glint at a time over the bonus bricks, in turn; every brick once in CG_GLINT_PERIOD frames, at most one glint
 * per CG_GLINT_MIN frames; bricks that go away do not make the others wait longer */
static int gl_at[64], gl_cell[64], gl_starts;
static void glint_run(int frames)      /* the starts of the glints (frame, cell); the ball stays on the paddle */
{
    static int f;
    int i, n, start;
    gl_starts = 0;
    for (; frames; frames--, f++) {
        int k0 = g.glint_k;
        g.kept = 1; g.held = 0; g.stc = 0;
        cg_step(&g);
        for (i = n = 0; i < 176; i++) if (g.fkeep[i]) {
            n++;
            CHECK(g.fkeep[i] <= CG_GLINT_N && CG_IS_BONUS(g.z[14 + i] & 31), "cell %d: step %d on type %d", i, g.fkeep[i], g.z[14 + i] & 31);
            start = !k0 && g.glint_k == 1;
            if (start && gl_starts < 64) { gl_cell[gl_starts] = i; gl_at[gl_starts++] = f; }
        }
        CHECK(n <= 1, "%d glints at once", n);
    }
}
static int glint_wait(int n)           /* the longest time between two glints of one brick, from glint n on */
{
    int i, j, w = 0;
    for (i = n; i < gl_starts; i++)
        for (j = i - 1; j >= 0; j--) if (gl_cell[j] == gl_cell[i]) { if (gl_at[i] - gl_at[j] > w) w = gl_at[i] - gl_at[j]; break; }
    return w;
}
static int glint_level(int bricks)     /* a level with this many bonus bricks in the top rows (the ball is not there) */
{
    CgOptions o = opts();
    static cg_u8 lv[190];              /* a copy of level 1: the assets are read only */
    const cg_u8 *stage = ga.stages[0];
    int i, ok;
    for (i = 0; i < 190; i++) lv[i] = i >= 14 && CG_IS_BONUS(stage[i] & 31) ? 1 : stage[i];
    ga.stages[0] = lv;
    for (i = 0; i < bricks; i++) lv[14 + 2 * i] = (cg_u8)(9 + i % 9);
    game_new(&o);
    ok = to_play();
    ga.stages[0] = stage;
    CHECK(ok && g.glint_n == bricks, "%d bonus bricks, play %d", g.glint_n, ok);
    return ok;
}
static void bonus_bricks_glint_in_turn(void)
{
    static const int N[6] = {1, 2, 3, 7, 10, 15};
    int k, i;
    for (k = 0; k < 6; k++) {          /* steady: the period for every brick, longer with more than 10 */
        int want = N[k] > 10 ? N[k] * CG_GLINT_MIN : CG_GLINT_PERIOD, gap = want / N[k], w;
        glint_level(N[k]);
        glint_run(2 * want + 200);
        w = glint_wait(0);
        CHECK(gl_starts >= 2 * N[k] && w >= want - 4 && w <= want + 4, "%d bricks: %d glints, every brick each %d frames", N[k], gl_starts, w);
        for (i = 1; i < gl_starts; i++) CHECK(gl_at[i] - gl_at[i - 1] >= gap - 2 && gl_at[i] - gl_at[i - 1] <= gap + 2, "%d bricks: gap %d", N[k], gl_at[i] - gl_at[i - 1]);
    }
    for (k = 0; k < 10; k++) {         /* 10 bricks, at some moment 8 of them go at once: nobody waits longer, then evenly spread */
        glint_level(10);
        glint_run(480 + 47 * k);
        for (i = 0; i < 176; i++) if (i != 2 * k && i != 2 * ((k * 3 + 1) % 10) && CG_IS_BONUS(g.z[14 + i] & 31)) g.z[14 + i] = 0;
        g.bb_state = 0;   /* z written directly: the brick box (and its count) from the whole field */
        {   int n0 = gl_starts, a0[64], c0[64], m = 0, w;
            for (i = 0; i < n0; i++) { a0[i] = gl_at[i]; c0[i] = gl_cell[i]; }
            glint_run(2000);
            for (i = 0; i < gl_starts; i++) {   /* the first glints after it against the last ones before it */
                int j;
                for (j = 0; j < i; j++) if (gl_cell[j] == gl_cell[i]) break;
                if (j < i) continue;
                for (j = n0 - 1; j >= 0; j--) if (c0[j] == gl_cell[i]) { if (gl_at[i] - a0[j] > m) m = gl_at[i] - a0[j]; break; }
            }
            w = glint_wait(0);
            CHECK(m <= CG_GLINT_PERIOD + CG_GLINT_MIN && w <= CG_GLINT_PERIOD + 4, "case %d: first wait %d, then %d", k, m, w);
            i = gl_at[gl_starts - 1] - gl_at[gl_starts - 2];
            CHECK(g.glint_n == 2 && i >= 246 && i <= 254, "case %d: %d bricks, gap %d at the end", k, g.glint_n, i);
        }
    }
    glint_level(3);                    /* a brick is hit during its glint; then all are gone */
    for (i = 0; i < 200 && !g.glint_k; i++) glint_run(1);
    k = g.glint_c[g.glint_i];
    g.z[14 + k] = 0;
    g.bb_state = 0;   /* z written directly: the brick box (and its count) from the whole field */
    glint_run(1);
    CHECK(!g.glint_k && !g.fkeep[k] && g.glint_n == 2, "the glint ends with its brick: step %d, %d left", g.glint_k, g.glint_n);
    for (i = 0; i < 176; i++) if (CG_IS_BONUS(g.z[14 + i] & 31)) g.z[14 + i] = 0;
    g.bb_state = 0;   /* z written directly: the brick box (and its count) from the whole field */
    glint_run(600);
    CHECK(gl_starts == 0 && g.glint_n == 0, "no brick: %d glints, %d in the list", gl_starts, g.glint_n);
}

/* v2 (René 2026-12-13): the menu's DIFFICULTY. EASY: paddle size 2 (32 px, the enlarge bonus still wider), ball
 * 3.0 px per frame (René 2026-12-13: 2.55 was too easy), auto launch after 10 s, no enemies; NORMAL: size 3 (30 px), 3.0 px, 5 s, no enemies; HARD: size 4,
 * 3.4 px, 5 s, enemies. Speed: the ball's path over the first 10 frames after the launch (upward from the paddle,
 * below the lowest bricks: no reflection). */
/* v2: the falling bonus is caught wherever it touches the paddle (16 px wide at screen x CG_FALL_X, 3 px tolerance),
 * from the first touch, also by a paddle passing over it */
static void put_fall(int i, int type, int fh, int fv)   /* coin i there, standing still */
{
    CgFall *f = &g.fall[i];
    f->type = (cg_s16)type; f->h = (cg_s16)fh; f->v = (cg_s16)fv; f->y = (cg_s16)(fv * 64); f->dy = 0; f->t = 0;
}
static int fall_at(int type, int fh, int fv)   /* one step with the bonus moving to fv; 1 = caught */
{
    put_fall(0, type, fh, fv - 2);
    g.fall[0].dy = 2 * 64;
    cg_step(&g);
    return !g.fall[0].type;
}
static void bonus_caught_where_it_touches(void)
{
    static const int W[3] = {32, 30, 28};
    int d, fh, fv, m, i, score, want, n, bad;
    for (d = CG_DIFF_EASY; d <= CG_DIFF_HARD; d++) {
        CgOptions o = opts();
        o.difficulty = (cg_u8)d;
        game_new(&o);
        CHECK(to_play(), "%d: level start not reached", d);
        cg_pointer(&g, 120 * CG_FIX); cg_button(&g, 1); cg_button(&g, 0);
        for (i = 0; i < 6; i++) cg_step(&g);
        CHECK(!g.kept, "%d: ball launched", d);
        m = 32 + g.mous_x;
        for (n = bad = 0, fh = 81; fh <= 161; fh++) {
            CgGame save = g;
            int x = CG_FALL_X(fh);
            want = x + 15 >= m - 3 && x <= m + W[d] - 1 + 3;
            if (fall_at(10, fh, 220) != want) bad++;
            n += want;
            g = save;
        }
        CHECK(!bad && n > 15, "%d: %d of 81 places wrong, %d catches", d, bad, n);
        for (bad = 0, fv = 200; fv <= 238; fv += 2) {   /* the height: first touch at 210 (bottom row 181) */
            CgGame save = g;
            if (fall_at(10, (m + 8 + 129) / 2, fv) != (fv >= 210 && fv <= 234)) bad++;
            g = save;
        }
        CHECK(!bad, "%d: %d heights wrong", d, bad);
    }
    {   /* a fast paddle passes over the bonus within one frame */
        CgGame save = g;
        int x0, x1;
        cg_pointer(&g, 60 * CG_FIX); cg_step(&g); cg_step(&g);   /* from the left side: room to pass it */
        x0 = 32 + g.mous_x;
        fh = (x0 + 50 + 129) / 2;
        cg_pointer_rel(&g, 110 * CG_FIX);
        i = fall_at(10, fh, 220);
        x1 = 32 + g.mous_x;
        CHECK(x1 > CG_FALL_X(fh) + 15 + 3, "the paddle is past the bonus: %d -> %d", x0, x1);
        CHECK(i, "caught by the passing paddle");
        g = save;
    }
    {   /* no use for it: caught all the same, only the score changes */
        fh = (m + 8 + 129) / 2;
        for (i = 0; i < CG_XBALLS; i++) { g.xb[i].x = g.b.x; g.xb[i].y = g.b.y; g.xb[i].vx = (cg_s16)-g.b.vx; g.xb[i].vy = g.b.vy; }
        g.xballs = CG_XBALLS; g.laser = 1; score = g.score;
        CHECK(fall_at(16, fh, 220) && g.xballs == CG_XBALLS && g.laser && g.score == score + 10, "16 with three balls in play");
        CHECK(fall_at(17, fh, 220) && g.xballs == CG_XBALLS && g.laser, "17 with three balls in play");
    }
}
/* v2 (René 2026-12-23): the brown bricks' shine at a level start runs as a wave: every one shines, at most 8 at a time
 * (the Amiga drew level 15's 33 at once too late, most never showed) */
static void shine_runs_as_a_wave(void)
{
    CgOptions o = opts();
    int f, i, n, most = 0, brown = 0, missing = 0;
    static int seen[176];
    o.level = 22;   /* Stage A level 22: 43 brown bricks */
    game_new(&o);
    CHECK(to_play(), "level start not reached");
    memset(seen, 0, sizeof seen);
    for (f = 0; f < 120; f++) {
        for (n = 0, i = 0; i < 176; i++) if (g.fl[i] >= 149 && g.fl[i] <= 156) { n++; seen[i] = 1; }
        if (n > most) most = n;
        cg_step(&g);
    }
    for (i = 0; i < 176; i++) if ((g.z[14 + i] & 15) == 8) { brown++; if (!seen[i]) missing++; }
    CHECK(brown > 30 && most <= 8 && !missing, "%d brown bricks: at most %d at a time, %d never shone", brown, most, missing);
}
/* v2 (René 2026-12-23): the laser keeps the paddle's width on every difficulty; with the button held it fires a shot
 * every CG_SHOT_GAP frames, several in flight at once (oldest highest, at least the gap apart), + CG_LASER_SHOT
 * heat each (EASY: none); the shots hit bricks; it ends the magnet, a multi-ball bonus keeps it */
static void laser_fires_several_shots(void)
{
    int d, f, i, fh, most, fired, hits, bad;
    for (d = CG_DIFF_EASY; d <= CG_DIFF_HARD; d++) {
        CgOptions o = opts();
        cg_s32 z0;
        o.difficulty = (cg_u8)d;
        game_new(&o);
        CHECK(to_play(), "%d: level start not reached", d);
        for (i = 2 * 11; i < 176; i++) g.z[14 + i] = 0;   /* only the top two rows: the shots fly far (as test level laser) */
        g.bb_state = 0;   /* z written directly: the brick box (and its count) from the whole field */
        cg_pointer(&g, 120 * CG_FIX); cg_button(&g, 1); cg_button(&g, 0);
        for (i = 0; i < 6; i++) cg_step(&g);
        CHECK(!g.kept, "%d: ball launched", d);
        fh = (32 + g.mous_x + 8 + 129) / 2;
        g.hold = 1;
        CHECK(fall_at(9, fh, 220) && g.laser && !g.hold, "%d: the laser on, the magnet off", d);
        CHECK((d == CG_DIFF_EASY) == !g.las_n, "%d: the laser's timer %d (EASY: none)", d, g.las_n);
        CHECK(g.size == g.pad_base, "%d: the paddle keeps its size (%d, not %d)", d, g.size, g.pad_base);
        cg_button(&g, 1);
        for (z0 = 0, i = 0; i < 176; i++) z0 += (g.z[14 + i] & 31) != 0;
        for (most = fired = bad = 0, f = 0; f < 120; f++) {
            int t0 = g.shot_t;
            cg_s32 p0 = g.las_heat;
            cg_pointer(&g, (40 + (f & 63) * 2) * CG_FIX);   /* sweep: shots under different columns */
            if (g.b.y > 150 * CG_FIX && g.b.vy > 0) g.b.vy = (cg_s16)-g.b.vy;   /* the ball stays in the air */
            cg_step(&g);
            if (g.shot_t == 0) {
                fired++;
                if (t0 < CG_SHOT_GAP - 1 || g.las_heat != (d == CG_DIFF_EASY ? 0 : p0 + CG_LASER_SHOT)) bad++;
            }
            if (g.shot_n > most) most = g.shot_n;
            for (i = 1; i < g.shot_n; i++) if (g.shot[i].v - g.shot[i - 1].v < 6 * CG_SHOT_GAP - 6) bad++;
            CHECK(g.size == g.pad_base, "%d: the size stays (frame %d)", d, f);
        }
        for (hits = 0, i = 0; i < 176; i++) hits += (g.z[14 + i] & 31) != 0;
        hits = z0 - hits;
        CHECK(!bad && most == CG_SHOTS && fired >= 120 / CG_SHOT_GAP - 1, "%d: %d shots, up to %d in flight, %d wrong", d, fired, most, bad);
        CHECK(hits > 0, "%d: shots destroyed bricks (%d)", d, hits);
        CHECK(cg_aim(&g) == CG_AIM_OFF, "%d: no aim pointer", d);
        cg_button(&g, 0);
        {   /* the top row: a shot reaches row 0 (René 2026-12-24: from v 226 the original's drop at 54 skipped it);
             * one shot under columns 4 / 5 (h 120), only row 0 filled, the ball parked mid-field (no speed) */
            int left = 0;
            cg_s16 bvx = g.b.vx, bvy = g.b.vy;
            cg_s32 by = g.b.y;
            g.b.y = 150 * CG_FIX; g.b.vx = 0; g.b.vy = 0;
            for (i = 0; i < 176; i++) g.z[14 + i] = 0;
            for (i = 0; i < 11; i++) g.z[14 + i] = 3;
            g.bb_state = 0;   /* z written directly: the brick box (and its count) from the whole field */
            g.shot_n = 1; g.shot[0].v = 226; g.shot[0].h = 120;
            for (f = 0; f < 40 && g.shot_n; f++) cg_step(&g);
            for (i = 0; i < 11; i++) left += (g.z[14 + i] & 31) != 0;
            CHECK(!g.shot_n && left == 10, "%d: a shot destroys a brick of the top row (%d left)", d, left);
            /* the paddle at its right stop, the button held: the top row's right columns go (column 0 keeps the level) */
            for (i = 0; i < 11; i++) g.z[14 + i] = 0;
            g.z[14] = 4; g.z[14 + 8] = 4; g.z[14 + 9] = 4; g.z[14 + 10] = 4;
            g.bb_state = 0;   /* z written directly: the brick box (and its count) from the whole field */
            cg_pointer(&g, 400 * CG_FIX);
            cg_button(&g, 1);
            for (f = 0; f < 100; f++) cg_step(&g);
            cg_button(&g, 0);
            for (f = 0; f < 40; f++) cg_step(&g);
            CHECK(g.laser && g.z[14] && !g.z[14 + 9] && !g.z[14 + 10], "%d: from the right stop the shots clear the top row's columns 9 / 10 (%d %d)",
                  d, g.z[14 + 9], g.z[14 + 10]);
            {   /* René 2027-01-01: fired nonstop the laser keeps the full rate for 10 s (temperature CG_LASER_KNEE), then
                 * the gap grows step by step (never shrinks, no stop) to about 1.5 s at 255; the paddle does not blow
                 * up; on NORMAL / HARD it ends with its timer (the tower shows it, the gong), on EASY it never heats and
                 * never ends, the tower stays full. Released, it cools from 255 to 0 in 500 frames */
                int lives = g.lives, top = 0, last = -1, gap0 = 0, gapn = 0, worse = 0, end = -1, first_slow = -1,
                    lit = 0, booms = 0, k;
                g.las_heat = 0;
                if (d != CG_DIFF_EASY) { g.las_n = 1; g.las_f = 1200; }   /* the last tower step: 24 s left */
                cg_button(&g, 1);
                for (f = 0; f < 1300; f++) {
                    CgSound sv[CG_MAXSND];
                    int ns;
                    cg_step(&g);
                    ns = (int)cg_take_sounds(&g, sv, CG_MAXSND);
                    for (k = 0; k < ns; k++) if (sv[k].snd == CG_SND_CLOCK && sv[k].offset > 2800) booms++;
                    if (g.shot_t == 0) {
                        if (last >= 0) {
                            if (!gap0) gap0 = f - last;
                            if (f - last < gapn || f - last > CG_LASER_GAP_MAX) worse++;   /* it only slows down */
                            gapn = f - last;
                            if (first_slow < 0 && gapn > CG_SHOT_GAP) first_slow = f;
                        }
                        last = f;
                    }
                    if (g.las_heat > top) top = g.las_heat;
                    if (end < 0 && !g.laser) end = f;
                    if (g.power) bad++;
                    if (g.laser) for (k = 1; k < 24; k++) lit += band_dark(g.pw_col[k]) == 0;
                }
                cg_button(&g, 0);
                CHECK(g.phase == CG_PLAY && g.lives == lives && !bad, "%d: lives %d -> %d, power not 0 in %d frames", d, lives, g.lives, bad);
                if (d == CG_DIFF_EASY) {
                    CHECK(g.laser && top == 0 && gapn == CG_SHOT_GAP && !worse && !lit && !booms,
                          "%d: EASY: on, heat %d, gap %d, %d lit bands (the tower stays empty), %d gongs", d, top, gapn, lit, booms);
                } else {
                    CHECK(gap0 == CG_SHOT_GAP && first_slow >= 490 && first_slow <= 520 && !worse,
                          "%d: full rate for about 10 s (gap %d first, slower from frame %d, %d gaps wrong)", d, gap0, first_slow, worse);
                    CHECK(top == CG_LASER_MAX && gapn >= CG_LASER_GAP_MAX - 5,
                          "%d: the laser reaches 255 (heat %d), the gap about 1.5 s (%d)", d, top, gapn);
                    CHECK(end >= 1195 && end <= 1201 && !g.laser && lit && booms == 1,
                          "%d: then the laser ends with its timer (frame %d, last shot %d, %d gongs)", d, end, last, booms);
                }
                /* released right after a shot at 255: the gap (CG_LASER_GAP_MAX) first, then it cools to 0 in 10 s */
                g.las_heat = CG_LASER_MAX; g.shot_t = 0;
                for (f = 0; f < CG_LASER_GAP_MAX - 1; f++) cg_step(&g);
                k = g.las_heat;
                for (f = 0; f < 490; f++) cg_step(&g);
                top = g.las_heat;
                for (f = 0; f < 10; f++) cg_step(&g);
                CHECK(k == CG_LASER_MAX && top > 0 && g.las_heat == 0, "%d: cooled from 255: %d after the gap, %d 490 frames later, %d after 500",
                      d, k, top, g.las_heat);
                g.laser = 1;   /* on for the checks below */
            }
            g.b.y = by; g.b.vx = bvx; g.b.vy = bvy;
        }
        g.xballs = 0;
        fh = (32 + g.mous_x + 8 + 129) / 2;
        CHECK(fall_at(17, fh, 220) && g.xballs == 1 && g.laser, "%d: a multi-ball bonus keeps the laser", d);
        CHECK(fall_at(11, fh, 220) && !g.laser, "%d: another bonus ends it", d);
    }
}
/* ---------------------------------------------------------------- v2 enemies (docs/ENEMIES_V2.md, René 2026-12-26)
 * The types and paths in the order of tools/assets/enemies.json */
enum { FOE_BAT, FOE_BOULDER, FOE_HAWK, FOE_WISP, FOE_BEETLE };
enum { PATH_EIGHT, PATH_ZIGZAG, PATH_SWIRL, PATH_SHADOW, PATH_GUARD, PATH_SWOOP, PATH_DRIFT, PATH_BUILD, PATH_LOOP, PATH_HELP };
/* a game on difficulty d, the ball launched and flying, no enemy yet (the next one far away) */
static void foe_game(int d)
{
    CgOptions o = opts();
    int i;
    o.difficulty = (cg_u8)d; o.cheat = 1;
    game_new(&o);
    to_play();
    cg_pointer(&g, 120 * CG_FIX); cg_button(&g, 1); cg_button(&g, 0);
    for (i = 0; i < 6; i++) cg_step(&g);
    g.foe_wait = 30000;
}
/* enemy slot 0: type t hovering at (x, y) screen px (the path "loop": its HOVER, long) */
static CgFoe *foe_put(int t, int x, int y)
{
    CgFoe *f = &g.foe[0];
    memset(f, 0, sizeof *f);
    f->on = CG_FOE_FLY; f->type = (cg_u8)t; f->path = PATH_LOOP; f->seg = 0;
    f->hp = (cg_u8)(cg_foe_type(&g, t)[9]);
    f->x = (cg_s16)(x * 16); f->y = (cg_s16)(y * 16); f->tx = f->x; f->ty = f->y; f->left = 30000;
    return f;
}
/* ball 1 at screen px (x, y) (its top left), angle index k (-24..24) of the difficulty's table, up or down */
static void ball_at(int x, int y, int k, int up)
{
    g.b.x = x * CG_FIX; g.b.y = y * CG_FIX; g.b.slow = 0; g.b.acc = 0; g.xballs = 0;
    g.b.vx = (cg_s16)(k * 9); g.b.vy = (cg_s16)(up ? -200 : 200);   /* set exactly below */
    {
        static const cg_s16 V[25][2] = {
            {0, 256}, {11, 256}, {22, 255}, {33, 254}, {44, 252}, {55, 250}, {66, 247}, {77, 244}, {88, 241}, {98, 237},
            {108, 232}, {118, 227}, {128, 222}, {138, 216}, {147, 210}, {156, 203}, {165, 196}, {173, 189}, {181, 181},
            {189, 173}, {196, 165}, {203, 156}, {210, 147}, {216, 138}, {222, 128}};
        int a = k < 0 ? -k : k;
        g.b.vx = (cg_s16)(k < 0 ? -V[a][0] : V[a][0]); g.b.vy = (cg_s16)(up ? -V[a][1] : V[a][1]);
    }
}
/* frames until enemy f is hit (its hit points drop or it breaks), at most n; -1 = not hit */
static int foe_wait_hit(CgFoe *f, int n)
{
    int i, hp = f->hp;
    for (i = 0; i < n; i++) {
        cg_step(&g);
        if (f->hp != hp || f->on == CG_FOE_BREAK) return i;
    }
    return -1;
}
/* rule 3 (never down) and rule 2 (the same hit, the same bounce): a boulder at (120, 90) hit from every side at many
 * angles (NORMAL, the 3.0 px table); after every hit the ball flies up, and a hit played twice bounces the same */
static void foe_bounce_never_down(void)
{
    int dx, k, up, hits = 0, down = 0, differ = 0;
    foe_game(CG_DIFF_NORMAL);
    for (up = 0; up < 2; up++)
        for (dx = -24; dx <= 24; dx += 4)
            for (k = -20; k <= 20; k += 5) {
                cg_s16 vx[2], vy[2];
                int run, hit = 0;
                for (run = 0; run < 2; run++) {
                    CgFoe *f;
                    foe_game(CG_DIFF_NORMAL);
                    f = foe_put(FOE_BOULDER, 120, 90);
                    /* the ball 30 px above or below the boulder, moving towards it, offset dx */
                    ball_at(117 + dx - k * 30 / 20, up ? 118 : 56, k, up);
                    hit = foe_wait_hit(f, 40) >= 0;
                    vx[run] = g.b.vx; vy[run] = g.b.vy;
                }
                if (!hit) continue;
                hits++;
                if (vy[0] >= 0) down++;
                if (vx[0] != vx[1] || vy[0] != vy[1]) differ++;
            }
    CHECK(hits > 60, "hits %d", hits);
    CHECK(down == 0, "%d of %d hits sent the ball down", down, hits);
    CHECK(differ == 0, "%d of %d hits bounced differently the second time", differ, hits);
}
/* rule 4: below the line an enemy is a ghost (no hit); hit points and points: a boulder takes 3 hits, +50 each (shown
 * 500), the third breaks it (+250 instead); a bat breaks at the first; the laser hits them too */
static void foe_hits_and_points(void)
{
    CgFoe *f;
    cg_s32 s0;
    int i;
    foe_game(CG_DIFF_HARD);
    f = foe_put(FOE_BOULDER, 120, 140);   /* centre below 134 */
    ball_at(117, 168, 0, 1);
    g.b.vx = 11;
    CHECK(foe_wait_hit(f, 40) < 0 && f->hp == 3, "a ghost below the line was hit (hp %d)", f->hp);
    foe_game(CG_DIFF_HARD);
    f = foe_put(FOE_BOULDER, 120, 90);
    for (i = 0; i < 3; i++) {
        s0 = g.score;
        ball_at(117, 118, 2, 1);
        f->ign[0] = 0;
        CHECK(foe_wait_hit(f, 40) >= 0, "hit %d", i + 1);
        CHECK(g.score - s0 == (i < 2 ? 50 : 250), "hit %d: +%d", i + 1, (int)(g.score - s0));
    }
    CHECK(f->on == CG_FOE_BREAK && f->hp == 0, "the third hit breaks it (on %d hp %d)", f->on, f->hp);
    for (i = 0; i < 20; i++) cg_step(&g);
    CHECK(f->on == CG_FOE_OFF, "gone after the break (on %d)", f->on);
    foe_game(CG_DIFF_HARD);
    f = foe_put(FOE_BAT, 120, 90);
    s0 = g.score;
    ball_at(117, 118, 2, 1);
    CHECK(foe_wait_hit(f, 40) >= 0 && f->on == CG_FOE_BREAK && g.score - s0 == 250, "the bat breaks at the first hit");
    /* the laser: a shot under the boulder's centre */
    foe_game(CG_DIFF_HARD);
    f = foe_put(FOE_BOULDER, 120, 90);
    g.b.y = 30 * CG_FIX; g.b.vx = 0;
    g.shot_n = 1; g.shot[0].v = 200; g.shot[0].h = (cg_s16)((120 - 2 + 129) >> 1);
    for (i = 0; i < 30 && f->hp == 3; i++) cg_step(&g);
    CHECK(f->hp == 2 && g.shot_n == 0, "the laser hit it (hp %d, shots %d)", f->hp, g.shot_n);
}
/* the boulder's guard rolls with acceleration (René 2026-12-26): after a paddle shot far to the side it looks
 * (FOE_SHADOW_T), speeds up by 1/16 px per frame to its speed (0.75 px), brakes and stops at the shot's x */
static void foe_boulder_accelerates(void)
{
    CgFoe *f;
    int i, prev = 0, jump = 0, fast = 0, moved = 0;
    foe_game(CG_DIFF_HARD);
    f = foe_put(FOE_BOULDER, 60, 124);
    f->path = PATH_SHADOW; f->seg = 1; f->st = 2; f->left = 30000; f->rate = 0;
    g.b.x = 40 * CG_FIX; g.b.y = 30 * CG_FIX; g.b.vx = 0; g.b.vy = 0;   /* far away, standing */
    g.foe_tx = 180; g.foe_tnew = 1;
    for (i = 0; i < 400; i++) {
        int x0 = f->x, v;
        g.b.y = 30 * CG_FIX; g.b.vy = 0;
        cg_step(&g);
        v = f->x - x0;
        if (v) moved++;
        if (v - prev > 1 || prev - v > 1) jump++;
        if (v > 12 || v < -12) fast++;
        prev = v;
    }
    CHECK(moved > 100, "it rolled (%d frames)", moved);
    CHECK(!jump && !fast, "speed changes of more than 1/16 px: %d, faster than 0.75 px: %d", jump, fast);
    CHECK(f->x == 180 * 16 && f->rate == 0, "stopped at the shot's x (x %d / 16, speed %d)", f->x, f->rate);
}
/* the boulder's telegraph (René 2026-12-27): its eyes turn to the target before it rolls and stay turned until it
 * arrives, hurt or not (7 pictures per look: straight, left, right) */
static void foe_boulder_looks(void)
{
    int side, hp;
    for (hp = 1; hp <= 3; hp++) for (side = 1; side <= 2; side++) {
        CgFoe *f;
        int i, wait = 0, bad = 0, lost = 0;
        foe_game(CG_DIFF_HARD);
        f = foe_put(FOE_BOULDER, 120, 124);
        f->path = PATH_SHADOW; f->seg = 1; f->st = 2; f->left = 30000; f->rate = 0; f->hp = (cg_u8)hp;
        g.b.x = 40 * CG_FIX; g.b.y = 30 * CG_FIX; g.b.vx = 0; g.b.vy = 0;
        cg_step(&g);
        CHECK(f->pic < 7, "hp %d: straight while it rests (picture %d)", hp, f->pic);
        g.foe_tx = side == 1 ? 70 : 170; g.foe_tnew = 1;
        for (i = 0; i < 300; i++) {
            int d;
            g.b.y = 30 * CG_FIX; g.b.vy = 0;
            cg_step(&g);
            d = f->tx - f->x; if (d < 0) d = -d;
            if (f->x == 120 * 16 && f->pic / 7 == side) wait++;
            if (d >= 16 && f->pic / 7 != side) lost++;
            if (hp < 3 ? f->pic % 7 != 6 - hp : f->pic % 7 > 3) bad++;
        }
        CHECK(wait >= 6, "hp %d side %d: it looks before it rolls (%d frames)", hp, side, wait);
        CHECK(!lost && !bad, "hp %d side %d: eyes off the target %d, wrong cracks %d", hp, side, lost, bad);
        CHECK(f->x == g.foe_tx * 16 && f->pic < 7, "hp %d side %d: straight when it is there (picture %d)", hp, side, f->pic);
    }
}
/* the loop breaker (5.1): the loop detector's turn (here: the time fallback) sends a bat to the loop's highest
 * reflection; the nudge waits for it (no turn); the bat hovers there, then leaves. On EASY too; not in the demo (the
 * nudge turns the ball at once) */
static void foe_loop_breaker(void)
{
    int d;
    for (d = CG_DIFF_EASY; d <= CG_DIFF_HARD + 1; d++) {
        int i, sent = -1, there = -1, gone = -1, slot = -1;
        if (d <= CG_DIFF_HARD) foe_game(d);
        else {   /* the demo */
            CgOptions o = opts();
            o.demo = 1;
            game_new(&o);
            for (i = 0; i < 400 && g.kept; i++) cg_step(&g);
        }
        g.loop_h[0] = 1; g.loop_x[0] = 100; g.loop_y[0] = 60; g.loop_vx[0] = 0; g.loop_vy[0] = 256; g.loop_wall[0] = 0;
        g.loop_h[1] = 2; g.loop_x[1] = 150; g.loop_y[1] = 40; g.loop_vx[1] = 0; g.loop_vy[1] = 256; g.loop_wall[1] = 1;
        g.loop_t = 750; g.loop_w = 0; g.loop_n = 0;
        for (i = 0; i < 600; i++) {
            int k;
            cg_step(&g);
            if (g.loop_t < 750 && sent < 0 && g.loop_n == 0 && slot < 0) { g.loop_t = 750; }   /* keep it due */
            for (k = 0; k < CG_FOE_N; k++) if (g.foe[k].loop && slot < 0) { slot = k; sent = i; }
            if (slot >= 0 && there < 0 && g.foe[slot].loop == 2) there = i;
            if (slot >= 0 && there >= 0 && gone < 0 && g.foe[slot].on == CG_FOE_OFF) gone = i;
            if (sent < 0 && g.loop_n) break;   /* the nudge turned the ball instead */
        }
        if (d > CG_DIFF_HARD) {
            CHECK(sent < 0 && g.loop_n == 1, "demo: no bat (sent %d), the nudge turned (%d)", sent, g.loop_n);
            continue;
        }
        CHECK(sent >= 0, "%d: a bat was sent", d);
        if (sent < 0) continue;
        CHECK(g.foe[slot].type == FOE_BAT, "%d: it is a bat (%d)", d, g.foe[slot].type);
        CHECK(there >= 0, "%d: it reached the loop", d);
        CHECK(gone >= 0, "%d: it left after hovering (sent %d there %d)", d, sent, there);
    }
}
/* one frame with the auto paddle (the ball stays in play) */
static void foe_step_auto(void)
{
    g.autop = 1;
    cg_step(&g);
}
/* René 2026-12-26 (the Amiga's sprites 2 + 3, one colour set): two enemies at once only as a pair of the same narrow
 * type. Next to a boulder (wide) nothing comes, not the loop breaker either (the nudge acts alone); next to a bat only a
 * bat */
static void foe_pairs_same_type(void)
{
    int i, other = 0, second = -1, sent = 0;
    foe_game(CG_DIFF_HARD);
    g.foe_max = 2;
    foe_put(FOE_BOULDER, 120, 30)->hp = 255;   /* stays out however often it is hit */
    for (i = 0; i < 1500; i++) {
        g.foe_wait = 0;
        foe_step_auto();
        if (g.foe[1].on) other = 1;
    }
    CHECK(g.foe[0].on == CG_FOE_FLY && !other, "nothing next to a boulder (on %d, other %d)", g.foe[0].on, other);
    foe_game(CG_DIFF_HARD);
    g.foe_max = 2;
    foe_put(FOE_BAT, 120, 30)->hp = 255;
    for (i = 0; i < 1500 && second < 0; i++) {
        g.foe_wait = 0;
        foe_step_auto();
        if (g.foe[1].on) second = g.foe[1].type;
    }
    CHECK(second == FOE_BAT, "a bat next to a bat (%d after %d frames)", second, i);
    foe_game(CG_DIFF_NORMAL);
    foe_put(FOE_BOULDER, 120, 30)->hp = 255;
    g.loop_h[0] = 1; g.loop_x[0] = 100; g.loop_y[0] = 60; g.loop_vx[0] = 0; g.loop_vy[0] = 256; g.loop_wall[0] = 0;
    g.loop_t = 750; g.loop_w = 0; g.loop_n = 0;
    for (i = 0; i < 1500 && !g.loop_n; i++) {
        if (g.loop_t < 750) g.loop_t = 750;   /* keep it due */
        foe_step_auto();
        if (g.foe[1].on || g.foe[0].loop) sent = 1;
    }
    CHECK(!sent && g.loop_n == 1, "no loop breaker next to a boulder (sent %d), the nudge turned (%d)", sent, g.loop_n);
}
/* v2 (René 2026-12-24): an enemy on the paddle line does nothing (the original: +30 power, the bonus cleared, the enemy
 * gone with a plopp, past 240 power the paddle blew up); v2 enemies: a boulder put on the paddle line is a ghost (rule
 * 4), the paddle and its bonus stay */
static void enemy_on_paddle_does_nothing(void)
{
    CgFoe *f;
    int i;
    foe_game(CG_DIFF_HARD);
    g.hold = 1;
    f = foe_put(FOE_BOULDER, 32 + g.mous_x + 15, 184);
    for (i = 0; i < 30; i++) { g.b.y = 100 * CG_FIX; g.b.vx = 0; g.b.vy = 0; cg_step(&g); }
    CHECK(f->on == CG_FOE_FLY && f->hp == 3 && g.hold && g.phase == CG_PLAY, "on %d hp %d hold %d phase %d", f->on, f->hp,
          g.hold, g.phase);
}
/* the hawk's AIM (ENEMIES_V2.md 4, 5): the wind-up (wings up, the second half flashing), the swoop at ball 1's position
 * then (5 px per frame, never below y 124: rule 4), back to where it started, the next segment. A ball low in the field
 * (the swoop clamped to the line) and one above it (the swoop to the ball) */
static void foe_hawk_swoops_at_the_ball(void)
{
    static const int BX[2] = {60, 150}, BY[2] = {160, 90};
    int k;
    for (k = 0; k < 2; k++) {
        CgFoe *f;
        int i, wind = 0, flash = 0, swoop = 0, maxy = 0, frames = -1, tx = 0, ty = 0;
        foe_game(CG_DIFF_HARD);
        f = foe_put(FOE_HAWK, 120, 40);
        f->path = PATH_SWOOP; f->seg = 2; f->ang = f->x; f->left = f->y;   /* its first AIM, started here */
        for (i = 0; i < 300 && f->seg == 2; i++) {
            ball_at(BX[k], BY[k], 0, 1); g.b.vx = 0; g.b.vy = 0;   /* the ball held still */
            cg_step(&g);
            if (f->st == 0) { wind += f->pic == 2; flash += f->pic == 3; }
            if (f->st == 1) { swoop += f->pic == 4; tx = f->tx; ty = f->ty; }
            if (f->y > maxy) maxy = f->y;
            if (f->st == 2 && frames < 0) frames = i;
        }
        CHECK(wind > 0 && flash > 0 && swoop > 0, "ball %d: poses wind-up %d flash %d swoop %d", k, wind, flash, swoop);
        CHECK(tx == (BX[k] * 16 + 40) && ty == (k ? BY[k] * 16 + 40 : 124 * 16), "ball %d: aimed at %d,%d", k, tx, ty);
        CHECK(maxy <= 124 * 16, "ball %d: never below y 124 (%d)", k, maxy);
        CHECK(frames > 30 && frames < 30 + 30, "ball %d: the swoop is fast (there after %d frames)", k, frames);
        CHECK(f->seg == 3 && f->on == CG_FOE_FLY, "ball %d: back up, the next segment (%d)", k, f->seg);
    }
}
/* the hawk's swoop catches up with a ball flying away from it (TODO, 2026-12-28): a hit (a hit point), the ball keeps
 * its way (falling, not reflected back into the hawk), the hawk breaks off and climbs back up, never through the ball */
static void foe_hawk_swoop_hits_a_ball_flying_away(void)
{
    CgFoe *f;
    int i, hit = -1, maxy = 0, away = 1, hp;
    foe_game(CG_DIFF_HARD);
    f = foe_put(FOE_HAWK, 120, 40);
    f->path = PATH_SWOOP; f->seg = 2; f->ang = f->x; f->left = f->y;   /* its first AIM, started here */
    hp = f->hp;
    for (i = 0; i < 300 && f->seg == 2; i++) {
        ball_at(118, 90, 0, 0);   /* held there, falling straight down: away from the hawk above */
        cg_step(&g);
        if (g.b.vy <= 0 || g.b.vx != 0) away = 0;
        if (f->y > maxy) maxy = f->y;
        if (hit < 0 && f->hp < hp) {
            hit = i;
            CHECK(f->st == 2 && !f->swoop, "the hit ends the swoop (st %d, swoop %d)", f->st, f->swoop);
        }
    }
    CHECK(hit > 0 && f->hp == hp - 1, "a hit (frame %d, hp %d -> %d)", hit, hp, f->hp);
    CHECK(away, "the ball keeps falling straight down");
    CHECK(maxy < 92 * 16, "the hawk turns before the ball's centre (y %d)", maxy >> 4);
    CHECK(f->seg == 3 && f->on == CG_FOE_FLY, "back up, the next segment (%d)", f->seg);
}
/* v2 (René 2026-12-30): the helper (enemies.json "helper"): the wisp comes on EASY / NORMAL only when no more than 5
 * breakable bricks are left (the indestructible ones do not count), 10 s (500 frames of play) after that, and stays;
 * after a lost life (the enemies cleared) it comes back at once. v2 (René 2026-12-31): on HARD too, with 2 bricks left
 * and 20 s (1000 frames) after that. v2 (René 2027-01-01): EASY / NORMAL 3 bricks, HARD 1, each 60 s (3000 frames) */
static int helper_out(void)
{
    int k;
    for (k = 0; k < CG_FOE_N; k++) if (g.foe[k].on != CG_FOE_OFF && g.foe[k].path == PATH_HELP) return 1;
    return 0;
}
static void helper_frames(int n)
{   /* n frames, ball 1 held low in the field rising (it reaches no brick), no other enemy */
    int i;
    for (i = 0; i < n; i++) { ball_at(60, 140, 3, 1); g.foe_wait = 30000; cg_step(&g); }
}
static void foe_helper_comes_late(void)
{
    static const int BRICKS[3] = {3, 3, 1}, WAIT[3] = {3000, 3000, 3000};
    int d, i, early;
    for (d = CG_DIFF_EASY; d <= CG_DIFF_HARD; d++) {
        foe_game(d);
        for (i = 0; i < 176; i++) g.z[14 + i] = 0;
        for (i = 0; i <= BRICKS[d]; i++) g.z[14 + i] = 1;   /* row 0: one breakable brick more than its bricks */
        for (i = 0; i < 11; i++) g.z[14 + 11 + i] = 8;      /* row 1: indestructible, not counted */
        g.bb_state = 0;
        g.foe_hc = -2;   /* (count again: the bricks were set by hand) */
        helper_frames(WAIT[d] + 700);
        CHECK(!helper_out() && g.foe_hc == -1, "%d: %d bricks: no helper (state %d)", d, BRICKS[d] + 1, g.foe_hc);
        g.z[14 + BRICKS[d]] = 0;   /* its bricks left */
        g.bb_state = 0;
        g.foe_hc = -2;
        helper_frames(WAIT[d] - 5);
        early = helper_out();
        helper_frames(10);
        CHECK(!early && helper_out(), "%d: %d bricks: the helper after %d frames (early %d, out %d)", d, BRICKS[d],
              WAIT[d], early, helper_out());
        helper_frames(3000);
        CHECK(helper_out(), "%d: it stays (60 s later)", d);
        for (i = 0; i < CG_FOE_N; i++) g.foe[i].on = CG_FOE_OFF;   /* as a lost life (foe_clear) */
        helper_frames(2);
        CHECK(helper_out(), "%d: back at once after the enemies were cleared", d);
    }
}
/* v2 (René 2026-12-30): the wisp does not turn a ball that hits a breakable brick anyway (path_brick): a full row of
 * bricks above the ball, so every rising line hits one; the same row indestructible: the ball is pulled again */
static void foe_wisp_leaves_a_ball_that_hits(void)
{
    CgFoe *f;
    int i, row;
    for (row = 0; row < 2; row++) {
        cg_s16 k0;
        foe_game(CG_DIFF_NORMAL);
        for (i = 0; i < 176; i++) g.z[14 + i] = 0;
        g.z[14 + 2 * 11 + 10] = 1;   /* row 2, column 10: the brick the wisp pulls towards */
        for (i = 0; i < 11; i++) g.z[14 + 3 * 11 + i] = (cg_u8)(row == 0 ? 1 : 8);   /* row 3 (y 30..37) */
        g.z[14 + 3 * 11 + 10] = 0;   /* (the pull's target stays reachable) */
        g.bb_state = 0;
        f = foe_put(FOE_WISP, 100, 80);
        f->path = PATH_DRIFT; f->seg = 1; f->st = 1; f->t = 30000; f->left = 1000;   /* resting in its WISP */
        ball_at(96, 92, -6, 1);
        k0 = g.b.vx;
        for (i = 0; i < 16; i++) {
            cg_s16 vx = g.b.vx, vy = g.b.vy;
            ball_at(96, 92, 0, 1); g.b.vx = vx; g.b.vy = vy;   /* held there, its direction kept */
            cg_step(&g);
        }
        if (row == 0) CHECK(g.b.vx == k0, "a ball that hits a brick anyway is not turned (vx %d -> %d)", k0, g.b.vx);
        else CHECK(g.b.vx > k0, "a ball that hits only an indestructible brick is turned (vx %d -> %d)", k0, g.b.vx);
    }
}
/* the wisp's pull (ENEMIES_V2.md 4): one brick left, top right; a ball rising up-left near the wisp turns one step
 * towards it every 4 frames (rising all the time), the wide halo shows; a falling ball and one far away are not pulled */
static void foe_wisp_pulls_towards_the_brick(void)
{
    CgFoe *f;
    int i, k0, k1, halo = 0, up = 1;
    foe_game(CG_DIFF_NORMAL);
    for (i = 0; i < 176; i++) g.z[14 + i] = 0;
    g.z[14 + 2 * 11 + 10] = 1;   /* row 2, column 10: centre (200, 26) */
    g.bb_state = 0;   /* z written directly: the brick box (and its count) from the whole field */
    f = foe_put(FOE_WISP, 100, 80);
    f->path = PATH_DRIFT; f->seg = 1; f->st = 1; f->t = 30000; f->left = 1000;   /* resting in its WISP */
    ball_at(96, 92, -6, 1);
    k0 = g.b.vx;
    for (i = 0; i < 16; i++) {
        cg_s16 vx = g.b.vx, vy = g.b.vy;
        ball_at(96, 92, 0, 1); g.b.vx = vx; g.b.vy = vy;   /* held there, its direction kept */
        cg_step(&g);
        halo += f->pic >= 4;
        if (g.b.vy >= 0) up = 0;
    }
    k1 = g.b.vx;
    CHECK(k1 > k0 && up, "turned towards the brick, still rising (vx %d -> %d, up %d)", k0, k1, up);
    /* v2 (René 2026-12-28): a step every frame, through vertical: -6 .. -2 (4 frames), 2 (the 5th), 3 .. 13 */
    CHECK(k1 == g.vel[13][0], "one step per frame, over to the brick's side (vx %d, step 13: %d)", k1, g.vel[13][0]);
    CHECK(halo > 0, "the wide halo while it pulls");
    for (i = 0; i < 16; i++) { ball_at(96, 92, -6, 0); cg_step(&g); }   /* falling */
    CHECK(g.b.vx == -g.vel[6][0], "a falling ball is not pulled (vx %d)", g.b.vx);
    for (i = 0; i < 16; i++) { ball_at(40, 60, -6, 1); cg_step(&g); }   /* 60 px away */
    CHECK(g.b.vx == -g.vel[6][0], "a ball far away is not pulled (vx %d)", g.b.vx);
    {   /* v2 (René 2026-12-28): unbreakable: a ball hitting it bounces, no points, it stays; a laser shot passes */
        cg_s32 sc = g.score;
        int hits = 0;
        f->ang = 0;
        for (i = 0; i < 6; i++) {
            ball_at(98, 90, 0, 1);   /* straight up into it */
            for (k0 = 0; k0 < 20 && g.b.vy < 0; k0++) cg_step(&g);
            hits += g.b.vy > 0 || g.b.vx != 0;
        }
        CHECK(hits > 0 && f->on == CG_FOE_FLY && f->hp == 0 && g.score == sc,
              "unbreakable: %d hits, still flying (on %d), no points (%ld)", hits, f->on, (long)(g.score - sc));
    }
}
/* v2 (René 2026-12-31): the helper wisp as a magnet (MAGNET): the slot-0 enemy flying the helper's path, its brick not
 * picked yet (picked in its next frame) */
static CgFoe *magnet_put(void)
{
    CgFoe *f = foe_put(FOE_WISP, 120, 60);
    f->path = PATH_HELP; f->seg = 0; f->st = 0; f->cell = CG_FOE_NO_CELL; f->left = 30000;
    return f;
}
/* frames with ball 1 held low and far left, rising (no pull, no brick), the paddle where the pointer px puts it;
 * stops when the wisp sits (stop) */
static void magnet_frames(CgFoe *f, int px, int n, int stop)
{
    int i;
    cg_pointer(&g, px * CG_FIX);
    for (i = 0; i < n && !(stop && f->sit); i++) { ball_at(36, 140, -3, 1); g.foe_wait = 30000; cg_step(&g); }
}
/* its brick: the lowest row first, in it the brick nearest the paddle; it flies there and sits on it (a circle of 3 px);
 * a ball goes through it to the brick; when the brick is gone it picks the next one, the paddle's place then */
static void foe_magnet_sits_on_its_brick(void)
{
    CgFoe *f;
    int i, far = 0, moved = 0, n;
    cg_s16 x0;
    foe_game(CG_DIFF_NORMAL);
    for (i = 0; i < 176; i++) g.z[14 + i] = 0;
    g.z[14 + 2 * 11 + 1] = 1;                                  /* row 2, column 1 */
    g.z[14 + 5 * 11 + 2] = 1; g.z[14 + 5 * 11 + 7] = 1; g.z[14 + 5 * 11 + 9] = 1;   /* row 5: columns 2, 7, 9 */
    g.z[14 + 6 * 11 + 8] = 8;                                  /* row 6: indestructible, never its brick */
    g.bb_state = 0;
    f = magnet_put();
    magnet_frames(f, 300, 400, 1);   /* the paddle right */
    CHECK(f->cell == 5 * 11 + 9 && f->tx == (40 + 9 * 16) * 16 && f->ty == (7 + 4 + 5 * 8) * 16,
          "the lowest row, the brick nearest the paddle (cell %d, at %d, %d)", f->cell, f->tx >> 4, f->ty >> 4);
    CHECK(f->sit == 1, "it sits on its brick (sit %d, at %d, %d)", f->sit, f->x >> 4, f->y >> 4);
    x0 = f->x;
    for (i = 0; i < 100; i++) {
        int dx = f->x - f->tx, dy = f->y - f->ty;
        magnet_frames(f, 300, 1, 0);
        dx = f->x - f->tx; dy = f->y - f->ty;
        if (dx > 3 * 16 || dx < -3 * 16 || dy > 3 * 16 || dy < -3 * 16) far = 1;
        if (f->x != x0) moved = 1;
    }
    CHECK(!far && moved && f->sit == 1, "a small circle on its brick (far %d, moved %d)", far, moved);
    magnet_frames(f, 0, 30, 0);   /* the paddle left (the wisp stays: its brick is still there) */
    CHECK(f->cell == 5 * 11 + 9 && f->sit == 1, "it stays on its brick (cell %d)", f->cell);
    ball_at(40 + 9 * 16 - 2, 80, 0, 1);   /* straight up into the wisp and its brick */
    for (n = 0; n < 40 && g.z[14 + 5 * 11 + 9] != 0; n++) cg_step(&g);
    CHECK(g.z[14 + 5 * 11 + 9] == 0 && f->on == CG_FOE_FLY, "the ball went through the wisp to the brick (%d frames)", n);
    magnet_frames(f, 0, 1, 0);   /* the next brick, from the paddle's place then */
    CHECK(f->cell == 5 * 11 + 2, "the next: the lowest row, the brick nearest the paddle now (cell %d)", f->cell);
    g.z[14 + 5 * 11 + 2] = 0; g.z[14 + 5 * 11 + 7] = 0; g.cell_chg = 1; g.bb_state = 0;
    magnet_frames(f, 0, 1, 0);
    CHECK(f->cell == 2 * 11 + 1 && f->sit == 0, "row 5 gone: row 2 (cell %d), flying there (sit %d)", f->cell, f->sit);
}
/* the magnet's pull: a rising ball left of its brick (rising up-left, away) turns towards it, a step every frame within
 * 24 px, every 2nd within 48, every 4th within 64, none farther; a falling ball is not pulled. Row 1 above is
 * indestructible: the ball's path meets it first (a path to a breakable brick would end the pull, path_brick) */
static void foe_magnet_pulls_stronger_when_nearer(void)
{
    static const int D[4] = {20, 40, 60, 72}, STEPS[4] = {16, 8, 4, 0};
    CgFoe *f;
    int j, i, n, cx = 40 + 5 * 16, cy = 7 + 4 + 2 * 8;   /* its brick: row 2, column 5 */
    for (j = 0; j < 4; j++) {
        foe_game(CG_DIFF_NORMAL);
        for (i = 0; i < 176; i++) g.z[14 + i] = 0;
        g.z[14 + 2 * 11 + 5] = 1;
        for (i = 0; i < 11; i++) g.z[14 + 11 + i] = 8;
        g.bb_state = 0;
        f = magnet_put();
        magnet_frames(f, 120, 600, 1);
        CHECK(f->sit == 1, "%d: it sits on its brick", D[j]);
        ball_at(cx - D[j] - 2, cy + 2, -20, 1);
        for (i = 0, n = 0; i < 16; i++) {
            cg_s16 vx = g.b.vx, vy = g.b.vy;
            ball_at(cx - D[j] - 2, cy + 2, 0, 1); g.b.vx = vx; g.b.vy = vy;   /* held there, its direction kept */
            cg_step(&g);
            n += g.b.vx != vx;
        }
        CHECK(n == STEPS[j], "%d px left: %d steps in 16 frames (%d)", D[j], n, STEPS[j]);
        if (j == 0) {
            for (i = 0; i < 16; i++) { ball_at(cx - D[j] - 2, cy + 2, -20, 0); cg_step(&g); }
            CHECK(g.b.vx == -g.vel[20][0], "a falling ball is not pulled (vx %d)", g.b.vx);
        }
    }
}
/* the mason beetle (ENEMIES_V2.md 4, HARD): rows 2 and 3 full but one gap; it builds one 1-hit brick in a gap next to
 * bricks (a coloured neighbour's colour) and goes on with its path; none at its limit (3 per level) or with 10 bricks
 * or fewer left; a hit at work breaks it, no brick; no gap with bricks left, right and above (nowhere to stand) */
static int beetle_bricks(void) { int i, n = 0; for (i = 0; i < 176; i++) n += g.z[14 + i] != 0; return n; }
static CgFoe *beetle_at_work(int frames)   /* the beetle's first BUILD from (120, 20), the ball held low; NULL: timeout */
{
    CgFoe *f;
    int i;
    for (i = 0; i < 176; i++) g.z[14 + i] = (cg_u8)(i >= 22 && i < 44 && i != 38 ? 3 : 0);   /* rows 2, 3; gap (3, 5) */
    g.bb_state = 0;   /* z written directly: the brick box (and its count) from the whole field */
    f = foe_put(FOE_BEETLE, 120, 20);
    f->path = PATH_BUILD; f->seg = 0; f->st = 0;
    f->on = CG_FOE_PEEK; f->t = 24;   /* the last frame of its peek: the path starts as in the game (foe_begin) */
    for (i = 0; i < frames && f->seg == 0 && (f->on == CG_FOE_FLY || f->on == CG_FOE_PEEK); i++) {
        ball_at(36, 170, 6, 1);   /* held far from the bricks */
        cg_step(&g);
    }
    return f;
}
static void foe_beetle_builds_a_brick(void)
{
    CgFoe *f;
    int i, n, built = -1, near = 0, work = 0;
    foe_game(CG_DIFF_HARD);
    n = 21;
    f = beetle_at_work(600);
    for (i = 0; i < 176; i++)
        if (g.z[14 + i] && !(i >= 22 && i < 44 && i != 38)) built = i;
    if (built < 0 && g.z[14 + 38]) built = 38;
    if (built >= 0) {
        int c = built % 11;
        near = (c > 0 && g.z[13 + built]) || (c < 10 && g.z[15 + built]) || (built >= 11 && g.z[3 + built]) ||
               (built < 165 && g.z[25 + built]);
    }
    CHECK(beetle_bricks() == n + 1 && built >= 0 && near && g.z[14 + built] == 3 && g.foe_built == 1 && f->seg == 1,
          "one brick next to bricks (%d -> %d, cell %d, colour %d, built %d, seg %d)", n, beetle_bricks(), built,
          built >= 0 ? g.z[14 + built] : -1, g.foe_built, f->seg);
    g.foe_built = 3;   /* the limit: no brick, the path goes on */
    f = beetle_at_work(50);
    CHECK(beetle_bricks() == 21 && f->seg == 1, "none past the limit (%d bricks, seg %d)", beetle_bricks(), f->seg);
    g.foe_built = 0;
    for (i = 0; i < 176; i++) g.z[14 + i] = (cg_u8)(i >= 22 && i < 32 ? 3 : 0);   /* 10 bricks left */
    g.bb_state = 0;   /* z written directly: the brick box (and its count) from the whole field */
    f = foe_put(FOE_BEETLE, 120, 20);
    f->path = PATH_BUILD; f->seg = 0; f->st = 0;
    for (i = 0; i < 20; i++) { ball_at(36, 170, 6, 1); cg_step(&g); }
    CHECK(beetle_bricks() == 10 && f->seg >= 1, "none with 10 bricks left (%d, seg %d)", beetle_bricks(), f->seg);
    {   /* René 2026-12-28: the only gap closed on three sides (left, right, above): not chosen, no brick, it goes on */
        g.foe_built = 0;
        for (i = 0; i < 176; i++) g.z[14 + i] = (cg_u8)(i != 38 ? 3 : 0);   /* all full but (3, 5) */
        g.bb_state = 0;   /* z written directly: the brick box (and its count) from the whole field */
        f = foe_put(FOE_BEETLE, 120, 20);
        f->path = PATH_BUILD; f->seg = 0; f->st = 0;
        f->on = CG_FOE_PEEK; f->t = 24;
        for (i = 0; i < 60 && f->seg == 0; i++) { ball_at(36, 170, 6, 1); cg_step(&g); }
        CHECK(beetle_bricks() == 175 && f->seg >= 1, "a gap closed on three sides is not chosen (%d bricks, seg %d)",
              beetle_bricks(), f->seg);
    }
    f = beetle_at_work(1);   /* at work, then a hit */
    for (i = 0; i < 300 && f->st != 3; i++) { ball_at(36, 170, 6, 1); cg_step(&g); }
    work = f->st == 3;
    n = beetle_bricks();
    /* a ball rising straight into it from below (with this seed it works under the bricks, cell 45: René 2026-12-28 the
     * gap closed on three sides is no longer chosen) */
    ball_at(f->x / 16 - 3, f->y / 16 + 12, 0, 1);
    for (i = 0; i < 20 && f->on == CG_FOE_FLY; i++) cg_step(&g);
    for (i = 0; i < 120; i++) { ball_at(36, 170, 6, 1); cg_step(&g); }
    CHECK(work && f->on != CG_FOE_FLY && beetle_bricks() == n, "a hit at work: broken (on %d), no brick (%d -> %d)", f->on, n,
          beetle_bricks());
}
/* v2 (René 2026-12-26): a test set (CRACK_TEST_LEVEL=enemies, test_levels/enemies.json) forces an enemy per Stage A
 * level. The test entries are the FOE3 block's last part: a copy of enemy.bin gets this set instead of its own (none):
 * A1..A5 one enemy each (always), A6 none but the loop breaker, A7 the hawk, A8 the wisp, A10 the beetle, A9 and A11 not in the set (the cast) */
static void foe_test_set_per_level(void)
{
    static cg_u8 buf[65536];
    static const cg_u8 SET[] = {
        0xff, 0xff, 0, 9,                                     /* the menu's difficulty, 9 entries */
        0, 1, 0, 1, 0, 0, FOE_BAT, PATH_EIGHT, 1, 0,          /* level, n, flags, n x (type, path, always, 0) */
        0, 2, 0, 1, 0, 0, FOE_BAT, PATH_ZIGZAG, 1, 0,
        0, 3, 0, 1, 0, 0, FOE_BAT, PATH_SWIRL, 1, 0,
        0, 4, 0, 1, 0, 0, FOE_BOULDER, PATH_SHADOW, 1, 0,
        0, 5, 0, 1, 0, 0, FOE_BOULDER, PATH_GUARD, 1, 0,
        0, 6, 0, 0, 0, 1,
        0, 7, 0, 1, 0, 0, FOE_HAWK, PATH_SWOOP, 1, 0,
        0, 8, 0, 1, 0, 0, FOE_WISP, PATH_DRIFT, 1, 0,
        0, 10, 0, 1, 0, 0, FOE_BEETLE, PATH_BUILD, 1, 0 };
    static const int WT[10] = {FOE_BAT, FOE_BAT, FOE_BAT, FOE_BOULDER, FOE_BOULDER, FOE_BAT, FOE_HAWK, FOE_WISP, -1,
                               FOE_BEETLE};
    static const int WP[10] = {PATH_EIGHT, PATH_ZIGZAG, PATH_SWIRL, PATH_SHADOW, PATH_GUARD, PATH_LOOP, PATH_SWOOP, PATH_DRIFT,
                               -1, PATH_BUILD};
    const cg_u8 *enemy = ga.enemy;
    unsigned len = asset_len[A_ENEMY], i, blk = 0, tofs;
    int lv, f, k;
    CHECK(len + sizeof SET <= sizeof buf, "enemy.bin fits (%u)", len);
    if (len + sizeof SET > sizeof buf) return;
    memcpy(buf, enemy, len);
    for (i = 0; i + 4 <= len; i++) if (!memcmp(buf + i, "FOE3", 4)) blk = i;   /* the last one */
    CHECK(blk != 0, "FOE3 block found");
    if (!blk) return;
    tofs = (unsigned)(buf[blk + 14] << 8 | buf[blk + 15]);
    {   /* v2 (René 2027-01-01): without a test level only the start stage's entries (Stage F: level word 5 << 8 | n) */
        unsigned o = blk + tofs + 4, cnt = (unsigned)(buf[blk + tofs + 2] << 8 | buf[blk + tofs + 3]), ne, fs = 0;
        for (i = 0; i < cnt && o + 6 <= len; i++) {
            fs += buf[o] == CG_STAGES - 1 && buf[o + 1] >= 1 && buf[o + 1] <= 16;
            ne = (unsigned)(buf[o + 2] << 8 | buf[o + 3]);
            o += 6 + (ne == 0xffff ? 0 : 4 * ne);
        }
        CHECK(o == len && cnt > 0 && fs == cnt, "the test entries last, only Stage F's (%u of %u, end %u of %u)",
              fs, cnt, o - blk, len - blk);
    }
    memcpy(buf + blk + tofs, SET, sizeof SET);
    ga.enemy = buf;
    for (lv = 1; lv <= 11; lv++) {
        CgOptions o = opts();
        o.level = (cg_u8)lv; o.difficulty = CG_DIFF_HARD; o.cheat = 1;
        game_new(&o);
        to_play();
        cg_pointer(&g, 120 * CG_FIX); cg_button(&g, 1); cg_button(&g, 0);
        if (lv == 9 || lv == 11) { CHECK(g.foe_force < 0 && !g.foe_tloop, "A%d: the cast (force %d)", lv, g.foe_force); continue; }
        for (f = 0, k = -1; f < 1500 && k < 0; f++) {   /* a lost ball (the paddle stands still): launch again */
            int j;
            if (g.kept && g.phase == CG_PLAY) { cg_button(&g, 1); cg_button(&g, 0); }
            cg_step(&g);
            for (j = 0; j < CG_FOE_N; j++) if (g.foe[j].on) k = j;
        }
        CHECK(k >= 0 && g.foe[k].type == WT[lv - 1] && g.foe[k].path == WP[lv - 1] && g.foe[k].always == (lv != 6),
              "A%d: type %d path %d always %d (frame %d)", lv, k >= 0 ? g.foe[k].type : -1, k >= 0 ? g.foe[k].path : -1,
              k >= 0 ? g.foe[k].always : -1, f);
        if (lv == 10) {   /* the beetle past its limit: in a test level's list it still comes (René 2026-12-28; a normal
                           * game: none past the limit, foe_beetle_builds_a_brick) */
            int j, seen = 0;
            g.foe_built = 3;
            for (j = 0; j < CG_FOE_N; j++) g.foe[j].on = CG_FOE_OFF;
            for (f = 0; f < 300; f++) {
                if (g.kept && g.phase == CG_PLAY) { cg_button(&g, 1); cg_button(&g, 0); }
                cg_step(&g);
                for (j = 0; j < CG_FOE_N; j++) seen |= g.foe[j].on != CG_FOE_OFF;
            }
            CHECK(seen, "A10: a test level's beetle past its limit");
        }
    }
    ga.enemy = enemy;
}
/* v2 (René 2027-01-01): a level's own cast per difficulty (the start stage, art/stages/stage_start.json: "enemies"
 * {"NORMAL": [...], "HARD": [...]}, "first"): an entry for its difficulties only, picked from at random with the gap,
 * the helper kept; "first": the first one after so many s. A1: NORMAL the bat zigzag / swirl after 20 s, HARD the hawk
 * after the gap, EASY the cast; A2 NORMAL an empty cast: none */
static void foe_own_cast_per_difficulty(void)
{
    static cg_u8 buf[65536];
    static const cg_u8 SET[] = {
        0xff, 0xff, 0, 3,                                                    /* the menu's difficulty, 3 entries */
        0, 1, 0, 2, 0x14, 0x22, FOE_BAT, PATH_ZIGZAG, 0, 0, FOE_BAT, PATH_SWIRL, 0, 0,   /* NORMAL, own cast, first 20 s */
        0, 1, 0, 1, 0x00, 0x42, FOE_HAWK, PATH_SWOOP, 0, 0,                  /* HARD, own cast */
        0, 2, 0, 0, 0x00, 0x22 };                                            /* NORMAL, an empty cast */
    const cg_u8 *enemy = ga.enemy;
    unsigned len = asset_len[A_ENEMY], i, blk = 0, tofs;
    int d, lv, f, first;
    CHECK(len + sizeof SET <= sizeof buf, "enemy.bin fits (%u)", len);
    if (len + sizeof SET > sizeof buf) return;
    memcpy(buf, enemy, len);
    for (i = 0; i + 4 <= len; i++) if (!memcmp(buf + i, "FOE3", 4)) blk = i;   /* the last one */
    if (!blk) { CHECK(0, "FOE3 block found"); return; }
    tofs = (unsigned)(buf[blk + 14] << 8 | buf[blk + 15]);
    memcpy(buf + blk + tofs, SET, sizeof SET);
    ga.enemy = buf;
    for (d = CG_DIFF_EASY; d <= CG_DIFF_HARD; d++) {
        for (lv = 1; lv <= 2; lv++) {
            CgOptions o = opts();
            o.level = (cg_u8)lv; o.difficulty = (cg_u8)d;
            game_new(&o);
            to_play();
            cg_pointer(&g, 120 * CG_FIX); cg_button(&g, 1); cg_button(&g, 0);
            for (f = 0, first = -1; f < 3500 && first < 0; f++) {   /* the ball held in play, far from the bricks */
                int j;
                ball_at(36, 170, 6, 1);
                cg_step(&g);
                for (j = 0; j < CG_FOE_N; j++)
                    if (g.foe[j].on) first = j;
            }
            if (d == CG_DIFF_EASY) {
                CHECK(g.foe_tofs == 0 && first < 0, "EASY A%d: the cast (entry %u), none out (%d)", lv, g.foe_tofs, first);
            } else if (d == CG_DIFF_NORMAL && lv == 1) {
                CHECK(g.foe_force < 0 && g.foe_tofs != 0 && g.foe_help == 1, "NORMAL A1: own cast, helper kept (force %d, "
                      "entry %u, helper %d)", g.foe_force, g.foe_tofs, g.foe_help);
                CHECK(first >= 0 && g.foe[first].type == FOE_BAT && (g.foe[first].path == PATH_ZIGZAG ||
                      g.foe[first].path == PATH_SWIRL) && g.foe[first].always == 0 && f >= 990 && f <= 1010,
                      "NORMAL A1: a bat of its cast after 20 s (type %d path %d, frame %d)",
                      first >= 0 ? g.foe[first].type : -1, first >= 0 ? g.foe[first].path : -1, f);
            } else if (d == CG_DIFF_NORMAL) {
                CHECK(g.foe_tofs != 0 && g.foe_help == 1 && first < 0, "NORMAL A2: an empty cast, none out (%d), helper %d",
                      first, g.foe_help);
            } else if (lv == 1) {
                CHECK(first >= 0 && g.foe[first].type == FOE_HAWK && f >= 1500, "HARD A1: the hawk after the gap "
                      "(type %d, frame %d)", first >= 0 ? g.foe[first].type : -1, f);
            } else {
                CHECK(g.foe_tofs == 0 && first >= 0, "HARD A2: the cast (entry %u, one out: %d)", g.foe_tofs, first);
            }
        }
    }
    ga.enemy = enemy;
}
/* v2 (René 2027-01-01): Stage F = the start stage (art/stages/stage_start.json, the new stage form): 16 levels (the
 * level clamped, the game finished after 16, a snapshot past it refused), its levels' own enemies from enemy.bin (level
 * 1: HARD its own cast, NORMAL an empty one, EASY the difficulty's cast); Stage A without a test level: the casts */
static void stage_f_the_start_stage(void)
{
    static CgGame keep;
    CgOptions o = opts();
    KeyAt next[1] = {{10, CG_KEY_NEXTLEVEL}};
    cg_s32 score, hl;
    int fin, r, d;
    CHECK(cg_stage_levels(ga.stages[0]) == 32 && cg_stage_levels(ga.stages[CG_STAGES - 1]) == 16,
          "levels: A %d, F %d", cg_stage_levels(ga.stages[0]), cg_stage_levels(ga.stages[CG_STAGES - 1]));
    o.stage = 'F'; o.level = 20;
    game_new(&o);
    CHECK(g.stage == CG_STAGES - 1 && g.level_no == 16, "F level 20: stage %d level %d", (int)g.stage, g.level_no);
    o.cheat = 1; o.level = 15;
    game_new(&o);
    cg_key(&g, CG_KEY_NEXTLEVEL);
    for (d = 0; d < 2000 && g.level_no == 15; d++) cg_step(&g);
    CHECK(g.level_no == 16 && !g.finished, "F 15 -> %d, finished %d", g.level_no, g.finished);
    memcpy(&keep, &g, sizeof keep);
    CHECK(cg_valid(&keep, &ga), "F level 16: a valid snapshot");
    keep.level_no = 17;
    CHECK(!cg_valid(&keep, &ga), "F level 17: refused");
    o.level = 16;
    game_new(&o);
    r = run_until_end(next, 1, &score, &fin, &hl);
    CHECK(r != CG_END_NONE && fin, "F 16 -> the end of the stage: result %d finished %d", r, fin);
    o.stage = 'A';
    game_new(&o);
    cg_key(&g, CG_KEY_NEXTLEVEL);
    for (d = 0; d < 2000 && g.level_no == 16; d++) cg_step(&g);
    CHECK(g.level_no == 17 && !g.finished, "A 16 -> %d, finished %d", g.level_no, g.finished);
    for (d = CG_DIFF_EASY; d <= CG_DIFF_HARD; d++) {
        o = opts();
        o.stage = 'F'; o.difficulty = (cg_u8)d;
        game_new(&o);
        if (d == CG_DIFF_EASY) CHECK(g.foe_tofs == 0 && g.foe_force < 0, "F1 EASY: the cast (entry %u)", g.foe_tofs);
        else CHECK(g.foe_tofs != 0 && g.foe_force < 0, "F1 %d: its own cast (entry %u, force %d)", d, g.foe_tofs, g.foe_force);
        o.stage = 'A';
        game_new(&o);
        CHECK(g.foe_tofs == 0 && g.foe_force < 0, "A1 %d: the cast (entry %u)", d, g.foe_tofs);
    }
}
/* v2 (René 2026-12-23): bonus 16 adds two balls, 17 one, up to three; another catch keeps them */
static void bonus_adds_balls_up_to_three(void)
{
    CgOptions o = opts();
    int m, fh, i;
    game_new(&o);
    CHECK(to_play(), "level start not reached");
    cg_pointer(&g, 120 * CG_FIX); cg_button(&g, 1); cg_button(&g, 0);
    for (i = 0; i < 6; i++) cg_step(&g);
    CHECK(!g.kept, "ball launched");
    m = 32 + g.mous_x;
    fh = (m + 8 + 129) / 2;
    CHECK(fall_at(17, fh, 220) && g.xballs == 1, "17: a second ball (%d)", g.xballs);
    CHECK(g.xb[0].vy < 0, "the new ball flies up");
    CHECK(g.b.base * 100 >= g.ball_sub * 8 * 7 && g.b.base * 100 <= g.ball_sub * 8 * 13,
          "ball 1 at about 90 %% (%d of %d eighths slower)", g.b.base, g.ball_sub * 8);
    CHECK(g.xb[0].base * 100 >= g.ball_sub * 8 * 17 && g.xb[0].base * 100 <= g.ball_sub * 8 * 23,
          "the new ball at about 80 %% (%d of %d eighths slower)", g.xb[0].base, g.ball_sub * 8);
    CHECK(fall_at(16, fh, 220) && g.xballs == 2, "16 with two in play: tops up to three (%d)", g.xballs);
    CHECK(g.xb[1].base * 100 >= g.ball_sub * 8 * 27 && g.xb[1].base * 100 <= g.ball_sub * 8 * 33,
          "the third at about 70 %% (%d of %d eighths slower)", g.xb[1].base, g.ball_sub * 8);
    CHECK(fall_at(9, fh, 220) && g.xballs == 2 && g.laser, "the laser keeps the balls");
    {
        CgGame save = g;
        g.xballs = 0;
        CHECK(fall_at(16, fh, 220) && g.xballs == 2, "16 with one ball: three");
        CHECK((g.xb[0].vx < 0) != (g.xb[1].vx < 0), "fanned out left and right");
        g = save;
    }
    {   /* every ball but one lost: no life lost; then the last one costs a life */
        int lives = g.lives, k;
        g.xb[0].y = 260 * CG_FIX; g.xb[0].vy = 256; g.xb[1].y = 260 * CG_FIX; g.xb[1].vy = 256;
        cg_step(&g);
        CHECK(g.xballs == 0 && g.lives == lives && g.phase == CG_PLAY, "two balls lost: one flies on (%d, lives %d)", g.xballs, g.lives);
        CHECK(!g.b.base, "the last ball gets its full speed back");
        g.b.y = 260 * CG_FIX; g.b.vy = 256;
        for (k = 0; k < 3; k++) cg_step(&g);
        CHECK(g.phase != CG_PLAY || g.lives != lives, "the last ball lost ends the life");
    }
}
/* v2 (item 3): the coin falls at half the ball's vertical speed at the hit: it reaches the paddle when the ball, played
 * meanwhile, would be up at the brick again; two fall at once, a third is lost; a lost ball ends both */
static void only_bricks(int t0, int t1, int t2)   /* row 5: bonus bricks in columns 2, 5, 8; one far brick keeps the level */
{
    int i;
    for (i = 0; i < 176; i++) g.z[14 + i] = 0;
    g.z[14] = 1; g.z[14 + 55 + 2] = (cg_u8)t0; g.z[14 + 55 + 5] = (cg_u8)t1; g.z[14 + 55 + 8] = (cg_u8)t2;
    g.bb_state = 0;   /* z written directly: the brick box from the whole field */
}
static int hit_from_below(int col, int k)   /* ball 1 flies up into the brick (row 5, y 46..53) at angle k; frames to the hit */
{
    int f, ci = 14 + 55 + col;
    g.b.x = (32 + 16 * col + 5) * CG_FIX; g.b.y = 58 * CG_FIX; g.b.vx = g.vel[k][0]; g.b.vy = (cg_s16)-g.vel[k][1];
    for (f = 1; f < 10; f++) { cg_step(&g); if ((g.z[ci] & 31) == 0) return f; }
    return 0;
}
static void bonus_falls_at_half_the_ball_speed(void)
{
    int d, k, f, t_ball, t_coin;
    for (d = CG_DIFF_NORMAL; d <= CG_DIFF_HARD; d++)
        for (k = 2; k <= 24; k += 2) {
            CgOptions o = opts();
            o.difficulty = (cg_u8)d;
            game_new(&o);
            CHECK(to_play(), "level start not reached");
            cg_button(&g, 1); cg_button(&g, 0); cg_step(&g); cg_step(&g);
            g.launch_n = 0;   /* v2: without the gentle launch (launch_is_gentle) */
            only_bricks(0, 10, 0);
            CHECK(hit_from_below(5, k) && g.fall[0].type == 10 && g.b.vy > 0, "%d/%d: brick hit, coin there at once", d, k);
            CHECK(g.fall[0].v >= 90 && g.fall[0].v <= 92, "%d/%d: coin at the brick (%d)", d, k, g.fall[0].v);
            for (t_ball = t_coin = f = 0; f < 400 && !t_coin; f++) {
                if (CG_BALL_Y(&g) >= 170) { if (!t_ball) t_ball = f; g.b.y = 120 * CG_FIX; g.b.vy = g.vel[k][1]; }   /* kept in play */
                cg_step(&g);
                if (g.fall[0].type && g.fall[0].v >= 206) t_coin = f;
            }
            CHECK(t_ball > 20 && t_coin >= 2 * t_ball - 8 && t_coin <= 2 * t_ball + 8, "%d/%d: ball %d, coin %d frames", d, k, t_ball, t_coin);
        }
    {   /* two at once */
        CgOptions o = opts();
        game_new(&o);
        CHECK(to_play(), "level start not reached");
        cg_pointer(&g, 0); cg_button(&g, 1); cg_button(&g, 0); cg_step(&g); cg_step(&g);
        only_bricks(10, 12, 13);
        CHECK(hit_from_below(2, 2) && g.fall[0].type == 10 && !g.fall[1].type, "the first coin");
        CHECK(hit_from_below(5, 2) && g.fall[0].type == 10 && g.fall[1].type == 12, "the second coin at once");
        CHECK(g.fall[0].v > g.fall[1].v && g.fall[0].h == 2 * 8 + 81 && g.fall[1].h == 5 * 8 + 81, "each from its brick");
        CHECK(hit_from_below(8, 2) && g.fall[0].type == 10 && g.fall[1].type == 12, "the third is lost");
        {   /* the first one caught: the second falls on, the next takes the free place */
            CgGame save = g;
            put_fall(0, 10, (g.mous_x >> 1) + 74 + 8, 220);
            cg_step(&g);
            CHECK(!g.fall[0].type && g.fall[1].type == 12 && g.view.fall[0].h == 0, "one caught, the other falls on");
            g.z[14 + 55 + 8] = 13; g.bb_state = 0;
            CHECK(hit_from_below(8, 2) && g.fall[0].type == 13 && g.fall[1].type == 12, "the free place is used again");
            g = save;
        }
        g.b.y = 199 * CG_FIX; g.b.vy = g.vel[2][1];
        for (f = 0; f < 5; f++) cg_step(&g);
        CHECK(g.phase == CG_EXPLODE && !g.fall[0].type && !g.fall[1].type, "a lost ball ends both");
    }
}
/* v2 (item 7): the falling bonus shows the symbol of its type, over its brick and inside the field */
static void falling_bonus_shows_its_type(void)
{
    static CgRender r;
    CgOptions o = opts();
    int t, u, i, x, y;
    static cg_u8 seen[CG_BONUS_LAST - 8][16 * CG_FALL_H];
    enum { NARROW = (CG_BONUS_LAST - 8) * 5 };   /* the 6, 4, 2 px pictures, shared by all types */
    static cg_u32 out[CG_W * CG_H];
    CHECK(cg_render_init(&r, asset_data[A_GFX], asset_len[A_GFX]), "gfx.bin");
    game_new(&o);
    CHECK(to_play(), "level start not reached");
    CHECK(CG_FALL_X(81) == 32 && CG_FALL_X(10 * 8 + 81) + 16 == 208, "over the bricks of columns 0 and 10");
    for (t = 9; t <= CG_BONUS_LAST; t++) {
        int face = 0, sym = 0;
        put_fall(0, t, 5 * 8 + 81, 44 + 140);
        cg_view(&g, &g.view);
        cg_render(&r, &g, out);
        for (y = 0; y < CG_FALL_H; y++)
            for (x = 0; x < 16; x++) {
                cg_u8 c = r.idx[(140 + y) * CG_W + CG_FALL_X(5 * 8 + 81) + x];
                seen[t - 9][y * 16 + x] = c; face += c == 17; sym += c == 30;
            }
        CHECK(face > 50 && sym > 10, "type %d: %d face, %d symbol pixels", t, face, sym);
        for (u = 9; u < t; u++) {
            int diff = 0;
            for (i = 0; i < 16 * CG_FALL_H; i++) diff += seen[u - 9][i] != seen[t - 9][i];
            CHECK(diff > 8, "types %d and %d differ in %d pixels", u, t, diff);
        }
    }
    /* the turn: always moving, 16 px (the face) -> 2 px (the edge, frame 20) -> 16 px, at most one picture (2 px) per frame,
     * no picture for more than 9 frames (the face: 5 before and 4 after the start of a half turn). The background picture
     * may have the outline's colour 30 there: black in the measured row */
    for (x = 0; x < 16; x++) r.base[(140 + 8) * CG_W + CG_FALL_X(5 * 8 + 81) + x] = r.layer[(140 + 8) * CG_W + CG_FALL_X(5 * 8 + 81) + x] = 0;
    for (t = 9; t <= CG_BONUS_LAST; t++) {
        int last = -1, same = 0, w0 = 16;
        put_fall(0, t, 5 * 8 + 81, 44 + 140);
        for (i = 0; i < 3 * CG_FALL_HALF; i++) {
            int lo = 16, hi = -1, w, pic;
            g.fall[0].t = (cg_s16)(i % CG_FALL_HALF);
            pic = cg_fall_pic(&g.fall[0]);
            CHECK(pic >= 0 && pic < NARROW + 3 && (pic >= NARROW || pic / 5 == t - 9), "type %d frame %d: picture %d", t, i, pic);
            same = pic == last ? same + 1 : 1; last = pic;
            CHECK(same <= 9, "type %d frame %d: stands still", t, i);
            cg_view(&g, &g.view);
            cg_render(&r, &g, out);
            for (x = 0; x < 16; x++) {   /* the outline's columns in the middle row */
                int c = r.idx[(140 + 8) * CG_W + CG_FALL_X(5 * 8 + 81) + x];
                if (c == 30 || c == 31) { if (x < lo) lo = x; hi = x; }
            }
            w = hi - lo + 1;
            CHECK(w >= w0 - 2 && w <= w0 + 2 && w == 16 - 2 * (pic >= NARROW ? pic - NARROW + 5 : pic % 5), "type %d frame %d: %d px wide", t, i, w);
            if (i % CG_FALL_HALF == 0) CHECK(w == 16, "type %d: the face at the start", t);
            if (i % CG_FALL_HALF == CG_FALL_HALF / 2) CHECK(w == 2, "type %d: the edge in the middle", t);
            w0 = w;
        }
    }
}
static void difficulty_settings(void)
{
    static const int SIZE[3] = {2, 3, 4}, LAUNCH[3] = {751, 751, 751}, SPARE[3] = {4, 2, 2};
    static const cg_s32 SPEED[3] = {768, 768, 870};   /* px per frame x 256: 3 x 256, 3 x 256, 4 x 217.5 */
    int d, f, k, launched;
    for (d = CG_DIFF_EASY; d <= CG_DIFF_HARD; d++) {
        CgOptions o = opts();
        cg_s32 x0, y0, dx, dy, dist;
        o.difficulty = (cg_u8)d;
        game_new(&o);
        CHECK(to_play(), "%d: level start not reached", d);
        CHECK(g.size == SIZE[d] && g.pad_base == SIZE[d], "%d: paddle size %d", d, g.size);
        CHECK(g.lives == SPARE[d], "%d: %d spare lives at the start", d, g.lives);   /* item 63: EASY 5 lives */
        /* the auto launch: frames of waiting without paddle movement or click */
        for (f = 0, launched = 0; f < 900 && !launched; f++) { cg_step(&g); launched = !g.kept; }
        CHECK(launched && f >= LAUNCH[d] - 2 && f <= LAUNCH[d] + 2, "%d: auto launch after %d frames", d, f);
        /* speed: 10 frames, straight from the paddle upward (the field's lowest bricks are far above); without the
         * gentle launch (launch_is_gentle) */
        g.launch_n = 0;
        x0 = g.b.x; y0 = g.b.y;
        for (f = 0; f < 10; f++) cg_step(&g);
        dx = (g.b.x - x0) / 10; dy = (g.b.y - y0) / 10;
        dist = 0;
        { cg_s32 sq = dx * dx + dy * dy; while ((dist + 1) * (dist + 1) <= sq) dist++; }
        CHECK(dist >= SPEED[d] - 8 && dist <= SPEED[d] + 8, "%d: speed %d / 256 px per frame", d, dist);
        /* the enlarge bonus is wider than the normal paddle of every difficulty; its end goes back to the base */
        cg_key(&g, CG_KEY_ENLARGE);
        for (f = 0; f < 20; f++) cg_step(&g);
        CHECK(g.size == 0, "%d: enlarged to size %d", d, g.size);
        /* item 61: catching the extra life (a falling bonus 10 just above the paddle) keeps the enlarged paddle */
        {
            int lives = g.lives = 2;   /* (EASY starts at the limit) */
            put_fall(0, 10, (g.mous_x >> 1) + 74 + 8, 222);
            for (f = 0; f < 10; f++) cg_step(&g);
            CHECK(!g.fall[0].type && g.lives == lives + 1 && g.size == 0, "%d: life caught: lives %d, size %d", d, g.lives, g.size);
        }
        cg_key(&g, CG_KEY_NORMAL);
        for (f = 0; f < 20; f++) cg_step(&g);
        CHECK(g.size == SIZE[d], "%d: back to size %d", d, g.size);
        /* item 60: NORMAL / HARD end the enlarged paddle after 60 s of play, shown by the tower; EASY keeps it */
        o.cheat = 1;
        game_new(&o);
        CHECK(to_play(), "%d: level start not reached", d);
        cg_key(&g, CG_KEY_ENLARGE);
        int empty = -1, shrunk = -1;   /* the last box turns dark, the paddle shrinks */
        int blinks = 0, off = 0;       /* v2: the warning before the end */
        for (f = 0, launched = 0; launched < 3100 && f < 8000; f++) {
            int k, n = 0, m = 0;
            for (k = 1; k < 25; k++) n += band_dark(g.pw_col[k]);   /* dark (used-up) bands */
            g.fall[0].type = g.fall[1].type = 0; g.en_on = 0; g.loch_dir = 0;   /* no other bonus, no enemy to end it */
            cg_pointer(&g, (CG_BALL_X(&g) + 3) * CG_FIX);
            if (g.kept && g.phase == CG_PLAY) { cg_button(&g, 1); cg_button(&g, 0); }
            cg_step(&g);
            if (g.phase == CG_PLAY && !g.kept) launched++;   /* frames the timer runs */
            for (k = 1; k < 25; k++) m += band_dark(g.pw_col[k]);
            /* the lit boxes off (v2: past the tower's fill at the catch, from empty) */
            if (launched > 100 && g.big_n && band_dark(g.pw_col[23])) { if (!off) blinks++; off = 1; }
            else { if (!off) CHECK(n - m <= 1, "%d: the tower jumped from %d to %d dark bands", d, n, m); off = 0; }
            if (launched == 1500 && d != CG_DIFF_EASY)
                CHECK(g.size == 0 && band_dark(g.pw_col[12]) && band_dark(g.pw_col[14]) == 0, "%d: half time, size %d", d, g.size);
            if (launched == 2970) CHECK(g.size == 0, "%d: ended early", d);
            if (empty < 0 && !g.big_n && band_dark(g.pw_col[23])) empty = f;
            if (shrunk < 0 && launched > 2000 && g.size != 0) shrunk = f;
        }
        if (d != CG_DIFF_EASY)
            CHECK(empty >= 0 && shrunk >= empty && shrunk <= empty + 3, "%d: empty %d, shrunk %d", d, empty, shrunk);
        CHECK(g.size == (d == CG_DIFF_EASY ? 0 : SIZE[d]), "%d: size %d after 60 s", d, g.size);
        CHECK(blinks == (d == CG_DIFF_EASY ? 0 : 25), "%d: %d warning blinks", d, blinks);
        if (d != CG_DIFF_EASY) {   /* the test option: a 10 s timer ends after 500 frames of play */
            int ticks, tocks, booms;
            o.bonus_s = 10;
            game_new(&o);
            CHECK(to_play(), "%d: level start not reached", d);
            cg_key(&g, CG_KEY_ENLARGE);
            for (f = 0, launched = 0, ticks = 0, tocks = 0, booms = 0; f < 3000 && !(launched > 20 && g.size != 0); f++) {
                CgSound sv[CG_MAXSND];
                int k, ns = (int)cg_take_sounds(&g, sv, CG_MAXSND);   /* of the step before */
                for (k = 0; k < ns; k++) if (sv[k].snd == CG_SND_CLOCK) { if (sv[k].offset > 2800) booms++; else if (sv[k].offset) tocks++; else ticks++; }
                g.fall[0].type = g.fall[1].type = 0; g.en_on = 0; g.loch_dir = 0;
                cg_pointer(&g, (CG_BALL_X(&g) + 3) * CG_FIX);
                if (g.kept && g.phase == CG_PLAY) { cg_button(&g, 1); cg_button(&g, 0); }
                cg_step(&g);
                if (g.phase == CG_PLAY && !g.kept) launched++;
            }
            CHECK(launched >= 499 && launched <= 503, "%d: 10 s timer ended after %d frames", d, launched);
            CHECK(ticks == 13 && tocks == 12 && booms == 1, "%d: %d ticks, %d tocks, %d booms", d, ticks, tocks, booms);
            o.bonus_s = 0;
        }
        o.cheat = 0;
        /* v2 enemies (docs/ENEMIES_V2.md): none in 6000 frames on EASY (only the loop breaker and the helper could
         * come; cheat: no game over); NORMAL and HARD have some (seeded) */
        o.cheat = 1; o.seed = 0x13579bdfu;
        game_new(&o);
        launched = 0;
        for (f = 0; f < 6000; f++) {
            cg_pointer(&g, (CG_BALL_X(&g) + 3) * CG_FIX);
            if (g.kept && g.phase == CG_PLAY) { cg_button(&g, 1); cg_button(&g, 0); }
            cg_step(&g);
            for (k = 0; k < CG_FOE_N; k++)
                if (g.foe[k].on && !g.foe[k].loop && g.foe[k].path != PATH_HELP) launched = 1;
        }
        CHECK(launched == (d != CG_DIFF_EASY), "%d: enemies %d", d, launched);
    }
}

/* v2 item 23 (René 2026-12-13): after the last life EASY / NORMAL offer to continue ("CONTINUE 9".."0", 10 s): a
 * click goes on at the level reached with 3 lives and the score frozen (v2, René 2026-12-23: kept, it grows no more,
 * shown grey); no click: the game ends with the score as it was. HARD and the demo end at once. */
static int lose_all_lives(void)   /* frames until the continue prompt or the game's end */
{
    int f;
    cg_s32 sc, hl;
    int fin;
    for (f = 0; f < 5000; f++) {
        if (g.phase == CG_PLAY) cg_key(&g, CG_KEY_LOSELIFE);
        cg_step(&g);
        if (g.phase == CG_CONTINUE || cg_result(&g, &sc, &fin, &hl) != CG_END_NONE) return f;
    }
    return -1;
}
/* v2 (René 2026-12-23): Esc asks first. In the play: pause, a second Esc ends; the button (a click, Space, Enter) or
 * P go back. At the continue prompt: Esc ends, the button continues, P does nothing. Elsewhere (the fade in) Esc does
 * nothing */
static int ended(void) { cg_s32 sc, hl; int fin; return cg_result(&g, &sc, &fin, &hl) != CG_END_NONE || g.phase == CG_FADE || g.phase == CG_BLACK; }
static void esc_asks_first(void)
{
    CgOptions o = opts();
    int k;
    cg_init(&g, &ga, &o);   /* the fade in: Esc does nothing */
    cg_key(&g, CG_KEY_QUIT);
    for (k = 0; k < 16; k++) cg_step(&g);
    CHECK(g.phase == CG_PLAY && !g.game_paused && !ended(), "Esc in the fade in: nothing (phase %d)", g.phase);
    cg_key(&g, CG_KEY_QUIT);
    cg_step(&g);
    CHECK(g.phase == CG_PLAY && g.game_paused, "first Esc: paused");
    cg_key(&g, CG_KEY_PAUSE);
    CHECK(!g.game_paused, "P: back to the game");
    cg_key(&g, CG_KEY_QUIT);
    cg_button(&g, 1); cg_button(&g, 0);
    CHECK(!g.game_paused && !ended(), "the button (a click, Space, Enter): back to the game");
    cg_key(&g, CG_KEY_QUIT);
    cg_key(&g, CG_KEY_QUIT);
    cg_step(&g);
    CHECK(ended(), "second Esc: the game ends (phase %d)", g.phase);
    /* the continue prompt */
    o = opts();
    game_new(&o);
    CHECK(lose_all_lives() >= 0 && g.phase == CG_CONTINUE, "the continue prompt");
    cg_key(&g, CG_KEY_PAUSE);   /* P: nothing */
    cg_step(&g);
    CHECK(g.phase == CG_CONTINUE && !g.game_paused, "P at the continue prompt: nothing");
    cg_button(&g, 1); cg_button(&g, 0);   /* the button (a click, Space, Enter) */
    cg_step(&g);
    CHECK(g.phase != CG_CONTINUE && !ended() && !g.game_paused && g.lives == 2, "the button continues (phase %d)", g.phase);
    o = opts();
    game_new(&o);
    CHECK(lose_all_lives() >= 0 && g.phase == CG_CONTINUE, "the continue prompt again");
    cg_key(&g, CG_KEY_QUIT);
    cg_step(&g);
    CHECK(ended(), "Esc at the continue prompt: the game ends (phase %d)", g.phase);
}

/* bug (René 2026-12-23): in the auto bonus, P then Space ended the bonus: the button in the pause only resumes */
static void button_in_the_pause_only_resumes(void)
{
    CgOptions o = opts();
    int k;
    game_new(&o);
    cg_button(&g, 1); cg_button(&g, 0);   /* the launch */
    for (k = 0; k < 20; k++) cg_step(&g);
    g.autop = 1;   /* the auto bonus on */
    cg_key(&g, CG_KEY_PAUSE);
    cg_step(&g);
    CHECK(g.game_paused && g.autop, "paused in the auto bonus");
    cg_button(&g, 1);   /* Space / Enter / a click */
    cg_step(&g);
    cg_button(&g, 0);
    cg_step(&g);
    CHECK(!g.game_paused && g.autop && !g.btn, "the button resumed only: the auto bonus stays (autop %d)", g.autop);
    cg_button(&g, 1); cg_button(&g, 0);   /* a click in the play still ends it */
    CHECK(!g.autop, "a click in the play ends the auto bonus");
}
/* v2 (René 2026-12-30): the auto bonus lasts 30 s on every difficulty (else it could play a whole level alone): the
 * tower starts half down (12 steps), the clock ticks, then the paddle glides back under the pointer. René 2027-01-01:
 * 45 s (17 steps), steering as the demo's paddle: the ball is never lost, the paddle hits change its angle */
static void auto_bonus_ends_after_45_s(void)
{
    int d, f, i, fh, end, booms, h0, kinds, k0;
    for (d = CG_DIFF_EASY; d <= CG_DIFF_HARD; d++) {
        CgOptions o = opts();
        o.difficulty = (cg_u8)d; o.cheat = 1;
        game_new(&o);
        CHECK(to_play(), "%d: level start not reached", d);
        cg_pointer(&g, 60 * CG_FIX); cg_button(&g, 1); cg_button(&g, 0);
        for (i = 0; i < 6; i++) cg_step(&g);
        CHECK(!g.kept, "%d: ball launched", d);
        fh = (32 + g.mous_x + 8 + 129) / 2;
        h0 = g.hand_x;   /* the hand under the pointer (EASY's pull aside) */
        CHECK(fall_at(13, fh, 220) && g.autop, "%d: the auto bonus caught", d);
        CHECK(g.auto_n == 17, "%d: the tower starts a quarter down (%d steps left)", d, g.auto_n);
        for (end = -1, booms = 0, kinds = 0, k0 = g.b.vx < 0 ? -g.b.vx : g.b.vx, f = 0; f < 2400 && end < 0; f++) {
            CgSound sv[CG_MAXSND];
            int k, ns;
            g.fall[0].type = g.fall[1].type = 0;   /* no other catch: it would end the bonus */
            cg_step(&g);
            ns = (int)cg_take_sounds(&g, sv, CG_MAXSND);
            for (k = 0; k < ns; k++) if (sv[k].snd == CG_SND_CLOCK && sv[k].offset > 2800) booms++;
            CHECK(g.phase == CG_PLAY, "%d: still in play (frame %d, phase %d)", d, f, g.phase);
            if (g.phase != CG_PLAY) break;
            if (!g.autop) end = f;
            if ((g.b.vx < 0 ? -g.b.vx : g.b.vx) != k0) { kinds++; k0 = g.b.vx < 0 ? -g.b.vx : g.b.vx; }   /* |vx|: the angle */
        }
        CHECK(end >= 2245 && end <= 2255 && !g.auto_n && booms == 1, "%d: ended after %d frames, %d booms", d, end, booms);
        CHECK(kinds >= 4, "%d: the auto paddle changed the ball's angle %d times", d, kinds);
        for (f = 0; f < 100; f++) { g.fall[0].type = g.fall[1].type = 0; cg_step(&g); }
        CHECK(!g.glide && g.hand_x == h0, "%d: the paddle back under the pointer (glide %d, hand %d, was %d)",
              d, g.glide, g.hand_x, h0);
    }
}
/* v2 (René 2027-01-01): bonus 18, the slow ball: every ball at 70 % of its speed for 30 s (EASY 60 s, the tower full),
 * then back to full speed an eighth every 12 frames; another bonus ends it the same way, a multi-ball keeps it, a lost
 * life ends it at once */
static int slow_dist(int frames)   /* px ball 1 rises in frames, from (100, 185) nearly straight up (no brick on the way) */
{
    int f;
    cg_s32 y0;
    ball_at(100, 185, 2, 1);
    y0 = g.b.y;
    for (f = 0; f < frames; f++) { g.fall[0].type = g.fall[1].type = 0; cg_step(&g); }
    return (int)((y0 - g.b.y) >> 8);
}
static void slow_ball_bonus(void)
{
    int d, f, fh, end, full, slow, want;
    for (d = CG_DIFF_EASY; d <= CG_DIFF_HARD; d++) {
        CgOptions o = opts();
        o.difficulty = (cg_u8)d; o.cheat = 1;
        game_new(&o);
        CHECK(to_play(), "%d: level start not reached", d);
        cg_pointer(&g, 60 * CG_FIX); cg_button(&g, 1); cg_button(&g, 0);
        for (f = 0; f < 150; f++) { ball_at(36, 170, 6, 1); cg_step(&g); }   /* past the gentle launch */
        full = slow_dist(30);
        fh = (32 + g.mous_x + 8 + 129) / 2;
        want = d == CG_DIFF_HARD ? 10 : 7;   /* 30 % of the frame's eighths: NORMAL 24 -> 7, HARD 32 -> 10 */
        CHECK(fall_at(18, fh, 220) && g.slo == want && g.slo_n == (d == CG_DIFF_EASY ? 22 : 12),
              "%d: the slow ball caught (slowing %d, tower steps %d)", d, g.slo, g.slo_n);
        slow = slow_dist(30);
        CHECK(slow * 100 >= full * 66 && slow * 100 <= full * 74, "%d: 70 %% of the speed (%d px against %d in 30 frames)",
              d, slow, full);
        for (end = -1, f = 0; f < 3100 && end < 0; f++) {   /* the ball held far from the bricks */
            g.fall[0].type = g.fall[1].type = 0;
            ball_at(36, 170, 6, 1);
            cg_step(&g);
            if (g.slo_n == 0) end = f;
        }
        want = d == CG_DIFF_EASY ? 22 * 136 : 1500;
        CHECK(end >= want - 40 && end <= want + 5 && g.slo == (d == CG_DIFF_HARD ? 10 : 7),
              "%d: the time is up after %d frames (about %d), slowing %d", d, end, want, g.slo);
        for (f = 0; f < 200 && g.slo != 0; f++) { g.fall[0].type = g.fall[1].type = 0; ball_at(36, 170, 6, 1); cg_step(&g); }
        want = (d == CG_DIFF_HARD ? 10 : 7) * 12;
        CHECK(g.slo == 0 && f >= want - 13 && f <= want + 1, "%d: back to full speed in %d frames (about %d)", d, f, want);
    }
    {   /* NORMAL: another bonus ends it step by step, a multi-ball keeps it, a lost life ends it at once */
        CgOptions o = opts();
        o.cheat = 1;
        game_new(&o);
        to_play();
        cg_pointer(&g, 60 * CG_FIX); cg_button(&g, 1); cg_button(&g, 0);
        for (f = 0; f < 6; f++) cg_step(&g);
        fh = (32 + g.mous_x + 8 + 129) / 2;
        CHECK(fall_at(18, fh, 220) && g.slo == 7, "caught (slowing %d)", g.slo);
        CHECK(fall_at(17, fh, 220) && g.slo_n != 0 && g.slo == 7 && g.xballs == 1, "one more ball keeps it (steps %d, "
              "slowing %d, %d balls more)", g.slo_n, g.slo, g.xballs);
        CHECK(fall_at(11, fh, 220) && g.slo_n == 0 && g.slo == 7 && g.big_n != 0, "enlarge ends it (steps %d, slowing %d)",
              g.slo_n, g.slo);
        for (f = 0; f < 90; f++) { g.fall[0].type = g.fall[1].type = 0; ball_at(36, 170, 6, 1); cg_step(&g); }
        CHECK(g.slo == 0, "then back to full speed (slowing %d)", g.slo);
        CHECK(fall_at(18, fh, 220) && g.slo == 7, "caught again (slowing %d)", g.slo);
        cg_key(&g, CG_KEY_LOSELIFE);
        cg_step(&g);
        CHECK(g.slo == 0 && g.slo_n == 0, "a lost life ends it at once (slowing %d, steps %d)", g.slo, g.slo_n);
    }
}
/* the lit boxes of the power tower (bands 1..23; 0 is not shown, 24 shares the last box) */
static int tower_lit(void)
{
    int k, n = 0;
    for (k = 1; k < 24; k++) n += band_dark(g.pw_col[k]) == 0;
    return n;
}
/* steps n frames (no other catch, the ball kept in the air); the strokes of the fill sound; 1 = the lit boxes never
 * grew by more than one a frame */
static int tower_steps(int n, int *strokes)
{
    int f, k, ok = 1;
    for (f = 0; f < n; f++) {
        CgSound sv[CG_MAXSND];
        int ns, lit = tower_lit();
        g.fall[0].type = g.fall[1].type = 0;
        if (g.b.y > 150 * CG_FIX && g.b.vy > 0) g.b.vy = (cg_s16)-g.b.vy;
        cg_step(&g);
        ns = (int)cg_take_sounds(&g, sv, CG_MAXSND);
        for (k = 0; k < ns; k++) *strokes += sv[k].snd == CG_SND_SCORE && sv[k].chan == 3;
        if (tower_lit() > lit + 1) ok = 0;
    }
    return ok;
}
/* v2 (René 2026-12-31): the power tower is empty at rest; a catch fills it, a box per frame with the fill sound, to
 * the time it gives (60 s full, the auto bonus's 45 s three quarters, René 2027-01-01); the level end fills it up (the level's 1,150 points
 * meanwhile), holds it until the fanfare ends, then fades; a new level and a lost life start empty */
static void power_tower_empty_at_rest(void)
{
    int fh, strokes = 0, f;
    cg_s32 sc;
    CgOptions o = opts();
    o.cheat = 1;
    game_new(&o);
    CHECK(to_play(), "level start not reached");
    CHECK(tower_lit() == 0, "empty at the start (%d lit)", tower_lit());
    cg_pointer(&g, 60 * CG_FIX); cg_button(&g, 1); cg_button(&g, 0);
    for (f = 0; f < 6; f++) cg_step(&g);
    CHECK(tower_steps(100, &strokes) && tower_lit() == 0 && strokes == 0, "empty in play (%d lit, %d strokes)", tower_lit(), strokes);
    fh = (32 + g.mous_x + 8 + 129) / 2;
    CHECK(fall_at(11, fh, 220) && g.big_n == 22, "enlarge caught (%d steps)", g.big_n);
    CHECK(tower_steps(30, &strokes), "the enlarge fill: a box per frame");
    CHECK(tower_lit() == 22 && strokes == 11, "filled for 60 s: %d lit, %d strokes of the fill sound", tower_lit(), strokes);
    fh = (32 + g.mous_x + 8 + 129) / 2;
    CHECK(fall_at(13, fh, 220) && g.auto_n == 17, "auto caught (%d steps)", g.auto_n);
    strokes = 0;
    /* 45 s = 16 steps of 136 frames and a first one of 74: after 30 frames still 17 boxes; down from 22: no fill sound */
    CHECK(tower_steps(30, &strokes) && tower_lit() == 17 && strokes == 0, "the auto bonus: three quarters (%d lit, %d strokes)", tower_lit(), strokes);
    cg_key(&g, CG_KEY_LOSELIFE);
    for (f = 0; f < 500 && !(g.phase == CG_PLAY && g.kept); f++) cg_step(&g);
    CHECK(g.phase == CG_PLAY && tower_lit() == 0, "empty after a lost life (%d lit)", tower_lit());
    /* the level end */
    sc = g.score;
    cg_key(&g, CG_KEY_NEXTLEVEL);
    for (f = 0; f < 500 && g.phase != CG_PDOWN; f++) cg_step(&g);   /* (the paddle slides out through the gate first) */
    CHECK(g.phase == CG_PDOWN, "the level end (phase %d)", g.phase);
    sc = g.score;
    for (f = 0; f < 200 && g.phase == CG_PDOWN; f++) {
        int lit = tower_lit();
        cg_step(&g);
        CHECK(tower_lit() <= lit + 1, "the level end's fill: a box per frame (frame %d)", f);
    }
    CHECK(f == 69 && tower_lit() == 23 && g.score - sc == 115, "the level end: %d frames, %d lit, +%d", f, tower_lit(), (int)(g.score - sc));
    CHECK(to_play() && g.level_no == 2 && tower_lit() == 0, "the next level starts empty (level %d, %d lit)", g.level_no, tower_lit());
}

static void continue_after_game_over(void)
{
    int d, f, fin, r;
    cg_s32 sc, hl;
    for (d = CG_DIFF_EASY; d <= CG_DIFF_HARD; d++) {
        CgOptions o = opts();
        o.difficulty = (cg_u8)d; o.level = 5;
        game_new(&o);
        CHECK(to_play(), "%d: level start", d);
        g.score = 1234;
        CHECK(lose_all_lives() >= 0, "%d: game over reached", d);
        if (d == CG_DIFF_HARD) {
            r = cg_result(&g, &sc, &fin, &hl);
            CHECK(g.phase != CG_CONTINUE && r == CG_END_OVER && sc == 12340, "HARD: no continue (phase %d end %d score %d)",
                  g.phase, r, (int)sc);
            continue;
        }
        CHECK(g.phase == CG_CONTINUE && g.cont_n == 9, "%d: the continue prompt (phase %d)", d, g.phase);
        for (f = 0; f < 120; f++) cg_step(&g);   /* 2.4 s: the digit counts down */
        CHECK(g.phase == CG_CONTINUE && g.cont_n == 7, "%d: countdown at %d", d, g.cont_n);
        cg_button(&g, 1); cg_button(&g, 0);
        CHECK(to_play(), "%d: back in play", d);
        CHECK(g.lives == 2 && g.score == 1234 && g.frozen && g.level_no == 5 && g.kept, "%d: lives %d score %d frozen %d level %d",
              d, g.lives, (int)g.score, g.frozen, g.level_no);
        {   /* the frozen score: brick hits (the auto paddle) and a level change (the power tower's count) add nothing */
            int k, before = 0, after = 0, max = 0, moved = 0;
            cg_s32 pl = g.place, pt = g.points;   /* they follow the score: frozen too */
            for (k = 0; k < 176; k++) if (g.z[14 + k]) before++;
            cg_button(&g, 1); cg_button(&g, 0);   /* the launch (a click would end the auto paddle) */
            cg_step(&g);
            g.autop = 1;
            for (f = 0; f < 1500; f++) {
                cg_step(&g);
                if (g.score > max) max = (int)g.score;
                if (g.place != pl || g.points != pt) moved++;
            }
            for (k = 0; k < 176; k++) if (g.z[14 + k]) after++;
            /* (2026-12-31, the brick rows from y 7: 2 bricks in the 1500 frames, was 12; any brick shows the frozen score) */
            CHECK(after < before && max == 1234 && g.lives >= 1, "%d: frozen: bricks %d -> %d, score up to %d, lives %d", d,
                  before, after, max, g.lives);
            g.autop = 0; g.cheat = 1;
            cg_key(&g, CG_KEY_NEXTLEVEL);
            for (f = 0; f < 3000 && !(g.level_no == 6 && g.phase == CG_PLAY && g.kept); f++) {
                cg_step(&g);
                if (g.score > max) max = (int)g.score;
                if (g.place != pl || g.points != pt) moved++;
            }
            g.cheat = 0;
            CHECK(!moved, "%d: frozen: place / points changed in %d frames", d, moved);
            CHECK(g.level_no == 6 && max == 1234, "%d: frozen: level %d, score up to %d", d, g.level_no, max);
        }
        /* again, no click: after the countdown the game ends with the frozen score */
        CHECK(lose_all_lives() >= 0 && g.phase == CG_CONTINUE, "%d: second prompt", d);
        for (f = 0; f < 700 && (r = cg_result(&g, &sc, &fin, &hl)) == CG_END_NONE; f++) cg_step(&g);
        CHECK(r == CG_END_OVER && sc == 12340 && f >= 500, "%d: no click: end %d score %d after %d frames", d, r, (int)sc, f);
    }
    {   /* the demo: no prompt */
        CgOptions o = opts();
        int seen;
        o.demo = 1;
        game_new(&o);
        seen = 0;
        for (f = 0; f < 60000 && (r = cg_result(&g, &sc, &fin, &hl)) == CG_END_NONE; f++) {
            cg_step(&g);
            if (g.phase == CG_CONTINUE) seen = 1;
        }
        CHECK(!seen && r == CG_END_DEMO, "demo: prompt %d, end %d after %d frames", seen, r, f);
    }
}

/* item 40: the blended picture (cg_render_at) at a = 0 is the step before's picture, at 256 the last step's
 * (compared as colour indices: the colour cycling changes the colours every step); only steps where nothing but
 * the ball moved (bricks, HUD, lives the same, no enemy, no falling bonus, the paddle still) */
static CgRender rnd_r;
static cg_u32 rnd_out[CG_W * CG_H];
static cg_u8 idx_prev[CG_W * CG_H], idx_0[CG_W * CG_H];
static void blend_ends_are_the_two_steps(void)
{
    CgOptions o = opts();
    int f, same = 0, diff = 0, mid = 0, have = 0;
    CHECK(cg_render_init(&rnd_r, fd.gfx, fd.gfx_len), "gfx.bin");
    game_new(&o);
    CHECK(to_play(), "level start not reached");
    cg_button(&g, 1); cg_button(&g, 0);
    for (f = 0; f < 400; f++) {
        const CgView *p = &g.prev, *c;
        CgView pv = *p;
        cg_s32 sc = g.view.score, pt = g.view.points;
        cg_step(&g);
        c = &g.view;
        if (have && c->phase == CG_PLAY && pv.phase == CG_PLAY && !c->kept && !pv.kept && !c->en_on && !pv.en_on &&
            !c->rub.on && !pv.rub.on && !c->fall[0].h && !pv.fall[0].h && !c->fall[1].h && !pv.fall[1].h && !c->xballs && c->score == sc && c->points == pt && c->lives == pv.lives &&
            !memcmp(c->z, g.prev.z, sizeof c->z) && !memcmp(c->fade, g.prev.fade, sizeof c->fade) && c->pad_x == g.prev.pad_x) {
            cg_render_at(&rnd_r, &g, 0, rnd_out);
            memcpy(idx_0, rnd_r.idx, sizeof idx_0);
            if (!memcmp(idx_0, idx_prev, sizeof idx_0)) same++; else diff++;
            cg_render_at(&rnd_r, &g, 128, rnd_out);
            if (memcmp(rnd_r.idx, idx_0, sizeof idx_0)) mid++;   /* half way: the ball elsewhere */
        }
        cg_render(&rnd_r, &g, rnd_out);
        memcpy(idx_prev, rnd_r.idx, sizeof idx_prev);
        have = 1;
    }
    CHECK(same > 100 && !diff && mid > same / 2, "a = 0 as the step before: %d same, %d different; half way moved: %d",
          same, diff, mid);
}

/* v2 item 39: the rubble of a cleared row clears the row (not the indestructible brick) and ends by itself; the game goes on */
static void rubble_pieces_ok(int row, int f)
{
    int i, k;
    for (i = 0; i < CG_RUB_N; i++) {
        const CgPiece *p = g.rub.p + i;
        for (k = 0; k < p->n; k++) {
            int y = p->top + k - 7;
            CHECK(y >= 0 && y < CG_RUB_END + 3 - 7 && p->skip + p->n <= 4 && (y >= 128 || !g.z[14 + (y >> 3) * 11 + CG_RUB_COL(i)]), "row %d frame %d piece %d: row %d", row, f, i, y);
        }
        if (CG_RUB_UP(i) && p->live && p[-CG_RUB_PER / 2].live) CHECK(p->y < p[-CG_RUB_PER / 2].y + 4 * 128, "row %d frame %d: piece %d overtakes", row, f, i);
    }
}
static void row_clear_rubble(void)
{
    static const cg_u8 ROW[11] = {1, 8, 2 * 32 + 7, 0, 9, 14, 3, 4, 14, 5, 6};
    CgOptions o = opts();
    int i, row, f, moved;
    CHECK(cg_render_init(&rnd_r, fd.gfx, fd.gfx_len), "gfx.bin");
    for (row = 0; row < 16; row += 5) {
        cg_s32 score, by;
        game_new(&o);
        CHECK(to_play(), "level start not reached");
        for (i = 0; i < 176; i++) g.z[14 + i] = 0;
        g.z[14 + (row ? 0 : 33)] = 3 * 32 + 7;            /* something is left, out of the way */
        for (i = 0; i < 11; i++) g.z[14 + row * 11 + i] = ROW[i];
        g.bb_state = 0;   /* z written directly: the brick box from the whole field */
        cg_button(&g, 1); cg_button(&g, 0);
        for (i = 0; i < 4; i++) cg_step(&g);
        score = g.score;
        CHECK(!g.kept && cg_row_clear(&g, row, 5) && !cg_row_clear(&g, 0, 0), "row %d: start", row);
        for (f = moved = 0; g.rub.on && f < 200; f++) {
            by = g.b.y;
            cg_step(&g);
            if (g.b.y != by) moved++;
            CHECK(g.rub.nchg <= 2, "row %d frame %d: %d bricks changed", row, f, g.rub.nchg);
            rubble_pieces_ok(row, f);
            if (f == 5) {
                cg_key(&g, CG_KEY_PAUSE); i = g.rub.h; by = g.b.y; cg_step(&g);
                CHECK(g.rub.h == i && g.b.y == by, "not paused"); cg_key(&g, CG_KEY_PAUSE);
            }
            cg_render(&rnd_r, &g, rnd_out);
        }
        /* v2: after the pause at frame 5 the game stands still 25 frames, then the ball speeds up from a quarter of its
         * speed (some frames without a whole sub-step) */
        CHECK(!g.rub.on && f > 25 && f < 95 && moved <= f - 25 && moved >= f - 30, "row %d: %d frames, the ball moved in %d", row, f, moved);
        for (i = 0; i < 11; i++) CHECK(g.z[14 + row * 11 + i] == (ROW[i] == 8 ? 8 : 0), "row %d col %d: %d left", row, i, g.z[14 + row * 11 + i]);
        CHECK(g.score == score && g.phase == CG_PLAY && !g.cleared, "score, phase or level changed");
    }
}
/* through a hit of the ball: the score of the original; the last row of the level halts the game until the effect is over */
static void row_clear_by_the_ball(void)
{
    CgOptions o = opts();
    int i, f, halted = 0;
    cg_s32 score, by = 0;
    game_new(&o);
    CHECK(to_play(), "level start not reached");
    for (i = 0; i < 176; i++) g.z[14 + i] = 0;
    for (i = 0; i < 11; i++) g.z[14 + 9 * 11 + i] = 14;
    g.bb_state = 0;   /* z written directly: the brick box from the whole field */
    score = g.score;
    cg_button(&g, 1); cg_button(&g, 0);
    for (f = 0; f < 300 && !g.rub.on; f++) cg_step(&g);
    CHECK(g.rub.on && g.cleared && g.pending_next && g.score == score + 15, "the hit: cleared %d, score + %d", g.cleared, (int)(g.score - score));
    for (by = g.b.y; g.rub.on && halted < 200; halted++) {
        cg_step(&g);
        CHECK(!g.rub.on || (g.phase == CG_PLAY && g.b.y == by), "frame %d: not halted", halted);   /* (over: the level change starts in the same step) */
    }
    CHECK(halted > 25 && halted < 70, "%d frames", halted);
    for (f = 0; f < 5 && g.phase == CG_PLAY; f++) cg_step(&g);
    CHECK(g.phase != CG_PLAY, "no level change");
}
/* the ball flies through the row that is about to break; other bricks are hit as usual; a second row vanishes at once */
static void row_clear_and_other_bricks(void)
{
    CgOptions o = opts();
    int i, f, other = 0;
    game_new(&o);
    CHECK(to_play(), "level start not reached");
    for (i = 0; i < 176; i++) g.z[14 + i] = 0;
    for (i = 0; i < 11; i++) { g.z[14 + 12 * 11 + i] = 1; g.z[14 + 8 * 11 + i] = 14; g.z[14 + i] = 1; }
    g.bb_state = 0;   /* z written directly: the brick box from the whole field */
    cg_button(&g, 1); cg_button(&g, 0);
    cg_step(&g);
    g.b.y = 112 * CG_FIX; g.b.vy = (cg_s16)(g.b.vy < 0 ? g.b.vy : -g.b.vy);   /* just below row 12 (y 103..110), upwards */
    CHECK(cg_row_clear(&g, 12, 0), "start");
    for (f = 0; f < 200 && g.rub.on; f++) {
        cg_step(&g);
        rubble_pieces_ok(12, f);
        if (!other) { int n = 0; for (i = 0; i < 11; i++) n += g.z[14 + 8 * 11 + i] != 0; if (!n) other = f + 1; }
    }
    CHECK(!g.rub.on && other > 0 && other < 40, "the row above: hit at frame %d", other);
    CHECK(!g.cleared && g.z[14] == 1, "the top row is left");
}
/* a ball lost during the effect: the rubble falls on, the level goes on afterwards */
static void row_clear_and_lost_ball(void)
{
    CgOptions o = opts();
    int i, f;
    game_new(&o);
    CHECK(to_play(), "level start not reached");
    cg_button(&g, 1); cg_button(&g, 0);
    for (i = 0; i < 4; i++) cg_step(&g);
    for (i = 0; i < 11; i++) g.z[14 + 3 * 11 + i] = 2;
    g.bb_state = 0;   /* z written directly: the brick box from the whole field */
    CHECK(cg_row_clear(&g, 3, 10), "start");
    cg_step(&g);
    cg_key(&g, CG_KEY_LOSELIFE);
    CHECK(g.phase == CG_EXPLODE, "phase %d", g.phase);
    for (f = 0; f < 100 && g.rub.on; f++) { cg_step(&g); rubble_pieces_ok(3, f); cg_render(&rnd_r, &g, rnd_out); }
    CHECK(!g.rub.on && f < 70, "the rubble stopped");
    for (i = 0; i < 11; i++) CHECK(!g.z[14 + 3 * 11 + i], "col %d left", i);
    CHECK(to_play(), "no new ball");
}

/* v2 (René 2026-12-20): no ball in the picture while the paddle leaves through the door: the picture is the same
 * wherever the balls are (in play it is not) */
static int ball_in_picture(void)
{
    cg_render(&rnd_r, &g, rnd_out);
    memcpy(idx_0, rnd_r.idx, sizeof idx_0);
    g.view.bx = 100; g.view.by = 140; g.view.xballs = 1; g.view.xbx[0] = 60; g.view.xby[0] = 150;
    cg_render(&rnd_r, &g, rnd_out);
    return memcmp(idx_0, rnd_r.idx, sizeof idx_0) != 0;
}
static void no_ball_while_the_paddle_leaves(void)
{
    CgOptions o = opts();
    int f, seen = 0;
    CHECK(cg_render_init(&rnd_r, fd.gfx, fd.gfx_len), "gfx.bin");
    o.cheat = 1;
    game_new(&o);
    CHECK(to_play(), "level start not reached");
    cg_step(&g);
    CHECK(ball_in_picture(), "no ball in play");
    cg_key(&g, CG_KEY_NEXTLEVEL);
    for (f = 0; f < 100; f++) {
        cg_step(&g);
        if (g.phase != CG_SLIDE) break;
        seen += ball_in_picture();
    }
    CHECK(f > 10 && f < 100 && !seen, "slide of %d frames, a ball in %d", f, seen);
}

/* v2: no coconut game: every level change goes straight to the next level with the next picture (after the last the first) */
static void level_changes_without_coconut_game(void)
{
    CgOptions o = opts();
    int change, i;
    o.cheat = 1;
    game_new(&o);
    CHECK(g.pic_no == 1, "a new game: pic %d", (int)g.pic_no);
    for (change = 1; change <= CG_PICS + 1; change++) {
        cg_s32 level = g.level_no;
        cg_key(&g, CG_KEY_NEXTLEVEL);
        for (i = 0; g.level_no == level && i < 2000; i++) cg_step(&g);
        CHECK(g.level_no == level + 1 && g.pic_no == change % CG_PICS + 1, "change %d: level %d pic %d", change,
              (int)g.level_no, (int)g.pic_no);
        for (i = 0; g.phase != CG_PLAY && i < 2000; i++) cg_step(&g);
        CHECK(g.phase == CG_PLAY, "change %d: phase %d", change, g.phase);
    }
}

/* ---------------------------------------------------------------- menu, hall of fame */
/* v2 (René 2026-12-18): the menu fades in from black (CG_MENU_FADE_IN frames) and out when leaving (CG_MENU_FADE_OUT) */
static void menu_fades_in_and_out(void)
{
    static CgMenu m;
    CgMenuOpt o;
    int i, v, last;
    memset(&o, 0, sizeof o);
    o.stage = 'A'; o.music = 1; o.effects = 1; o.idle_next = CG_M_DEMO; o.idle_frames = CG_MENU_IDLE;
    cg_menu_init(&m, &o);
    CHECK(cg_fade_comp(15, cg_menu_fade_up(&m), cg_menu_fade_down(&m)) == 0, "starts black");
    for (i = 0, last = 0; i < CG_MENU_FADE_IN; i++) {
        cg_menu_step(&m);
        v = cg_fade_comp(15, cg_menu_fade_up(&m), cg_menu_fade_down(&m));
        CHECK(v == (i + 1 < 15 ? i + 1 : 15) && v >= last, "fade in frame %d: the brightest component %d after %d", i, v, last);
        last = v;
    }
    CHECK(last == 15, "full brightness after %d frames (%d)", CG_MENU_FADE_IN, last);
    cg_menu_step(&m);
    CHECK(cg_fade_comp(15, cg_menu_fade_up(&m), cg_menu_fade_down(&m)) == 15, "stays full");
    cg_menu_key(&m, CG_MK_ENTER);
    for (i = 0, last = 15; i < CG_MENU_FADE_OUT; i++) {
        cg_menu_step(&m);
        v = cg_fade_comp(15, cg_menu_fade_up(&m), cg_menu_fade_down(&m));
        CHECK(v <= last && v >= 0, "fade out frame %d: %d after %d", i, v, last);
        last = v;
    }
    CHECK(last == 0 && m.wipe_done, "black at the end (%d)", last);
    cg_menu_init(&m, &o);
    for (i = 0; i < 10; i++) cg_menu_step(&m);
    last = cg_fade_comp(15, cg_menu_fade_up(&m), cg_menu_fade_down(&m));
    cg_menu_key(&m, CG_MK_HISC);   /* left during the fade in: it stops, the fade out goes on from there */
    for (i = 0; i < 10; i++) { cg_menu_step(&m); v = cg_fade_comp(15, cg_menu_fade_up(&m), cg_menu_fade_down(&m)); CHECK(v <= last, "leaving at %d: %d", last, v); last = v; }
    CHECK(m.appear == 10, "the fade in stops when the fade out starts (%d)", m.appear);
}

static void menu_h_opens_hall_of_fame(void)
{
    static CgMenu m;
    CgMenuOpt o, s;
    int n = 0, choice, idle;
    memset(&o, 0, sizeof o);
    o.stage = 'A'; o.music = 1; o.effects = 1; o.idle_next = CG_M_DEMO; o.idle_frames = CG_MENU_IDLE;
    cg_menu_init(&m, &o);
    cg_menu_step(&m);
    cg_menu_key(&m, CG_MK_HISC);
    while (!cg_menu_result(&m, &choice, &s, &idle) && n < 1000) { cg_menu_step(&m); n++; }
    CHECK(n == CG_MENU_FADE_OUT, "fade out: %d frames", n);   /* v2: 50 (the original's DelScrLine wipe: 64) */
    CHECK(choice == CG_M_HISC && !idle, "choice %d idle %d", choice, idle);
}

/* v2 (item 56): the menu's music fades out with the wipe into the game / demo, not into the hall of fame */
static void menu_music_fades_with_the_wipe(void)
{
    static CgMenu m;
    CgMenuOpt o;
    int i, v, last = 128;
    memset(&o, 0, sizeof o);
    o.stage = 'A'; o.music = 1; o.effects = 1; o.idle_next = CG_M_DEMO; o.idle_frames = CG_MENU_IDLE;
    cg_menu_init(&m, &o);
    cg_menu_step(&m);
    CHECK(cg_menu_music_volume(&m) == -1, "no fade before the wipe");
    cg_menu_key(&m, CG_MK_ENTER);   /* START */
    for (i = 0; i < CG_MENU_FADE_OUT; i++) {
        cg_menu_step(&m);
        v = cg_menu_music_volume(&m);
        CHECK(v >= 0 && v < last + (v == 0), "frame %d: volume %d after %d", i, v, last);
        last = v;
    }
    CHECK(last == 0, "end volume %d", last);
    cg_menu_init(&m, &o);
    cg_menu_key(&m, CG_MK_HISC);
    cg_menu_step(&m);
    CHECK(cg_menu_music_volume(&m) == -1, "plays on into the hall of fame");
}

static CgHiscore hs;
static double hs_acc;
static void hs_drag(double dy)   /* the flow's touch drag: 3 lores pixels = 1 count, whole counts, the rest kept */
{
    double n;
    if (hs.closed) return;
    hs_acc += -dy / 3.0;
    n = hs_acc < 0 ? -(double)(long)(-hs_acc) : (double)(long)hs_acc;
    if (n != 0.0) { hs_acc -= n; cg_hiscore_scroll(&hs, (int)n); }
}

static void hiscore_name_entry_saves_and_cheat(void)
{
    const char *name = "AMIGA 88";
    int i, row = -1;
    /* too low: no entry (the flow does not open the hall of fame at all, like DoHiScore) */
    CHECK(!cg_hiscore_qualifies(default_list, 10) && !cg_hiscore_qualifies(default_list, 0), "low scores qualify");
    CHECK(cg_hiscore_qualifies(default_list, 50000), "50000 does not qualify");
    cg_hiscore_init(&hs, cg_hiscore_section(asset_data[A_HISCORE], 0), default_list, 2, 10, 1);
    CHECK(hs.result == CG_HR_NOENTRY, "result %d", hs.result);
    /* 50000 makes the list. v2 (René 2026-12-25): the name first (no Herby), type AMIGA 88 (cheat), Enter, then Herby
     * walks in, hammers the name into the row a letter per stroke, jumps away; list, Esc */
    cg_hiscore_init(&hs, cg_hiscore_section(asset_data[A_HISCORE], 0), default_list, 2, 50000, 1);
    for (i = 0; i < CG_HI_FADE_IN - 1; i++) cg_hiscore_step(&hs);
    CHECK(!cg_hiscore_entering_name(&hs), "no name entry during the opening");
    cg_hiscore_key(&hs, CG_HK_CHAR, 'X');
    CHECK(hs.ptr == 0, "a key during the opening types nothing: ptr %d", hs.ptr);
    cg_hiscore_step(&hs);
    CHECK(cg_hiscore_entering_name(&hs), "the name entry starts when the screen is complete");
    {   /* the cursor blinks at the next letter's cell: on and off CG_HI_CURSOR_BLINK frames each */
        int on = 0, off = 0;
        for (i = 0; i < 100; i++) {
            cg_hiscore_step(&hs);
            if (cg_hiscore_cursor(&hs) == 0) on++;
            else if (cg_hiscore_cursor(&hs) == -1) off++;
        }
        CHECK(on > 30 && off > 30 && on + off == 100, "the cursor blinks at cell 0: on %d off %d", on, off);
    }
    CHECK(hs.b.x == 0 && !hs.b.drawn, "Herby waits for the name: x %d drawn %d", hs.b.x, hs.b.drawn);
    cg_hiscore_mouse_down(&hs, 1);   /* a click does not close while the name is typed */
    CHECK(hs.result == CG_HR_NONE, "click during the name entry: result %d", hs.result);
    for (i = 0; name[i]; i++) { cg_hiscore_key(&hs, CG_HK_CHAR, name[i]); cg_hiscore_step(&hs); }
    CHECK(!hs.b.drawn && hs.b.seq == 0, "typing does not bring Herby: drawn %d seq %d", hs.b.drawn, hs.b.seq);
    cg_hiscore_key(&hs, CG_HK_ENTER, 0);
    CHECK(hs.saved, "saved after Enter");
    hs.saved = 0;
    CHECK(hs.cheat, "cheat on");
    CHECK(!cg_hiscore_entering_name(&hs) && hs.nphase == CG_HN_WALK && hs.name_len == 6 && hs.row_n == 0,
          "Enter: Herby walks in (phase %d, name length %d, row %d)", hs.nphase, hs.name_len, hs.row_n);
    CHECK(!memcmp(hs.sign, " CRACK  ", 8), "the sign shows the cheat's name: '%.8s'", hs.sign);
    for (i = 0; i < 40; i++) { cg_hiscore_step(&hs); if (cg_hiscore_cursor(&hs) >= 0) break; }
    CHECK(i == 40, "no cursor after Enter");
    for (i = 0; i < 40; i++) cg_hiscore_step(&hs);   /* 80 frames of the walk now */
    for (i = 0; i < 100; i++) if (hs.entries[i].score == 5000) { row = i; break; }
    CHECK(row >= 0 && !memcmp(hs.entries[row].name, " CRACK  ", 8), "row %d", row);
    CHECK(hs.b.drawn && hs.b.x > 60 && hs.b.x < 100, "Herby walks in from the left edge: x %d", hs.b.x);
    cg_hiscore_mouse_down(&hs, 1);   /* Herby walks in: a click does not close */
    for (i = 0; hs.nphase == CG_HN_WALK && i < 2000; i++) cg_hiscore_step(&hs);
    CHECK(hs.nphase == CG_HN_HAMMER && hs.b.x == 244 && hs.row_n == 0, "he arrives and hammers: phase %d x %d row %d",
          hs.nphase, hs.b.x, hs.row_n);
    {   /* a letter per stroke: row_n grows by one at the hammer's strike picture, never by more */
        int last = 0, ok = 1, strikes = 0, frames = 0;
        for (i = 0; hs.nphase == CG_HN_HAMMER && i < 2000; i++) {
            cg_hiscore_step(&hs);
            frames++;
            if (hs.row_n != last) {
                if (hs.row_n != last + 1 || hs.b.frame != CG_HI_HAMMER_HIT) ok = 0;
                strikes++;
                last = hs.row_n;
            }
        }
        CHECK(ok && strikes == 6 && hs.row_n == 6 && hs.nphase == CG_HN_WAIT,
              "6 letters in 6 strokes (%d, ok %d, phase %d) in %d frames", strikes, ok, hs.nphase, frames);
        CHECK(frames < 6 * 40, "the hammering takes %d frames", frames);
    }
    cg_hiscore_mouse_down(&hs, 1);   /* nor while he hammers / waits */
    CHECK(hs.result == CG_HR_NONE, "click during the hammering: result %d", hs.result);
    for (i = 0; hs.nphase == CG_HN_WAIT && i < 200; i++) cg_hiscore_step(&hs);
    CHECK(hs.nphase == CG_HN_JUMP && hs.b.x == 244, "he stays at one place until the jump: x %d", hs.b.x);
    for (i = 0; i < 200; i++) cg_hiscore_step(&hs);
    CHECK(hs.nphase == CG_HN_LIST, "he jumped away: phase %d", hs.nphase);
    cg_hiscore_key(&hs, CG_HK_ESC, 0);
    CHECK(hs.result == CG_HR_CLOSED, "result %d", hs.result);
    /* an empty name: Herby walks in and jumps away without hammering */
    cg_hiscore_init(&hs, cg_hiscore_section(asset_data[A_HISCORE], 0), default_list, 2, 50000, 1);
    for (i = 0; !cg_hiscore_entering_name(&hs) && i < 2000; i++) cg_hiscore_step(&hs);
    cg_hiscore_key(&hs, CG_HK_ENTER, 0);
    for (i = 0; hs.nphase == CG_HN_WALK && i < 2000; i++) cg_hiscore_step(&hs);
    CHECK(hs.nphase == CG_HN_WAIT && hs.row_n == 0, "empty name: no hammering (phase %d)", hs.nphase);
}

/* v2: the name entry takes only characters font.bin can show ('?', '=' and others do nothing, Herby does not
 * chisel); Backspace clears the place with a space (the original wrote ',') */
static void hiscore_name_entry_glyphs_and_backspace(void)
{
    int i;
    cg_hiscore_init(&hs, cg_hiscore_section(asset_data[A_HISCORE], 0), default_list, 2, 50000, 1);
    for (i = 0; !cg_hiscore_entering_name(&hs) && i < 2000; i++) cg_hiscore_step(&hs);
    CHECK(cg_hiscore_entering_name(&hs), "name entry reached");
    cg_hiscore_key(&hs, CG_HK_CHAR, 'B');
    cg_hiscore_key(&hs, CG_HK_CHAR, '?');
    cg_hiscore_key(&hs, CG_HK_CHAR, '=');
    cg_hiscore_key(&hs, CG_HK_CHAR, '!');
    cg_hiscore_key(&hs, CG_HK_CHAR, ',');
    CHECK(hs.ptr == 1 && !memcmp(hs.sign, "B       ", 8), "no-glyph keys ignored: ptr %d '%.8s'", hs.ptr, hs.sign);
    cg_hiscore_key(&hs, CG_HK_CHAR, 'O');
    cg_hiscore_key(&hs, CG_HK_CHAR, 'B');
    cg_hiscore_key(&hs, CG_HK_BACKSPACE, 0);
    CHECK(hs.ptr == 2 && !memcmp(hs.sign, "BO      ", 8), "Backspace writes a space: ptr %d '%.8s'", hs.ptr, hs.sign);
    cg_hiscore_key(&hs, CG_HK_CHAR, '-');
    CHECK(!memcmp(hs.sign, "BO-     ", 8), "'-' typed over the cleared place: '%.8s'", hs.sign);
    cg_hiscore_init(&hs, cg_hiscore_section(asset_data[A_HISCORE], 0), default_list, 2, 50000, 1);
    for (i = 0; !cg_hiscore_entering_name(&hs) && i < 2000; i++) cg_hiscore_step(&hs);
    cg_hiscore_key(&hs, CG_HK_CHAR, '?');
    CHECK(hs.ptr == 0 && hs.b.seq == 0, "an ignored key types nothing: ptr %d seq %d", hs.ptr, hs.b.seq);
}

/* v2 (René 2026-12-27): the name entry times out after CG_HI_IDLE without input: the entry is dropped (never saved),
 * back to the menu; the list after an entry closes the same way; Herby's walk / hammer / jump do not count */
static void hiscore_name_entry_times_out(void)
{
    cg_s32 shown;
    char nm[8];
    int i;
    cg_hiscore_init(&hs, cg_hiscore_section(asset_data[A_HISCORE], 0), default_list, CG_HI_NEW, 50000, 1);
    for (i = 0; !cg_hiscore_entering_name(&hs) && i < 2000; i++) cg_hiscore_step(&hs);
    cg_hiscore_key(&hs, CG_HK_CHAR, 'A');
    for (i = 0; i < CG_HI_IDLE - 1; i++) cg_hiscore_step(&hs);
    CHECK(hs.result == CG_HR_NONE && cg_hiscore_entering_name(&hs), "name: open 1 frame before 96 s (result %d)", hs.result);
    cg_hiscore_key(&hs, CG_HK_CHAR, '?');   /* any key counts as input, also one without a glyph */
    for (i = 0; i < CG_HI_IDLE - 1; i++) cg_hiscore_step(&hs);
    CHECK(hs.result == CG_HR_NONE, "name: a key starts the 96 s again (result %d)", hs.result);
    cg_hiscore_step(&hs);
    CHECK(hs.result == CG_HR_TIMEOUT && hs.wipe == 0 && !hs.saved, "name: timed out, not saved (result %d saved %d)",
          hs.result, hs.saved);
    CHECK(!cg_hiscore_entering_name(&hs) && cg_hiscore_cursor(&hs) == -1 && !cg_hiscore_entry(&hs, &shown, nm),
          "timed out: no name entry, no cursor, nothing to resume");
    cg_hiscore_key(&hs, CG_HK_CHAR, 'B');
    cg_hiscore_key(&hs, CG_HK_ENTER, 0);
    CHECK(hs.ptr == 1 && !hs.saved && hs.nphase == CG_HN_NAME, "keys after the timeout do nothing (ptr %d saved %d)",
          hs.ptr, hs.saved);
    for (i = 0; i < 100; i++) CHECK(!memcmp(hs.defaults[i].name, default_list[i].name, 8) &&
                                    hs.defaults[i].score == default_list[i].score, "stored list unchanged at %d", i);
    /* the list after an entry: Enter, Herby's work (no count), then 96 s idle on the list */
    cg_hiscore_init(&hs, cg_hiscore_section(asset_data[A_HISCORE], 0), default_list, CG_HI_NEW, 50000, 1);
    for (i = 0; !cg_hiscore_entering_name(&hs) && i < 2000; i++) cg_hiscore_step(&hs);
    cg_hiscore_key(&hs, CG_HK_CHAR, 'Z');
    cg_hiscore_key(&hs, CG_HK_ENTER, 0);
    CHECK(hs.saved, "Enter saves");
    for (i = 0; hs.nphase != CG_HN_LIST && i < 5000; i++) cg_hiscore_step(&hs);
    CHECK(hs.nphase == CG_HN_LIST && hs.idle == 0 && hs.result == CG_HR_NONE,
          "Herby's work does not count (phase %d idle %d after %d frames)", hs.nphase, hs.idle, i);
    for (i = 0; i < CG_HI_IDLE - 1; i++) cg_hiscore_step(&hs);
    CHECK(hs.result == CG_HR_NONE, "list: open 1 frame before 96 s");
    cg_hiscore_step(&hs);
    CHECK(hs.result == CG_HR_TIMEOUT, "list after the entry: closed after 96 s idle (result %d)", hs.result);
}

/* v2 item 13: the idle hall of fame waits at the top, scrolls down to the last entry by itself, waits, closes with
 * the wipe; mouse movement does not scroll it; browse mode never scrolls by itself */
static void hall_of_fame_attract_scrolls_then_wipes(void)
{
    int i, prev = 0, ok = 1, rows = 0;
    cg_hiscore_init(&hs, cg_hiscore_section(asset_data[A_HISCORE], 0), default_list, CG_HI_ATTRACT, 0, 1);
    CHECK(hs.appear == 0 && cg_fade_comp(15, hs.appear, hs.wipe) == 0, "the opening starts black (%d)", cg_fade_comp(15, hs.appear, hs.wipe));
    for (i = 0, rows = 0; i < CG_HI_FADE_IN; i++) {
        int v;
        cg_hiscore_step(&hs);
        v = cg_fade_comp(15, hs.appear, hs.wipe);
        CHECK(v == (i + 1 < 15 ? i + 1 : 15) && v >= rows, "fade in frame %d: the brightest component %d after %d", i, v, rows);
        CHECK(cg_fade_comp(4, hs.appear, hs.wipe) == (i + 1 < 4 ? i + 1 : 4), "a component of 4 reaches 4 and stays");
        rows = v;
    }
    CHECK(rows == 15, "the opening: full brightness after %d frames (%d)", CG_HI_FADE_IN, rows);
    rows = 0;
    for (i = CG_HI_FADE_IN; i < CG_HI_AUTO_TOP; i++) cg_hiscore_step(&hs);
    CHECK(cg_hiscore_scroll_rows(&hs) == 0, "top pause: %d", cg_hiscore_scroll_rows(&hs));
    cg_hiscore_scroll(&hs, 50);   /* the mouse: ignored */
    for (i = 0; hs.result == CG_HR_NONE && i < 2000; i++) {
        int r;
        cg_hiscore_step(&hs);
        r = cg_hiscore_scroll_rows(&hs);
        if (r < prev || r > prev + CG_HI_AUTO_SPEED) ok = 0;
        prev = r;
    }
    CHECK(ok, "the scroll goes down steadily");
    CHECK(prev == CG_HI_AUTO_END && hs.result == CG_HR_TIMEOUT, "end %d result %d", prev, hs.result);
    CHECK((int)hs.frame == CG_HI_ATTRACT_FRAMES, "closed at frame %d", (int)hs.frame);
    CHECK(1246 - prev >= 0 && 1256 - prev <= 160, "entry 99 in the window (rows %d..%d)", 1246 - prev, 1256 - prev);
    CHECK(hs.wipe == 0 && cg_fade_comp(15, hs.appear, hs.wipe) == 15, "the fade out starts at full brightness");
    for (i = 0; !hs.wipe_done && i < 200; i++) cg_hiscore_step(&hs);
    CHECK(i == CG_HI_FADE_OUT, "fade out: %d frames", i);
    CHECK(cg_fade_comp(15, hs.appear, hs.wipe) == 0, "black at the end (%d)", cg_fade_comp(15, hs.appear, hs.wipe));
    CHECK(cg_hiscore_scroll_rows(&hs) == CG_HI_AUTO_END, "the list stands still during the fade out");
    /* browse: no automatic scrolling */
    cg_hiscore_init(&hs, cg_hiscore_section(asset_data[A_HISCORE], 0), default_list, CG_HI_BROWSE, 0, 1);
    for (i = 0; i < 2000; i++) cg_hiscore_step(&hs);
    CHECK(cg_hiscore_scroll_rows(&hs) == 0 && hs.result == CG_HR_NONE, "browse: rows %d result %d",
          cg_hiscore_scroll_rows(&hs), hs.result);
    cg_hiscore_mouse_down(&hs, 0);
    CHECK(hs.result == CG_HR_NONE, "browse: the right button does nothing");
    for (i = 0; i < CG_HI_IDLE - 1; i++) cg_hiscore_step(&hs);   /* the button was input: 96 s from it */
    CHECK(hs.result == CG_HR_NONE, "browse: open 1 frame before 96 s idle");
    cg_hiscore_scroll(&hs, 1);
    for (i = 0; i < CG_HI_IDLE - 1; i++) cg_hiscore_step(&hs);
    CHECK(hs.result == CG_HR_NONE, "browse: a scroll starts the 96 s again");
    cg_hiscore_step(&hs);
    CHECK(hs.result == CG_HR_TIMEOUT && hs.wipe == 0, "browse: closed after 96 s idle (result %d)", hs.result);
    cg_hiscore_init(&hs, cg_hiscore_section(asset_data[A_HISCORE], 0), default_list, CG_HI_BROWSE, 0, 1);
    cg_hiscore_mouse_down(&hs, 1);
    CHECK(hs.result == CG_HR_CLOSED && hs.wipe == 0, "browse: the left button closes (wipe)");
    cg_hiscore_init(&hs, cg_hiscore_section(asset_data[A_HISCORE], 0), default_list, CG_HI_BROWSE, 0, 1);
    cg_hiscore_key(&hs, CG_HK_ESC, 0);
    CHECK(hs.wipe == 0, "Esc wipes too");
}

/* touch drag in the hall of fame (iOS): the list follows the finger, 3 lores pixels = 1 count; top and bottom clamp */
static void hall_of_fame_list_follows_a_drag(void)
{
    int i;
    cg_hiscore_init(&hs, cg_hiscore_section(asset_data[A_HISCORE], 0), default_list, 0, 0, 1);
    hs_acc = 0;
    cg_hiscore_step(&hs);
    CHECK(hs.img_x == 0, "pos %d", hs.img_x);
    hs_drag(30.0);    /* finger down at the top: nothing above */
    CHECK(hs.img_x == 0, "pos %d", hs.img_x);
    hs_drag(-30.0);   /* finger up 30 px: 10 counts */
    CHECK(hs.img_x == 10, "pos %d", hs.img_x);
    for (i = 0; i < 10; i++) hs_drag(-1.0);   /* small moves add up */
    CHECK(hs.img_x == 13, "pos %d", hs.img_x);
    hs_drag(-100000.0);
    CHECK(hs.img_x == 510, "end of the list: pos %d", hs.img_x);
}

/* v2 menu (René 2026-12-12): START, HISCORE, (a gap), STAGE, DIFFICULTY, MUSIC, EFFECTS; the pointer selects by
 * line, the keys move over the six items, a click changes a value once, the keys left / right step it */
#define VALUE_HIT (CG_MENU_VALUE_X + 4)   /* v2 (René 2026-12-25): a click on a value's letters (START / HISCORE: anywhere) */
static void click_item(CgMenu *m, int item, int button)
{
    cg_menu_down(m, button, VALUE_HIT, cg_menu_item_y(item) + 4);
    cg_menu_step(m);
    cg_menu_up(m, button);
    cg_menu_step(m);
}
static void menu_items_values_and_keys(void)
{
    static CgMenu m;
    CgMenuOpt o;
    int k, choice, idle;
    memset(&o, 0, sizeof o);
    o.stage = 'A'; o.difficulty = CG_DIFF_NORMAL; o.music = 1; o.effects = 1;
    o.idle_next = CG_M_DEMO; o.idle_frames = CG_MENU_IDLE;
    cg_menu_init(&m, &o);
    for (k = 0; k < CG_MENU_ITEMS; k++) {
        cg_menu_pointer(&m, 100, cg_menu_item_y(k) + 4);
        CHECK(m.sel_pos == k, "item %d: selected %d", k, m.sel_pos);
    }
    cg_menu_pointer(&m, 100, cg_menu_item_y(CG_MI_HISCORE) + 16);   /* the gap: the selection stays */
    CHECK(m.sel_pos == CG_MENU_ITEMS - 1, "the gap: %d", m.sel_pos);
    cg_menu_pointer(&m, 40, cg_menu_item_y(CG_MI_START) + 4);        /* beside the slab */
    CHECK(m.sel_pos == CG_MENU_ITEMS - 1, "beside the slab: %d", m.sel_pos);
    cg_menu_key(&m, CG_MK_DOWN);
    CHECK(m.sel_pos == CG_MI_START, "down from EFFECTS: %d", m.sel_pos);
    cg_menu_key(&m, CG_MK_UP);
    CHECK(m.sel_pos == CG_MI_EFFECTS, "up from START: %d", m.sel_pos);
    /* values */
    CHECK(!strcmp(cg_menu_value(&m, CG_MI_DIFFICULTY), "MID") && !strcmp(cg_menu_value(&m, CG_MI_MUSIC), "ON") &&
          !cg_menu_value(&m, CG_MI_START), "start values");
    click_item(&m, CG_MI_DIFFICULTY, CG_MB_LEFT);
    CHECK(m.opt.difficulty == CG_DIFF_HARD, "difficulty %d", m.opt.difficulty);
    click_item(&m, CG_MI_DIFFICULTY, CG_MB_LEFT);
    CHECK(m.opt.difficulty == CG_DIFF_EASY, "round: difficulty %d", m.opt.difficulty);
    click_item(&m, CG_MI_DIFFICULTY, CG_MB_RIGHT);
    CHECK(m.opt.difficulty == CG_DIFF_HARD, "right button back: difficulty %d", m.opt.difficulty);
    cg_menu_down(&m, CG_MB_LEFT, VALUE_HIT, cg_menu_item_y(CG_MI_MUSIC) + 4);
    for (k = 0; k < 10; k++) cg_menu_step(&m);   /* held: one change only */
    cg_menu_up(&m, CG_MB_LEFT);
    cg_menu_step(&m);
    CHECK(!m.opt.music && !strcmp(cg_menu_value(&m, CG_MI_MUSIC), "OFF"), "music %d", m.opt.music);
    click_item(&m, CG_MI_EFFECTS, CG_MB_LEFT);
    CHECK(!m.opt.effects, "effects %d", m.opt.effects);
    /* stage: keys left / right step and stop at A / F (CG_STAGE_LAST), Enter goes round */
    cg_menu_select(&m, CG_MI_STAGE);
    cg_menu_key(&m, CG_MK_LEFT);
    CHECK(m.opt.stage == 'A', "stage below A: %c", m.opt.stage);
    for (k = 0; k < 20; k++) cg_menu_key(&m, CG_MK_RIGHT);
    CHECK(m.opt.stage == CG_STAGE_LAST && !strcmp(cg_menu_value(&m, CG_MI_STAGE), "F"), "stage %c", m.opt.stage);
    cg_menu_key(&m, CG_MK_ENTER);
    CHECK(m.opt.stage == 'A', "Enter after F: %c", m.opt.stage);
    /* v2 (René 2026-12-21): a click steps at once (left on, right back, going round); held it counts on after 20
     * frames and stops at A / F */
    click_item(&m, CG_MI_STAGE, CG_MB_LEFT);
    CHECK(m.opt.stage == 'B', "a short left click: %c", m.opt.stage);
    click_item(&m, CG_MI_STAGE, CG_MB_RIGHT);
    click_item(&m, CG_MI_STAGE, CG_MB_RIGHT);
    CHECK(m.opt.stage == CG_STAGE_LAST, "right click back, round from A: %c", m.opt.stage);
    click_item(&m, CG_MI_STAGE, CG_MB_LEFT);
    CHECK(m.opt.stage == 'A', "left click round from F: %c", m.opt.stage);
    cg_menu_down(&m, CG_MB_LEFT, VALUE_HIT, cg_menu_item_y(CG_MI_STAGE) + 4);
    for (k = 0; k < 19; k++) cg_menu_step(&m);
    CHECK(m.opt.stage == 'B', "held: one step for 19 frames: %c", m.opt.stage);
    cg_menu_step(&m);
    CHECK(m.opt.stage == 'C', "held: on after 20 frames: %c", m.opt.stage);
    for (k = 0; k < 100; k++) cg_menu_step(&m);
    CHECK(m.opt.stage == CG_STAGE_LAST, "held: stops at F: %c", m.opt.stage);
    cg_menu_up(&m, CG_MB_LEFT); cg_menu_step(&m);
    click_item(&m, CG_MI_STAGE, CG_MB_LEFT);
    CHECK(m.opt.stage == 'A', "the next click goes round: %c", m.opt.stage);
    /* START ends the menu with the settings */
    cg_menu_select(&m, CG_MI_START);
    cg_menu_key(&m, CG_MK_ENTER);
    for (k = 0; k < 100 && !cg_menu_result(&m, &choice, &o, &idle); k++) cg_menu_step(&m);
    CHECK(choice == CG_M_START && o.stage == 'A' && o.difficulty == CG_DIFF_HARD && !o.music && !o.effects,
          "choice %d stage %c difficulty %d music %d effects %d", choice, o.stage, o.difficulty, o.music, o.effects);
}

/* v2 (René 2026-12-23): the previous / next buttons of STAGE and DIFFICULTY: either mouse button steps in the
 * button's direction, going round; held on a STAGE button it counts on in that direction; one step per DIFFICULTY click */
static void click_button(CgMenu *m, int item, int dir, int button)
{
    int x = cg_menu_button_x(item, dir) + CG_MENU_BTN_W / 2, y = cg_menu_item_y(item) - CG_MENU_BTN_UP + CG_MENU_BTN_H / 2;
    cg_menu_down(m, button, x, y);
    cg_menu_step(m);
    cg_menu_up(m, button);
    cg_menu_step(m);
}
static void menu_stage_and_difficulty_buttons(void)
{
    static CgMenu m;
    CgMenuOpt o;
    int k, dir, x, y;
    memset(&o, 0, sizeof o);
    o.stage = 'A'; o.difficulty = CG_DIFF_NORMAL; o.music = 1; o.effects = 1;
    cg_menu_init(&m, &o);
    CHECK(cg_menu_button_x(CG_MI_START, 1) < 0 && cg_menu_button_x(CG_MI_MUSIC, -1) < 0, "buttons only on STAGE / DIFFICULTY");
    click_button(&m, CG_MI_STAGE, 1, CG_MB_LEFT);
    CHECK(m.opt.stage == 'B', "next: %c", m.opt.stage);
    click_button(&m, CG_MI_STAGE, -1, CG_MB_LEFT);
    click_button(&m, CG_MI_STAGE, -1, CG_MB_LEFT);
    CHECK(m.opt.stage == CG_STAGE_LAST, "previous, round from A: %c", m.opt.stage);
    click_button(&m, CG_MI_STAGE, 1, CG_MB_RIGHT);
    CHECK(m.opt.stage == 'A', "right mouse button on next: on, round from F: %c", m.opt.stage);
    x = cg_menu_button_x(CG_MI_STAGE, -1) + 2; y = cg_menu_item_y(CG_MI_STAGE);
    cg_menu_down(&m, CG_MB_LEFT, x, y);   /* held on previous with the left mouse button: counts back */
    for (k = 0; k < 20; k++) cg_menu_step(&m);
    CHECK(m.opt.stage == CG_STAGE_LAST - 1, "held on previous: F, then E after 20 frames: %c", m.opt.stage);
    for (k = 0; k < 100; k++) cg_menu_step(&m);
    CHECK(m.opt.stage == 'A', "held: stops at A: %c", m.opt.stage);
    cg_menu_up(&m, CG_MB_LEFT); cg_menu_step(&m);
    CHECK(!m.stage_active && !m.btn_dir, "let go");
    click_button(&m, CG_MI_DIFFICULTY, 1, CG_MB_LEFT);
    CHECK(m.opt.difficulty == CG_DIFF_HARD, "difficulty next: %d", m.opt.difficulty);
    click_button(&m, CG_MI_DIFFICULTY, 1, CG_MB_RIGHT);
    CHECK(m.opt.difficulty == CG_DIFF_EASY, "difficulty next, round: %d", m.opt.difficulty);
    cg_menu_down(&m, CG_MB_LEFT, cg_menu_button_x(CG_MI_DIFFICULTY, -1) + 3, cg_menu_item_y(CG_MI_DIFFICULTY) + 2);
    for (k = 0; k < 50; k++) cg_menu_step(&m);   /* held: one change only */
    cg_menu_up(&m, CG_MB_LEFT); cg_menu_step(&m);
    CHECK(m.opt.difficulty == CG_DIFF_HARD, "difficulty previous, round, held once: %d", m.opt.difficulty);
    /* the hit zone: the square and one pixel around it; the value between the buttons keeps the row's click rule */
    CHECK(cg_menu_button_at(CG_MENU_BTN_PREV_X - 1, cg_menu_item_y(CG_MI_STAGE), &dir) == CG_MI_STAGE && dir == -1, "edge left");
    CHECK(cg_menu_button_at(CG_MENU_BTN_DIFF_X + CG_MENU_BTN_W, cg_menu_item_y(CG_MI_DIFFICULTY), &dir) == CG_MI_DIFFICULTY && dir == 1, "edge right");
    CHECK(cg_menu_button_at(CG_MENU_VALUE_X + 4, cg_menu_item_y(CG_MI_STAGE) + 4, &dir) < 0, "the value is no button");
    click_item(&m, CG_MI_STAGE, CG_MB_LEFT);
    CHECK(m.opt.stage == 'B', "a click on the letter still steps on: %c", m.opt.stage);
}

/* v2 (René 2026-12-25): on STAGE, DIFFICULTY, MUSIC and EFFECTS only a button or the value's letters (+ one pixel)
 * react, not the label or the gaps; the line under the pointer still lights up; START / HISCORE: the whole line.
 * The ink table of cg_menu.c (cg_menu_value_ink) is checked against the menu font (art/menu_font.png). */
static void click_at(CgMenu *m, int x, int y)
{
    cg_menu_pointer(m, x, y);
    cg_menu_down(m, CG_MB_LEFT, x, y);
    cg_menu_step(m);
    cg_menu_up(m, CG_MB_LEFT);
    cg_menu_step(m);
}
static void menu_values_react_only_on_their_letters(void)
{
    static CgMenu m;
    static const char *const stages = "ABCDEF";
    CgMenuOpt o, s;
    CgMenuFont ft;
    const cg_u8 *bin = asset_data[A_MENU];
    cg_u32 off = (cg_u32)bin[24] << 24 | (cg_u32)bin[25] << 16 | (cg_u32)bin[26] << 8 | bin[27];
    int item, v, k, y, choice, idle;
    memset(&o, 0, sizeof o);
    o.stage = 'A'; o.difficulty = CG_DIFF_NORMAL; o.music = 1; o.effects = 1;
    CHECK(cg_menu_font_init(&ft, bin + off, asset_len[A_MENU] - off), "menu font");
    /* the ink table: every value of every item, the first and the last column with letter, outline or shadow */
    for (item = CG_MI_STAGE; item <= CG_MI_EFFECTS; item++)
        for (v = 0; v < (item == CG_MI_STAGE ? CG_STAGES : item == CG_MI_DIFFICULTY ? 3 : 2); v++) {
            int chr[8], cx[8], n, i, r, b, lo = 999, hi = -999;
            const char *t;
            cg_menu_init(&m, &o);
            if (item == CG_MI_STAGE) m.opt.stage = stages[v];
            if (item == CG_MI_DIFFICULTY) m.opt.difficulty = (cg_u8)v;
            if (item == CG_MI_MUSIC) m.opt.music = (cg_u8)v;
            if (item == CG_MI_EFFECTS) m.opt.effects = (cg_u8)v;
            t = cg_menu_value(&m, item);
            n = cg_menu_font_layout(&ft, t, 0, chr, cx, 8);
            for (i = 0; i < n; i++)
                for (r = 0; r < ft.cell_h; r++) {
                    cg_u32 bits = cg_menu_font_letter(&ft, chr[i], r) | cg_menu_font_outline(&ft, chr[i], r) |
                                  cg_menu_font_shadow(&ft, chr[i], r);
                    for (b = 0; b < 32; b++)
                        if (bits & (0x80000000u >> b)) {
                            if (cx[i] + b < lo) lo = cx[i] + b;
                            if (cx[i] + b > hi) hi = cx[i] + b;
                        }
                }
            CHECK(lo == -1 && hi == cg_menu_value_ink(&m, item), "%s: ink %d..%d, the table says -1..%d", t, lo, hi,
                  cg_menu_value_ink(&m, item));
            y = cg_menu_item_y(item) + 4;
            CHECK(cg_menu_value_at(&m, CG_MENU_VALUE_X - 2, y) == item &&
                  cg_menu_value_at(&m, CG_MENU_VALUE_X + hi + 1, y) == item, "%s: the edges hit", t);
            CHECK(cg_menu_value_at(&m, CG_MENU_VALUE_X - 3, y) < 0 && cg_menu_value_at(&m, CG_MENU_VALUE_X + hi + 2, y) < 0,
                  "%s: beside the letters no hit", t);
        }
    /* the value's rows: as the buttons' squares, one row around (v2 2026-12-27: lines 16 rows apart, so the rows of
     * the lines above and below follow without a gap) */
    cg_menu_init(&m, &o);
    y = cg_menu_item_y(CG_MI_MUSIC) - CG_MENU_BTN_UP;
    CHECK(cg_menu_value_at(&m, VALUE_HIT, y - 1) == CG_MI_MUSIC && cg_menu_value_at(&m, VALUE_HIT, y + CG_MENU_BTN_H) == CG_MI_MUSIC &&
          cg_menu_value_at(&m, VALUE_HIT, y - 2) == CG_MI_DIFFICULTY &&
          cg_menu_value_at(&m, VALUE_HIT, y + CG_MENU_BTN_H + 1) == CG_MI_EFFECTS, "the rows");
    CHECK(cg_menu_value_at(&m, VALUE_HIT, cg_menu_item_y(CG_MI_START) + 4) < 0, "START has no value");
    /* a click on a label or a gap: nothing changes, the line lights up */
    for (item = CG_MI_STAGE; item <= CG_MI_EFFECTS; item++) {
        y = cg_menu_item_y(item) + 4;
        click_at(&m, CG_MENU_LABEL_X + 5, y);
        CHECK(m.sel_pos == item, "item %d: the label lights the line: %d", item, m.sel_pos);
        click_at(&m, CG_MENU_VALUE_X + cg_menu_value_ink(&m, item) + 3, y);
        if (item == CG_MI_STAGE) click_at(&m, CG_MENU_BTN_PREV_X + CG_MENU_BTN_W + 1, y);   /* between button and letter */
    }
    CHECK(m.opt.stage == 'A' && m.opt.difficulty == CG_DIFF_NORMAL && m.opt.music && m.opt.effects,
          "labels and gaps change nothing: stage %c difficulty %d music %d effects %d", m.opt.stage, m.opt.difficulty,
          m.opt.music, m.opt.effects);
    for (k = 0; k < 5; k++) cg_menu_step(&m);
    CHECK(!m.stage_active && !m.toggle_lock, "no press left over");
    /* on the letters: each changes once */
    for (item = CG_MI_STAGE; item <= CG_MI_EFFECTS; item++) click_at(&m, VALUE_HIT, cg_menu_item_y(item) + 4);
    CHECK(m.opt.stage == 'B' && m.opt.difficulty == CG_DIFF_HARD && !m.opt.music && !m.opt.effects,
          "the letters: stage %c difficulty %d music %d effects %d", m.opt.stage, m.opt.difficulty, m.opt.music, m.opt.effects);
    click_at(&m, CG_MENU_VALUE_X + cg_menu_value_ink(&m, CG_MI_MUSIC) - 1, cg_menu_item_y(CG_MI_MUSIC) + 4);   /* OFF: its last column (wider than ON) */
    CHECK(m.opt.music, "OFF's last letter: music %d", m.opt.music);
    /* START and HISCORE: the whole line (the label too) */
    click_at(&m, CG_MENU_LABEL_X + 5, cg_menu_item_y(CG_MI_START) + 4);
    for (k = 0; k < 100 && !cg_menu_result(&m, &choice, &s, &idle); k++) cg_menu_step(&m);
    CHECK(choice == CG_M_START, "START's label: %d", choice);
    cg_menu_init(&m, &o);
    click_at(&m, CG_MENU_SLAB_X1 - 5, cg_menu_item_y(CG_MI_HISCORE) + 4);
    for (k = 0; k < 100 && !cg_menu_result(&m, &choice, &s, &idle); k++) cg_menu_step(&m);
    CHECK(choice == CG_M_HISC, "HISCORE's right end: %d", choice);
}

/* ---------------------------------------------------------------- the whole flow, driven like a front end */
static CgFlow f;
static void flow_new(const CgOptions *o, int start, const CgHiEntry *stored)
{
    if (!cg_flow_init(&f, &fd, o, start, stored, 0)) { printf("FAIL: cg_flow_init\n"); exit(1); }
}
static void steps(int n) { while (n-- > 0) cg_flow_step(&f); }
static int run_until(int want, int max)
{
    int n;
    for (n = 0; n < max; n++) { if (cg_flow_screen(&f) == want) return n; cg_flow_step(&f); }
    CHECK(0, "screen %d not reached, still %d", want, cg_flow_screen(&f));
    return -1;
}
static void at(double x, double y, double *px, double *py)   /* viewport position of a lores screen pixel */
{
    double s, ox, oy;
    cg_flow_layout(&f, &s, &ox, &oy);
    *px = ox + x * s; *py = oy + y * s;
}
static void key(int k, int ch) { cg_flow_key(&f, k, ch, 1, 0); cg_flow_key(&f, k, ch, 0, 0); }
static void click(int b) { cg_flow_button(&f, b, 1); cg_flow_button(&f, b, 0); }
static CgFlowMusic mus[1024];
static int take_music(void)
{
    int n = 0, k;
    while (n < 1024 && (k = cg_flow_take_music(&f, mus + n, 1024 - n)) > 0) n += k;
    return n;
}
static void frame_dims(int *w, int *h, int *xd) { cg_flow_frame(&f, w, h, xd); }

/* v2 (René 2026-12-18): intro 2 fades in (reveal phase) and out (fade phase) instead of the rows */
static void intro2_fades_in_and_out(void)
{
    static CgIntro2 s;
    static const cg_u8 anim[14] = {0};   /* 7 empty lists (3 sequences, 4 paths; mk_bob reads them all) */
    int i, v, last = 0;
    cg_intro2_init(&s, anim, anim, anim);
    CHECK(cg_fade_comp(15, cg_intro2_fade_up(&s), cg_intro2_fade_down(&s)) == 0, "boot: black");
    while (s.phase == CG_I2_BOOT) cg_intro2_step(&s);
    for (i = 0; s.phase == CG_I2_REVEAL && i < 100; i++) {
        v = cg_fade_comp(15, cg_intro2_fade_up(&s), cg_intro2_fade_down(&s));
        CHECK(v == (i < 15 ? i : 15) && v >= last, "fade in frame %d: %d after %d", i, v, last);
        last = v;
        cg_intro2_step(&s);
    }
    CHECK(i == CG_I2_FADE_IN && s.phase == CG_I2_MAIN && cg_fade_comp(15, cg_intro2_fade_up(&s), cg_intro2_fade_down(&s)) == 15, "full brightness after %d frames", i);
    cg_intro2_click(&s);
    CHECK(s.phase == CG_I2_FADE && cg_fade_comp(15, cg_intro2_fade_up(&s), cg_intro2_fade_down(&s)) == 15, "the fade out starts at full brightness");
    for (i = 0, last = 15; s.phase == CG_I2_FADE && i < 100; i++) {
        cg_intro2_step(&s);
        v = cg_fade_comp(15, cg_intro2_fade_up(&s), cg_intro2_fade_down(&s));
        CHECK(v <= last, "fade out frame %d: %d after %d", i, v, last);
        last = v;
    }
    CHECK(i == CG_I2_FADE_OUT && s.phase == CG_I2_DONE && last == 0, "black at the end (%d frames, %d)", i, last);
}

/* v2 (René 2026-12-23): intro 2 alone ends in the menu as soon as Herby 5 has jumped off the screen (about counter
 * 2788 since the scroller changes of 2026-12-25, 3036 before; plus the boot and the fade) */
static void intro2_ends_when_herby_is_gone(void)
{
    CgOptions o = opts();
    int n, c = -1;
    flow_new(&o, CG_START_INTRO2, 0);
    for (n = 0; n < 6000 && cg_flow_screen(&f) == CG_FS_INTRO2; n++) {
        if (c < 0 && f.i2.phase == CG_I2_FADE) c = f.i2.counter;
        steps(1);
    }
    CHECK(c > 2752 && c < 2812 && run_until(CG_FS_MENU, 300) >= 0, "intro 2 fades out at counter %d (%d frames)", c, n);
}

/* v2 (René 2026-12-23): Herby 5 walks through intro 2 with the scroller's "STARRING: HERBIE STONE" (cg_intro2.c
 * WALK_START): in the picture from counter 2452 (2700 before the scroller changes), jumps off at the right, and the intro ends; STARRING stands 2 s */
static void intro2_herby_walks_through(void)
{
    CgOptions o = opts();
    int in = -1, jump = -1, out = -1, stop0 = -1, fade = -1, standing = 0, minx = 9999, maxx = 0, n = 0;
    flow_new(&o, CG_START_INTRO2, 0);
    while (cg_flow_screen(&f) == CG_FS_INTRO2 && n++ < 6000) {
        const CgIntro2 *s = &f.i2;
        int c = s->counter, w = s->nlist >= 2 && c >= 2352;   /* (from 781 on only Tarzan, list[0]) */
        if (s->phase == CG_I2_FADE) { if (fade < 0) { fade = c; standing = s->timer > 0; } steps(1); continue; }
        steps(1);
        if (w && in < 0) in = c;
        if (w && s->list[1].img >= 19 && jump < 0) jump = c;
        if (w && s->list[1].x >= 704 && out < 0) out = c;   /* off the screen (cg_intro2.c WALK_GONE) */
        if (w && s->list[1].img >= 0) { if (s->list[1].x < minx) minx = s->list[1].x; if (s->list[1].x > maxx) maxx = s->list[1].x; }
        if (c > 2452 && s->timer > 60 && stop0 < 0) stop0 = c;   /* the scroller's stop after HERBIE STONE */
    }
    CHECK(in == 2452 && jump > 2712 && jump < 2772 && out > jump && minx <= 321 && maxx >= 700,
          "walker: in %d, jump %d, off the screen %d, x %d..%d", in, jump, out, minx, maxx);
    CHECK(stop0 > in && stop0 < jump && fade >= out && fade <= out + 2 && standing,
          "HERBIE STONE stands from %d, the fade at %d (still standing %d), walker gone %d", stop0, fade, standing, out);
}

/* v2 (René 2026-12-27): CRACK²: the 2 right of the K dissolves in from counter 1051 (song B) in 75 frames (1.5 s),
 * every pixel of the grid once, inside the picture right of the logo (x >= 224, rows 119..141), colours 20 / 28 / 31 */
static void intro2_crack2_dissolves_in(void)
{
    CgOptions o = opts();
    int first = -1, full = -1, n = 0, i, ok = 1, prev = 0;
    static cg_u8 seen[32 * 32];
    flow_new(&o, CG_START_INTRO2, 0);
    while (cg_flow_screen(&f) == CG_FS_INTRO2 && n++ < 2000 && full < 0) {
        const CgIntro2 *s = &f.i2;
        int c = s->counter;
        steps(1);
        if (s->two_shown < prev) ok = 0;
        prev = s->two_shown;
        if (s->two_shown > 0 && first < 0) first = c;
        if (s->two_n > 0 && s->two_shown == s->two_n && full < 0) full = c;
    }
    for (i = 0; i < 32 * 32; i++) seen[i] = 0;
    for (i = 0; i < f.i2.two_n; i++) {
        cg_u16 v = f.i2.two_px[i];
        int col = v >> 10;
        if (seen[v & 1023]++ || (col != 20 && col != 28 && col != 31) || ((v >> 5) & 31) > 22 || (v & 31) > 18) ok = 0;
    }
    CHECK(f.i2.two_n == 339 && first == CG_I2_TWO_START && full - first == 75 && ok,
          "CRACK²: %d pixels, from counter %d, all at %d, each once and in the grid %d", f.i2.two_n, first, full, ok);
}

/* v2 (René 2026-12-25): no intro 1, the flow starts with intro 2 at once */
static void intro_to_menu_with_music(void)
{
    CgOptions o = opts();
    int w, h, xd, n, i, found = 0;
    flow_new(&o, CG_START_INTRO2, 0);
    cg_flow_set_viewport(&f, 960.0, 600.0);
    CHECK(cg_flow_screen(&f) == CG_FS_INTRO2, "screen %d", cg_flow_screen(&f));
    frame_dims(&w, &h, &xd);
    CHECK(w == 640 && h == 200 && xd == 2, "%dx%d/%d", w, h, xd);   /* v2: 200 rows like the other screens */
    steps(600);                 /* boot 40 + reveal 52, music A starts at counter 466 */
    n = take_music();
    for (i = 0; i < n; i++) if (mus[i].ev == CG_FM_PLAY && mus[i].song == 0) found = 1;
    CHECK(found, "song A plays");
    click(CG_PB_LEFT);          /* fade-out */
    run_until(CG_FS_MENU, 200);
    n = take_music();
    CHECK(n >= 2 && mus[n - 2].ev == CG_FM_STOP && mus[n - 1].ev == CG_FM_PLAY && mus[n - 1].song == 1,
          "intro 2 stops, the menu plays song B (%d requests)", n);
    frame_dims(&w, &h, &xd);
    CHECK(w == 320 && h == CG_MENU_H && xd == 1, "%dx%d/%d", w, h, xd);
    CHECK(cg_flow_cursor_visible(&f), "cursor in the menu");
}

/* v2 (René 2026-12-25): a stored MUSIC OFF keeps intro 2 quiet too; the menu after it stays quiet, and MUSIC switched
 * on there starts song B */
static void intro2_quiet_with_music_off(void)
{
    CgOptions o = opts();
    CgSettings in;
    int n, i, plays = 0;
    in.stage = 'A'; in.difficulty = CG_DIFF_NORMAL; in.music = 0; in.effects = 1;
    if (!cg_flow_init(&f, &fd, &o, CG_START_INTRO2, 0, &in)) { printf("FAIL: cg_flow_init\n"); exit(1); }
    cg_flow_set_viewport(&f, 960.0, 600.0);
    steps(600);                 /* past counter 466, where song A starts with the music on */
    n = take_music();
    CHECK(n == 0, "intro 2 with MUSIC OFF: no music requests (%d)", n);
    click(CG_PB_LEFT);          /* fade-out */
    run_until(CG_FS_MENU, 200);
    steps(5);
    n = take_music();
    CHECK(n == 0 && !f.music_on, "the menu after it: still quiet (%d requests)", n);
    f.menu.opt.music = 1;       /* MUSIC switched on in the menu */
    steps(1);
    n = take_music();
    for (i = 0; i < n; i++) if (mus[i].ev == CG_FM_PLAY && mus[i].song == 1) plays = 1;
    CHECK(plays, "MUSIC on in the menu: song B (%d requests)", n);
}

static void menu_h_hall_of_fame_and_back(void)
{
    CgOptions o = opts();
    int n, k;
    flow_new(&o, CG_START_MENU, 0);
    n = take_music();
    CHECK(n == 1 && mus[0].ev == CG_FM_PLAY && mus[0].song == 1, "the menu's music");
    /* v2 (René 2026-12-23): Space as Enter: a value one step on (going round), START / HISCORE chosen */
    cg_menu_select(&f.menu, CG_MI_STAGE);
    f.menu.opt.stage = CG_STAGE_LAST;
    key(CG_FK_SPACE, 0);
    steps(1);
    CHECK(f.menu.opt.stage == 'A', "Space on STAGE: F -> %c", f.menu.opt.stage);
    cg_menu_select(&f.menu, CG_MI_DIFFICULTY);
    key(CG_FK_SPACE, 0);
    steps(1);   /* (one change per press: the lock lets go at the next frame) */
    CHECK(f.menu.opt.difficulty == CG_DIFF_HARD, "Space on DIFFICULTY: NORMAL -> %d", f.menu.opt.difficulty);
    cg_menu_select(&f.menu, CG_MI_EFFECTS);
    key(CG_FK_SPACE, 0);
    steps(1);
    CHECK(!f.menu.opt.effects, "Space on EFFECTS: off");
    key(CG_FK_SPACE, 0);   /* the next press (the toggle lock let go after the step) */
    steps(1);
    CHECK(f.menu.opt.effects && cg_flow_screen(&f) == CG_FS_MENU, "Space again: on, still the menu");
    key(CG_FK_CHAR, 'h');
    run_until(CG_FS_HISCORE, 200);   /* wipe 50 + loading 40 */
    n = take_music();
    CHECK(n == 0, "v2: the music plays on into the hall of fame (%d events)", n);
    CHECK(cg_flow_cursor_visible(&f), "v2: the pointer shows in the hall of fame (René 2026-12-27)");
    CHECK(cg_flow_hiscore_scrolls(&f), "browse: scrolls by hand (the raw mouse movement)");
    key(CG_FK_CHAR, 'h');            /* inside the hall of fame: hidden credits, stays */
    steps(5);
    CHECK(cg_flow_screen(&f) == CG_FS_HISCORE, "screen %d", cg_flow_screen(&f));
    key(CG_FK_ESCAPE, 0);
    cg_flow_step(&f);
    CHECK(!cg_flow_hiscore_scrolls(&f), "closing: no capture");
    for (k = 0; k < 200 && cg_flow_screen(&f) == CG_FS_HISCORE; k++) cg_flow_step(&f);
    CHECK(k == CG_HI_FADE_OUT - 1, "v2: the wipe (1 step above), then loading (%d frames)", k);
    run_until(CG_FS_MENU, 100);
    n = take_music();
    CHECK(n == 0, "v2: the music plays on into the menu (%d events)", n);
    cg_menu_select(&f.menu, CG_MI_START);   /* START: the music fades out */
    key(CG_FK_ENTER, 0);
    run_until(CG_FS_GAME, 200);
    n = take_music();
    CHECK(n == CG_MENU_FADE_OUT + 1 && mus[0].ev == CG_FM_VOLUME && mus[n - 2].ev == CG_FM_VOLUME && mus[n - 2].vol == 0.0f &&
          mus[n - 1].ev == CG_FM_STOP, "into the game: faded out, then stopped (%d events)", n);
}

/* v2: --start hiscore-demo: the hall of fame as the idle menu shows it, then the menu */
static void start_in_the_idle_hall_of_fame(void)
{
    CgOptions o = opts();
    flow_new(&o, CG_START_HISCORE_DEMO, 0);
    CHECK(cg_flow_screen(&f) == CG_FS_HISCORE && f.hi.mode == CG_HI_ATTRACT, "screen %d mode %d", cg_flow_screen(&f),
          f.hi.mode);
    CHECK(!cg_flow_hiscore_scrolls(&f), "no capture");
    run_until(CG_FS_MENU, CG_HI_ATTRACT_FRAMES + CG_HI_FADE_OUT + 40 + 5);
}

/* v2 (René 2026-12-23): Esc, Space and Enter end intro 2 early, as the left button */
static void intro2_space_and_enter_stop_early(void)
{
    static const int KEYS[3] = {CG_FK_ESCAPE, CG_FK_SPACE, CG_FK_ENTER};
    int i, n;
    for (i = 0; i < 3; i++) {
        CgOptions o = opts();
        flow_new(&o, CG_START_INTRO2, 0);
        steps(600);
        CHECK(cg_flow_screen(&f) == CG_FS_INTRO2, "key %d: still intro 2", i);
        key(KEYS[i], 0);
        n = run_until(CG_FS_MENU, 200);
        CHECK(n >= 0, "key %d: the menu after the fade out (%d)", i, n);
    }
}

/* v2 (René 2026-12-23): back from the pause the game stands still 25 frames (only the paddle moves), then the balls
 * speed up from a quarter of their speed over 25 frames */
static void resume_after_pause_is_gentle(void)
{
    CgOptions o = opts();
    cg_s32 bx, by, m;
    int i, still = 1;
    game_new(&o);
    CHECK(to_play(), "level start not reached");
    cg_pointer(&g, 120 * CG_FIX); cg_button(&g, 1); cg_button(&g, 0);
    for (i = 0; i < 6; i++) cg_step(&g);
    CHECK(!g.kept, "ball launched");
    cg_key(&g, CG_KEY_PAUSE); cg_step(&g); cg_step(&g);
    cg_key(&g, CG_KEY_PAUSE);
    bx = g.b.x; by = g.b.y; m = g.mous_x;
    for (i = 0; i < 25; i++) {
        cg_pointer(&g, (120 - 2 * i) * CG_FIX); cg_step(&g);
        if (g.b.x != bx || g.b.y != by) still = 0;
    }
    CHECK(still && g.mous_x != m, "25 frames: the ball stands still (%d), the paddle moves (%d -> %d)", still, (int)m, g.mous_x);
    cg_step(&g);
    CHECK(g.wake == g.ball_sub * 6, "then at a quarter of its speed (%d of %d eighths slower)", g.wake, g.ball_sub * 8);
    cg_step(&g); cg_step(&g);
    CHECK(g.b.x != bx || g.b.y != by, "it moves");
    for (i = 0; i < 25; i++) cg_step(&g);
    CHECK(g.wake == 0, "full speed after 25 frames (%d)", g.wake);
}
/* bug (René 2027-01-01, level 22 of the start stage's recording): in the pause the mouse moved the paddle, the ball
 * waiting on it stayed and jumped on after the pause. Now the pause box holds the paddle (absolute and relative
 * pointer); after it the paddle glides to the pointer, the waiting ball on it all the way */
static void pause_holds_the_paddle(void)
{
    CgOptions o = opts();
    cg_s32 m, off;
    int i, still = 1, on = 1;
    game_new(&o);
    CHECK(to_play(), "level start not reached");
    cg_pointer(&g, 120 * CG_FIX);
    for (i = 0; i < 30; i++) cg_step(&g);
    CHECK(g.kept, "the ball waits on the paddle");
    m = g.mous_x; off = CG_BALL_X(&g) - g.mous_x;
    cg_key(&g, CG_KEY_PAUSE);
    for (i = 0; i < 25; i++) {
        if (i < 15) cg_pointer(&g, (120 - 4 * i) * CG_FIX);
        else cg_pointer_rel(&g, 3 * CG_FIX);
        cg_step(&g);
        if (g.mous_x != m || CG_BALL_X(&g) - g.mous_x != off) still = 0;
    }
    CHECK(still, "in the pause the paddle and the ball stay (paddle %d, was %d)", g.mous_x, (int)m);
    cg_pointer(&g, 60 * CG_FIX);
    cg_key(&g, CG_KEY_PAUSE);
    for (i = 0; i < 60; i++) {
        cg_step(&g);
        if (g.kept && (CG_BALL_X(&g) - g.mous_x - off > 1 || CG_BALL_X(&g) - g.mous_x - off < -1)) on = 0;   /* (1 px: rounding) */
        if (g.kept == 0) break;   /* launched by itself (WAIT_AUTO) */
    }
    CHECK(on && g.mous_x < m, "then it glides to the pointer with the ball on it (paddle %d, glide %d, frames %d)",
          g.mous_x, g.glide, i);
}

/* v2 (René 2026-12-27): the gentle launch: ball 1 leaving the paddle goes from half its speed to the full one in 20
 * frames (launch_w; a bit quicker than the pause's wake, the field was never hidden); at a magnet release the other
 * balls keep their speed */
static cg_s32 moved(cg_s32 x0, cg_s32 y0, cg_s32 x1, cg_s32 y1)
{   /* |dx| + |dy|, 1/256 px */
    cg_s32 dx = x1 - x0, dy = y1 - y0;
    return (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
}
static void launch_is_gentle(void)
{
    CgOptions o = opts();
    cg_s32 x, y, first, full, d0, d1;
    int i;
    o.cheat = 1;
    game_new(&o);
    CHECK(to_play(), "level start not reached");
    for (i = 0; i < 176; i++) g.z[14 + i] = 0;
    g.z[14] = 1;   /* one brick at the top left keeps the level; nothing in the ball's way */
    g.bb_state = 0;
    cg_pointer(&g, 120 * CG_FIX); cg_step(&g);
    cg_button(&g, 1); cg_button(&g, 0);
    for (i = 0; i < 10 && g.kept; i++) cg_step(&g);
    CHECK(!g.kept && g.launch_n == 20, "launched (kept %d), the ramp set (%d frames)", g.kept, g.launch_n);
    x = g.b.x; y = g.b.y; cg_step(&g);
    CHECK(g.launch_w == g.ball_sub * 4, "the first frame at half its speed (%d of %d eighths slower)", g.launch_w, g.ball_sub * 8);
    cg_step(&g);   /* (two frames: whole sub-steps, the eighths carried over) */
    first = moved(x, y, g.b.x, g.b.y);
    for (i = 0; i < 19; i++) cg_step(&g);
    CHECK(g.launch_w == 0 && g.launch_n == 0, "full speed after 20 frames (%d)", g.launch_w);
    x = g.b.x; y = g.b.y; cg_step(&g); cg_step(&g);
    full = moved(x, y, g.b.x, g.b.y);
    CHECK(first * 2 >= full - 64 && first * 2 <= full + 64, "first two frames %d, at full speed %d / 256 px", first, full);
    /* the magnet with two more balls in play: only the released ball 1 starts slowly */
    cg_key(&g, CG_KEY_BALLS); cg_step(&g);
    cg_key(&g, CG_KEY_MAGNET); cg_step(&g);
    CHECK(g.xballs == 2 && g.hold, "three balls (%d more), the magnet (%d)", g.xballs, g.hold);
    g.b.x = (cg_s32)(g.mous_x + 32 + 4) * CG_FIX; g.b.y = 150 * CG_FIX; g.b.vx = g.vel[3][0]; g.b.vy = g.vel[3][1];
    cg_button(&g, 1);
    for (i = 0; i < 40 && !g.kept; i++) cg_step(&g);
    cg_button(&g, 0);
    CHECK(g.kept && g.held, "ball 1 caught (kept %d, held %d)", g.kept, g.held);
    cg_step(&g);
    x = g.xb[0].x; y = g.xb[0].y; cg_step(&g);
    d0 = moved(x, y, g.xb[0].x, g.xb[0].y);
    cg_button(&g, 1); cg_button(&g, 0);
    cg_step(&g);   /* the release launches */
    CHECK(!g.kept && g.launch_n == 20, "released (kept %d, ramp %d)", g.kept, g.launch_n);
    x = g.xb[0].x; y = g.xb[0].y; cg_step(&g);
    d1 = moved(x, y, g.xb[0].x, g.xb[0].y);
    CHECK(g.launch_w == g.ball_sub * 4 && d1 * 8 >= d0 * 7, "ball 1 slowed (%d), ball 2 not (%d, was %d / 256 px)", g.launch_w, d1, d0);
}

/* v2 (René 2026-12-23): in the game Space is the mouse button (held: down, then up), P pauses / resumes, O is the
 * three balls' test key (was the second paddle's; before that P) */
static void space_is_the_button_p_pauses(void)
{
    CgOptions o = opts();
    flow_new(&o, CG_START_GAME, 0);
    steps(25);
    CHECK(cg_flow_screen(&f) == CG_FS_GAME && !cg_flow_ball_in_play(&f), "the ball waits");
    cg_flow_key(&f, CG_FK_SPACE, 0, 1, 0);   /* down: the aim stops */
    steps(3);
    cg_flow_key(&f, CG_FK_SPACE, 0, 1, 1);   /* a key repeat: ignored */
    CHECK(f.game.btn, "Space held = the button held");
    cg_flow_key(&f, CG_FK_SPACE, 0, 0, 0);   /* up: the ball leaves */
    steps(3);
    CHECK(!f.game.btn && cg_flow_ball_in_play(&f) && !cg_flow_game_paused(&f), "Space released: the ball is in play, no pause");
    key(CG_FK_CHAR, 'p');
    steps(1);
    CHECK(cg_flow_game_paused(&f), "P pauses");
    key(CG_FK_CHAR, 'P');
    steps(1);
    CHECK(!cg_flow_game_paused(&f), "P again resumes");
    key(CG_FK_CHAR, 'p');
    key(CG_FK_SPACE, 0);
    steps(1);
    CHECK(!cg_flow_game_paused(&f), "Space (the button) resumes");
    /* v2 (René 2026-12-23): any key but Esc ends the pause, its own action dropped */
    {   int lives = f.game.lives, level = f.game.level_no;
        key(CG_FK_CHAR, 'p'); steps(1);
        key(CG_FK_CHAR, 'b');   /* lose a life (a test key): not while the box shows */
        steps(1);
        CHECK(!cg_flow_game_paused(&f) && f.game.lives == lives && f.game.phase == CG_PLAY, "D in the pause: resumes only");
        key(CG_FK_ESCAPE, 0); steps(1);
        key(CG_FK_CHAR, 'x');   /* next level (cheat key): not while the box shows */
        steps(1);
        CHECK(!cg_flow_game_paused(&f) && f.game.level_no == level, "X after Esc: resumes only");
        key(CG_FK_ESCAPE, 0); steps(1);
        key(CG_FK_UP, 0);
        CHECK(!cg_flow_game_paused(&f), "cursor up: resumes");
    }
    key(CG_FK_CHAR, 'c'); key(CG_FK_CHAR, 'o');   /* cheat mode, three balls */
    steps(1);
    CHECK(f.game.xballs == CG_XBALLS && !cg_flow_game_paused(&f), "O: three balls (test key)");
    /* the continue prompt: any key but Esc continues */
    {   CgOptions o2 = opts();
        int n;
        flow_new(&o2, CG_START_GAME, 0);
        for (n = 0; n < 3000 && f.game.phase != CG_CONTINUE; n++) {
            if (f.game.phase == CG_PLAY) cg_key(&f.game, CG_KEY_LOSELIFE);   /* (B: cheat mode only) */
            cg_flow_step(&f);
        }
        CHECK(f.game.phase == CG_CONTINUE, "the continue prompt (phase %d)", f.game.phase);
        key(CG_FK_CHAR, 'k');
        steps(1);
        CHECK(f.game.phase != CG_CONTINUE && cg_flow_screen(&f) == CG_FS_GAME && f.game.lives == 2, "a letter continues (phase %d)", f.game.phase);
    }
}

/* v2 keyboard play (René 2026-12-24): cursor / A D move the paddle with acceleration, cursor up / W are the button,
 * the test keys only in cheat mode */
static void keyboard_play(void)
{
    CgOptions o = opts();
    cg_s32 x0, x;
    int n, lives;
    flow_new(&o, CG_START_GAME, 0);
    for (n = 0; n < 600 && !(f.game.phase == CG_PLAY && f.game.kept); n++) cg_flow_step(&f);
    CHECK(f.game.phase == CG_PLAY && f.game.kept, "waits at the start (phase %d)", f.game.phase);
    cg_pointer(&f.game, 100 * CG_FIX);
    steps(1);
    x0 = f.game.raw_x;
    cg_flow_key(&f, CG_FK_RIGHT, 0, 1, 0);
    steps(1);
    CHECK(f.game.raw_x - x0 == CG_FIX, "the first frame: 1 px (%d)", (int)(f.game.raw_x - x0));
    steps(5);   /* 6 frames at 1 px */
    CHECK(f.game.raw_x - x0 == 6 * CG_FIX && f.game.key_v == CG_FIX, "6 frames at 1 px (%d)", (int)(f.game.raw_x - x0));
    steps(10);   /* 1.5, 2, ... 6 */
    CHECK(f.game.key_v == 6 * CG_FIX && f.game.raw_x - x0 == 87 * CG_FIX / 2, "full speed after 16 frames, 43.5 px (%d %d)",
          f.game.key_v, (int)(f.game.raw_x - x0));
    cg_flow_key(&f, CG_FK_RIGHT, 0, 1, 1);   /* key repeat: nothing */
    cg_flow_key(&f, CG_FK_RIGHT, 0, 0, 0);
    x = f.game.raw_x;
    steps(2);   /* 3 + 0 */
    CHECK(f.game.key_v == 0 && f.game.raw_x - x == 3 * CG_FIX, "released: stops in 2 frames, 3 px (%d)", (int)(f.game.raw_x - x));
    x = f.game.raw_x;
    cg_flow_key(&f, CG_FK_CHAR, 'a', 1, 0);
    cg_flow_key(&f, CG_FK_CHAR, 'd', 1, 0);   /* both: stands */
    steps(3);
    CHECK(f.game.raw_x == x, "both held: no movement");
    cg_flow_key(&f, CG_FK_CHAR, 'd', 0, 0);
    steps(2);
    CHECK(f.game.raw_x - x == -2 * CG_FIX, "A: left (%d)", (int)(f.game.raw_x - x));
    cg_flow_key(&f, CG_FK_CHAR, 'a', 0, 0);
    cg_flow_key(&f, CG_FK_RIGHT, 0, 1, 0);   /* the other way: brakes first */
    steps(1);
    CHECK(f.game.key_v == 0, "reversed: braking (%d)", f.game.key_v);
    steps(1);
    CHECK(f.game.key_v == CG_FIX, "then the other way (%d)", f.game.key_v);
    cg_flow_release_keys(&f);
    CHECK(f.game.keys == 0 && f.kheld == 0, "focus lost: released");
    steps(2);
    CHECK(f.game.key_v == 0, "stopped");
    for (n = 0; n < 200; n++) {   /* to the left edge: stops there */
        if (!(n & 1)) cg_flow_key(&f, CG_FK_LEFT, 0, 1, 0);
        steps(1);
    }
    CHECK(f.game.hand_x == 1 && f.game.key_v == 0, "the left edge (%d)", f.game.hand_x);
    cg_flow_key(&f, CG_FK_LEFT, 0, 0, 0);
    /* the button keys: held as one button */
    cg_flow_key(&f, CG_FK_UP, 0, 1, 0);
    CHECK(f.game.btn, "cursor up: the button");
    cg_flow_key(&f, CG_FK_CHAR, 'W', 1, 0);
    cg_flow_key(&f, CG_FK_UP, 0, 0, 0);
    CHECK(f.game.btn, "W still held");
    cg_flow_key(&f, CG_FK_CHAR, 'W', 0, 0);
    CHECK(!f.game.btn, "all released");
    steps(5);
    /* the test keys: only in cheat mode */
    lives = f.game.lives;
    key(CG_FK_CHAR, 'b');
    steps(1);
    CHECK(f.game.lives == lives && f.game.phase == CG_PLAY, "B without cheat mode: nothing");
    key(CG_FK_CHAR, 'c');
    key(CG_FK_CHAR, 'b');
    steps(1);
    CHECK(f.game.phase != CG_PLAY, "B in cheat mode: a life lost (phase %d)", f.game.phase);
    /* the demo ignores the keys */
    o.demo = 1;
    flow_new(&o, CG_START_DEMO, 0);
    for (n = 0; n < 600 && f.game.phase != CG_PLAY; n++) cg_flow_step(&f);
    cg_flow_key(&f, CG_FK_RIGHT, 0, 1, 0);
    steps(3);
    CHECK(f.game.key_v == 0, "demo: no key speed");
}

static void esc_in_the_menu_does_nothing(void)
{
    CgOptions o = opts();
    flow_new(&o, CG_START_MENU, 0);
    steps(5);
    key(CG_FK_ESCAPE, 0);   /* v2 (René 2026-12-23): Esc in the menu no longer ends the program */
    steps(50);
    CHECK(!cg_flow_quit_requested(&f) && cg_flow_screen(&f) == CG_FS_MENU, "no quit, still the menu");
}

static void one_player_game_esc_no_entry_back_to_menu(void)
{
    CgOptions o = opts();
    double x, y;
    int w, h, xd, i;
    flow_new(&o, CG_START_MENU, 0);
    cg_flow_set_viewport(&f, 1280.0, 800.0);
    cg_flow_step(&f);
    at(100.5, 48.5, &x, &y);   /* START */
    cg_flow_pointer(&f, x, y);
    cg_flow_step(&f);
    click(CG_PB_LEFT);
    run_until(CG_FS_GAME, 200);
    frame_dims(&w, &h, &xd);
    CHECK(w == 320 && h == 200, "%dx%d", w, h);
    steps(20);
    key(CG_FK_ESCAPE, 0);      /* v2: the first Esc pauses and asks */
    steps(1);
    CHECK(cg_flow_screen(&f) == CG_FS_GAME && cg_flow_game_paused(&f), "Esc pauses");
    key(CG_FK_ESCAPE, 0);      /* game over by Esc, score 0: does not make the list -> menu */
    for (i = 0; i < 300; i++) {
        cg_flow_step(&f);
        if (cg_flow_screen(&f) == CG_FS_HISCORE) { CHECK(0, "hall of fame shown"); return; }
        if (cg_flow_screen(&f) == CG_FS_MENU) return;
    }
    CHECK(0, "menu not reached");
}

static void type_name(const char *s)
{
    for (; *s; s++) { key(CG_FK_CHAR, *s); cg_flow_step(&f); }
    key(CG_FK_ENTER, 0);
    cg_flow_step(&f);
}

static void new_high_score_is_saved(void)
{
    static CgHiEntry low[100];
    CgOptions o = opts();
    const CgHiEntry *saved;
    int i;
    for (i = 0; i < 100; i++) { memcpy(low[i].name, "ZERO    ", 8); low[i].score = 0; }   /* any score makes it */
    flow_new(&o, CG_START_GAME, low);
    steps(20);
    key(CG_FK_ESCAPE, 0);   /* v2: pauses and asks, the second ends the game */
    steps(1);
    key(CG_FK_ESCAPE, 0);
    run_until(CG_FS_HISCORE, 300);
    steps(300);   /* the opening (50 frames), then Herby walks in (243) */
    type_name("RENE");
    saved = cg_flow_take_saved(&f);
    CHECK(saved && !memcmp(saved[0].name, "RENE    ", 8), "saved %.8s", saved ? saved[0].name : "(none)");
}

/* v2 (René 2026-12-27): without any input every screen comes back to the menu: the hall of fame (browse), the name
 * entry (dropped, nothing saved), How To Play, the demo */
static void every_screen_returns_to_the_menu(void)
{
    static CgHiEntry low[100];
    CgOptions o = opts();
    double x, y;
    int i;
    for (i = 0; i < 100; i++) { memcpy(low[i].name, "ZERO    ", 8); low[i].score = 0; }   /* any score makes it */
    flow_new(&o, CG_START_HISCORE, 0);   /* browse */
    run_until(CG_FS_MENU, CG_HI_IDLE + CG_HI_FADE_OUT + 64);
    flow_new(&o, CG_START_GAME, low);    /* game over, then the name entry, nothing typed */
    steps(20);
    key(CG_FK_ESCAPE, 0);
    steps(1);
    key(CG_FK_ESCAPE, 0);
    run_until(CG_FS_HISCORE, 300);
    CHECK(f.hi.mode == CG_HI_NEW, "name entry: mode %d", f.hi.mode);
    run_until(CG_FS_MENU, CG_HI_FADE_IN + CG_HI_IDLE + CG_HI_FADE_OUT + 64);
    CHECK(!cg_flow_take_saved(&f), "the timed-out entry is not saved");
    flow_new(&o, CG_START_MENU, 0);      /* How To Play */
    while (f.menu.appear < CG_MENU_FADE_IN) cg_flow_step(&f);
    cg_flow_set_viewport(&f, 960.0, 600.0);
    at(CG_MENU_LABEL_X + 10, cg_menu_item_y(CG_MI_HOWTO) + 4, &x, &y);
    cg_flow_pointer(&f, x, y);
    click(CG_PB_LEFT);
    steps(1);
    CHECK(cg_flow_page(&f), "How To Play open");
    for (i = 0; i < CG_INFO_IDLE + 5 && cg_flow_page(&f); i++) cg_flow_step(&f);
    CHECK(!cg_flow_page(&f) && cg_flow_screen(&f) == CG_FS_MENU && i >= CG_INFO_IDLE - 1,
          "How To Play: back to the menu after 96 s (%d frames)", i);
    flow_new(&o, CG_START_DEMO, 0);      /* the demo: 120 s (a level change may hold it a little) */
    run_until(CG_FS_MENU, 6000 + 2000);
}

static void idle_menu_demo_and_hall_of_fame_in_turns(void)
{
    CgOptions o = opts();
    flow_new(&o, CG_START_MENU, 0);
    run_until(CG_FS_DEMO, 5000);      /* 96 s idle -> demo first */
    CHECK(cg_flow_hi_level(&f) == 1, "hi_level %d", cg_flow_hi_level(&f));
    steps(100);
    click(CG_PB_RIGHT);               /* any button ends the demo */
    run_until(CG_FS_MENU, 200);
    run_until(CG_FS_HISCORE, 5000);   /* next idle: hall of fame (attract) */
    CHECK(!cg_flow_hiscore_scrolls(&f), "attract: no capture");
    run_until(CG_FS_MENU, CG_HI_ATTRACT_FRAMES + 64 + 40 + 5);   /* scrolled through, closed (fade + loading) */
    run_until(CG_FS_DEMO, 5000);      /* and the demo again */
}

static void menu_test_area_opens_the_name_entry(void)
{
    CgOptions o = opts();
    const CgHiEntry *saved;
    double x, y;
    int i, n = 0;
    flow_new(&o, CG_START_MENU, 0);
    cg_flow_set_viewport(&f, 960.0, 600.0);
    steps(5);
    at(36.0, 40.0, &x, &y);   /* the test area, the top left Herby (CG_MENU_HITEST_X0..Y1) */
    cg_flow_pointer(&f, x, y);
    click(CG_PB_LEFT);
    run_until(CG_FS_HISCORE, 300);
    steps(300);   /* the opening (50 frames), then Herby walks in (243) */
    type_name("TEST");
    saved = cg_flow_take_saved(&f);
    if (saved) for (i = 0; i < 100; i++) n += !memcmp(saved[i].name, "TEST    ", 8);
    CHECK(n == 1, "name entered at rank 99 or above (%d)", n);
}

static void hall_of_fame_drag_only_on_the_list(void)
{
    static const double P[5][2] = {{60, 100}, {135, 100}, {200, 185}, {350, 100}, {120, 100}};
    static const int WANT[5] = {0, 10, 20, 30, 30};
    CgOptions o = opts();
    double s, ox, oy, x, y;
    int i;
    flow_new(&o, CG_START_HISCORE, 0);
    cg_flow_set_viewport(&f, 844.0, 390.0);
    cg_flow_step(&f);
    cg_flow_layout(&f, &s, &ox, &oy);
    /* Herby (no scrolling), left of the list within the margin, below the list (ends at 173) within the margin,
     * right of the picture (black margin: still the list), too far left */
    for (i = 0; i < 5; i++) {
        at(P[i][0], P[i][1], &x, &y);
        cg_flow_drag_begin(&f, x, y);
        cg_flow_drag(&f, -30.0 * s);   /* finger up 30 lores px */
        CHECK(cg_flow_hiscore_list_pos(&f) == WANT[i], "drag at %g,%g: pos %d", P[i][0], P[i][1], cg_flow_hiscore_list_pos(&f));
    }
}

/* v2: the game screen stays through every level change (the original: the coconut game every 3rd) */
static void level_changes_stay_in_the_game(void)
{
    CgOptions o = opts();
    int change;
    o.cheat = 1;
    flow_new(&o, CG_START_GAME, 0);
    for (change = 1; change <= 4; change++) {
        steps(400);
        key(CG_FK_CHAR, 'x');   /* cheat: next level */
        steps(400);
        CHECK(cg_flow_screen(&f) == CG_FS_GAME, "change %d: screen %d", change, cg_flow_screen(&f));
    }
}

/* v2: the menu's title bar and C (the coconut game's test access before) do nothing; below the title the game */
static void menu_title_bar_and_c_do_nothing(void)
{
    static const double Y[2] = {15.0, 48.5};   /* the title bar, START */
    static const int WANT[2] = {CG_FS_MENU, CG_FS_GAME};
    int i;
    for (i = 0; i < 2; i++) {
        CgOptions o = opts();
        double x, y;
        flow_new(&o, CG_START_MENU, 0);
        cg_flow_set_viewport(&f, 874.0, 402.0);
        cg_flow_step(&f);
        if (i == 0) { key(CG_FK_CHAR, 'c'); steps(100); CHECK(cg_flow_screen(&f) == CG_FS_MENU, "C: screen %d", cg_flow_screen(&f)); }
        at(160.0, Y[i], &x, &y);
        cg_flow_pointer(&f, x, y);
        click(CG_PB_LEFT);
        steps(100);
        if (i == 0) CHECK(cg_flow_screen(&f) == CG_FS_MENU, "title bar: screen %d", cg_flow_screen(&f));
        else run_until(WANT[i], 200);
    }
}

/* v2: MUSIC in the menu stops / starts the menu's music at once and keeps the hall of fame quiet; EFFECTS OFF drops
 * the game's sound requests */
static void music_and_effects_switches(void)
{
    CgOptions o = opts();
    double x, y;
    int n, i, snd_on = 0;
    flow_new(&o, CG_START_MENU, 0);
    cg_flow_set_viewport(&f, 1280.0, 800.0);
    cg_flow_step(&f);
    n = take_music();
    CHECK(n == 1 && mus[0].ev == CG_FM_PLAY, "menu music");
    at(VALUE_HIT + 0.5, cg_menu_item_y(CG_MI_MUSIC) + 4.5, &x, &y);
    cg_flow_pointer(&f, x, y);
    click(CG_PB_LEFT);
    steps(2);
    n = take_music();
    CHECK(n == 1 && mus[0].ev == CG_FM_STOP, "MUSIC OFF: %d requests", n);
    key(CG_FK_CHAR, 'h');
    run_until(CG_FS_HISCORE, 200);
    n = take_music();
    CHECK(n == 0, "hall of fame quiet: %d requests", n);
    /* effects: the demo with and without */
    for (i = 0; i < 2; i++) {
        CgSound sb[64];
        int got = 0, k;
        flow_new(&o, CG_START_DEMO, 0);
        f.menu_opt.effects = (cg_u8)(i == 0);
        for (k = 0; k < 3000; k++) { cg_flow_step(&f); got += cg_flow_take_sounds(&f, sb, 64); }
        if (i == 0) { snd_on = got; CHECK(got > 0, "effects on: %d sounds", got); }
        else CHECK(got == 0, "effects off: %d sounds (on: %d)", got, snd_on);
    }
}

/* v2: the stored settings start the menu and the game; a change in the menu is handed out once, after a pause or
 * when the menu ends; a value out of range keeps its start value */
static void settings_stored_and_handed_out(void)
{
    CgOptions o = opts();
    CgSettings in;
    const CgSettings *out;
    double x, y;
    int i, n = 0;
    in.stage = 'D'; in.difficulty = CG_DIFF_HARD; in.music = 0; in.effects = 0;
    if (!cg_flow_init(&f, &fd, &o, CG_START_GAME, 0, &in)) { printf("FAIL: cg_flow_init\n"); exit(1); }
    CHECK(f.game.opt.stage == 'D' && f.game.opt.difficulty == CG_DIFF_HARD, "the game: stage %c, difficulty %d",
          f.game.opt.stage, f.game.opt.difficulty);   /* --start game: made in cg_flow_init */
    CHECK(!f.menu_opt.music && !f.menu_opt.effects, "music and effects off");
    in.stage = 'Z'; in.difficulty = 7; in.music = 0xFF; in.effects = 0;
    if (!cg_flow_init(&f, &fd, &o, CG_START_MENU, 0, &in)) { printf("FAIL: cg_flow_init\n"); exit(1); }
    CHECK(f.menu_opt.stage == o.stage && f.menu_opt.difficulty == o.difficulty && f.menu_opt.music == 1 &&
          f.menu_opt.effects == 0, "out of range: start values");
    cg_flow_set_viewport(&f, 1280.0, 800.0);
    steps(60);
    CHECK(!cg_flow_take_settings(&f), "no change: nothing to store");
    at(VALUE_HIT + 0.5, cg_menu_item_y(CG_MI_MUSIC) + 4.5, &x, &y);   /* MUSIC OFF */
    cg_flow_pointer(&f, x, y);
    click(CG_PB_LEFT);
    for (i = 0; i < CG_SETTINGS_WAIT + 5; i++) {
        cg_flow_step(&f);
        if ((out = cg_flow_take_settings(&f))) {
            n++;
            CHECK(out->music == 0 && out->effects == 0 && out->stage == o.stage, "music %d", out->music);
        }
    }
    CHECK(n == 1, "handed out %d times", n);
    cg_flow_set_menu_stage(&f, 'B');   /* then at once when the menu ends */
    cg_flow_step(&f);
    key(CG_FK_CHAR, 'h');
    for (i = 0, n = 0; i < 200 && cg_flow_screen(&f) == CG_FS_MENU; i++) {
        cg_flow_step(&f);
        if ((out = cg_flow_take_settings(&f))) n += out->stage == 'B';
    }
    CHECK(n == 1 && i < CG_SETTINGS_WAIT + 40, "stored when the menu ends (%d, frame %d)", n, i);
}

/* v2: CRT colours (cg_crt.h): black and white unchanged, the 16 Amiga levels darker and still distinct, rising, the
 * components independent; a frame through cg_crt as through cg_crt_rgb */
/* code review L5: cut or foreign data files are refused by cg_flow_init (the web loads them at run time) */
static void data_lengths_checked(void)
{
    static cg_u8 junk[8192];
    CgOptions o = opts();
    CgFlowData d;
    int i;
    for (i = 0; i < (int)sizeof junk; i++) junk[i] = (cg_u8)("<html>"[i % 6]);
    CHECK(cg_flow_init(&f, &fd, &o, CG_START_MENU, 0, 0), "the built-in data");
    d = fd; d.stages_len[3] = 32 * 190 - 1;
    CHECK(!cg_flow_init(&f, &d, &o, CG_START_MENU, 0, 0), "a stage cut");
    d = fd; d.stages_len[0] = 0;
    CHECK(!cg_flow_init(&f, &d, &o, CG_START_MENU, 0, 0), "no length");
    d = fd; d.intro2_len /= 2;
    CHECK(!cg_flow_init(&f, &d, &o, CG_START_MENU, 0, 0), "intro2.bin cut");
    d = fd; d.hiscore = junk; d.hiscore_len = sizeof junk;
    CHECK(!cg_flow_init(&f, &d, &o, CG_START_MENU, 0, 0), "an error page for hiscore.bin");
    d = fd; d.menu_len = 40;
    CHECK(!cg_flow_init(&f, &d, &o, CG_START_MENU, 0, 0), "menu.bin cut");
    d = fd; d.gfx_len = 100;
    CHECK(!cg_flow_init(&f, &d, &o, CG_START_MENU, 0, 0), "gfx.bin cut");
    for (i = 0; i < 64; i++) {   /* enemy.bin cut anywhere: refused (each table needs its bytes) */
        d = fd; d.enemy_len = fd.enemy_len * (cg_u32)i / 64;
        CHECK(!cg_flow_init(&f, &d, &o, CG_START_MENU, 0, 0), "enemy.bin cut to %u of %u", d.enemy_len, fd.enemy_len);
    }
    d = fd; d.demo_len = 100;
    CHECK(!cg_flow_init(&f, &d, &o, CG_START_MENU, 0, 0), "the demo level cut");
    d = fd; d.demo = 0; d.demo_len = 0;
    CHECK(cg_flow_init(&f, &d, &o, CG_START_MENU, 0, 0), "no demo level: allowed");
}

/* code review L20: the sections' contents against their lengths (cg_data.h). A copy of a data file with one value
 * changed (k: the section, at: its byte, v: the new byte) refused, the original accepted. */
static cg_u8 l20_buf[700000];
static const cg_u8 *l20_sec(const cg_u8 *b, int i) { return b + ((cg_u32)b[8 + 4 * i] << 24 | (cg_u32)b[9 + 4 * i] << 16 | b[10 + 4 * i] << 8 | b[11 + 4 * i]); }
static int l20_rw(const cg_u8 *p) { return p[0] << 8 | p[1]; }
static int l20_init(CgFlowData *d) { CgOptions o = opts(); return cg_flow_init(&f, d, &o, CG_START_MENU, 0, 0); }
/* which: 0 gfx, 1 intro2, 2 hiscore, 3 menu; the copy in l20_buf; returns the section k's start in it */
static cg_u8 *l20_copy(CgFlowData *d, int which, int k)
{
    const cg_u8 *src = which == 0 ? fd.gfx : which == 1 ? fd.intro2 : which == 2 ? fd.hiscore : fd.menu;
    cg_u32 len = which == 0 ? fd.gfx_len : which == 1 ? fd.intro2_len : which == 2 ? fd.hiscore_len : fd.menu_len;
    *d = fd;
    memcpy(l20_buf, src, len);
    if (which == 0) d->gfx = l20_buf; else if (which == 1) d->intro2 = l20_buf; else if (which == 2) d->hiscore = l20_buf; else d->menu = l20_buf;
    return (cg_u8 *)l20_sec(l20_buf, k);
}
static void l20_put(cg_u8 *p, int v) { p[0] = (cg_u8)(v >> 8); p[1] = (cg_u8)v; }
static void data_contents_checked(void)
{
    static const struct { int which, k; } SEC[] = {{0, 4}, {0, 5}, {1, 0}, {1, 1}, {1, 8}, {2, 0}, {2, 3}, {3, 2}, {3, 6},
                                                   {3, 7}, {3, 8}, {3, 9}};
    CgFlowData d;
    cg_u8 *s;
    cg_u32 i, n, len;
    int j, ok;
    CHECK(l20_init(&fd), "the built-in data");
    for (j = 0; j < (int)(sizeof SEC / sizeof SEC[0]); j++) {   /* each count-led section cut anywhere: refused */
        const cg_u8 *b = SEC[j].which == 0 ? fd.gfx : SEC[j].which == 1 ? fd.intro2 : SEC[j].which == 2 ? fd.hiscore : fd.menu;
        cg_u32 blen = SEC[j].which == 0 ? fd.gfx_len : SEC[j].which == 1 ? fd.intro2_len : SEC[j].which == 2 ? fd.hiscore_len : fd.menu_len;
        cg_u32 o = (cg_u32)(l20_sec(b, SEC[j].k) - b), sl = cg_cgfx_len(b, blen, SEC[j].k);
        for (i = 0, ok = 1; i < 16; i++) {   /* the section's last byte, then 15 more lengths over it */
            cg_u32 cut = i == 0 ? sl - 1 : sl * (i - 1) / 15;
            int r = 0;
            switch (SEC[j].which * 16 + SEC[j].k) {
            case 0 * 16 + 4: r = cg_gfx_events_ok(b + o, cut); break;
            case 0 * 16 + 5: r = cg_gfx_cycle_ok(b + o, cut); break;
            case 1 * 16 + 0: r = cg_intro2_anim_ok(b + o, cut, 25); break;
            case 1 * 16 + 1: r = cg_intro2_scroll_ok(b + o, cut, 59); break;
            case 1 * 16 + 8: r = cg_list_ok(b + o, cut, 6, 0xffff); break;
            case 2 * 16 + 0: r = cg_hiscore_anim_ok(b + o, cut, 23); break;
            case 3 * 16 + 8: r = cg_info_pics_ok(b + o, cut); break;
            case 3 * 16 + 9: r = cg_info_layout_ok(b + o, cut); break;
            case 2 * 16 + 3: case 3 * 16 + 2: case 3 * 16 + 6: case 3 * 16 + 7: r = cg_colour_list_ok(b + o, cut); break;
            }
            if (r) ok = 0;
        }
        CHECK(ok, "file %d section %d cut: refused", SEC[j].which, SEC[j].k);
    }
    /* one value wrong: refused by cg_flow_init */
    s = l20_copy(&d, 0, 4); s[2 + 2] = 32;   /* an event's register */
    CHECK(!l20_init(&d), "gfx: an event's register 32");
    s = l20_copy(&d, 0, 4);
    for (i = 0, n = (cg_u32)l20_rw(s); i < n && s[2 + 8 * i + 3] != 2; i++) {}
    s[2 + 8 * i + 4] = 32;
    CHECK(i < n && !l20_init(&d), "gfx: a cycle 2 event's index 32");
    s = l20_copy(&d, 0, 5); l20_put(s + 6, l20_rw(s + 4));   /* end2 = n2 */
    CHECK(!l20_init(&d), "gfx: the cycle's end past list 2");
    s = l20_copy(&d, 1, 0); l20_put(s + 2, 25);   /* sequence 1, the first image */
    CHECK(!l20_init(&d), "intro2: an image 25");
    s = l20_copy(&d, 1, 1);
    for (i = 0, n = (cg_u32)l20_rw(s); i < n && l20_rw(s + 2 + 2 * i) != 0; i++) {}
    l20_put(s + 2 + 2 * i, 'A');
    CHECK(i < n && !l20_init(&d), "intro2: the scroller's text without its end");
    s = l20_copy(&d, 1, 1); l20_put(s + 2, 31);
    CHECK(!l20_init(&d), "intro2: a character without a glyph");
    s = l20_copy(&d, 2, 0); l20_put(s + 2, 23);
    CHECK(!l20_init(&d), "hiscore: an image 23");
    s = l20_copy(&d, 2, 3); l20_put(s + 4, 32);
    CHECK(!l20_init(&d), "hiscore: an event's register 32");
    s = l20_copy(&d, 3, 2); l20_put(s + 4, 40);
    CHECK(!l20_init(&d), "menu: an event's register 40");
    s = l20_copy(&d, 3, 8); l20_put(s + 2 + 4 * l20_rw(s) + 0, 0);   /* the first picture 0 wide */
    CHECK(!l20_init(&d), "menu: a picture 0 wide");
    s = l20_copy(&d, 3, 8); l20_put(s, CG_PP_COUNT - 1);
    CHECK(!l20_init(&d), "menu: a picture missing");
    s = l20_copy(&d, 3, 4); l20_put(s, 65);
    CHECK(!l20_init(&d), "menu: the menu font's count");
    s = l20_copy(&d, 3, 9); l20_put(s, CG_PAGES - 1);
    CHECK(!l20_init(&d), "menu: a page missing");
    s = l20_copy(&d, 3, 9); l20_put(s + l20_rw(s + 2), 0xffff);
    CHECK(!l20_init(&d), "menu: page 0 with 65535 items");
    {   /* the pages' items: a text offset at the end, a picture number, a button's place */
        cg_u8 *it = 0, *txt = 0, *pic = 0, *btn = 0;
        int pg;
        s = l20_copy(&d, 3, 9);
        len = cg_cgfx_len(l20_buf, fd.menu_len, 9);
        for (pg = 0; pg < CG_PAGES; pg++)
            for (i = 0, n = (cg_u32)l20_rw(s + l20_rw(s + 2 + 2 * pg)); i < n; i++) {
                it = s + l20_rw(s + 2 + 2 * pg) + 2 + 16 * i;
                if (!txt && it[0] <= CG_II_SMALL && l20_rw(it + 14) >= 3) txt = it;
                if (!pic && it[0] == CG_II_PIC) pic = it;
                if (!btn && it[0] == CG_II_BUTTON) btn = it;
            }
        CHECK(txt && pic && btn, "the layout has texts, pictures and buttons");
        if (txt && pic && btn) {
            l20_put(txt + 14, (int)len);
            CHECK(!l20_init(&d), "menu: a text at the layout's end");
            s = l20_copy(&d, 3, 9); l20_put(txt + 14, 0);
            CHECK(!l20_init(&d), "menu: a text item without its text");
            s = l20_copy(&d, 3, 9); pic[3] = CG_PP_COUNT;
            CHECK(!l20_init(&d), "menu: a picture number %d", CG_PP_COUNT);
            s = l20_copy(&d, 3, 9); l20_put(btn + 6, 287);
            CHECK(!l20_init(&d), "menu: a button at x 287");
            s = l20_copy(&d, 3, 9); l20_put(btn + 8, CG_MENU_H - CG_MENU_BTN_H + 1);
            CHECK(!l20_init(&d), "menu: a button below the picture");
            s = l20_copy(&d, 3, 9); it[0] = CG_II_BUTTON + 1;
            CHECK(!l20_init(&d), "menu: an item of an unknown kind");
        }
    }
    s = l20_copy(&d, 3, 9);
    CHECK(l20_init(&d), "the copy unchanged: accepted");
}

static void crt_colours(void)
{
    static const cg_u32 LEVEL[16] = {0, 8, 20, 33, 47, 63, 79, 97, 115, 133, 152, 172, 192, 213, 234, 255};
    cg_u32 px[3] = {0x123456, 0xEECCAA, 0x000000};
    cg_u32 i, prev = 0, ok = 1;
    for (i = 0; i < 16; i++) if (cg_crt_rgb(i * 17) != LEVEL[i]) ok = 0;
    CHECK(ok, "the levels 0..F");
    for (i = 1, ok = 1; i < 256; i++) {
        cg_u32 v = cg_crt_rgb(i);
        if (v < prev || v > i) ok = 0;
        prev = v;
    }
    CHECK(ok, "rising, never brighter");
    CHECK(cg_crt_rgb(0xFFFFFF) == 0xFFFFFF && cg_crt_rgb(0) == 0, "white, black");
    CHECK(cg_crt_rgb(0xCC9988) == (cg_u32)(LEVEL[12] << 16 | LEVEL[9] << 8 | LEVEL[8]), "per component %06x", cg_crt_rgb(0xCC9988));
    cg_crt(px, px, 2);
    CHECK(px[0] == cg_crt_rgb(0x123456) && px[1] == cg_crt_rgb(0xEECCAA) && px[2] == 0, "a frame in place, n pixels");
}

#define T(fn) do { int f0 = fails; cur = #fn; fn(); printf("%s %s\n", fails == f0 ? "ok  " : "FAIL", #fn); } while (0)


/* ---------------------------------------------------------------- v2 (René 2026-12-27): the pages ABOUT / HOW TO PLAY */
static void info_version_text(void)
{
    static const char *const V[][3] = {
        {"2.0.0", "VERSION 2.0.0", ""}, {"2.0.0-beta.1", "VERSION 2.0.0", "BETA 1"},
        {"2.0.0-beta.1+5.gabc1234", "VERSION 2.0.0", "BETA 1"}, {"2.1.0-rc.2", "VERSION 2.1.0", "RC 2"},
        {"1.0.0+181.g8d44c4e.custom.dirty", "VERSION 1.0.0", ""}, {"0.0.0+unknown", "VERSION 0.0.0", ""},
        {"", "VERSION 0.0.0", ""}};
    char t[24], b[16];
    int k;
    for (k = 0; k < (int)(sizeof V / sizeof V[0]); k++) {
        cg_info_version(V[k][0], t, (int)sizeof t, b, (int)sizeof b);
        CHECK(!strcmp(t, V[k][1]) && !strcmp(b, V[k][2]), "%s -> \"%s\" \"%s\"", V[k][0], t, b);
    }
}
static void info_pages_turn_and_leave(void)
{
    static CgInfo in;
    int k, by = CG_INFO_BACK_Y + 4, py = CG_INFO_BTN_Y + 4;
    cg_info_init(&in, CG_PAGE_HOWTO1, "2.0.0");
    /* the next button goes round 1 -> 2 -> 3 -> 1, the previous one back */
    for (k = 0; k < 3; k++) { cg_info_down(&in, 1, CG_INFO_BTN_NEXT_X + 4, py); cg_info_up(&in, 1); }
    CHECK(in.page == CG_PAGE_HOWTO1 && cg_info_result(&in) < 0, "next x 3: page %d", in.page);
    cg_info_down(&in, 1, CG_INFO_BTN_PREV_X + 4, py); cg_info_up(&in, 1);
    CHECK(in.page == CG_PAGE_HOWTO3 && !in.drawn, "previous from 1: page %d", in.page);
    cg_info_key(&in, CG_IK_RIGHT);
    CHECK(in.page == CG_PAGE_HOWTO1, "key right from 3: page %d", in.page);
    cg_info_key(&in, CG_IK_LEFT);
    CHECK(in.page == CG_PAGE_HOWTO3, "key left from 1: page %d", in.page);
    /* held: one press, one turn */
    cg_info_down(&in, 1, CG_INFO_BTN_NEXT_X + 4, py); cg_info_down(&in, 1, CG_INFO_BTN_NEXT_X + 4, py); cg_info_up(&in, 1);
    CHECK(in.page == CG_PAGE_HOWTO1, "held: page %d", in.page);
    /* the right button and a click beside the areas do nothing */
    cg_info_down(&in, 0, CG_INFO_CX, by); cg_info_up(&in, 0);
    cg_info_down(&in, 1, CG_INFO_CX, 100); cg_info_up(&in, 1);
    CHECK(cg_info_result(&in) < 0 && in.page == CG_PAGE_HOWTO1, "the right button, a click on the text: nothing");
    /* the pointer lights the areas */
    cg_info_pointer(&in, CG_INFO_CX, by);
    CHECK(in.hover == CG_IH_BACK, "hover BACK: %d", in.hover);
    cg_info_pointer(&in, CG_INFO_BTN_PREV_X - 2, py);
    CHECK(in.hover == CG_IH_NONE, "beside the button: %d", in.hover);
    cg_info_pointer(&in, CG_INFO_BTN_PREV_X - 1, py);
    CHECK(in.hover == CG_IH_PREV, "the button's edge: %d", in.hover);
    /* BACK with the left button */
    cg_info_down(&in, 1, CG_INFO_CX, by);
    CHECK(cg_info_result(&in) == CG_MI_HOWTO, "BACK: %d", cg_info_result(&in));
    /* Esc; ABOUT has no page buttons */
    cg_info_init(&in, CG_PAGE_ABOUT, "2.0.0");
    CHECK(cg_info_hit_at(&in, CG_INFO_BTN_NEXT_X + 4, py) == CG_IH_NONE, "ABOUT: no next button");
    cg_info_key(&in, CG_IK_RIGHT);
    CHECK(in.page == CG_PAGE_ABOUT, "ABOUT: the keys do not turn");
    cg_info_key(&in, CG_IK_ESC);
    CHECK(cg_info_result(&in) == CG_MI_ABOUT, "Esc: %d", cg_info_result(&in));
    /* idle: back after CG_INFO_IDLE frames, input starts it again */
    cg_info_init(&in, CG_PAGE_HOWTO2, "2.0.0");
    for (k = 0; k < CG_INFO_IDLE - 2; k++) cg_info_step(&in);
    cg_info_pointer(&in, 10, 10);
    for (k = 0; k < CG_INFO_IDLE - 1; k++) cg_info_step(&in);
    CHECK(cg_info_result(&in) < 0, "idle: not yet");
    cg_info_step(&in);
    CHECK(cg_info_result(&in) == CG_MI_HOWTO, "idle: back");
}
/* every text and picture of every page on the slab's text area, BACK as wide as the core assumes */
static void info_layout_fits(void)
{
    static CgInfo in;
    const cg_u8 *bin = asset_data[A_MENU];
    CgMenuFont big, small;
    CgInfoItem it[CG_INFO_MAXITEMS];
    int page, k, n, beta;
    cg_u32 o4 = (cg_u32)bin[24] << 24 | (cg_u32)bin[25] << 16 | (cg_u32)bin[26] << 8 | bin[27];
    cg_u32 o5 = (cg_u32)bin[28] << 24 | (cg_u32)bin[29] << 16 | (cg_u32)bin[30] << 8 | bin[31];
    cg_u32 o8 = (cg_u32)bin[40] << 24 | (cg_u32)bin[41] << 16 | (cg_u32)bin[42] << 8 | bin[43];
    cg_u32 o9 = (cg_u32)bin[44] << 24 | (cg_u32)bin[45] << 16 | (cg_u32)bin[46] << 8 | bin[47];
    CHECK(cg_menu_font_init(&big, bin + o4, asset_len[A_MENU] - o4) && cg_menu_font_init(&small, bin + o5, asset_len[A_MENU] - o5),
          "the fonts");
    CHECK(cg_menu_font_width(&big, "BACK") == CG_INFO_BACK_W, "BACK: %d px, CG_INFO_BACK_W %d", cg_menu_font_width(&big, "BACK"),
          CG_INFO_BACK_W);
    for (k = 0; k < CG_PP_COUNT; k++) {
        CgInfoPic p;
        CHECK(cg_info_pic(bin + o8, k, &p) && p.ncol >= 1 && p.ncol <= 8, "picture %d", k);
    }
    for (beta = 0; beta < 2; beta++)
        for (page = 0; page < CG_PAGES; page++) {
            int px = 0, pw = 0;
            if (beta && page != CG_PAGE_ABOUT) continue;
            cg_info_init(&in, page, beta ? "2.0.0-beta.12" : "12.10.10");
            n = cg_info_items(&in, bin + o9, it);
            CHECK(n > 0, "page %d: items", page);
            for (k = 0; k < n; k++) {   /* the hit areas where the core looks for them (cg_info_hit_at) */
                const CgInfoItem *t = &it[k];
                if (t->hit == CG_IH_BACK)
                    CHECK(t->kind == CG_II_BIG && t->align == CG_IA_CENTRE && t->x == CG_INFO_CX && t->y == CG_INFO_BACK_Y &&
                          !strcmp(t->text, "BACK"), "page %d: BACK at %d, %d", page, t->x, t->y);
                if (t->hit == CG_IH_PREV || t->hit == CG_IH_NEXT)
                    CHECK(page != CG_PAGE_ABOUT && t->kind == CG_II_BUTTON && t->y == CG_INFO_BTN_Y &&
                          t->x == (t->hit == CG_IH_PREV ? CG_INFO_BTN_PREV_X : CG_INFO_BTN_NEXT_X), "page %d: button at %d, %d",
                          page, t->x, t->y);
            }
            for (k = 0; k < n; k++) {
                const CgInfoItem *t = &it[k];
                int x0 = t->x, x1, y0 = t->y, y1;
                if (t->kind == CG_II_BIG || t->kind == CG_II_SMALL) {
                    const CgMenuFont *ft = t->kind == CG_II_BIG ? &big : &small;
                    int w = cg_menu_font_width(ft, t->text);
                    if (t->align == CG_IA_CENTRE) x0 -= w / 2;
                    else if (t->align == CG_IA_RIGHT) x0 -= w;
                    else if (t->align == CG_IA_AFTER) x0 = px + pw + t->x;
                    px = x0; pw = w;
                    x1 = x0 + w + 1; y1 = y0 + (t->kind == CG_II_BIG ? 11 : 8);   /* outline and shadow */
                } else if (t->kind == CG_II_PIC) {
                    CgInfoPic p;
                    cg_info_pic(bin + o8, t->arg, &p);
                    if (t->align == CG_IA_CENTRE) { x0 -= p.w / 2; y0 -= p.h / 2; }
                    x1 = x0 + p.w + 1; y1 = y0 + p.h + 1;   /* the shadow */
                } else if (t->kind == CG_II_BUTTON) { x1 = x0 + CG_MENU_BTN_W - 1; y1 = y0 + CG_MENU_BTN_H - 1; }
                else { x1 = t->x1 > x0 ? t->x1 + 2 : x0 + 14; y1 = t->y1 > y0 ? t->y1 + 1 : y0 + 6; if (t->y1 && t->y1 < y0) y0 = t->y1; }
                CHECK(x0 >= 62 && x1 <= 272 && y0 >= 33 && y1 <= 174, "page %d item %d (%s): %d..%d x %d..%d", page, k,
                      t->text ? t->text : "-", x0, x1, y0, y1);
            }
        }
}
/* back from a page with the menu's own result as the options (the Amiga's menu.c: &m.res, inside m): the settings stay */
static void menu_back_keeps_settings_from_inside(void)
{
    static CgMenu m;
    CgMenuOpt o;
    memset(&o, 0, sizeof o);
    o.stage = 'C';
    o.difficulty = CG_DIFF_HARD;
    o.music = 1;
    o.effects = 0;
    cg_menu_init(&m, &o);
    m.res = m.opt;
    m.res.effects = 1;
    cg_menu_init_back(&m, &m.res, CG_MI_ABOUT);
    CHECK(m.opt.stage == 'C' && m.opt.difficulty == CG_DIFF_HARD && m.opt.music == 1 && m.opt.effects == 1,
          "settings kept: stage %c difficulty %d music %d effects %d", m.opt.stage ? m.opt.stage : '0', m.opt.difficulty,
          m.opt.music, m.opt.effects);
    CHECK(m.sel_pos == CG_MI_ABOUT && m.appear == CG_MENU_FADE_IN, "ABOUT selected (sel %d appear %d)", m.sel_pos, m.appear);
}
/* the menu's HOW TO PLAY / ABOUT through the flow: at once, the music plays on, back at once to the item */
static void menu_pages_and_back(void)
{
    CgOptions o = opts();
    double x, y;
    int n;
    flow_new(&o, CG_START_MENU, 0);
    take_music();
    while (f.menu.appear < CG_MENU_FADE_IN) cg_flow_step(&f);
    at(CG_MENU_LABEL_X + 10, cg_menu_item_y(CG_MI_ABOUT) + 4, &x, &y);
    cg_flow_pointer(&f, x, y);
    click(CG_PB_LEFT);
    steps(1);
    CHECK(cg_flow_screen(&f) == CG_FS_MENU && f.screen == 4 && f.info.page == CG_PAGE_ABOUT, "ABOUT at once: screen %d page %d",
          f.screen, f.info.page);
    n = take_music();
    CHECK(n == 0, "the music plays on (%d events)", n);
    CHECK(cg_flow_page(&f) && cg_flow_esc_enabled(&f), "a page: Esc closes it (iOS: the X)");
    click(CG_PB_RIGHT);
    steps(2);
    CHECK(f.screen == 4, "the right button stays");
    key(CG_FK_ESCAPE, 0);
    steps(1);
    CHECK(f.screen == 1 && f.menu.sel_pos == CG_MI_ABOUT && f.menu.appear == CG_MENU_FADE_IN && !f.menu.ended,
          "Esc: the menu at once, ABOUT selected (screen %d sel %d appear %d)", f.screen, f.menu.sel_pos, f.menu.appear);
    CHECK(!cg_flow_page(&f) && !cg_flow_esc_enabled(&f), "the menu: no page, Esc off");
    /* HOW TO PLAY by keys: the next page with the right key, BACK by its click */
    cg_menu_select(&f.menu, CG_MI_HOWTO);
    key(CG_FK_ENTER, 0);
    steps(1);
    CHECK(f.screen == 4 && f.info.page == CG_PAGE_HOWTO1, "HOW TO PLAY: page %d", f.info.page);
    key(CG_FK_RIGHT, 0);
    CHECK(f.info.page == CG_PAGE_HOWTO2, "right: page %d", f.info.page);
    CHECK(cg_flow_cursor_visible(&f), "the pages show the system pointer");
    at(CG_INFO_BTN_NEXT_X + 5, CG_INFO_BTN_Y + 6, &x, &y);   /* the page buttons by pointer and click, as the desktop */
    cg_flow_pointer(&f, x, y);
    click(CG_PB_LEFT);
    steps(1);
    CHECK(f.info.page == CG_PAGE_HOWTO3 && f.info.hover == CG_IH_NEXT, "next button: page %d hover %d", f.info.page, f.info.hover);
    click(CG_PB_LEFT);
    steps(1);
    CHECK(f.info.page == CG_PAGE_HOWTO1, "next again, round: page %d", f.info.page);
    at(CG_INFO_BTN_PREV_X + 5, CG_INFO_BTN_Y + 6, &x, &y);
    cg_flow_pointer(&f, x, y);
    click(CG_PB_LEFT);
    steps(1);
    CHECK(f.info.page == CG_PAGE_HOWTO3, "previous button: page %d", f.info.page);
    key(CG_FK_RIGHT, 0);   /* (back to page 2 as before) */
    key(CG_FK_RIGHT, 0);
    at(CG_INFO_CX, CG_INFO_BACK_Y + 4, &x, &y);
    cg_flow_pointer(&f, x, y);
    click(CG_PB_LEFT);
    steps(1);
    /* the menu takes the item under the pointer at once (absolute pointer), here EFFECTS where BACK was */
    CHECK(f.screen == 1 && f.menu.sel_pos == cg_menu_item_at(CG_INFO_CX, CG_INFO_BACK_Y + 4) && !f.menu.ended,
          "BACK: screen %d sel %d", f.screen, f.menu.sel_pos);
    CHECK(take_music() == 0, "no music event on the way");
}

int main(void)
{
    setup();
    T(game_end_results);
    T(menu_h_opens_hall_of_fame);
    T(info_version_text);
    T(info_pages_turn_and_leave);
    T(info_layout_fits);
    T(menu_pages_and_back);
    T(menu_back_keeps_settings_from_inside);
    T(menu_fades_in_and_out);
    T(game_starts_with_a_fade_in);
    T(intro2_fades_in_and_out);
    T(menu_music_fades_with_the_wipe);
    T(hiscore_name_entry_saves_and_cheat);
    T(hiscore_name_entry_glyphs_and_backspace);
    T(hiscore_name_entry_times_out);
    T(demo_mode_ends);
    T(waiting_ball_follows_pointer_and_tap_launches);
    T(hall_of_fame_list_follows_a_drag);
    T(hall_of_fame_attract_scrolls_then_wipes);
    T(relative_paddle_movement);
    T(easy_paddle_pull);
    T(low_ball_slowed);
    T(grazing_hit_does_not_count);
    T(ball_never_steeper_than_5_degrees);
    T(easy_aim_marks_the_brick_hit);
    T(demo_steers_the_angle);
    T(hiscore_place_steps_up);
    T(bonus_bricks_glint_in_turn);
    T(row_clear_rubble);
    T(row_clear_by_the_ball);
    T(row_clear_and_other_bricks);
    T(row_clear_and_lost_ball);
    T(difficulty_settings);
    T(bonus_caught_where_it_touches);
    T(bonus_adds_balls_up_to_three);
    T(laser_fires_several_shots);
    T(enemy_on_paddle_does_nothing);
    T(foe_test_set_per_level);
    T(foe_own_cast_per_difficulty);
    T(stage_f_the_start_stage);
    T(foe_hawk_swoops_at_the_ball);
    T(foe_hawk_swoop_hits_a_ball_flying_away);
    T(foe_wisp_pulls_towards_the_brick);
    T(foe_wisp_leaves_a_ball_that_hits);
    T(foe_magnet_sits_on_its_brick);
    T(foe_magnet_pulls_stronger_when_nearer);
    T(foe_helper_comes_late);
    T(foe_beetle_builds_a_brick);
    T(foe_bounce_never_down);
    T(foe_hits_and_points);
    T(foe_boulder_accelerates);
    T(foe_boulder_looks);
    T(foe_loop_breaker);
    T(foe_pairs_same_type);
    T(shine_runs_as_a_wave);
    T(falling_bonus_shows_its_type);
    T(auto_bonus_ends_after_45_s);
    T(slow_ball_bonus);
    T(power_tower_empty_at_rest);
    T(bonus_falls_at_half_the_ball_speed);
    T(continue_after_game_over);
    T(esc_asks_first);
    T(button_in_the_pause_only_resumes);
    T(blend_ends_are_the_two_steps);
    T(menu_items_values_and_keys);
    T(menu_stage_and_difficulty_buttons);
    T(menu_values_react_only_on_their_letters);
    T(no_ball_while_the_paddle_leaves);
    T(level_changes_without_coconut_game);
    T(intro_to_menu_with_music);
    T(intro2_quiet_with_music_off);
    T(intro2_ends_when_herby_is_gone);
    T(intro2_herby_walks_through);
    T(intro2_crack2_dissolves_in);
    T(menu_h_hall_of_fame_and_back);
    T(intro2_space_and_enter_stop_early);
    T(space_is_the_button_p_pauses);
    T(resume_after_pause_is_gentle);
    T(pause_holds_the_paddle);
    T(launch_is_gentle);
    T(keyboard_play);
    T(esc_in_the_menu_does_nothing);
    T(start_in_the_idle_hall_of_fame);
    T(one_player_game_esc_no_entry_back_to_menu);
    T(new_high_score_is_saved);
    T(every_screen_returns_to_the_menu);
    T(idle_menu_demo_and_hall_of_fame_in_turns);
    T(menu_test_area_opens_the_name_entry);
    T(hall_of_fame_drag_only_on_the_list);
    T(level_changes_stay_in_the_game);
    T(menu_title_bar_and_c_do_nothing);
    T(music_and_effects_switches);
    T(settings_stored_and_handed_out);
    T(crt_colours);
    T(data_lengths_checked);
    T(data_contents_checked);
    cur = "nbrk"; CHECK(nbrk_steps > 100000, "the brick count checked after %ld steps", nbrk_steps);
    printf("%s: %d checks, %d failed\n", fails ? "FAILED" : "all ok", checks, fails);
    return fails != 0;
}
