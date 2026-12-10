/* Headless run of a screen of the C core for the pixel comparisons against the HTML version (port/tools/compare/):
 * scripted input, PNG dumps of chosen frames. Port of the former Rust example crack-core/examples/headless.rs (same
 * options, the same scripted input, the same pictures; checked against it before it was removed).
 *   headless --seed 7 --frames 100,300 --out /tmp/c          the game (Stage A level 1), PNG /tmp/c_100.png ...
 *   --stage X --level N --script basic|catch|catch-even|none --demo --next F (cheat + next level at frame F)
 *   --lgame N --nuts N    the level change plays the coconut game, which ends at once with N coconuts
 *   --screen intro1|intro2 [--click F]    hires PNGs (712 x 284 / 640 x 230); click = mouse button at frame F
 *   --screen coconut                      scripted input (see coconut())
 *   --screen menu|hiscore [--score N] [--events "f:action:args,..."]   see screen()
 * Built by port/scripts/ctool.sh headless (build/work/ctools/headless). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "cg_game.h"
#include "cg_render.h"
#include "cg_intro1_render.h"
#include "cg_intro2_render.h"
#include "cg_menu_render.h"
#include "cg_hiscore_render.h"
#include "cg_coconut_render.h"
#include "assets_embed.h"

/* ---------------------------------------------------------------- PNG (RGB, stored deflate blocks) */
static unsigned long crc_tab[256];
static unsigned long crc(unsigned long c, const unsigned char *p, size_t n)
{
    size_t i;
    if (!crc_tab[1]) {
        unsigned long k, v; int b;
        for (k = 0; k < 256; k++) { v = k; for (b = 0; b < 8; b++) v = v & 1 ? 0xedb88320ul ^ (v >> 1) : v >> 1; crc_tab[k] = v; }
    }
    c ^= 0xfffffffful;
    for (i = 0; i < n; i++) c = crc_tab[(c ^ p[i]) & 0xff] ^ (c >> 8);
    return c ^ 0xfffffffful;
}
static void be32(unsigned char *p, unsigned long v) { p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16); p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v; }
static void chunk(FILE *fp, const char *type, const unsigned char *d, size_t n)
{
    unsigned char h[8], c[4];
    unsigned long v;
    be32(h, (unsigned long)n); memcpy(h + 4, type, 4);
    fwrite(h, 1, 8, fp); fwrite(d, 1, n, fp);
    v = crc(0, h + 4, 4); v = crc(v, d, n);   /* crc continues over type and data */
    be32(c, v); fwrite(c, 1, 4, fp);
}
static void write_png(const char *path, const cg_u32 *px, int w, int h)
{
    size_t raw_n = (size_t)h * (1 + 3 * (size_t)w), nblk = (raw_n + 65534) / 65535, z_n = 2 + raw_n + 5 * nblk + 4, i, o = 0;
    unsigned char *raw = malloc(raw_n), *z = malloc(z_n), ihdr[13];
    unsigned long a = 1, b = 0;
    FILE *fp;
    int x, y;
    for (y = 0; y < h; y++) {
        raw[o++] = 0;
        for (x = 0; x < w; x++) { cg_u32 p = px[y * w + x]; raw[o++] = (unsigned char)(p >> 16); raw[o++] = (unsigned char)(p >> 8); raw[o++] = (unsigned char)p; }
    }
    for (i = 0; i < raw_n; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
    o = 0; z[o++] = 0x78; z[o++] = 0x01;
    for (i = 0; i < raw_n; i += 65535) {
        size_t n = raw_n - i < 65535 ? raw_n - i : 65535;
        z[o++] = i + n == raw_n; z[o++] = (unsigned char)n; z[o++] = (unsigned char)(n >> 8);
        z[o++] = (unsigned char)~n; z[o++] = (unsigned char)(~n >> 8);
        memcpy(z + o, raw + i, n); o += n;
    }
    be32(z + o, (b << 16) | a); o += 4;
    if (!(fp = fopen(path, "wb"))) { perror(path); exit(1); }
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, fp);
    be32(ihdr, (unsigned long)w); be32(ihdr + 4, (unsigned long)h);
    ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = ihdr[11] = ihdr[12] = 0;
    chunk(fp, "IHDR", ihdr, 13); chunk(fp, "IDAT", z, o); chunk(fp, "IEND", 0, 0);
    fclose(fp);
    free(raw); free(z);
}

/* ---------------------------------------------------------------- options */
static long frames[4096]; static int nframes = 0; static long last = 0;
static const char *out = "/tmp/crack";
static int wanted(long f) { int i; for (i = 0; i < nframes; i++) if (frames[i] == f) return 1; return 0; }
static void dump(long f, const cg_u32 *px, int w, int h)
{
    char p[1024];
    snprintf(p, sizeof p, "%s_%ld.png", out, f);
    write_png(p, px, w, h);
}
static cg_s32 rnd(double v) { return (cg_s32)(v < 0 ? -floor(-v + 0.5) : floor(v + 0.5)); }   /* half away from zero */

static cg_u32 fb[712 * 284];
static CgHiEntry default_list[100];
static cg_s32 hi_scores[100];

static void load_default_list(void)
{
    const cg_u8 *dl = cg_hiscore_section(asset_data[A_HISCORE], 7);
    int i;
    for (i = 0; i < 100; i++) {
        memcpy(default_list[i].name, dl + 12 * i, 8);
        default_list[i].score = (cg_s32)((cg_u32)dl[12 * i + 8] << 24 | (cg_u32)dl[12 * i + 9] << 16 | (cg_u32)dl[12 * i + 10] << 8 | dl[12 * i + 11]);
        hi_scores[i] = default_list[i].score;
    }
}

static const char *PHASES[] = {"Play", "Explode", "Slide", "FlashAll", "PDown", "PreStore", "LFade", "Hell", "GameOver",
                               "Fade", "Black", "Coconut", "CcnBonus"};

/* ---------------------------------------------------------------- the game */
static void game(CgOptions *o, const char *script, long next, int nuts)
{
    static CgGame g; static CgRender r; static CgAssets a;
    int i;
    long f;
    for (i = 0; i < 15; i++) a.stages[i] = asset_data[i];
    a.bahn = asset_data[A_BAHN]; a.enemy = asset_data[A_ENEMY]; a.hiscore = hi_scores;
    cg_init(&g, &a, o);
    if (!cg_render_init(&r, asset_data[A_GFX], asset_len[A_GFX])) { fprintf(stderr, "gfx.bin: not a CGFX file\n"); exit(1); }
    for (f = 0; f <= last; f++) {
        int catch_ = !strncmp(script, "catch", 5);
        if (catch_ && !o->demo) {
            /* bonus test (the same formulas as compare_game.py --script catch): launch at 10, a click every 300
             * frames; the paddle follows the ball with a changing offset, or moves under a visible falling bonus while
             * the ball is high (y < 150) or the bonus is about to be caught; pointer x = MousX + 46, mirrored while the
             * mouse is reversed (bonus 17); catch-even: an even MousX at the catch (bonus 17: second paddle) */
            if (f == 10 || (f >= 300 && f % 300 == 0)) cg_button(&g, 1);
            if (f == 12 || (f >= 302 && f % 300 == 2)) cg_button(&g, 0);
            if (f >= 3) {
                static const int TAB2[6] = {19, 18, 17, 16, 15, 15}, OFF[5] = {0, 4, -4, 8, -8};
                int even = !strcmp(script, "catch-even") ? ~1 : ~0, t;
                if (g.fall && g.fh > 0 && (g.by < 150 || (g.fv > 190 && g.by < 195))) t = (2 * (g.fh - 74) - TAB2[g.size]) & even;
                else t = 2 * g.bx - 162 + OFF[f / 250 % 5];
                cg_pointer(&g, rnd((double)((g.revers ? 148 - t : t) + 46) * CG_FIX));
            }
        }
        if (!o->demo && !catch_ && strcmp(script, "none")) {
            static const long AT[6] = {3, 60, 120, 200, 400, 600}; static const int X[6] = {100, 150, 70, 110, 60, 130};
            for (i = 0; i < 6; i++) if (f == AT[i]) cg_pointer(&g, X[i] * CG_FIX);
            if (f == 10) cg_button(&g, 1);
            if (f == 12) cg_button(&g, 0);
        }
        if (f == next) { cg_key(&g, CG_KEY_CHEAT); cg_key(&g, CG_KEY_NEXTLEVEL); }
        if (wanted(f)) {
            cg_render(&r, &g, fb);
            dump(f, fb, 320, 200);
            printf("frame %ld: stage %c level %d pic %d  lives %d  score %ld  size %d  power %d/%d  %s  catches []  "
                   "[laser %d hold %d auto %d door %d twoball %d twoschl %d revers %d]\n",
                   f, 'A' + g.stage, (int)g.level_no, (int)g.pic_no, (int)g.lives, (long)g.score * 10, (int)g.size,
                   (int)g.power, (int)g.power_soll, PHASES[g.phase], g.laser != 0, g.hold != 0, g.autop != 0,
                   g.door != 0, g.twoball != 0, g.twoschl != 0, g.revers != 0);
        }
        cg_step(&g);
        cg_coconut_done(&g, nuts);   /* only acts while the game waits for the coconut game */
    }
}

/* ---------------------------------------------------------------- the coconut game */
/* scripted input (the same formulas as compare_coconut.py): chase the coconut, every 5th stretch walk right / left
 * blindly, a jump now and then, every third stretch uses the mouse direction instead of the keys */
static void coconut(cg_u32 seed)
{
    static CgCoconut c; static CgCoconutRender r;
    const cg_u8 *b = asset_data[A_COCONUT];
    long f;
    cg_coconut_init(&c, cg_coconut_section(b, 0), cg_coconut_section(b, 1), cg_coconut_section(b, 2), cg_coconut_section(b, 3),
                    cg_coconut_section(b, 4), seed);
    for (f = 0; f <= last; f++) {
        long k = f / 70, dir = (k * 7 + k * k) % 5;
        int mouse = k % 3 == 2, d, rr, ll, res;
        if (wanted(f)) {
            cg_coconut_render(&c, b, &r, fb);
            dump(f, fb, CG_CCN_W, CG_CCN_H);
            res = cg_coconut_result(&c);
            if (res < 0) printf("frame %ld: nuts %d result None\n", f, (int)c.nut_counter);
            else printf("frame %ld: nuts %d result Some(%d)\n", f, (int)c.nut_counter, res);
        }
        d = c.n.x - (c.h.x + 21 + (c.h.img >= 10 ? 50 : 0));
        if (k % 5 == 4) { rr = dir == 0 || dir == 3; ll = dir == 1 || dir == 4; }
        else { rr = c.n.img == 33 && d > 8; ll = c.n.img == 33 && d < -8; }
        cg_coconut_key(&c, CG_CK_RIGHT, rr && !mouse);
        cg_coconut_key(&c, CG_CK_LEFT, ll && !mouse);
        cg_coconut_key(&c, CG_CK_JUMP, f % 390 == 320);
        if (mouse) cg_coconut_mouse(&c, (rr ? 3 : ll ? -3 : 0) * 65536);
        cg_coconut_step(&c);
    }
}

/* ---------------------------------------------------------------- the intros: frame f = the state after f steps */
static void intro(const char *screen, long click)
{
    long f;
    if (!strcmp(screen, "intro1")) {
        static CgIntro1 s; static CgIntro1Render r;
        const cg_u8 *b = asset_data[A_INTRO1];
        cg_intro1_init(&s, cg_intro1_tables(b));
        for (f = 0; f <= last; f++) {
            if (click >= 0 && f == click) cg_intro1_button(&s, 1);
            if (click >= 0 && f == click + 2) cg_intro1_button(&s, 0);
            if (wanted(f)) {
                cg_intro1_render(&s, b, 0, &r, fb);
                dump(f, fb, CG_I1_FB_W, CG_I1_H);
                printf("frame %ld: phase %d\n", f, s.phase);
            }
            if (s.phase != CG_I1_DONE) cg_intro1_step(&s);
        }
    } else if (!strcmp(screen, "intro2")) {
        static CgIntro2 s; static CgIntro2Render r;
        const cg_u8 *b = asset_data[A_INTRO2];
        cg_s16 m[8][2];
        cg_intro2_init(&s, cg_intro2_section(b, 0), cg_intro2_section(b, 1), cg_intro2_section(b, 2));
        for (f = 0; f <= last; f++) {
            if (f == click) cg_intro2_click(&s);
            if (wanted(f)) {
                cg_intro2_render(&s, b, &r, fb);
                dump(f, fb, CG_I2_FB_W, CG_I2_H);
                printf("frame %ld: phase %d counter %d\n", f, s.phase, (int)s.counter);
            }
            cg_intro2_step(&s);
            while (cg_intro2_take_music(&s, m, 8) > 0) {}
        }
    } else {
        fprintf(stderr, "--screen game|intro1|intro2|menu|hiscore|coconut\n");
        exit(2);
    }
}

/* ---------------------------------------------------------------- menu and hall of fame */
/* scripted events, comma separated frame:action:args: move:x:y, down:L|M|R:x:y, up:L|M|R, key:NAME (browser
 * KeyboardEvent.key), wheel:dy, the same strings drive the HTML page in compare_screen.py. Per frame like the HTML loop:
 * render, events, step. */
typedef struct { long f; char a[8][32]; int n; } Ev;
static Ev ev[1024]; static int nev;

static void parse_events(const char *s)
{
    while (*s && nev < 1024) {
        Ev *e = &ev[nev];
        int k = 0, n = 0;
        memset(e, 0, sizeof *e);
        while (*s && *s != ',') {
            if (*s == ':') { if (n < 7) n++; k = 0; }
            else if (k < 31) e->a[n][k++] = *s;
            s++;
        }
        if (*s == ',') s++;
        if (!e->a[0][0]) continue;
        e->n = n + 1; e->f = atol(e->a[0]);
        nev++;
    }
}
static int button(const char *s) { return !strcmp(s, "L") ? 0 : !strcmp(s, "R") ? 2 : 1; }
static int menu_px(const char *s) { return (int)floor(atof(s)); }
static int name_char(int c)
{
    if (c >= 'a' && c <= 'z') c -= 32;
    if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '=' || c == ' ' || c == '?') return c;
    if (c == '.' || c == ',') return '.';
    if (c == '/') return '?';
    return 0;
}

static void screen(const char *name, long score)
{
    long f;
    int i;
    if (!strcmp(name, "menu")) {
        static CgMenu m;
        CgMenuOpt o;
        memset(&o, 0, sizeof o);
        o.stage = 'A'; o.joystick = 1; o.coconut = 1; o.idle_next = CG_M_DEMO; o.idle_frames = CG_MENU_IDLE;
        cg_menu_init(&m, &o);
        for (f = 0; f <= last; f++) {
            if (wanted(f)) {
                int choice, idle; CgMenuOpt s;
                cg_menu_render(&m, asset_data[A_MENU], fb);
                dump(f, fb, CG_MENU_W, CG_MENU_H);
                if (cg_menu_result(&m, &choice, &s, &idle)) printf("frame %ld: selected %d result %d\n", f, m.mouse_pos, choice);
                else printf("frame %ld: selected %d result None\n", f, m.mouse_pos);
            }
            for (i = 0; i < nev; i++) {
                Ev *e = &ev[i];
                if (e->f != f) continue;
                if (!strcmp(e->a[1], "move")) cg_menu_pointer(&m, menu_px(e->a[2]), menu_px(e->a[3]));
                else if (!strcmp(e->a[1], "down")) cg_menu_down(&m, button(e->a[2]), menu_px(e->a[3]), menu_px(e->a[4]));
                else if (!strcmp(e->a[1], "up")) cg_menu_up(&m, button(e->a[2]));
                else if (!strcmp(e->a[1], "key")) {
                    const char *k = e->a[2];
                    if (!strcmp(k, "ArrowDown")) cg_menu_key(&m, CG_MK_DOWN);
                    else if (!strcmp(k, "ArrowUp")) cg_menu_key(&m, CG_MK_UP);
                    else if (!strcmp(k, "Space") || !strcmp(k, "h") || !strcmp(k, "H")) cg_menu_key(&m, CG_MK_HISC);
                    else if (!strcmp(k, "c") || !strcmp(k, "C")) cg_menu_key(&m, CG_MK_COCONUT);
                    else if (!strcmp(k, "Enter")) cg_menu_key(&m, CG_MK_ENTER);
                }
            }
            cg_menu_step(&m);
        }
    } else {
        static CgHiscore h; static CgHiscoreRender r;
        double acc = 0;
        cg_hiscore_init(&h, cg_hiscore_section(asset_data[A_HISCORE], 0), default_list, score >= 0 ? 2 : 0,
                        score >= 0 ? (cg_s32)score : 0, 1);
        for (f = 0; f <= last; f++) {
            if (wanted(f)) {
                cg_hiscore_render(&h, asset_data[A_HISCORE], &r, fb);
                dump(f, fb, CG_HI_W, CG_HI_H);
                printf("frame %ld: result %d\n", f, (int)h.result);
            }
            for (i = 0; i < nev; i++) {
                Ev *e = &ev[i];
                if (e->f != f) continue;
                if (!strcmp(e->a[1], "key")) {
                    static const char *NAMES[] = {"Enter", "Backspace", "Escape", "ArrowDown", "ArrowUp", "PageDown",
                                                  "PageUp", "Home", "End", "Space"};
                    static const int KEYS[] = {CG_HK_ENTER, CG_HK_BACKSPACE, CG_HK_ESC, CG_HK_DOWN, CG_HK_UP,
                                               CG_HK_PGDOWN, CG_HK_PGUP, CG_HK_HOME, CG_HK_END, CG_HK_CHAR};
                    const char *k = e->a[2];
                    int key = CG_HK_OTHER, ch = 0, j;
                    for (j = 0; j < 10; j++) if (!strcmp(k, NAMES[j])) { key = KEYS[j]; ch = j == 9 ? ' ' : 0; }
                    if (key == CG_HK_OTHER && k[0] && !k[1]) { key = CG_HK_CHAR; ch = name_char((unsigned char)k[0]); }
                    cg_hiscore_key(&h, key, ch);
                } else if (!strcmp(e->a[1], "wheel")) {   /* 40 px per mouse count, whole counts, the rest kept */
                    double n;
                    if (h.closed) continue;
                    acc += atof(e->a[2]) / 40.0;
                    n = acc < 0 ? -floor(-acc) : floor(acc);
                    if (n != 0.0) { acc -= n; cg_hiscore_scroll(&h, (int)n); }
                } else if (!strcmp(e->a[1], "down")) cg_hiscore_mouse_down(&h);
            }
            h.blink = 0;   /* no eye blink by random number (pixel comparisons) */
            cg_hiscore_step(&h);
        }
    }
}

int main(int argc, char **argv)
{
    CgOptions o;
    const char *script = "basic", *scr = "game";
    long click = -1, next = -1, score = -1;
    int nuts = 0, i;
    memset(&o, 0, sizeof o);
    o.stage = 'A'; o.level = 1; o.pic = 1; o.seed = 0x12345678u;
    frames[nframes++] = 100;
    for (i = 1; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : "";
        if (!strcmp(a, "--demo")) { o.demo = 1; continue; }
        if (i + 1 >= argc) break;
        i++;
        if (!strcmp(a, "--seed")) o.seed = (cg_u32)strtoul(v, 0, 10);
        else if (!strcmp(a, "--stage")) o.stage = v[0];
        else if (!strcmp(a, "--level")) o.level = atoi(v);
        else if (!strcmp(a, "--frames")) {
            const char *p = v;
            nframes = 0;
            while (*p && nframes < 4096) { frames[nframes++] = strtol(p, (char **)&p, 10); if (*p == ',') p++; else break; }
        }
        else if (!strcmp(a, "--out")) out = v;
        else if (!strcmp(a, "--script")) script = v;
        else if (!strcmp(a, "--lgame")) { o.coconut = 1; o.lgame = atoi(v); }
        else if (!strcmp(a, "--nuts")) nuts = atoi(v);
        else if (!strcmp(a, "--next")) next = atol(v);
        else if (!strcmp(a, "--screen")) scr = v;
        else if (!strcmp(a, "--click")) click = atol(v);
        else if (!strcmp(a, "--events")) parse_events(v);
        else if (!strcmp(a, "--score")) score = atol(v);
    }
    for (i = 0; i < nframes; i++) if (frames[i] > last) last = frames[i];
    load_default_list();
    if (!strcmp(scr, "menu") || !strcmp(scr, "hiscore")) screen(scr, score);
    else if (!strcmp(scr, "coconut")) coconut(o.seed);
    else if (strcmp(scr, "game")) intro(scr, click);
    else game(&o, script, next, nuts);
    return 0;
}
