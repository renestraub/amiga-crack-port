/* The replay tool (v2, René 2026-12-30): plays a recording of the desktop app (--record, port/host/play_rec.h) back
 * through the flow, without picture or sound, and prints what the player model needs (port/tools/levels/fit_player.py).
 *
 *   replay FILE            the check: steps, the checks compared and how many differ (0 = the replay is the game played)
 *   replay FILE --frames   also one CSV line per step of a game (not the demo), header first:
 *     step       steps since the start of the recording (20 ms each; the wall clock: the header's start + the checks)
 *     game       the game's number in the recording (1, 2, ...: each start of the game screen)
 *     stage, level, diff     the level played now (diff 0 EASY, 1 NORMAL, 2 HARD)
 *     phase, paused, kept    CG_PLAY etc. (cg_game.h), the pause box, the ball waits on the paddle
 *     lives, score, bricks   spare lives, the score / 10, breakable bricks left
 *     hand, pad, size        the hand's paddle place (hand_x) and the paddle's (mous_x, both px from the field's left
 *                            edge, the paddle's left end), the paddle size (0..5; width 36 - 2 size)
 *     door, laser, magnet    the gate's opening (CG_DOOR_OPEN = open), the bonuses on
 *     b<i>on,x,y,vx,vy       ball i (0..2): in play, top-left screen px, movement per frame (px)
 *     f<i>type,x,v,dy        falling bonus i (0..1): type (0 none), its left screen px, sprite v, speed (1/64 px)
 *     e<i>type,x,y           enemy i (0..1): type (255 none), centre screen px
 *     ev                     this step's events: P paddle hit, K brick sound, W wall, S shot, X explosion,
 *                            H<n> ball n hit an enemy
 *   replay --selftest FILE [SEED [STEPS]]   writes a recording of a scripted player (a game on Stage A level 1, NORMAL: the
 *                          captured mouse follows the ball with an error, a launch click, a pause, the cheat key's
 *                          level change, then the hall of fame and the menu) into FILE as the desktop app does
 *                          (play_rec.h), then replays it: 0 = every check the same
 * The columns are written by frame_csv.h (the level bot's --trace the same). Built by port/scripts/ctool.sh replay. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cg_flow.h"
#include "flow_data.h"
#include "play_rec.h"
#include "frame_csv.h"

static CgFlow flow;

/* the self test's player: a recording made through the same writer as the desktop app's */
static int selftest(const char *path, unsigned seed, cg_u32 steps)
{
    static PrInit in;
    static PrWriter w;
    static CgFlowData d;
    unsigned long long rs = 0x9E3779B97F4A7C15ull ^ seed;
    FILE *fp = fopen(path, "wb");
    cg_u32 st;
    if (!fp) { fprintf(stderr, "replay: cannot write %s\n", path); return 2; }
    memset(&in, 0, sizeof in);
    in.opt.stage = 'A'; in.opt.level = 1; in.opt.pic = 1; in.opt.seed = seed; in.opt.difficulty = CG_DIFF_NORMAL;
    in.start = CG_START_GAME;
    flow_data_embedded(&d);
    if (!cg_flow_init(&flow, &d, &in.opt, in.start, 0, 0)) { fclose(fp); return 2; }
    pr_begin(&w, fp, "{\"build\": \"selftest\"}", &in);
    pr_doubles(&w, PR_VIEWPORT, 1280.0, 800.0, 2);
    cg_flow_set_viewport(&flow, 1280.0, 800.0);
    for (st = 0; st < steps; st++) {
        const CgGame *g = &flow.game;
        double ls, ox, oy;
        cg_flow_layout(&flow, &ls, &ox, &oy);
        rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17;
        if (cg_flow_screen(&flow) == CG_FS_GAME) {
            double want = (double)g->b.x / CG_FIX + 3 - 32 - (36 - 2 * g->size) / 2.0, dx;
            dx = ((want - g->mous_x) * 0.35 + (double)(rs % 7) - 3.0) * ls;   /* viewport px of a mouse count */
            dx = (double)(long)dx;   /* whole counts, as SDL's xrel x 2 */
            pr_doubles(&w, PR_MOVE, dx, 0.0, 2);
            cg_flow_pointer_move(&flow, dx);
            cg_flow_mouse_motion(&flow, dx, 0.0);
            if (st % 150 == 20 || st % 150 == 22) {   /* the launch: a click */
                pr_button(&w, CG_PB_LEFT, st % 150 == 20);
                cg_flow_button(&flow, CG_PB_LEFT, st % 150 == 20);
            }
            if (st == 3000 || st == 3100) { pr_key(&w, CG_FK_CHAR, 'p', 1, 0); cg_flow_key(&flow, CG_FK_CHAR, 'p', 1, 0); }
            if (st == 4000 || st == 4002) { pr_key(&w, CG_FK_CHAR, st == 4000 ? 'c' : 'x', 1, 0); cg_flow_key(&flow, CG_FK_CHAR, st == 4000 ? 'c' : 'x', 1, 0); }
        } else if (st % 400 == 0) {   /* elsewhere: the pointer, a click now and then */
            pr_doubles(&w, PR_POINTER, 300.0 + (double)(rs % 600), 200.0 + (double)(rs % 400), 2);
            cg_flow_pointer(&flow, 300.0 + (double)(rs % 600), 200.0 + (double)(rs % 400));
            pr_key(&w, CG_FK_ENTER, 0, 1, 0); cg_flow_key(&flow, CG_FK_ENTER, 0, 1, 0);
            pr_key(&w, CG_FK_ENTER, 0, 0, 0); cg_flow_key(&flow, CG_FK_ENTER, 0, 0, 0);
        }
        cg_flow_step(&flow);
        { CgSound s[CG_FLOW_MAXSND]; while (cg_flow_take_sounds(&flow, s, CG_FLOW_MAXSND) > 0) {} }
        { CgFlowMusic m[CG_FLOW_MAXMUS]; while (cg_flow_take_music(&flow, m, CG_FLOW_MAXMUS) > 0) {} }
        (void)cg_flow_take_saved(&flow);
        (void)cg_flow_take_settings(&flow);
        pr_step(&w, &flow, 1767100000LL + st / 50);
    }
    pr_finish(&w, 1767100000LL + st / 50);
    return 0;
}

int main(int argc, char **argv)
{
    static PrReader r;
    static PrInit in;
    static CgFlowData d;
    static cg_u8 ign[CG_FOE_N][1 + CG_XBALLS];
    char json[2048];
    int frames = argc > 2 && !strcmp(argv[2], "--frames"), game = 0, was_game = 0;
    FILE *fp;
    if (argc < 2) { fprintf(stderr, "replay FILE [--frames] | --selftest FILE [SEED [STEPS]]\n"); return 2; }
    if (!strcmp(argv[1], "--selftest")) {
        if (argc < 3) return 2;
        if (selftest(argv[2], argc > 3 ? (unsigned)atol(argv[3]) : 7u, argc > 4 ? (cg_u32)atol(argv[4]) : 20000u)) return 2;
        memset(&flow, 0, sizeof flow);
        argv[1] = argv[2];   /* then the check of the file */
        argc = 2;
    }
    if (!(fp = fopen(argv[1], "rb"))) { fprintf(stderr, "replay: cannot open %s\n", argv[1]); return 2; }
    if (!pr_open(&r, fp, &in, json, sizeof json)) { fprintf(stderr, "replay: %s: not a recording of this build\n", argv[1]); return 2; }
    flow_data_embedded(&d);
    if (!cg_flow_init(&flow, &d, &in.opt, in.start, in.has_stored ? in.stored : 0, in.has_set ? &in.set : 0)) {
        fprintf(stderr, "replay: the data is not readable\n");
        return 2;
    }
    if (frames) fc_header(stdout);
    while (pr_next(&r, &flow)) {
        CgSound s[CG_FLOW_MAXSND];
        char ev[64];
        int n, is_game;
        cg_flow_step(&flow);
        n = cg_flow_take_sounds(&flow, s, CG_FLOW_MAXSND);
        { CgFlowMusic m[CG_FLOW_MAXMUS]; while (cg_flow_take_music(&flow, m, CG_FLOW_MAXMUS) > 0) {} }
        (void)cg_flow_take_saved(&flow);
        (void)cg_flow_take_settings(&flow);
        is_game = cg_flow_screen(&flow) == CG_FS_GAME && !flow.game.demo;
        if (is_game && !was_game) { game++; memset(ign, 0, sizeof ign); }
        was_game = is_game;
        if (!frames || !is_game) continue;
        fc_events(&flow.game, s, n, ign, ev);
        fc_line(stdout, &flow.game, r.steps, game, ev);
    }
    fprintf(stderr, "replay: %u steps, %d games, %u checks, %u different (first at step %u)%s%s\n", r.steps, game,
            r.checks, r.check_fail, r.fail_step, r.bad ? ", the file is damaged" : "",
            r.end_steps ? "" : ", no end mark (the app did not end normally)");
    fclose(fp);
    return r.check_fail || r.bad ? 1 : 0;
}
