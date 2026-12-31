/* The screen flow: see cg_flow.h. Port of the former Rust flow.rs (same functions and order), including what the
 * Rust screen interfaces did with the input (the game pointer in 1/256 pixels, the menu pointer rounded down, the
 * hall of fame's mouse counts accumulated, the name characters). v2: no coconut game (GAMEPLAY_IMPROVEMENTS item 44),
 * no intro 1 (René 2026-12-25: the flow starts with intro 2). */
#include "cg_flow.h"
#include "cg_data.h"

enum { S_INTRO2, S_MENU, S_GAME, S_HISCORE, S_INFO, S_LOAD };   /* v2: S_INFO = the menu's pages (cg_info.h) */
enum { N_INTRO2, N_MENU, N_GAME, N_DEMO, N_HISCORE };

/* ---------------------------------------------------------------- numbers (no math.h: also for WebAssembly) */
static double trunc_(double x) { return x > 9e15 || x < -9e15 ? x : (double)(long long)x; }
static double floor_(double x) { double t = trunc_(x); return t > x ? t - 1.0 : t; }
static double round_(double x)   /* half away from zero, as Rust's f64::round */
{
    double t = trunc_(x), d = x - t;
    if (d >= 0.5) t += 1.0;
    else if (d <= -0.5) t -= 1.0;
    return t;
}
static int to_int(double x, double lim) { return x != x ? 0 : (int)(x > lim ? lim : x < -lim ? -lim : x); }   /* NaN: 0 */
static double mind(double a, double b) { return a < b ? a : b; }
static cg_u32 rd32(const cg_u8 *p) { return (cg_u32)p[0] << 24 | (cg_u32)p[1] << 16 | (cg_u32)p[2] << 8 | p[3]; }

/* ---------------------------------------------------------------- the screens' input (the former Rust interfaces) */
static void game_pointer(CgFlow *f, double gx) { cg_pointer(&f->game, to_int(round_(gx * 256.0), 2147483000.0)); }
static void menu_pointer(CgFlow *f, double x, double y)
{
    cg_menu_pointer(&f->menu, to_int(floor_(x), 1e6), to_int(floor_(y), 1e6));
}
static void hi_scroll(CgFlow *f, double c)   /* whole mouse counts (1 count = 3 rows), the rest kept */
{
    double n;
    if (f->hi.closed || c != c || c > 1e6 || c < -1e6) return;   /* NaN, infinite: ignored (hi_acc stays finite) */
    f->hi_acc += c;
    n = trunc_(f->hi_acc);
    if (n != 0.0) { f->hi_acc -= n; cg_hiscore_scroll(&f->hi, to_int(n, 1e6)); }
}
static int name_char(int c)   /* A-Z, 0-9, '-', ' '; '.' ',' -> '.'; 0 = not (v2: no '=', '?', '/': no glyph) */
{
    if (c >= 'a' && c <= 'z') c -= 32;
    if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == ' ') return c;
    if (c == '.' || c == ',') return '.';
    return 0;
}

/* ---------------------------------------------------------------- layout */
static void compute_layout(CgFlow *f)
{
    double lw, lh, s;
    if (f->fb_w == 0) return;
    lw = (double)(f->fb_w / f->fb_xdiv); lh = (double)f->fb_h;
    s = mind(f->vw / lw, f->vh / lh);
    f->ls = s; f->lx = (f->vw - lw * s) / 2.0; f->ly = (f->vh - lh * s) / 2.0;
}
static void to_screen(const CgFlow *f, double x, double y, double *sx, double *sy)
{
    *sx = (x - f->lx) / f->ls; *sy = (y - f->ly) / f->ls;
}
void cg_flow_set_viewport(CgFlow *f, double w, double h)
{
    f->vw = w < 1.0 ? 1.0 : w; f->vh = h < 1.0 ? 1.0 : h;
    compute_layout(f);
}
void cg_flow_layout(const CgFlow *f, double *scale, double *ox, double *oy) { *scale = f->ls; *ox = f->lx; *oy = f->ly; }

/* ---------------------------------------------------------------- outputs */
static void music(CgFlow *f, int ev, int song, float vol)
{
    if (ev == CG_FM_PLAY) f->music_on = 1;
    else if (ev == CG_FM_STOP) f->music_on = 0;
    if (f->nmus >= CG_FLOW_MAXMUS) return;
    f->mus[f->nmus].ev = ev; f->mus[f->nmus].song = song; f->mus[f->nmus].vol = vol;
    f->nmus++;
}
static void take_game_sounds(CgFlow *f)
{
    CgSound s[CG_MAXSND];
    int n = (int)cg_take_sounds(&f->game, s, CG_MAXSND), i;
    if (!f->menu_opt.effects) return;   /* v2: EFFECTS OFF (the menu) */
    for (i = 0; i < n && f->nsnd < CG_FLOW_MAXSND; i++) f->snd[f->nsnd++] = s[i];
}
static void take_intro2_music(CgFlow *f)
{
    cg_s16 ev[CG_I2_MAXMUSIC][2];
    int n = cg_intro2_take_music(&f->i2, ev, CG_I2_MAXMUSIC), i;
    if (!f->menu_opt.music) return;   /* v2: a stored MUSIC OFF keeps intro 2 quiet too (taken: its queue empties) */
    for (i = 0; i < n; i++) {
        if (ev[i][0] == CG_I2_PLAY) music(f, CG_FM_PLAY, ev[i][1], 0.0f);
        else if (ev[i][0] == CG_I2_VOLUME) music(f, CG_FM_VOLUME, 0, (float)(cg_u16)ev[i][1] / 16384.0f);   /* (v / 128)^2 */
        else music(f, CG_FM_STOP, 0, 0.0f);
    }
}
static void take_intro2_sounds(CgFlow *f)
{   /* v2: the Herbies' hammering (EFFECTS OFF: none) */
    CgSound s[CG_I2_MAXSND];
    int n = cg_intro2_take_sounds(&f->i2, s, CG_I2_MAXSND), i;
    if (!f->menu_opt.effects) return;
    for (i = 0; i < n && f->nsnd < CG_FLOW_MAXSND; i++) f->snd[f->nsnd++] = s[i];
}
int cg_flow_take_sounds(CgFlow *f, CgSound *out, int max)
{
    int n = f->nsnd < max ? f->nsnd : max, i;
    for (i = 0; i < n; i++) out[i] = f->snd[i];
    for (i = n; i < f->nsnd; i++) f->snd[i - n] = f->snd[i];
    f->nsnd -= n;
    return n;
}
int cg_flow_take_music(CgFlow *f, CgFlowMusic *out, int max)
{
    int n = f->nmus < max ? f->nmus : max, i;
    for (i = 0; i < n; i++) out[i] = f->mus[i];
    for (i = n; i < f->nmus; i++) f->mus[i - n] = f->mus[i];
    f->nmus -= n;
    return n;
}
const CgHiEntry *cg_flow_take_saved(CgFlow *f)
{
    if (!f->saved) return 0;
    f->saved = 0;
    return f->saved_list;
}
const CgSettings *cg_flow_take_settings(CgFlow *f)
{
    if (!f->set_saved) return 0;
    f->set_saved = 0;
    return &f->set_last;
}
/* v2: follows the menu's settings; a change is handed out CG_SETTINGS_WAIT frames after the last one (a held STAGE
 * button counts on: one file write, not one per step) or at once when the menu ends (now) */
static void track_settings(CgFlow *f, const CgMenuOpt *o, int now)
{
    CgSettings *s = &f->set_last;
    if (s->stage != o->stage || s->difficulty != o->difficulty || s->music != o->music || s->effects != o->effects) {
        s->stage = o->stage;
        s->difficulty = o->difficulty;
        s->music = o->music;
        s->effects = o->effects;
        f->set_wait = CG_SETTINGS_WAIT;
    }
    if (f->set_wait > 0 && (now || --f->set_wait == 0)) {
        f->set_wait = 0;
        f->set_saved = 1;
    }
}
int cg_flow_quit_requested(const CgFlow *f) { return f->quit; }
/* the system pointer (desktop, web): everywhere but in the game (René 2026-12-27: also the intro, the hall of fame, the
 * menu's pages and the black pauses; was the menu only); the game hides it (the paddle, locked while played) */
int cg_flow_cursor_visible(const CgFlow *f) { return f->screen != S_GAME; }
int cg_flow_screen(const CgFlow *f)
{
    switch (f->screen) {
    case S_INTRO2: return CG_FS_INTRO2;
    case S_MENU: case S_INFO: return CG_FS_MENU;   /* v2: the pages count as the menu */
    case S_GAME: return f->game.demo ? CG_FS_DEMO : CG_FS_GAME;
    case S_HISCORE: return CG_FS_HISCORE;
    default: return CG_FS_LOADING;
    }
}
int cg_flow_esc_enabled(const CgFlow *f)
{
    return (f->screen == S_GAME && !f->game.demo) || (f->screen == S_HISCORE && cg_hiscore_can_close(&f->hi)) ||
           f->screen == S_INFO;   /* v2: Esc closes the menu's pages */
}
int cg_flow_page(const CgFlow *f) { return f->screen == S_INFO; }
int cg_flow_name_entry(const CgFlow *f) { return f->screen == S_HISCORE && cg_hiscore_entering_name(&f->hi); }
void cg_flow_set_menu_stage(CgFlow *f, int letter)
{
    if (f->screen == S_MENU && letter >= 0 && letter < 128) cg_menu_set_stage(&f->menu, (char)letter);
}
int cg_flow_game_paused(const CgFlow *f)
{
    if (f->screen == S_GAME) return !f->game.demo && f->game.game_paused;
    return 0;
}
/* the play field is shown (the game screen) */
int cg_flow_play_field(const CgFlow *f) { return f->screen == S_GAME; }
/* the ball is in play (game screen, play phase, launched or caught by the hold bonus): not while it waits on the
 * paddle at a (re)start, nor during the explosion, the level change or game over (iOS: the touch pad is bright then) */
int cg_flow_ball_in_play(const CgFlow *f)
{
    const CgGame *g = &f->game;
    return f->screen == S_GAME && g->phase == CG_PLAY && !(g->kept && !g->held);
}
/* v2 (René 2026-12-21): a ball waits on the paddle for the player's launch, with the aim pointer (as aiming() in
 * cg_game.c: at the start, after a lost life, at the next level, held by the magnet; not the demo or the auto
 * paddle). iOS: the paddle finger is the held button then: down freezes the aim, up launches */
int cg_flow_aiming(const CgFlow *f)
{
    const CgGame *g = &f->game;
    return f->screen == S_GAME && g->phase == CG_PLAY && g->kept && !g->demo && !g->autop;
}
/* v2 item 50: the hold (magnet) bonus is on in the game (not the demo): iOS shows the zone for the second finger,
 * which holds the button (arms the magnet) */
int cg_flow_magnet_on(const CgFlow *f)
{
    const CgGame *g = &f->game;
    return f->screen == S_GAME && !g->demo && g->phase == CG_PLAY && g->hold;
}
int cg_flow_laser_on(const CgFlow *f)
{
    const CgGame *g = &f->game;
    return f->screen == S_GAME && !g->demo && g->phase == CG_PLAY && g->laser;
}
int cg_flow_hi_level(const CgFlow *f) { return f->hi_level; }
int cg_flow_hiscore_list_pos(const CgFlow *f) { return f->screen == S_HISCORE ? f->hi.img_x : -1; }
int cg_flow_hiscore_scrolls(const CgFlow *f)
{
    return f->screen == S_HISCORE && f->hi.mode != CG_HI_ATTRACT && cg_hiscore_can_close(&f->hi);
}

const cg_u32 *cg_flow_frame(CgFlow *f, int *w, int *h, int *xdiv) { return cg_flow_frame_at(f, 256, w, h, xdiv); }

const cg_u32 *cg_flow_frame_at(CgFlow *f, int a, int *w, int *h, int *xdiv)
{
    int i;
    switch (f->screen) {
    case S_INTRO2: cg_intro2_render(&f->i2, f->d.intro2, &f->i2r, f->fb); break;
    case S_MENU: cg_menu_render(&f->menu, f->d.menu, f->fb); break;
    case S_INFO: cg_info_render(&f->info, f->d.menu, f->fb); break;
    case S_GAME:   /* item 40: blended (the other screens: not yet); v2 frame step: stopped, the last step as it is */
        cg_render_at(&f->gr, &f->game, f->fstop != 0 ? 256 : a, f->fb);
        break;
    case S_HISCORE: cg_hiscore_render(&f->hi, f->d.hiscore, &f->hir, f->fb); break;
    default: for (i = 0; i < f->fb_w * f->fb_h; i++) f->fb[i] = 0; break;
    }
    *w = f->fb_w; *h = f->fb_h; *xdiv = f->fb_xdiv;
    return f->fb;
}

/* ---------------------------------------------------------------- screens */
static void show_screen(CgFlow *f, int s)   /* the screen and its picture size (no input) */
{
    static const int DIMS[5][3] = {{CG_I2_FB_W, CG_I2_H, 2}, {CG_MENU_W, CG_MENU_H, 1}, {320, 200, 1}, {320, 200, 1},
                                   {CG_MENU_W, CG_MENU_H, 1}};
    typedef char fb_fits[CG_MENU_W * CG_MENU_H <= CG_FB_MAX && 320 * 200 <= CG_FB_MAX ? 1 : -1];   /* DIMS: each fits */
    (void)sizeof(fb_fits);
    f->screen = s;
    if (s != S_LOAD && (DIMS[s][0] != f->fb_w || DIMS[s][1] != f->fb_h || DIMS[s][2] != f->fb_xdiv)) {
        int i;
        f->fb_w = DIMS[s][0]; f->fb_h = DIMS[s][1]; f->fb_xdiv = DIMS[s][2];
        for (i = 0; i < f->fb_w * f->fb_h; i++) f->fb[i] = 0;
        compute_layout(f);
    }
}
static void set_screen(CgFlow *f, int s)
{
    show_screen(f, s);
    if (f->has_cursor) {
        double x, y;
        to_screen(f, f->cx, f->cy, &x, &y);
        if (s == S_GAME) game_pointer(f, x);   /* the paddle starts under the pointer (flow: ?px=) */
        else if (s == S_MENU) menu_pointer(f, x, y);
        else if (s == S_INFO) cg_info_pointer(&f->info, to_int(floor_(x), 1e6), to_int(floor_(y), 1e6));
    }
}

static void load(CgFlow *f, int next, int mode, cg_s32 score)
{
    f->next = next; f->next_mode = mode; f->next_score = score;
    f->load_n = CG_LOAD_FRAMES;
    set_screen(f, S_LOAD);
}

static void new_game(CgFlow *f, int demo)
{
    CgOptions o = f->opt;
    int i;
    o.stage = f->menu_opt.stage;
    o.difficulty = f->menu_opt.difficulty;   /* v2: the menu's DIFFICULTY (the demo: always NORMAL, cg_init) */
    for (i = 0; i < 100; i++) f->hi_scores[i] = f->has_stored ? f->stored[i].score : f->default_list[i].score;
    if (demo) {   /* Demo: Auto paddle, starts at HiStufe (web/index.html: ?demo=1&level=hiLevel) */
        o.demo = 1; o.level = f->hi_level; o.cheat = 0;
    }
    cg_init(&f->game, &f->ga, &o);
    f->kheld = 0;
    f->fstop = 0; f->fgo = 0;
    cg_render_init(&f->gr, f->d.gfx, f->d.gfx_len);
}

static void next_screen(CgFlow *f, int n, int mode, cg_s32 score)
{
    const cg_u8 *b;
    switch (n) {
    case N_INTRO2:
        b = f->d.intro2;
        cg_intro2_init(&f->i2, cg_intro2_section(b, 0), cg_intro2_section(b, 1), cg_intro2_section(b, 2));
        set_screen(f, S_INTRO2);
        break;
    case N_MENU:   /* the menu plays song B (the shipped disk; the 1995 source has it commented out) from its start */
        f->menu_music = f->menu_opt.music;   /* v2: MUSIC OFF in the menu: no music after intro 2 */
        if (f->menu_music && !f->music_on) music(f, CG_FM_PLAY, 1, 0.0f);   /* v2: from the hall of fame / intro 2 it plays on */
        else if (!f->menu_music && f->music_on) music(f, CG_FM_STOP, 0, 0.0f);
        cg_menu_init(&f->menu, &f->menu_opt);
        set_screen(f, S_MENU);
        break;
    case N_GAME: case N_DEMO:
        new_game(f, n == N_DEMO);
        set_screen(f, S_GAME);
        break;
    case N_HISCORE:   /* the hall of fame plays song B too (v2: from the menu it plays on) */
        if (f->menu_opt.music && !f->music_on) music(f, CG_FM_PLAY, 1, 0.0f);
        cg_hiscore_init(&f->hi, cg_hiscore_section(f->d.hiscore, 0), f->has_stored ? f->stored : f->default_list, mode,
                        score, f->opt.seed);
        f->hi_acc = 0.0;
        f->hir.built = 0;
        set_screen(f, S_HISCORE);
        break;
    }
}

/* a "CGFX" container (tools/assets/assetlib.py cgfx) of len bytes with at least n sections, each inside the file */
static int cgfx_ok(const cg_u8 *b, cg_u32 len, cg_u32 n)
{
    cg_u32 i, k, o, prev;
    if (!b || len < 8 || b[0] != 'C' || b[1] != 'G' || b[2] != 'F' || b[3] != 'X' || (b[4] << 8 | b[5]) != 1) return 0;
    k = (cg_u32)(b[6] << 8 | b[7]);
    if (k < n || len < 8 + 4 * k) return 0;
    for (i = 0, prev = 8 + 4 * k; i < k; i++) {   /* in order, none past the end */
        o = rd32(b + 8 + 4 * i);
        if (o < prev || o > len) return 0;
        prev = o;
    }
    return 1;
}
/* the sections' contents against their lengths (code review L20, cg_data.h). Sizes: what the renderers read of each
 * (cg_render.c, cg_intro2_render.c, cg_hiscore_render.c, cg_menu_render.c, cg_info_render.c) */
#define SEC(b, n, i) ((b) + rd32((b) + 8 + 4 * (i)))
static int gfx_ok(const cg_u8 *b, cg_u32 n)
{
    static const cg_u32 min[16] = {
        CG_W * CG_H, CG_PICS * 194 * 208, CG_PICS * 64, 64, 0, 0,   /* frame, pictures, palettes, init; events, cycle */
        50 * 128, 14 * 128, 0, 18 * 384, 3 * 288, 18 * 1536,          /* tiles, flash, drops (v2: unused), paddle, icon, explosion */
        48 * CG_FALL_H * 8, 11 * 336, 0, 6 * 384 };                   /* bonus, hole, font (font_row checks), magnet paddle */
    int i;
    for (i = 0; i < 16; i++) if (cg_cgfx_len(b, n, i) < min[i]) return 0;
    return cg_gfx_events_ok(SEC(b, n, 4), cg_cgfx_len(b, n, 4)) && cg_gfx_cycle_ok(SEC(b, n, 5), cg_cgfx_len(b, n, 5));
}
static int intro2_ok(const cg_u8 *b, cg_u32 n)
{   /* anim, scroll, font, mask, palette, background, stone, bobs (25 images of 64 x 72), sky */
    static const cg_u32 min[9] = {0, 0, 0, 18 * 20, 96, CG_I2_W * CG_I2_VR, 36 * 144, 72 * 64 * 25, 0};
    int i;
    for (i = 0; i < 9; i++) if (cg_cgfx_len(b, n, i) < min[i]) return 0;
    return cg_intro2_anim_ok(SEC(b, n, 0), cg_cgfx_len(b, n, 0), 25) &&
           cg_intro2_scroll_ok(SEC(b, n, 1), cg_cgfx_len(b, n, 1), (int)(cg_cgfx_len(b, n, 2) / 10)) &&
           cg_list_ok(SEC(b, n, 8), cg_cgfx_len(b, n, 8), 6, 0xffff);
}
static int hiscore_ok(const cg_u8 *b, cg_u32 n)
{   /* anim, picture, init, events, list window mask, font (59 glyphs: names are font.bin's characters), bobs, list */
    static const cg_u32 min[8] = {0, CG_HI_W * CG_HI_H, 64, 0, 160 * CG_HI_TW, 59 * 10, 23 * 64 * 72, 100 * 12};
    int i;
    for (i = 0; i < 8; i++) if (cg_cgfx_len(b, n, i) < min[i]) return 0;
    return cg_hiscore_anim_ok(SEC(b, n, 0), cg_cgfx_len(b, n, 0), (int)(cg_cgfx_len(b, n, 6) / (64 * 72))) &&
           cg_colour_list_ok(SEC(b, n, 3), cg_cgfx_len(b, n, 3));
}
static int menu_ok(const cg_u8 *b, cg_u32 n)
{   /* stone, palette, the menu's events, (font.bin), menu font, small font, the pages' events, pictures, layout */
    CgMenuFont ft;
    int i;
    if (cg_cgfx_len(b, n, 0) < CG_MENU_W * CG_MENU_H || cg_cgfx_len(b, n, 1) < 64) return 0;
    for (i = 2; i <= 7; i += i == 2 ? 4 : 1)
        if (!cg_colour_list_ok(SEC(b, n, i), cg_cgfx_len(b, n, i))) return 0;
    return cg_menu_font_init(&ft, SEC(b, n, 4), cg_cgfx_len(b, n, 4)) &&
           cg_menu_font_init(&ft, SEC(b, n, 5), cg_cgfx_len(b, n, 5)) &&
           cg_info_pics_ok(SEC(b, n, 8), cg_cgfx_len(b, n, 8)) && cg_info_layout_ok(SEC(b, n, 9), cg_cgfx_len(b, n, 9));
}

/* the data, with lengths (code review L5): what the core reads is inside each file */
static int data_ok(const CgFlowData *d)
{
    int i;
    for (i = 0; i < CG_STAGES; i++)
        if (!d->stages[i] || d->stages_len[i] < 32 * 190) return 0;   /* 32 levels of 190 bytes */
    if (d->demo && d->demo_len < 190) return 0;
    if (!d->bahn || !d->bahn_len || !cg_enemy_ok(d->enemy, d->enemy_len)) return 0;
    return cgfx_ok(d->gfx, d->gfx_len, 16) && cgfx_ok(d->intro2, d->intro2_len, 9) &&
           cgfx_ok(d->hiscore, d->hiscore_len, 8) && cgfx_ok(d->menu, d->menu_len, 10) &&
           gfx_ok(d->gfx, d->gfx_len) && intro2_ok(d->intro2, d->intro2_len) &&
           hiscore_ok(d->hiscore, d->hiscore_len) && menu_ok(d->menu, d->menu_len);
}

int cg_flow_init(CgFlow *f, const CgFlowData *d, const CgOptions *opt, int start, const CgHiEntry *stored,
                 const CgSettings *settings)
{
    unsigned char *p = (unsigned char *)f;
    unsigned int i;
    const cg_u8 *dl;
    for (i = 0; i < sizeof(*f); i++) p[i] = 0;
    if (!data_ok(d)) return 0;
    f->d = *d;
    for (i = 0; i < CG_STAGES; i++) f->ga.stages[i] = d->stages[i];
    f->ga.bahn = d->bahn; f->ga.enemy = d->enemy; f->ga.hiscore = f->hi_scores; f->ga.demo = d->demo;
    if (rd32(d->hiscore + 8 + 4 * 7) == 0 || d->hiscore_len - rd32(d->hiscore + 8 + 4 * 7) < 100 * 12) return 0;
    dl = cg_hiscore_section(d->hiscore, 7);   /* the default list: 8 name characters, score / 10 (big-endian) */
    for (i = 0; i < 100; i++) {
        int k;
        for (k = 0; k < 8; k++) f->default_list[i].name[k] = (char)dl[12 * i + k];
        f->default_list[i].score = (cg_s32)rd32(dl + 12 * i + 8);
    }
    f->opt = *opt;
    /* idle menu: demo first, then hall of fame, in turns (web/index.html: idleNext 'DEMO') */
    f->menu_opt.stage = opt->stage;
    f->menu_opt.difficulty = opt->difficulty <= CG_DIFF_HARD ? opt->difficulty : CG_DIFF_NORMAL;   /* the start value */
    f->menu_opt.music = 1; f->menu_opt.effects = 1;
    if (settings) {   /* v2: the stored settings */
        if (settings->stage >= 'A' && settings->stage <= CG_STAGE_LAST) f->menu_opt.stage = settings->stage;
        if (settings->difficulty <= CG_DIFF_HARD) f->menu_opt.difficulty = settings->difficulty;
        if (settings->music <= 1) f->menu_opt.music = settings->music;
        if (settings->effects <= 1) f->menu_opt.effects = settings->effects;
    }
    f->set_last.stage = f->menu_opt.stage;   /* what is stored: no write until the menu changes it */
    f->set_last.difficulty = f->menu_opt.difficulty;
    f->set_last.music = f->menu_opt.music;
    f->set_last.effects = f->menu_opt.effects;
    f->menu_opt.idle_next = CG_M_DEMO; f->menu_opt.idle_frames = CG_MENU_IDLE;
    if (stored) { for (i = 0; i < 100; i++) f->stored[i] = stored[i]; f->has_stored = 1; }
    f->hi_level = 1;
    f->fb_xdiv = 1;
    f->vw = 960.0; f->vh = 600.0;
    f->ls = 3.0;
    f->screen = S_LOAD; f->load_n = 1; f->next = N_MENU;
    switch (start) {
    case CG_START_INTRO2: next_screen(f, N_INTRO2, 0, 0); break;
    case CG_START_GAME: next_screen(f, N_GAME, 0, 0); break;
    case CG_START_DEMO: next_screen(f, N_DEMO, 0, 0); break;
    case CG_START_HISCORE: next_screen(f, N_HISCORE, CG_HI_BROWSE, 0); break;
    case CG_START_HISCORE_DEMO: next_screen(f, N_HISCORE, CG_HI_ATTRACT, 0); break;   /* then the menu */
    default: next_screen(f, N_MENU, 0, 0); break;
    }
    return 1;
}

int cg_flow_entry_state(const CgFlow *f, cg_s32 *shown, char *name)
{
    return f->screen == S_HISCORE && cg_hiscore_entry(&f->hi, shown, name);
}

int cg_flow_resume_entry(CgFlow *f, cg_s32 shown, const char *name)
{   /* v2: straight into the name entry for this score (no intro, no menu); 0 = the score does not make the list */
    if (shown < 0 || !cg_hiscore_qualifies(f->has_stored ? f->stored : f->default_list, shown)) return 0;
    next_screen(f, N_HISCORE, CG_HI_NEW, shown);
    cg_hiscore_set_name(&f->hi, name);
    return 1;
}

/* ---------------------------------------------------------------- one 50 Hz frame of the current screen, then the flow */
void cg_flow_step(CgFlow *f)
{
    switch (f->screen) {
    case S_INTRO2:
        cg_intro2_step(&f->i2);
        take_intro2_music(f);
        take_intro2_sounds(f);
        if (f->i2.phase == CG_I2_DONE) load(f, N_MENU, 0, 0);
        break;
    case S_MENU: {
        int choice, idle, vol;
        CgMenuOpt r;
        cg_menu_step(&f->menu);
        if (f->menu.opt.music != f->menu_music && !f->menu.ended) {   /* v2: MUSIC switched in the menu */
            f->menu_music = f->menu.opt.music;
            music(f, f->menu_music ? CG_FM_PLAY : CG_FM_STOP, 1, 0.0f);
        }
        track_settings(f, &f->menu.opt, 0);   /* v2: a change is stored after a pause */
        vol = cg_menu_music_volume(&f->menu);   /* v2: the music fades out with the wipe */
        if (vol >= 0 && f->music_on) music(f, CG_FM_VOLUME, 0, (float)vol / 128.0f);
        if (cg_menu_result(&f->menu, &choice, &r, &idle)) {
            track_settings(f, &r, 1);   /* v2: stored now */
            /* the menu ends: its music stops (v2: faded out by now); v2: not into the hall of fame */
            if (f->music_on && choice != CG_M_HISC && choice != CG_M_HITEST && choice != CG_M_HOWTO && choice != CG_M_ABOUT)
                music(f, CG_FM_STOP, 0, 0.0f);
            f->menu_opt.stage = r.stage; f->menu_opt.difficulty = r.difficulty;
            f->menu_opt.music = r.music; f->menu_opt.effects = r.effects;
            if (idle) f->menu_opt.idle_next = (cg_u8)(choice == CG_M_DEMO ? CG_M_HISC : CG_M_DEMO);   /* FromMenu toggles */
            switch (choice) {
            case CG_M_START: load(f, N_GAME, 0, 0); break;
            case CG_M_DEMO: load(f, N_DEMO, 0, 0); break;
            case CG_M_HISC: load(f, N_HISCORE, idle ? CG_HI_ATTRACT : CG_HI_BROWSE, 0); break;
            case CG_M_HITEST:   /* test area: the score of entry 99, the lowest that makes the list -> name entry */
                load(f, N_HISCORE, CG_HI_NEW, (f->has_stored ? f->stored : f->default_list)[98].score * 10);
                break;
            case CG_M_HOWTO: case CG_M_ABOUT:   /* v2: the page at once on the same picture, the music plays on */
                cg_info_init(&f->info, choice == CG_M_ABOUT ? CG_PAGE_ABOUT : CG_PAGE_HOWTO1, f->d.version);
                set_screen(f, S_INFO);
                break;
            default: load(f, N_MENU, 0, 0); break;
            }
        }
        break;
    }
    case S_INFO: {   /* v2: back to the menu at once, the item that opened the page selected */
        int item;
        cg_info_step(&f->info);
        item = cg_info_result(&f->info);
        if (item >= 0) {
            cg_menu_init_back(&f->menu, &f->menu_opt, item);
            set_screen(f, S_MENU);
        }
        break;
    }
    case S_GAME: {
        cg_s32 score, hl;
        int fin, end;
        if (f->fstop != 0) {   /* v2 frame step: no step (sounds, music events, the end) until key . asks for one */
            if (f->fgo == 0) break;
            f->fgo = 0;
        }
        cg_step(&f->game);
        take_game_sounds(f);
        end = cg_result(&f->game, &score, &fin, &hl);
        if (end == CG_END_QUIT) load(f, N_MENU, 0, 0);   /* cheat mode: no hall of fame */
        else if (end == CG_END_DEMO) {   /* demo over: always back to the menu, no hall of fame */
            if (hl > f->hi_level) f->hi_level = hl;
            load(f, N_MENU, 0, 0);
        } else if (end == CG_END_OVER) {   /* DoHiScore: a score that does not make the list goes back to the menu */
            if (hl > f->hi_level) f->hi_level = hl;
            if (cg_hiscore_qualifies(f->has_stored ? f->stored : f->default_list, score)) load(f, N_HISCORE, CG_HI_NEW, score);
            else load(f, N_MENU, 0, 0);
        }
        break;
    }
    case S_HISCORE:
        if (f->hi.result != CG_HR_NONE) {   /* v2: the menu's wipe (the original: FadeSound), the music plays on */
            cg_hiscore_step(&f->hi);
            if (f->hi.wipe_done || f->hi.wipe < 0) load(f, N_MENU, 0, 0);
        } else {
            int i;
            f->hi.blink = 1;
            cg_hiscore_step(&f->hi);
            if (f->hi.saved) {
                f->hi.saved = 0;
                for (i = 0; i < 100; i++) { f->stored[i] = f->hi.entries[i]; f->saved_list[i] = f->hi.entries[i]; }
                f->has_stored = 1; f->saved = 1;
            }
            if (f->hi.cheat) f->opt.cheat = 1;   /* name AMIGA 88 -> Cheat=1 */
        }
        break;
    default:
        if (f->load_n <= 1) next_screen(f, f->next, f->next_mode, f->next_score);
        else f->load_n--;
        break;
    }
}

/* ---------------------------------------------------------------- input */
void cg_flow_pointer(CgFlow *f, double x, double y)
{
    double sx, sy;
    f->has_cursor = 1; f->cx = x; f->cy = y;
    to_screen(f, x, y, &sx, &sy);
    if (f->screen == S_GAME) game_pointer(f, sx);
    else if (f->screen == S_MENU) menu_pointer(f, sx, sy);
    else if (f->screen == S_INFO) cg_info_pointer(&f->info, to_int(floor_(sx), 1e6), to_int(floor_(sy), 1e6));
}

void cg_flow_pointer_move(CgFlow *f, double dx)
{
    if (f->screen == S_GAME) cg_pointer_rel(&f->game, to_int(round_(dx / f->ls * 256.0), 2147483000.0));
}

void cg_flow_button(CgFlow *f, int b, int down)
{
    double x = -1.0, y = -1.0;
    if (f->has_cursor) to_screen(f, f->cx, f->cy, &x, &y);
    switch (f->screen) {
    case S_GAME: if (f->game.demo || b == CG_PB_LEFT) cg_button(&f->game, down); break;   /* demo: any button ends it */
    case S_INTRO2: if (b == CG_PB_LEFT && down) cg_intro2_click(&f->i2); break;   /* the left button: fade out */
    case S_HISCORE: if (down) cg_hiscore_mouse_down(&f->hi, b == CG_PB_LEFT); break;   /* v2: left closes */
    case S_MENU: {
        int mb = b == CG_PB_LEFT ? CG_MB_LEFT : b == CG_PB_RIGHT ? CG_MB_RIGHT : CG_MB_MIDDLE;
        if (down) cg_menu_down(&f->menu, mb, to_int(floor_(x), 1e6), to_int(floor_(y), 1e6));
        else cg_menu_up(&f->menu, mb);
        break;
    }
    case S_INFO:   /* v2: the left button (René 2026-12-27: the right one does not go back) */
        if (down) cg_info_down(&f->info, b == CG_PB_LEFT, to_int(floor_(x), 1e6), to_int(floor_(y), 1e6));
        else cg_info_up(&f->info, b == CG_PB_LEFT);
        break;
    }
}

void cg_flow_wheel(CgFlow *f, double dy)
{
    if (f->screen == S_HISCORE) hi_scroll(f, dy / 40.0);
}

void cg_flow_drag_begin(CgFlow *f, double x, double y)
{   /* the following drags scroll the hall of fame only when the touch starts on the list window (+ the margin) */
    double sx, sy;
    to_screen(f, x, y, &sx, &sy);
    f->drag_ok = f->screen == S_HISCORE && sx >= 144.0 - CG_DRAG_MARGIN && sy >= 13.0 - CG_DRAG_MARGIN &&
                 sy <= 13.0 + 160.0 + CG_DRAG_MARGIN;
}

void cg_flow_drag(CgFlow *f, double dy)
{
    if (f->screen == S_HISCORE && f->drag_ok) hi_scroll(f, -(dy / f->ls) / 3.0);   /* the list follows the finger */
}

void cg_flow_mouse_motion(CgFlow *f, double dx, double dy)
{
    (void)dx;
    if (f->screen == S_HISCORE) hi_scroll(f, dy / 2.5);   /* COUNT_PX: mouse pixels per counter step */
}

/* v2 keyboard play (René 2026-12-24): the game keys held, a bit each: the paddle keys (cursor left / right, A / D) go
 * to cg_keys, the button keys (Enter, Space, cursor up, W) to cg_button (down with the first, up with the last) */
enum { KB_LEFT = 1, KB_A = 2, KB_RIGHT = 4, KB_D = 8, KB_ENTER = 16, KB_SPACE = 32, KB_UP = 64, KB_W = 128,
       KB_PADL = KB_LEFT | KB_A, KB_PADR = KB_RIGHT | KB_D, KB_BTN = KB_ENTER | KB_SPACE | KB_UP | KB_W };
static int game_key_bit(int k, int ch)
{
    switch (k) {
    case CG_FK_LEFT: return KB_LEFT;
    case CG_FK_RIGHT: return KB_RIGHT;
    case CG_FK_UP: return KB_UP;
    case CG_FK_ENTER: return KB_ENTER;
    case CG_FK_SPACE: return KB_SPACE;
    case CG_FK_CHAR:
        if (ch == 'a' || ch == 'A') return KB_A;
        if (ch == 'd' || ch == 'D') return KB_D;
        if (ch == 'w' || ch == 'W') return KB_W;
        return 0;
    default: return 0;
    }
}
static void game_keys_set(CgFlow *f, int held)
{
    int was = f->kheld;
    f->kheld = held;
    cg_keys(&f->game, ((held & KB_PADL) ? CG_KEYS_LEFT : 0) | ((held & KB_PADR) ? CG_KEYS_RIGHT : 0));
    if (!(was & KB_BTN) != !(held & KB_BTN)) cg_button(&f->game, (held & KB_BTN) != 0);
}
void cg_flow_release_keys(CgFlow *f)
{
    if (f->screen == S_GAME) game_keys_set(f, 0);
    else f->kheld = 0;
}

static void game_key(CgFlow *f, int k, int ch, int down, int repeat)
{
    int key, bit = game_key_bit(k, ch);
    if (bit) {
        /* the button keys: the mouse button (held: launch, laser, magnet; a pause ends, the continue prompt continues);
         * the paddle keys: a pause ends / the continue prompt continues (as any key), the paddle moves while held */
        if (repeat) return;
        if (down && !(bit & KB_BTN)) cg_box_key(&f->game);   /* held on, the paddle moves after the pause */
        game_keys_set(f, down ? f->kheld | bit : f->kheld & ~bit);
        return;
    }
    /* P or Esc pause (Esc asks, cg_game.h) */
    if (!down || repeat) return;
    if (k != CG_FK_ESCAPE && cg_box_key(&f->game)) return;   /* v2: any other key ends the pause / continues */
    if (k == CG_FK_ESCAPE) { key = CG_KEY_QUIT; f->fstop = 0; }   /* (v2 frame step: runs again, the pause box shows) */
    else if (k == CG_FK_CHAR) {
        if (ch >= 'A' && ch <= 'Z') ch += 32;
        /* v2 frame step (René 2026-12-31, cheat mode): . stops the game, then each . is one step; P runs it again */
        if (ch == '.') {
            if (f->game.cheat != 0 && f->game.demo == 0) {
                if (f->fstop == 0) f->fstop = 1;
                else f->fgo = 1;
            }
            return;
        }
        if (ch == 'p' && f->fstop != 0) { f->fstop = 0; f->fgo = 0; return; }
        switch (ch) {
        case 's': key = CG_KEY_SOUND; break;
        case 'c': key = CG_KEY_CHEAT; break;
        case 'p': key = CG_KEY_PAUSE; break;    /* v2 (René 2026-12-23; was Space) */
        /* v2 (René 2026-12-24): the test keys only in cheat mode (C), some of them were live in the play before;
         * lose a life moved from D (now the paddle) to B */
        case 'b': key = CG_KEY_LOSELIFE; break;
        case 'k': key = CG_KEY_ENEMY; break;
        case 'e': key = CG_KEY_ENLARGE; break;
        case 'n': key = CG_KEY_NORMAL; break;
        case 'r': key = CG_KEY_RESTART; break;
        case 'l': key = CG_KEY_DOOR; break;
        case 'x': key = CG_KEY_NEXTLEVEL; break;
        case 'y': case 'z': key = CG_KEY_PREVLEVEL; break;
        case 'm': key = CG_KEY_MAGNET; break;   /* the hold bonus */
        case 'f': key = CG_KEY_LASER; break;    /* the laser bonus (fire) */
        case 'o': key = CG_KEY_BALLS; break;    /* three balls (was the second paddle; before that P) */
        case 'h': key = CG_KEY_HISCORE; break;  /* the score makes a place in the hall of fame */
        default:
            if (ch >= '0' && ch <= '5') key = CG_KEY_SIZE0 + (ch - '0');
            else return;
        }
        if (key != CG_KEY_SOUND && key != CG_KEY_CHEAT && key != CG_KEY_PAUSE && !f->game.cheat) return;
    } else return;
    cg_key(&f->game, key);
}

void cg_flow_key(CgFlow *f, int k, int ch, int down, int repeat)
{
    switch (f->screen) {
    case S_GAME: game_key(f, k, ch, down, repeat); break;
    case S_HISCORE: {
        int hk, hc = 0;
        if (!down) break;
        if (repeat && cg_hiscore_entering_name(&f->hi)) break;   /* the name entry ignores auto repeat */
        switch (k) {
        case CG_FK_ESCAPE: hk = CG_HK_ESC; break;
        case CG_FK_ENTER: hk = CG_HK_ENTER; break;
        case CG_FK_BACKSPACE: hk = CG_HK_BACKSPACE; break;
        case CG_FK_UP: hk = CG_HK_UP; break;
        case CG_FK_DOWN: hk = CG_HK_DOWN; break;
        case CG_FK_PAGEUP: hk = CG_HK_PGUP; break;
        case CG_FK_PAGEDOWN: hk = CG_HK_PGDOWN; break;
        case CG_FK_HOME: hk = CG_HK_HOME; break;
        case CG_FK_END: hk = CG_HK_END; break;
        case CG_FK_SPACE: hk = CG_HK_CHAR; hc = ' '; break;
        case CG_FK_CHAR: hk = CG_HK_CHAR; hc = name_char(ch); break;
        default: hk = CG_HK_OTHER; break;   /* left, right */
        }
        cg_hiscore_key(&f->hi, hk, hc);
        break;
    }
    case S_MENU:
        if (!down) break;
        if (k == CG_FK_DOWN) cg_menu_key(&f->menu, CG_MK_DOWN);
        else if (k == CG_FK_UP) cg_menu_key(&f->menu, CG_MK_UP);
        else if (k == CG_FK_CHAR && (ch == 'h' || ch == 'H')) cg_menu_key(&f->menu, CG_MK_HISC);
        /* v2 (René 2026-12-23): Space as Enter (START / HISCORE chosen, a value one step on; was the hall of fame) */
        else if (k == CG_FK_ENTER || k == CG_FK_SPACE) cg_menu_key(&f->menu, CG_MK_ENTER);
        else if (k == CG_FK_LEFT) cg_menu_key(&f->menu, CG_MK_LEFT);     /* v2: the value of the item */
        else if (k == CG_FK_RIGHT) cg_menu_key(&f->menu, CG_MK_RIGHT);
        /* Esc: nothing (v2, René 2026-12-23: a player does not expect it to end the program; the original's FastExit,
         * Esc / F10, left to the OS; v1 quit). The window's close button quits. */
        break;
    case S_INFO:   /* v2: Esc back to the menu, left / right turn the HOW TO PLAY pages, Enter / Space: the area under the pointer */
        if (!down) break;
        if (k == CG_FK_ESCAPE) cg_info_key(&f->info, CG_IK_ESC);
        else if (k == CG_FK_LEFT) cg_info_key(&f->info, CG_IK_LEFT);
        else if (k == CG_FK_RIGHT) cg_info_key(&f->info, CG_IK_RIGHT);
        else if (k == CG_FK_ENTER || k == CG_FK_SPACE) cg_info_key(&f->info, CG_IK_ENTER);
        break;
    case S_INTRO2:   /* v2 (René 2026-12-23): Esc, Space or Enter act like the left button (the original: the button only) */
        if (down && (k == CG_FK_ESCAPE || k == CG_FK_SPACE || k == CG_FK_ENTER)) cg_intro2_click(&f->i2);
        break;
    }
}

/* ---------------------------------------------------------------- v2 item 24: save and resume (CgFlowSnap) */
static cg_u32 fnv(cg_u32 h, const void *p, cg_u32 n)
{
    const cg_u8 *b = (const cg_u8 *)p;
    cg_u32 i;
    for (i = 0; i < n; i++) {
        h ^= b[i];
        h *= 16777619u;
    }
    return h;
}
static cg_u32 fnv_u32(cg_u32 h, cg_u32 v) { return fnv(h, &v, 4); }
#define SNAP_OFS(base, field) ((cg_u32)((const cg_u8 *)&(field) - (const cg_u8 *)(base)))
/* the layout of the saved structs in this build: sizes, the offsets of fields spread over CgGame, CG_VIEW, the byte
 * order and the pointer size (a change of any of them refuses the older saves) */
static cg_u32 snap_layout(const CgFlowSnap *s)
{
    const CgGame *g = &s->game;
    cg_u32 h = 2166136261u;
    h = fnv_u32(h, (cg_u32)sizeof(CgFlowSnap));
    h = fnv_u32(h, (cg_u32)sizeof(CgGame));
    h = fnv_u32(h, (cg_u32)sizeof(CgOptions));
    h = fnv_u32(h, (cg_u32)sizeof(CgMenuOpt));
    h = fnv_u32(h, (cg_u32)sizeof(CgXBall));
    h = fnv_u32(h, (cg_u32)sizeof(CgRubble));
    h = fnv_u32(h, (cg_u32)sizeof(CgFall));
    h = fnv_u32(h, (cg_u32)sizeof(CgEnemy));
    h = fnv_u32(h, (cg_u32)sizeof(CgSound));
    h = fnv_u32(h, (cg_u32)sizeof(void *));
    h = fnv_u32(h, (cg_u32)CG_BIG_ENDIAN);
    h = fnv_u32(h, SNAP_OFS(s, s->game));
    h = fnv_u32(h, SNAP_OFS(g, g->opt));
    h = fnv_u32(h, SNAP_OFS(g, g->z));
    h = fnv_u32(h, SNAP_OFS(g, g->rub));
    h = fnv_u32(h, SNAP_OFS(g, g->glint_c));
    h = fnv_u32(h, SNAP_OFS(g, g->loop_h));
    h = fnv_u32(h, SNAP_OFS(g, g->b));
    h = fnv_u32(h, SNAP_OFS(g, g->xb));
    h = fnv_u32(h, SNAP_OFS(g, g->fall));
    h = fnv_u32(h, SNAP_OFS(g, g->shot));
    h = fnv_u32(h, SNAP_OFS(g, g->en));
    h = fnv_u32(h, SNAP_OFS(g, g->phase));
    h = fnv_u32(h, SNAP_OFS(g, g->score));
    h = fnv_u32(h, SNAP_OFS(g, g->seed));
    h = fnv_u32(h, SNAP_OFS(g, g->hi));
    h = fnv_u32(h, SNAP_OFS(g, g->snd));
#if CG_VIEW
    h = fnv_u32(h, 1u);
    h = fnv_u32(h, (cg_u32)sizeof(CgView));
    h = fnv_u32(h, SNAP_OFS(g, g->view));
    h = fnv_u32(h, SNAP_OFS(g, g->prev));
#else
    h = fnv_u32(h, 0u);
#endif
    return h;
}
/* FNV-1a over the bytes from build to the end (all but the five header words) */
static cg_u32 snap_sum(const CgFlowSnap *s)
{
    cg_u32 at = SNAP_OFS(s, s->build);
    return fnv(2166136261u, (const cg_u8 *)s + at, (cg_u32)sizeof(CgFlowSnap) - at);
}
int cg_flow_can_snapshot(const CgFlow *f)
{
    const CgGame *g = &f->game;
    return f->screen == S_GAME && !g->demo && g->phase != CG_FADE && g->phase != CG_BLACK;
}
int cg_flow_snapshot(const CgFlow *f, const char *build, CgFlowSnap *s)
{
    unsigned char *p = (unsigned char *)s;
    cg_u32 i;
    if (!cg_flow_can_snapshot(f)) return 0;
    for (i = 0; i < sizeof(*s); i++) p[i] = 0;   /* the padding too: the same game gives the same bytes */
    s->magic = CG_SNAP_MAGIC;
    s->version = CG_SNAP_VERSION;
    s->size = (cg_u32)sizeof(*s);
    for (i = 0; build && build[i] && i < CG_SNAP_BUILD - 1; i++) s->build[i] = build[i];
    s->opt = f->opt;
    s->menu_opt = f->menu_opt;
    s->hi_level = f->hi_level;
    for (i = 0; i < 100; i++) s->hi_scores[i] = f->hi_scores[i];
    {
        const unsigned char *src = (const unsigned char *)&f->game;
        unsigned char *dst = (unsigned char *)&s->game;
        for (i = 0; i < sizeof(CgGame); i++) dst[i] = src[i];
    }
    s->game.a = 0;   /* no addresses in the file (they differ per process): cg_relink sets them after a restore */
    s->game.vel = 0;
    s->game.mb = 0;
    s->layout = snap_layout(s);
    s->sum = snap_sum(s);
    return 1;
}
int cg_flow_restore(CgFlow *f, const CgFlowSnap *s, cg_u32 len, const char *build)
{
    cg_u32 i;
    if (!s || len != sizeof(CgFlowSnap)) return 0;
    if (s->magic != CG_SNAP_MAGIC || s->version != CG_SNAP_VERSION || s->size != sizeof(CgFlowSnap)) return 0;
    if (s->layout != snap_layout(s) || s->sum != snap_sum(s)) return 0;
    for (i = 0; i < CG_SNAP_BUILD; i++) {   /* the same build text (cut as cg_flow_snapshot does) */
        char c = build && i < CG_SNAP_BUILD - 1 ? build[i] : 0;
        if (s->build[i] != c) return 0;
        if (!c) break;
    }
    if (i == CG_SNAP_BUILD || s->game.demo || s->game.phase == CG_FADE || s->game.phase == CG_BLACK) return 0;
    if (!cg_valid(&s->game, &f->ga)) return 0;   /* an edited file (its checksum made again): refused */
    {
        const unsigned char *src = (const unsigned char *)&s->game;
        unsigned char *dst = (unsigned char *)&f->game;
        for (i = 0; i < sizeof(CgGame); i++) dst[i] = src[i];
    }
    cg_relink(&f->game, &f->ga);
    f->opt = s->opt;
    f->menu_opt = s->menu_opt;
    f->hi_level = s->hi_level;
    for (i = 0; i < 100; i++) f->hi_scores[i] = s->hi_scores[i];
    f->kheld = 0;
    f->nsnd = 0;
    f->nmus = 0;
    if (f->music_on) music(f, CG_FM_STOP, 0, 0.0f);   /* the screen before played music (the game plays none) */
    f->load_n = 0;
    show_screen(f, S_GAME);   /* not set_screen: a pointer seen before would move the paddle */
    cg_render_init(&f->gr, f->d.gfx, f->d.gfx_len);   /* the picture built again (no state of its own to keep) */
    return 1;
}
void cg_flow_hold(CgFlow *f)
{
    if (f->screen != S_GAME || f->game.demo) return;
    cg_hold(&f->game);
    f->kheld = 0;
}
