/* Tests of the screens and the flow on the host (the former Rust tests crack-core/tests/flow.rs and flow_screens.rs,
 * the same checks): how a game ends, menu results, the hall of fame name entry and drag, the demo, the touch
 * controls, intro 1 clicks, the coconut game, and the whole flow driven like a front end.
 *   port/scripts/ctool.sh flow_test --run      (make test) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cg_flow.h"
#include "assets_embed.h"

static int fails, checks;
static const char *cur;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d (%s): %s: ", __FILE__, __LINE__, cur, #c); \
    printf(__VA_ARGS__); printf("\n"); } } while (0)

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
    for (i = 0; i < 15; i++) ga.stages[i] = fd.stages[i] = asset_data[A_STAGE_A + i];
    ga.bahn = fd.bahn = asset_data[A_BAHN]; ga.enemy = fd.enemy = asset_data[A_ENEMY]; ga.hiscore = hi_scores;
    fd.gfx = asset_data[A_GFX]; fd.gfx_len = asset_len[A_GFX];
    fd.intro1 = asset_data[A_INTRO1]; fd.intro2 = asset_data[A_INTRO2]; fd.menu = asset_data[A_MENU];
    fd.hiscore = asset_data[A_HISCORE]; fd.coconut = asset_data[A_COCONUT];
}

static CgOptions opts(void)   /* the defaults of the former Rust Options */
{
    CgOptions o;
    memset(&o, 0, sizeof o);
    o.stage = 'A'; o.level = 1; o.pic = 1; o.seed = 0x12345678u;
    return o;
}

/* ---------------------------------------------------------------- the game */
static CgGame g;
static void game_new(const CgOptions *o) { cg_init(&g, &ga, o); }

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

static void game_end_results(void)
{
    CgOptions o = opts();
    cg_s32 score, hl; int fin, r;
    KeyAt lose[3] = {{10, CG_KEY_LOSELIFE}, {100, CG_KEY_LOSELIFE}, {200, CG_KEY_LOSELIFE}}, quit[1] = {{10, CG_KEY_QUIT}};
    /* all lives lost: game over with HiStufe */
    game_new(&o);
    r = run_until_end(lose, 3, &score, &fin, &hl);
    CHECK(r == CG_END_OVER && hl == 1 && !fin, "end %d hi_level %d finished %d", r, (int)hl, fin);
    /* Esc: game over without HiStufe */
    game_new(&o);
    r = run_until_end(quit, 1, &score, &fin, &hl);
    CHECK(r == CG_END_OVER && score == 0 && !fin && hl <= 0, "end %d score %d hi_level %d", r, (int)score, (int)hl);
    /* cheat mode: Esc goes back to the menu */
    o.cheat = 1;
    game_new(&o);
    r = run_until_end(quit, 1, &score, &fin, &hl);
    CHECK(r == CG_END_QUIT, "end %d", r);
}

static void demo_mode_ends(void)
{
    CgOptions o = opts();
    cg_s32 score, hl; int fin, r = CG_END_NONE, i;
    o.demo = 1; o.level = 3;
    /* by itself (the power tower runs out, one ball): DemoEnd with the level reached */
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
        xs[i] = g.bx;
    }
    CHECK(xs[0] < xs[1] && xs[1] < xs[2] && xs[2] < xs[3], "ball follows the paddle: %d %d %d %d", xs[0], xs[1], xs[2], xs[3]);
    cg_button(&g, 1); cg_button(&g, 0);
    cg_step(&g); cg_step(&g);
    CHECK(!g.kept, "tap launched the ball");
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

/* the bonus count after the coconut game: 125 points per coconut (x 10 displayed), then the next level, same picture */
static void coconut_bonus_count(void)
{
    CgOptions o = opts();
    CgSound s[64];
    cg_s32 s0, level;
    int i, n, any400 = 0, last_looped = -2;
    o.cheat = 1; o.coconut = 1; o.lgame = 2;
    game_new(&o);
    cg_key(&g, CG_KEY_NEXTLEVEL);
    for (i = 0; g.phase != CG_COCONUT && i < 2000; i++) cg_step(&g);
    s0 = g.score; level = g.level_no;
    for (i = 0; i < 50; i++) cg_step(&g);   /* waits */
    CHECK(g.phase == CG_COCONUT && g.score == s0, "phase %d score %d", g.phase, (int)g.score);
    cg_take_sounds(&g, s, 64);
    cg_coconut_done(&g, 3);
    while (g.phase == CG_CCNBONUS) {
        cg_step(&g);
        n = (int)cg_take_sounds(&g, s, 64);   /* every frame, as a front end does (the core keeps up to 16) */
        for (i = 0; i < n; i++) { if (s[i].looped == 400) any400 = 1; last_looped = s[i].looped; }
    }
    CHECK((g.score - s0) * 10 == 3 * 1250, "bonus %d", (int)(g.score - s0) * 10);
    CHECK(g.phase == CG_HELL && g.level_no == level, "phase %d level %d", g.phase, (int)g.level_no);
    CHECK(any400 && last_looped == 0, "looped sound 400, then 0 (%d %d)", any400, last_looped);
}

/* ---------------------------------------------------------------- menu, hall of fame, intro 1, coconut game */
static void menu_h_opens_hall_of_fame(void)
{
    static CgMenu m;
    CgMenuOpt o, s;
    int n = 0, choice, idle;
    memset(&o, 0, sizeof o);
    o.stage = 'A'; o.joystick = 1; o.coconut = 1; o.idle_next = CG_M_DEMO; o.idle_frames = CG_MENU_IDLE;
    cg_menu_init(&m, &o);
    cg_menu_step(&m);
    cg_menu_key(&m, CG_MK_HISC);
    while (!cg_menu_result(&m, &choice, &s, &idle) && n < 1000) { cg_menu_step(&m); n++; }
    CHECK(n == CG_MENU_H / 4, "DelScrLine wipe: %d frames", n);   /* v2: 50 (the original's 256 rows: 64) */
    CHECK(choice == CG_M_HISC && !idle, "choice %d idle %d", choice, idle);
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
    /* 50000 makes the list: walk in, type AMIGA 88 (cheat), Enter, list, Esc */
    cg_hiscore_init(&hs, cg_hiscore_section(asset_data[A_HISCORE], 0), default_list, 2, 50000, 1);
    for (i = 0; !cg_hiscore_entering_name(&hs) && i < 2000; i++) cg_hiscore_step(&hs);
    for (i = 0; name[i]; i++) { cg_hiscore_key(&hs, CG_HK_CHAR, name[i]); cg_hiscore_step(&hs); }
    cg_hiscore_key(&hs, CG_HK_ENTER, 0);
    CHECK(hs.saved, "saved after Enter");
    hs.saved = 0;
    CHECK(hs.cheat, "cheat on");
    for (i = 0; i < 100; i++) if (hs.entries[i].score == 5000) { row = i; break; }
    CHECK(row >= 0 && !memcmp(hs.entries[row].name, " CRACK  ", 8), "row %d", row);
    for (i = 0; i < 200; i++) cg_hiscore_step(&hs);
    cg_hiscore_key(&hs, CG_HK_ESC, 0);
    CHECK(hs.result == CG_HR_CLOSED, "result %d", hs.result);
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

/* intro 1 clicks as in intro1.S: the animation jumps to PRESENTS, the final wait to the fade-out; ignored in between;
 * also for a tap (down + up between two frames) */
static CgIntro1 i1;
static void tap1(void) { cg_intro1_button(&i1, 1); cg_intro1_button(&i1, 0); cg_intro1_step(&i1); }
static void intro1_clicks_like_the_original(void)
{
    static CgIntro1Render r;
    static cg_u32 fb[CG_I1_FB_W * CG_I1_H];
    int i, black = 1;
    cg_intro1_init(&i1, cg_intro1_tables(asset_data[A_INTRO1]));
    tap1();
    CHECK(i1.phase == CG_I1_FADE, "fade-in: ignored (phase %d)", i1.phase);
    while (i1.phase != CG_I1_MAIN) cg_intro1_step(&i1);
    for (i = 0; i < 20; i++) cg_intro1_step(&i1);
    tap1();
    CHECK(i1.phase == CG_I1_PRESENTS, "phase %d", i1.phase);
    tap1();
    CHECK(i1.phase == CG_I1_PRESENTS, "PRESENTS: ignored (phase %d)", i1.phase);
    while (i1.phase != CG_I1_DELAY) cg_intro1_step(&i1);
    tap1();
    CHECK(i1.phase == CG_I1_DELAY, "delay: ignored (phase %d)", i1.phase);
    while (i1.phase != CG_I1_WAIT) cg_intro1_step(&i1);
    cg_intro1_step(&i1);
    CHECK(i1.phase == CG_I1_WAIT, "the earlier taps are forgotten (phase %d)", i1.phase);
    tap1();
    CHECK(i1.phase == CG_I1_FADEOUT, "phase %d", i1.phase);
    for (i = 0; i1.phase != CG_I1_DONE && i < 1000; i++) tap1();
    for (i = 0; i < CG_I1_FB_W * CG_I1_H; i++) fb[i] = 1;
    cg_intro1_render(&i1, asset_data[A_INTRO1], 0, &r, fb);
    for (i = 0; i < CG_I1_FB_W * CG_I1_H; i++) if (fb[i]) { black = 0; break; }
    CHECK(black, "all black");
}

/* coconut game buttons: hold = walk, a jump while walking goes in the facing direction, after it Herby walks on; a
 * tap between two frames counts and gives one jump only */
static void coconut_jump_while_walking(void)
{
    static CgCoconut c;
    const cg_u8 *b = asset_data[A_COCONUT];
    int t, i, n;
    for (t = 0; t < 2; t++) {
        int key = t ? CG_CK_LEFT : CG_CK_RIGHT, first = t ? 20 : 23, x0, x1, x2;
        cg_coconut_init(&c, cg_coconut_section(b, 0), cg_coconut_section(b, 1), cg_coconut_section(b, 2),
                        cg_coconut_section(b, 3), cg_coconut_section(b, 4), 1);
        cg_coconut_key(&c, CG_CK_RIGHT, 1);   /* away from the left border first */
        for (i = 0; i < (first == 23 ? 10 : 80); i++) cg_coconut_step(&c);
        cg_coconut_key(&c, CG_CK_RIGHT, 0);
        cg_coconut_key(&c, key, 1);
        for (i = 0; i < 10; i++) cg_coconut_step(&c);
        x0 = c.h.x;
        cg_coconut_button(&c, 1); cg_coconut_button(&c, 0);
        cg_coconut_step(&c);
        CHECK(c.h.img == first, "jump image of the facing direction: %d", c.h.img);
        for (n = 0; c.h.img >= 20 && n < 60; n++) cg_coconut_step(&c);
        CHECK(n < 60, "the jump ends");
        x1 = c.h.x;
        CHECK(first == 23 ? x1 > x0 : x1 < x0, "jumped in that direction: %d -> %d", x0, x1);
        for (i = 0; i < 4; i++) cg_coconut_step(&c);
        CHECK(c.h.img < 20, "one tap, one jump");
        x2 = c.h.x;
        CHECK(first == 23 ? x2 > x1 : x2 < x1, "walks on: %d -> %d", x1, x2);
    }
}

/* ---------------------------------------------------------------- the whole flow, driven like a front end */
static CgFlow f;
static void flow_new(const CgOptions *o, int start, const CgHiEntry *stored)
{
    if (!cg_flow_init(&f, &fd, o, start, stored)) { printf("FAIL: cg_flow_init\n"); exit(1); }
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
static void drain_sounds(void) { CgSound s[64]; while (cg_flow_take_sounds(&f, s, 64) > 0) {} }
static void frame_dims(int *w, int *h, int *xd) { cg_flow_frame(&f, w, h, xd); }

static void intros_to_menu_with_music(void)
{
    CgOptions o = opts();
    int w, h, xd, n, i, found = 0;
    flow_new(&o, CG_START_INTRO1, 0);
    cg_flow_set_viewport(&f, 960.0, 600.0);
    CHECK(cg_flow_screen(&f) == CG_FS_INTRO1, "screen %d", cg_flow_screen(&f));
    frame_dims(&w, &h, &xd);
    CHECK(w == 712 && h == 284 && xd == 2, "%dx%d/%d", w, h, xd);
    steps(50);                  /* fade-in 30, then the animation */
    key(CG_FK_SPACE, 0);        /* like a click: the animation ends */
    steps(45);
    CHECK(cg_flow_screen(&f) == CG_FS_INTRO1, "screen %d", cg_flow_screen(&f));
    click(CG_PB_LEFT);          /* in the wait: fade-out */
    steps(10);
    CHECK(cg_flow_screen(&f) == CG_FS_INTRO1, "still fading out");
    n = run_until(CG_FS_LOADING, 100);
    CHECK(n >= 0 && n < 10, "%d", n);
    n = run_until(CG_FS_INTRO2, 100);
    CHECK(n == CG_LOAD_FRAMES, "black loading pause %d", n);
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

static void menu_h_hall_of_fame_and_back(void)
{
    CgOptions o = opts();
    int n, i, nv = 0;
    float v0 = -1, v63 = -1;
    flow_new(&o, CG_START_MENU, 0);
    n = take_music();
    CHECK(n == 1 && mus[0].ev == CG_FM_PLAY && mus[0].song == 1, "the menu's music");
    key(CG_FK_CHAR, 'h');
    run_until(CG_FS_HISCORE, 200);   /* wipe 64 + loading 40 */
    n = take_music();
    CHECK(n == 2 && mus[0].ev == CG_FM_STOP && mus[1].ev == CG_FM_PLAY && mus[1].song == 1, "menu off, hall of fame on");
    CHECK(!cg_flow_cursor_visible(&f), "no cursor");
    key(CG_FK_CHAR, 'h');            /* inside the hall of fame: hidden credits, stays */
    steps(5);
    CHECK(cg_flow_screen(&f) == CG_FS_HISCORE, "screen %d", cg_flow_screen(&f));
    key(CG_FK_ESCAPE, 0);
    run_until(CG_FS_LOADING, 100);   /* FadeSound first: the hall of fame stays 64 frames */
    n = take_music();
    for (i = 0; i < n; i++) if (mus[i].ev == CG_FM_VOLUME) { if (nv == 0) v0 = mus[i].vol; if (nv == 63) v63 = mus[i].vol; nv++; }
    CHECK(nv == 64 && v0 == 126.0f / 128.0f && v63 == 0.0f, "fade: %d volumes, %g .. %g", nv, v0, v63);
    CHECK(n > 0 && mus[n - 1].ev == CG_FM_STOP, "music stops");
    run_until(CG_FS_MENU, 100);
    key(CG_FK_ESCAPE, 0);            /* Esc in the menu ends the program */
    CHECK(cg_flow_quit_requested(&f), "quit");
}

static void one_player_game_esc_no_entry_back_to_menu(void)
{
    CgOptions o = opts();
    double x, y;
    int w, h, xd, i;
    flow_new(&o, CG_START_MENU, 0);
    cg_flow_set_viewport(&f, 1280.0, 800.0);
    cg_flow_step(&f);
    at(100.5, 58.5, &x, &y);   /* ONE PLAYER */
    cg_flow_pointer(&f, x, y);
    cg_flow_step(&f);
    click(CG_PB_LEFT);
    run_until(CG_FS_GAME, 200);
    frame_dims(&w, &h, &xd);
    CHECK(w == 320 && h == 200, "%dx%d", w, h);
    steps(20);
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
    key(CG_FK_ESCAPE, 0);
    run_until(CG_FS_HISCORE, 300);
    steps(260);   /* Herby walks in */
    type_name("RENE");
    saved = cg_flow_take_saved(&f);
    CHECK(saved && !memcmp(saved[0].name, "RENE....", 8), "saved %.8s", saved ? saved[0].name : "(none)");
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
    run_until(CG_FS_MENU, 900);       /* closed after 15 s */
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
    at(300.0, 190.0, &x, &y);   /* the test area, bottom right corner (CG_MENU_HITEST_X / _Y) */
    cg_flow_pointer(&f, x, y);
    click(CG_PB_LEFT);
    run_until(CG_FS_HISCORE, 300);
    steps(260);
    type_name("TEST");
    saved = cg_flow_take_saved(&f);
    if (saved) for (i = 0; i < 100; i++) n += !memcmp(saved[i].name, "TEST....", 8);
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

static void coconut_game_from_the_menu(void)
{
    CgOptions o = opts();
    int w, h, xd;
    flow_new(&o, CG_START_MENU, 0);
    key(CG_FK_CHAR, 'c');
    run_until(CG_FS_COCONUT, 200);
    cg_flow_set_viewport(&f, 960.0, 600.0);
    frame_dims(&w, &h, &xd);
    CHECK(w == 320 && h == 256 && xd == 1, "%dx%d/%d", w, h, xd);
    key(CG_FK_CHAR, 'p');
    CHECK(cg_flow_game_paused(&f), "paused");
    click(CG_PB_LEFT);   /* ends the pause */
    CHECK(!cg_flow_game_paused(&f), "pause ended");
    key(CG_FK_ESCAPE, 0);
    run_until(CG_FS_MENU, 100);
    /* played to the end (1583 frames + 40): back to the menu */
    key(CG_FK_CHAR, 'c');
    run_until(CG_FS_COCONUT, 200);
    run_until(CG_FS_LOADING, 1700);
    run_until(CG_FS_MENU, 100);
}

/* every 3rd level change plays the coconut game, the game continues with the next level, the score and the lives */
static void coconut_game_between_levels(void)
{
    CgOptions o = opts();
    int change;
    o.cheat = 1;
    flow_new(&o, CG_START_GAME, 0);
    for (change = 1; change <= 3; change++) {
        steps(400);
        key(CG_FK_CHAR, 'x');   /* cheat: next level */
        if (change < 3) { steps(400); CHECK(cg_flow_screen(&f) == CG_FS_GAME, "change %d: screen %d", change, cg_flow_screen(&f)); }
    }
    run_until(CG_FS_COCONUT, 400);
    drain_sounds();
    key(CG_FK_ESCAPE, 0);       /* left: 0 coconuts, straight to the next level */
    cg_flow_step(&f);
    CHECK(cg_flow_screen(&f) == CG_FS_GAME, "screen %d", cg_flow_screen(&f));
    steps(400);
    CHECK(cg_flow_screen(&f) == CG_FS_GAME, "screen %d", cg_flow_screen(&f));
}

/* test access: a click / tap on the menu's title bar starts the coconut game, below it the game */
static void coconut_game_from_the_title_bar(void)
{
    static const double Y[2] = {15.0, 58.5};
    static const int WANT[2] = {CG_FS_COCONUT, CG_FS_GAME};
    int i;
    for (i = 0; i < 2; i++) {
        CgOptions o = opts();
        double x, y;
        flow_new(&o, CG_START_MENU, 0);
        cg_flow_set_viewport(&f, 874.0, 402.0);
        cg_flow_step(&f);
        at(160.0, Y[i], &x, &y);
        cg_flow_pointer(&f, x, y);
        click(CG_PB_LEFT);
        run_until(WANT[i], 200);
    }
}

#define T(fn) do { int f0 = fails; cur = #fn; fn(); printf("%s %s\n", fails == f0 ? "ok  " : "FAIL", #fn); } while (0)

int main(void)
{
    setup();
    T(game_end_results);
    T(menu_h_opens_hall_of_fame);
    T(hiscore_name_entry_saves_and_cheat);
    T(demo_mode_ends);
    T(waiting_ball_follows_pointer_and_tap_launches);
    T(hall_of_fame_list_follows_a_drag);
    T(relative_paddle_movement);
    T(intro1_clicks_like_the_original);
    T(coconut_jump_while_walking);
    T(coconut_bonus_count);
    T(intros_to_menu_with_music);
    T(menu_h_hall_of_fame_and_back);
    T(one_player_game_esc_no_entry_back_to_menu);
    T(new_high_score_is_saved);
    T(idle_menu_demo_and_hall_of_fame_in_turns);
    T(menu_test_area_opens_the_name_entry);
    T(hall_of_fame_drag_only_on_the_list);
    T(coconut_game_from_the_menu);
    T(coconut_game_between_levels);
    T(coconut_game_from_the_title_bar);
    printf("%s: %d checks, %d failed\n", fails ? "FAILED" : "all ok", checks, fails);
    return fails != 0;
}
