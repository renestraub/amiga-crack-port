/* Crack - the desktop app (macOS, Linux; Windows to come): SDL2 window, picture, input and sound around the C core
 * (port/core: the screens, the flow, the mixer with the music player), the same code as the web version
 * (port/web/app/crack.c) and the iOS app. This file only adds the window, the scaled picture, the audio output, the
 * input translation and the hall of fame file. The data files are built into the program (port/host/embed.py).
 * Built by port/scripts/desktop.sh against SDL2 built from source (port/scripts/sdl.sh, static, no Homebrew). */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#define make_dir(p) _mkdir(p)
#define sync_file(fp) _commit(_fileno(fp))
#define SEP '\\'
#else
#include <sys/stat.h>
#include <unistd.h>
#define make_dir(p) mkdir(p, 0755)
#define sync_file(fp) fsync(fileno(fp))
#define SEP '/'
#endif
#include <SDL_syswm.h>
#ifdef __APPLE__
#include <objc/message.h>
#include "macos_about.h"    /* the About window */
#endif
#include "cg_flow.h"
#include "cg_mixer.h"
#include "cg_crt.h"          /* v2: CRT colours */
#include "assets_embed.h"   /* the data, built in (port/host/embed.py) */
#include "flow_data.h"
#include "hiscore_json.h"
#include "settings_json.h"
#include "version.h"        /* crack_version (port/scripts/version.sh) */
#include "play_rec.h"       /* v2: --record / --replay, the player model's input recordings */

#define FRAME_MS 20.0   /* 50 Hz like the Amiga (PAL) */
#define ASPECT_W 320    /* the window keeps the ratio of the screens, 16 : 10 (v2: every screen is 320 x 200, */
#define ASPECT_H 200    /* intro 2 too; before 5 : 4, the full PAL screen, with bars from the letterbox layout) */
#define WINDOW_SCALE 4  /* v2: the window at the start, in points per game pixel (1280 x 800); smaller if it doesn't fit */
#define TITLE_BAR 40    /* points kept free above the picture for the window's title bar */


static CgFlow flow;     /* about 1.5 MB */
static CgMixer mixer;
static SDL_AudioDeviceID audio_dev;
static SDL_Window *window;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static int tex_w, tex_h, cursor_shown = -1;
/* v2: the mouse is captured (SDL relative mode) only while a game is played (not in the demo, not paused): the paddle
 * follows the mouse movement, as the Amiga's mouse counters, and the pointer cannot leave the window. Nowhere else
 * (René 2026-12-27: only where it is needed; the hall of fame list scrolls with the raw movement without it, as on the
 * web, and with the wheel / keys; was captured too while it scrolled by hand) */
static int captured;
static double pixel_ratio = 1.0;   /* drawable pixels per window point (Retina: 2) */
/* v2 (René 2026-12-30): --record DIR writes the input into a recording (play_rec.h), --replay FILE plays one back
 * (the input then comes only from the file; nothing is saved) */
static PrWriter rec;
static PrReader rp;
static int replaying;

/* ---------------------------------------------------------------- the hall of fame and settings files */
/* the platform's per-user data folder, as the former Rust app: hiscore.json, the hall of fame (SaveHiScore,
 * hiscore_json.h); v2: settings.json, the menu's settings (settings_json.h) */
static int data_path(char *dir, char *file, size_t n, const char *name)
{
    const char *base;
    int k;
#if defined(__APPLE__)
    if (!(base = getenv("HOME"))) return 0;
    k = snprintf(dir, n, "%s/Library/Application Support/Crack", base);
#elif defined(_WIN32)
    if (!(base = getenv("APPDATA"))) return 0;
    k = snprintf(dir, n, "%s\\Crack", base);
#else
    if ((base = getenv("XDG_DATA_HOME")) && *base) k = snprintf(dir, n, "%s/crack", base);
    else if ((base = getenv("HOME"))) k = snprintf(dir, n, "%s/.local/share/crack", base);
    else return 0;
#endif
    if (k < 0 || (size_t)k >= n) return 0;   /* a cut path would name another file: not used */
    k = snprintf(file, n, "%s/%s", dir, name);
    return k >= 0 && (size_t)k < n;
}

/* the folder and its parents (Linux: ~/.local/share may not exist yet); each mkdir fails when the folder exists */
static void make_dirs(char *dir)
{
    char *p;
    for (p = dir + 1; *p; p++)
        if (*p == SEP) {
            *p = 0;
            make_dir(dir);
            *p = SEP;
        }
    make_dir(dir);
}

/* writes the file whole or not at all: into <path>.tmp, flushed to the disk, then renamed over the old one (a crash
 * or a full disk during the write leaves the old file) */
static void save_file(char *dir, const char *path, const char *data, size_t n, const char *what)
{
    char tmp[1110];
    FILE *fp;
    int ok;
    make_dirs(dir);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);   /* path < 1100 bytes (data_path): never cut */
    if (!(fp = fopen(tmp, "wb"))) {
        fprintf(stderr, "%s not saved (%s)\n", what, tmp);
        return;
    }
    ok = fwrite(data, 1, n, fp) == n && fflush(fp) == 0 && sync_file(fp) == 0;
    ok = fclose(fp) == 0 && ok;
#ifdef _WIN32
    if (ok) remove(path);   /* rename does not replace a file there */
#endif
    if (!ok || rename(tmp, path) != 0) {
        remove(tmp);
        fprintf(stderr, "%s not saved (%s)\n", what, path);
    }
}
static int hiscore_path(char *dir, char *file, size_t n) { return data_path(dir, file, n, "hiscore.json"); }

static int load_hiscore(CgHiEntry *list)
{
    char dir[1024], path[1100];
    static char buf[16384];
    size_t len;
    FILE *fp;
    if (!hiscore_path(dir, path, sizeof dir) || !(fp = fopen(path, "rb"))) return 0;
    len = fread(buf, 1, sizeof buf - 1, fp);
    fclose(fp);
    buf[len] = 0;
    return hiscore_from_json(buf, list);
}

static void save_hiscore(const CgHiEntry *list)
{
    char dir[1024], path[1100], json[HISCORE_JSON_MAX];
    if (!hiscore_path(dir, path, sizeof dir)) return;
    save_file(dir, path, json, hiscore_to_json(list, json, sizeof json), "hall of fame");
}

static int load_settings(CgSettings *s)
{
    char dir[1024], path[1100], buf[1024];
    size_t len;
    FILE *fp;
    if (!data_path(dir, path, sizeof dir, "settings.json") || !(fp = fopen(path, "rb"))) return 0;
    len = fread(buf, 1, sizeof buf - 1, fp);
    fclose(fp);
    buf[len] = 0;
    return settings_from_json(buf, s);
}

static void save_settings(const CgSettings *s)
{
    char dir[1024], path[1100], json[SETTINGS_JSON_MAX];
    if (!data_path(dir, path, sizeof dir, "settings.json")) return;
    save_file(dir, path, json, settings_to_json(s, json, sizeof json), "settings");
}

/* ---------------------------------------------------------------- the command line */
/* a whole decimal number lo..hi, else dflt (atoi: undefined on overflow, takes "12x") */
static int arg_int(const char *v, long lo, long hi, int dflt)
{
    char *end;
    long x = strtol(v, &end, 10);
    return end != v && !*end && x >= lo && x <= hi ? (int)x : dflt;
}

/* ---------------------------------------------------------------- sound */
static void audio_cb(void *user, Uint8 *stream, int bytes)
{
    float *out = (float *)stream, l[1024], r[1024];
    int n = bytes / (int)(2 * sizeof(float)), i, k;
    (void)user;
    while (n > 0) {
        k = n > 1024 ? 1024 : n;
        cg_mixer_render(&mixer, l, r, k);
        for (i = 0; i < k; i++) {
            out[2 * i] = l[i] < -1.0f ? -1.0f : l[i] > 1.0f ? 1.0f : l[i];
            out[2 * i + 1] = r[i] < -1.0f ? -1.0f : r[i] > 1.0f ? 1.0f : r[i];
        }
        out += 2 * k;
        n -= k;
    }
}

static void audio_open(void)
{
    SDL_AudioSpec want, have;
    const cg_u8 *wav[CG_SND_COUNT];
    cg_u32 wav_len[CG_SND_COUNT];
    int i;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "audio disabled: %s\n", SDL_GetError());
        return;
    }
    SDL_zero(want);
    want.freq = 48000;
    want.format = AUDIO_F32SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = audio_cb;
    audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
    if (!audio_dev) {
        fprintf(stderr, "audio disabled: %s\n", SDL_GetError());
        return;
    }
    for (i = 0; i < CG_SND_COUNT; i++) { wav[i] = asset_data[A_WAV + i]; wav_len[i] = asset_len[A_WAV + i]; }
    if (!cg_mixer_init(&mixer, wav, wav_len, asset_data[A_MUSIC], asset_len[A_MUSIC], have.freq)) {
        fprintf(stderr, "audio disabled: the sound data is not readable\n");
        SDL_CloseAudioDevice(audio_dev);
        audio_dev = 0;
        return;
    }
    SDL_PauseAudioDevice(audio_dev, 0);
}

/* the flow's sound and music requests into the mixer (it runs in the audio thread) */
static void feed_mixer(void)
{
    CgSound s[64];
    CgFlowMusic m[64];
    int n, i;
    if (audio_dev) SDL_LockAudioDevice(audio_dev);
    while ((n = cg_flow_take_sounds(&flow, s, 64)) > 0)
        for (i = 0; i < n; i++) if (audio_dev) cg_mixer_play(&mixer, &s[i]);
    while ((n = cg_flow_take_music(&flow, m, 64)) > 0)
        for (i = 0; i < n && audio_dev; i++) {
            if (m[i].ev == CG_FM_PLAY) cg_mixer_song(&mixer, m[i].song);
            else if (m[i].ev == CG_FM_VOLUME) cg_mixer_volume(&mixer, m[i].vol);
            else cg_mixer_stop(&mixer);
        }
    if (audio_dev) SDL_UnlockAudioDevice(audio_dev);
}

/* ---------------------------------------------------------------- picture */
static void viewport(void)
{
    int pw, ph, ww, wh;
    SDL_GetRendererOutputSize(ren, &pw, &ph);
    SDL_GetWindowSize(window, &ww, &wh);
    pixel_ratio = ww > 0 ? (double)pw / ww : 1.0;
    if (replaying) return;   /* the recorded viewport (the pointer coordinates are in it) */
    cg_flow_set_viewport(&flow, pw, ph);   /* in drawable pixels, as the pointer coordinates */
    pr_doubles(&rec, PR_VIEWPORT, pw, ph, 2);
}

/* item 40: with vsync every display refresh presents. a = 0..256: how far the display is from the step before to
 * the last step (the game screen draws its moving objects in between, cg_flow_frame_at); a < 0: no blending (only
 * a new picture after a step, the texture shown again otherwise; CRACK_BLEND=0) */
static void draw(int new_frame, int a)
{
    static int fw, fh, xd;
    double s, ox, oy;
    if (a >= 0 || new_frame || !tex) {
        const cg_u32 *px = cg_flow_frame_at(&flow, a < 0 ? 256 : a, &fw, &fh, &xd);
        if (fw > 0) {
            if (!tex || tex_w != fw || tex_h != fh) {
                if (tex) SDL_DestroyTexture(tex);
                tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STREAMING, fw, fh);   /* 0x00RRGGBB */
                tex_w = fw; tex_h = fh;
                if (!tex) {   /* code review L24: said once; the next frame tries again (!tex) */
                    static int told;
                    if (!told) { fprintf(stderr, "SDL_CreateTexture: %s\n", SDL_GetError()); told = 1; }
                }
            }
            static cg_u32 crt[CG_FB_MAX];   /* v2: the frame in CRT colours (the largest picture) */
            cg_crt(px, crt, fw * fh);
            if (tex) SDL_UpdateTexture(tex, NULL, crt, fw * 4);
        }
    }
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    if (fw > 0 && tex) {
        SDL_Rect dst;
        cg_flow_layout(&flow, &s, &ox, &oy);
        if (replaying) {   /* the flow has the recorded viewport: letterboxed into this window instead */
            int pw, ph;
            double sw;
            SDL_GetRendererOutputSize(ren, &pw, &ph);
            s = (double)pw / (fw / xd);
            sw = (double)ph / fh;
            if (sw < s) s = sw;
            ox = (pw - (fw / xd) * s) / 2.0;
            oy = (ph - fh * s) / 2.0;
        }
        dst.x = (int)(ox < 0 ? 0 : ox + 0.5);
        dst.y = (int)(oy < 0 ? 0 : oy + 0.5);
        dst.w = (int)((double)(fw / xd) * s);
        dst.h = (int)((double)fh * s);
        SDL_RenderCopy(ren, tex, NULL, &dst);
    }
    SDL_RenderPresent(ren);
}

/* the window's ratio stays ASPECT_W : ASPECT_H. macOS: the window itself keeps it while it is dragged
 * (NSWindow contentAspectRatio, SDL2 has no call for it); elsewhere the size is corrected after a resize. */
static void lock_aspect(void)
{
#ifdef __APPLE__
    SDL_SysWMinfo info;
    typedef struct { double w, h; } Size;   /* NSSize (CGFloat = double) */
    Size sz;
    SDL_VERSION(&info.version);
    if (!SDL_GetWindowWMInfo(window, &info) || info.subsystem != SDL_SYSWM_COCOA) return;
    sz.w = ASPECT_W; sz.h = ASPECT_H;
    ((void (*)(id, SEL, Size))objc_msgSend)((id)info.info.cocoa.window, sel_registerName("setContentAspectRatio:"), sz);
#endif
}

static void fix_aspect(void)
{
#ifndef __APPLE__
    int w, h, nh;
    if (SDL_GetWindowFlags(window) & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_FULLSCREEN | SDL_WINDOW_FULLSCREEN_DESKTOP)) return;
    SDL_GetWindowSize(window, &w, &h);
    nh = (w * ASPECT_H + ASPECT_W / 2) / ASPECT_W;
    if (nh != h) SDL_SetWindowSize(window, w, nh);
#endif
}

/* v2: the start scale of the window: WINDOW_SCALE, or the biggest whole scale below it that fits the usable area of
 * the main display (without the menu bar, Dock or task bar; the title bar kept free), at least 1 */
static int window_scale(void)
{
    SDL_Rect r;
    int s = WINDOW_SCALE;
    if (SDL_GetDisplayUsableBounds(0, &r) != 0) return 3;   /* unknown: the old default */
    while (s > 1 && (s * ASPECT_W > r.w || s * ASPECT_H + TITLE_BAR > r.h)) s--;
    return s;
}

/* ---------------------------------------------------------------- input */
static int named_key(SDL_Keycode k)
{
    switch (k) {
    case SDLK_ESCAPE: return CG_FK_ESCAPE;
    case SDLK_RETURN: case SDLK_KP_ENTER: return CG_FK_ENTER;
    case SDLK_SPACE: return CG_FK_SPACE;
    case SDLK_BACKSPACE: case SDLK_DELETE: return CG_FK_BACKSPACE;
    case SDLK_UP: return CG_FK_UP;
    case SDLK_DOWN: return CG_FK_DOWN;
    case SDLK_LEFT: return CG_FK_LEFT;
    case SDLK_RIGHT: return CG_FK_RIGHT;
    case SDLK_PAGEUP: return CG_FK_PAGEUP;
    case SDLK_PAGEDOWN: return CG_FK_PAGEDOWN;
    case SDLK_HOME: return CG_FK_HOME;
    case SDLK_END: return CG_FK_END;
    default: return -1;
    }
}

/* Character keys: the character comes from the text input event that follows the key event (with Shift and the
 * keyboard layout: '?', '='), the key up from the key event; without a text event (Ctrl) the key's own character. */
static int held[SDL_NUM_SCANCODES];   /* the character sent for a pressed key */
static int pend_sc = -1, pend_ch, pend_rep;

/* the input to the flow, recorded with --record */
static void in_key(int k, int ch, int down, int repeat) { pr_key(&rec, k, ch, down, repeat); cg_flow_key(&flow, k, ch, down, repeat); }
static void in_pointer(double x, double y) { pr_doubles(&rec, PR_POINTER, x, y, 2); cg_flow_pointer(&flow, x, y); }
static void in_motion(double dx, double dy) { pr_doubles(&rec, PR_MOTION, dx, dy, 2); cg_flow_mouse_motion(&flow, dx, dy); }

static void char_down(int sc, int ch, int rep)
{
    held[sc] = ch;
    in_key(CG_FK_CHAR, ch, 1, rep);
    feed_mixer();
}

static void flush_pending(void)
{
    if (pend_sc >= 0) char_down(pend_sc, pend_ch, pend_rep);
    pend_sc = -1;
}

static int utf8_first(const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    int n, k, c;
    if (p[0] < 0x80) return p[0];
    if ((p[0] & 0xe0) == 0xc0) { n = 1; c = p[0] & 0x1f; }
    else if ((p[0] & 0xf0) == 0xe0) { n = 2; c = p[0] & 0x0f; }
    else if ((p[0] & 0xf8) == 0xf0) { n = 3; c = p[0] & 0x07; }
    else return 0;
    for (k = 1; k <= n; k++) {   /* stops at the end or a byte that does not continue the sequence (no read past the 0) */
        if ((p[k] & 0xc0) != 0x80) return 0;
        c = c << 6 | (p[k] & 0x3f);
    }
    return c;
}

static int pointer_button(int b)
{
    return b == SDL_BUTTON_LEFT ? CG_PB_LEFT : b == SDL_BUTTON_RIGHT ? CG_PB_RIGHT : b == SDL_BUTTON_MIDDLE ? CG_PB_MIDDLE : -1;
}

static int handle(const SDL_Event *e)   /* 0: quit */
{
    int k, sc;
    if (replaying && e->type != SDL_QUIT && e->type != SDL_WINDOWEVENT) return 1;   /* the input comes from the file */
    if (e->type != SDL_TEXTINPUT) flush_pending();
    switch (e->type) {
    case SDL_QUIT: return 0;
    case SDL_WINDOWEVENT:
        if (e->window.event == SDL_WINDOWEVENT_RESIZED) fix_aspect();
        if (e->window.event == SDL_WINDOWEVENT_SIZE_CHANGED) viewport();
        if (e->window.event == SDL_WINDOWEVENT_FOCUS_LOST && !replaying) {   /* no paddle key stays held */
            pr_op(&rec, PR_RELEASE);
            cg_flow_release_keys(&flow);
        }
        break;
    case SDL_MOUSEMOTION:
        if (captured) {   /* the paddle (game) */
            pr_doubles(&rec, PR_MOVE, e->motion.xrel * pixel_ratio, e->motion.yrel * pixel_ratio, 2);
            cg_flow_pointer_move(&flow, e->motion.xrel * pixel_ratio);
            cg_flow_mouse_motion(&flow, e->motion.xrel * pixel_ratio, e->motion.yrel * pixel_ratio);
            break;
        }
        in_pointer(e->motion.x * pixel_ratio, e->motion.y * pixel_ratio);
        /* raw movement: the hall of fame list scrolls with it (JOY0DAT) */
        in_motion(e->motion.xrel * pixel_ratio, e->motion.yrel * pixel_ratio);
        break;
    case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP:
        if ((k = pointer_button(e->button.button)) < 0) break;
        if (!captured) in_pointer(e->button.x * pixel_ratio, e->button.y * pixel_ratio);
        pr_button(&rec, k, e->type == SDL_MOUSEBUTTONDOWN);
        cg_flow_button(&flow, k, e->type == SDL_MOUSEBUTTONDOWN);
        feed_mixer();
        break;
    case SDL_MOUSEWHEEL:   /* browser deltaY: positive = down, about 100 px per wheel notch */
        pr_doubles(&rec, PR_WHEEL, -(double)e->wheel.preciseY * 100.0, 0.0, 1);
        cg_flow_wheel(&flow, -(double)e->wheel.preciseY * 100.0);
        break;
    case SDL_KEYDOWN: case SDL_KEYUP: {
        int down = e->type == SDL_KEYDOWN;
        SDL_Keycode kc = e->key.keysym.sym;
        sc = e->key.keysym.scancode;
        if ((k = named_key(kc)) >= 0) {
            in_key(k, 0, down, e->key.repeat != 0);
            feed_mixer();
        } else if (!down) {
            if (held[sc]) {
                in_key(CG_FK_CHAR, held[sc], 0, 0);
                held[sc] = 0;
            }
        } else if (kc >= SDLK_KP_1 && kc <= SDLK_KP_0) {   /* keypad digits: the paddle size keys */
            char_down(sc, kc == SDLK_KP_0 ? '0' : '1' + (int)(kc - SDLK_KP_1), e->key.repeat != 0);
        } else if (kc >= 0x21 && kc < 0x110000 && !(kc & SDLK_SCANCODE_MASK)) {
            pend_sc = sc; pend_ch = (int)kc; pend_rep = e->key.repeat != 0;
        }
        break;
    }
    case SDL_TEXTINPUT:
        if (pend_sc >= 0) {
            int ch = utf8_first(e->text.text);
            if (ch > ' ') pend_ch = ch;
            flush_pending();
        }
        break;
    }
    return 1;
}

/* ---------------------------------------------------------------- the program */
static double now_ms(void)
{
    return (double)SDL_GetPerformanceCounter() * 1000.0 / (double)SDL_GetPerformanceFrequency();
}

/* CRACK_FPS=1: once a second the presents, the steps, the longest gap between two presents (ms) and the waits of
 * the no-vsync fallback to stderr */
static int fps_log, fps_waits;
static double fps_ev, fps_st, fps_dr;   /* this pass: events, steps, draw + present (ms) */
static void fps_count(int steps)
{
    static double t0, last, gap, g_ev, g_st, g_dr;
    static int presents, nsteps, g_n;
    double t = now_ms();
    if (t0 == 0) t0 = last = t;
    if (t - last > gap) { gap = t - last; g_ev = fps_ev; g_st = fps_st; g_dr = fps_dr; g_n = steps; }
    last = t;
    presents++; nsteps += steps;
    if (t - t0 >= 1000.0) {
        fprintf(stderr, "presents %d, steps %d, longest gap %.1f ms (events %.1f, %d steps %.1f, draw %.1f), waits %d\n",
                presents, nsteps, gap, g_ev, g_n, g_st, g_dr, fps_waits);
        t0 = t; presents = nsteps = fps_waits = 0; gap = 0;
    }
}

static int step(void)   /* 0: the replay is at its end */
{
    const CgHiEntry *saved;
    const CgSettings *set;
    int show;
    if (replaying && !pr_next(&rp, &flow)) return 0;
    cg_flow_step(&flow);
    pr_step(&rec, &flow, (long long)time(NULL));
    feed_mixer();
    saved = cg_flow_take_saved(&flow);
    set = cg_flow_take_settings(&flow);
    if (saved && !replaying) save_hiscore(saved);   /* a replay saves nothing */
    if (set && !replaying) save_settings(set);
    show = cg_flow_cursor_visible(&flow);
    if (show != cursor_shown) {
        SDL_ShowCursor(show ? SDL_ENABLE : SDL_DISABLE);   /* the system pointer is only used in the menu */
        cursor_shown = show;
    }
    show = cg_flow_screen(&flow) == CG_FS_GAME && !cg_flow_game_paused(&flow) && !replaying;
    if (show != captured && SDL_SetRelativeMouseMode(show ? SDL_TRUE : SDL_FALSE) == 0) captured = show;
    return 1;
}

/* --record DIR: the recording's file DIR/<date>_<time>_<stage><level>_<difficulty>.rec (play_rec.h), its header line
 * with the build, the local start time, the game's start and the window's scale; 0 = not opened (said why) */
static FILE *rec_open(const char *dir, const PrInit *in, char *json, size_t json_n)
{
    static const char *const DIFF[3] = {"easy", "normal", "hard"};
    static const char *const START[6] = {"intro2", "menu", "game", "demo", "hiscore", "hiscore-demo"};
    char path[1200], stamp[32], zone[8];
    time_t now = time(NULL);
    struct tm lt;
    FILE *fp;
    int d = flow.menu_opt.difficulty <= 2 ? flow.menu_opt.difficulty : 1;
    int ww, wh, pw, ph;
    double scale, sh;
    /* the window at the start (a later resize: the PR_VIEWPORT events): its size in points, in drawable pixels, and
     * the scale = window points per game pixel (the default window WINDOW_SCALE, less on a small display; a bigger
     * one gives the mouse more counts per game pixel) */
    SDL_GetWindowSize(window, &ww, &wh);
    SDL_GetRendererOutputSize(ren, &pw, &ph);
    scale = (double)ww / ASPECT_W;
    sh = (double)wh / ASPECT_H;
    if (sh < scale) scale = sh;
#ifdef _WIN32
    localtime_s(&lt, &now);
#else
    localtime_r(&now, &lt);
#endif
    make_dir(dir);   /* one level; make desktop-run REC=1 makes build/work/play */
    strftime(stamp, sizeof stamp, "%Y-%m-%d_%H%M%S", &lt);
    snprintf(path, sizeof path, "%s%c%s_%c%02d_%s.rec", dir, SEP, stamp, flow.menu_opt.stage, (int)in->opt.level, DIFF[d]);
    if (!(fp = fopen(path, "wb"))) {
        fprintf(stderr, "--record: cannot write %s\n", path);
        return 0;
    }
    strftime(stamp, sizeof stamp, "%Y-%m-%dT%H:%M:%S", &lt);
    strftime(zone, sizeof zone, "%z", &lt);
    snprintf(json, json_n, "{\"build\": \"%s\", \"start\": \"%s%s\", \"unix\": %lld, \"stage\": \"%c\", \"level\": %d, "
             "\"difficulty\": \"%s\", \"seed\": %u, \"screen\": \"%s\", \"cheat\": %d, "
             "\"window\": [%d, %d], \"pixels\": [%d, %d], \"scale\": %.2f}",
             crack_version, stamp, zone, (long long)now, flow.menu_opt.stage, (int)in->opt.level, DIFF[d],
             (unsigned)in->opt.seed, in->start >= 0 && in->start < 6 ? START[in->start] : "?", in->opt.cheat,
             ww, wh, pw, ph, scale);
    fprintf(stderr, "recording to %s\n", path);
    return fp;
}

static const char *HELP =
    "crack [--start intro2|menu|game|demo|hiscore|hiscore-demo] [--stage A..F] [--level 1..32 (F: 1..16)] [--pic 1..8] [--seed N] [--difficulty easy|normal|hard] [--cheat] [--timer 1..59] [--mute] [--resethi] [--record DIR] [--replay FILE] [--version]\n"
    "--record DIR: the input of this run into DIR/<date>_<time>_<stage><level>_<difficulty>.rec (the player model, docs/LEVELS.md); --replay FILE: plays a recording back (made by this build)\n"
    "Intro: click, Esc, Space or Enter skips.\n"
    "Menu: pointer + click, Up/Down + Enter or Space, Left/Right the value, H hall of fame, click bottom right = name entry test, the buttons beside STAGE / DIFFICULTY (or left/right button on STAGE) = next/previous (hold to count), close the window to quit;\n"
    "idle for 96 s: demo and hall of fame in turns (a click, Enter or Esc ends the demo).\n"
    "Hall of fame: mouse/wheel/arrows/PgUp/PgDn/Home/End scroll, H hidden credits, Esc close.\n"
    "Game: click/Space/Enter/Up/W = the button (launch, laser, magnet), P pause, Esc pause and ask (Esc again: end; any other key or a click: back), continue prompt: any key but Esc or a click continues, Esc end, mouse = paddle (captured while playing, free when paused), Left/Right or A/D = paddle (accelerates), S sound, C cheat mode (R restart, E/N paddle size, 0-5 size, B lose life, K enemy, L door, X next / Y previous level, M magnet bonus, F laser bonus, O three balls, H hall of fame score)\n";

int main(int argc, char **argv)
{
    static const char *starts[] = {"intro2", "menu", "game", "demo", "hiscore", "hiscore-demo"};
    static CgHiEntry stored[100];
    CgFlowData d;
    CgOptions o;
    CgSettings set;
    int start = CG_START_INTRO2, mute = 0, reset_hi = 0, i, running = 1, has_set, has_stored, set_stage = 0, set_diff = 0;
    const char *rec_dir = 0, *replay_file = 0;
    static PrInit pin;
    const char *blend_env = getenv("CRACK_BLEND");
    int blend = !blend_env || strcmp(blend_env, "0") != 0;   /* item 40: CRACK_BLEND=0 = off */
    double next, last_present = 0;
    SDL_Event ev;

    memset(&o, 0, sizeof o);
    o.stage = 'A'; o.level = 1; o.pic = 1; o.difficulty = CG_DIFF_NORMAL;
    o.seed = (cg_u32)time(NULL) ^ (cg_u32)SDL_GetPerformanceCounter();
    for (i = 1; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : "";
        if (!strcmp(a, "--stage")) { set_stage = 1; o.stage = (char)(v[0] >= 'a' && v[0] <= 'z' ? v[0] - 32 : v[0] ? v[0] : 'A'); i++; }
        else if (!strcmp(a, "--level")) { o.level = arg_int(v, 1, 9999, 1); i++; }
        else if (!strcmp(a, "--pic")) { o.pic = arg_int(v, 1, 9999, 1); i++; }
        else if (!strcmp(a, "--seed")) { o.seed = (cg_u32)strtoul(v, NULL, 10); i++; }
        else if (!strcmp(a, "--difficulty")) { set_diff = 1; o.difficulty = (cg_u8)(v[0] == 'e' || v[0] == 'E' ? CG_DIFF_EASY : v[0] == 'h' || v[0] == 'H' ? CG_DIFF_HARD : CG_DIFF_NORMAL); i++; }
        else if (!strcmp(a, "--cheat")) o.cheat = 1;
        else if (!strcmp(a, "--timer")) { o.bonus_s = (cg_u8)arg_int(v, 1, 59, 0); i++; }
        else if (!strcmp(a, "--mute")) mute = 1;
        else if (!strcmp(a, "--resethi")) reset_hi = 1;
        else if (!strcmp(a, "--record")) { rec_dir = v; i++; }
        else if (!strcmp(a, "--replay")) { replay_file = v; i++; }
        else if (!strcmp(a, "--start")) {
            int k;
            start = CG_START_INTRO2;
            for (k = 0; k < 6; k++) if (!strcmp(v, starts[k])) start = k;
            i++;
        } else if (!strcmp(a, "-h") || !strcmp(a, "--help")) { printf("Crack %s\n%s", crack_version, HELP); return 0; }
        else if (!strcmp(a, "--version")) { printf("Crack %s\n", crack_version); return 0; }
    }
    o.demo = (cg_u8)(start == CG_START_DEMO);
    if (reset_hi) {   /* back to the original hall of fame (HTML: ?resethi=1) */
        char dir[1024], path[1100];
        if (hiscore_path(dir, path, sizeof dir)) remove(path);
    }

    flow_data_embedded(&d);
    d.version = crack_version;   /* v2: for ABOUT */
    has_set = load_settings(&set);   /* v2: --stage and --difficulty win over the stored ones */
    if (has_set && set_stage) set.stage = 0;
    if (has_set && set_diff) set.difficulty = 0xFF;
    has_stored = load_hiscore(stored);
    if (replay_file) {   /* the start of the recording instead of the options and the stored files */
        FILE *fp = fopen(replay_file, "rb");
        if (!pr_open(&rp, fp, &pin, 0, 0)) {
            fprintf(stderr, "--replay %s: not a recording of this build's format\n", replay_file);
            return 1;
        }
        replaying = 1;
        o = pin.opt; start = pin.start; has_set = pin.has_set; set = pin.set; has_stored = pin.has_stored;
        memcpy(stored, pin.stored, sizeof stored);
    }
    if (!cg_flow_init(&flow, &d, &o, start, has_stored ? stored : 0, has_set ? &set : 0)) {
        fprintf(stderr, "the data is not readable\n");
        return 1;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
#ifdef __APPLE__
    macos_about_install(crack_version);   /* SDL has made the app menu */
#endif
    {   /* window title: the name and the build version */
        static char title[96];
        int s = window_scale();
        snprintf(title, sizeof title, "CRACK %s", crack_version);
        window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, s * ASPECT_W, s * ASPECT_H,
                                  SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    }
    /* item 40: present in step with the display (vsync); the game still steps at 50 Hz by the clock */
    if (window && !(ren = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC)))
        ren = SDL_CreateRenderer(window, -1, 0);
    if (!window || !ren) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetWindowMinimumSize(window, ASPECT_W, ASPECT_H);
    lock_aspect();
    /* after the window (its scale goes into the header), before viewport(): the first recorded event */
    if (rec_dir && !replaying) {
        char json[1024];
        FILE *fp;
        memset(&pin, 0, sizeof pin);
        pin.opt = o; pin.start = start; pin.has_set = has_set; pin.has_stored = has_stored;
        if (has_set) pin.set = set;
        if (has_stored) memcpy(pin.stored, stored, sizeof stored);
        if ((fp = rec_open(rec_dir, &pin, json, sizeof json))) pr_begin(&rec, fp, json, &pin);
    }
    if (!mute) audio_open();
    viewport();
    feed_mixer();   /* requests made by cg_flow_init (the intro music) */
    if (getenv("CRACK_FPS")) {   /* item 40 check: vsync on? then presents per second = the display's refresh */
        SDL_RendererInfo ri;
        fps_log = 1;
        if (SDL_GetRendererInfo(ren, &ri) == 0)
            fprintf(stderr, "renderer %s, vsync %s, blending %s\n", ri.name,
                    (ri.flags & SDL_RENDERER_PRESENTVSYNC) ? "on" : "off", blend ? "on" : "off (CRACK_BLEND=0)");
    }

    next = now_ms();
    while (running) {
        double t, t_ev = now_ms(), t_st;
        int n = 0;
        while (running && SDL_PollEvent(&ev)) running = handle(&ev);
        flush_pending();
        t = now_ms();
        t_st = t;
        while (t >= next && n < 5) {
            if (!step()) { running = 0; break; }
            next += FRAME_MS; n++;
        }
        if (t >= next) next = t + FRAME_MS;   /* too far behind: skip */
        if (cg_flow_quit_requested(&flow)) break;
        if (fps_log) { fps_ev = t_st - t_ev; fps_st = now_ms() - t_st; }
        /* vsync: every pass presents and waits for the display's refresh (60 / 120 Hz), so the frames reach the
         * screen at even times. Metal's present itself may come back at once (it waits when the next frame is
         * drawn), so the test is the time since the last present: under 2 ms = no vsync (none, a hidden window on
         * macOS), the loop would spin: then wait a little, at most 4 ms and not past the next step. */
        if (fps_log) fps_dr = now_ms();
        if (blend) {   /* how far from the last step (next - FRAME_MS) to the next */
            double a = (now_ms() - (next - FRAME_MS)) * 256.0 / FRAME_MS;
            draw(n > 0, a < 0 ? 0 : a > 256 ? 256 : (int)a);
        } else draw(n > 0, -1);
        t = now_ms();
        if (fps_log) fps_dr = t - fps_dr;
        if (running && t - last_present < 2.0) {
            double w = next - t;
            if (w > 4.0) w = 4.0;
            if (w > 0) {
                if (fps_log) fps_waits++;
                if (SDL_WaitEventTimeout(&ev, (int)w)) running = handle(&ev);
            }
        }
        last_present = t;
        if (fps_log) fps_count(n);
    }
    pr_finish(&rec, (long long)time(NULL));
    if (replaying) {
        fprintf(stderr, "replay: %u steps, %u checks, %u different%s\n", rp.steps, rp.checks, rp.check_fail,
                rp.bad ? " (the file is damaged)" : "");
        fclose(rp.fp);
    }
    if (audio_dev) SDL_CloseAudioDevice(audio_dev);
    SDL_Quit();
    return 0;
}
