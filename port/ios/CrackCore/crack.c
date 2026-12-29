/* The C interface of the iOS app (crack.h, Swift: import CrackCore): the C core's flow and mixer, the same as the
 * desktop app (port/desktop/main.c) and the web version (port/web/app/crack.c). Replaces the former Rust bridge
 * crack-ffi (same functions, same behaviour). The data files are built in (port/host/embed.py -> assets.c).
 *
 * Threads: everything on one thread, except crack_audio_render on the audio thread. The mixer belongs to the audio
 * thread: crack_step puts the step's sound and music requests into a queue (one writer, one reader, no lock: code
 * review 2026-12-26 M4, the audio thread never waits for the main thread), crack_audio_render applies them before it
 * renders. The handle is shared by the flow and the caller (freed when both let go of it, an atomic count). */
#include <stdlib.h>
#include <string.h>
#include "crack.h"
#include "cg_flow.h"
#include "cg_mixer.h"
#include "cg_crt.h"
#include "assets_embed.h"
#include "flow_data.h"
#include "hiscore_json.h"
#include "settings_json.h"
#ifndef CRACK_VERSION
#define CRACK_VERSION "0.0.0"
#endif

/* a request for the mixer, in the order the step made them */
enum { RQ_SOUND, RQ_SONG, RQ_VOLUME, RQ_STOP };
typedef struct {
    int kind;
    CgSound sound;   /* RQ_SOUND */
    int song;        /* RQ_SONG: 0 (A) / 1 (B) */
    float vol;       /* RQ_VOLUME: 0..1 */
} AudioReq;
/* the queue: a power of 2; the last AQ_KEEP places only for music requests, so a full queue (no audio output for a
 * while: about 2 s of the busiest play) drops sounds but never a song change, the volume or a stop */
#define AQ_N 512
#define AQ_KEEP 16

struct CrackAudio {
    CgMixer mixer;            /* the audio thread's only (crack_audio_render) */
    AudioReq q[AQ_N];
    unsigned head, tail;      /* written: head by the main thread, tail by the audio thread (atomic, free-running) */
    int refs;                 /* the flow and the handle (atomic) */
};

/* main thread: one request into the queue; 0 = dropped (full) */
static int audio_push(CrackAudio *a, const AudioReq *r)
{
    unsigned h = __atomic_load_n(&a->head, __ATOMIC_RELAXED), t = __atomic_load_n(&a->tail, __ATOMIC_ACQUIRE);
    unsigned room = r->kind == RQ_SOUND ? AQ_N - AQ_KEEP : AQ_N;
    if (h - t >= room) return 0;
    a->q[h & (AQ_N - 1)] = *r;
    __atomic_store_n(&a->head, h + 1, __ATOMIC_RELEASE);   /* the request is written before the reader sees it */
    return 1;
}

/* audio thread: the waiting requests into the mixer */
static void audio_drain(CrackAudio *a)
{
    unsigned t = __atomic_load_n(&a->tail, __ATOMIC_RELAXED), h = __atomic_load_n(&a->head, __ATOMIC_ACQUIRE);
    for (; t != h; t++) {
        const AudioReq *r = &a->q[t & (AQ_N - 1)];
        if (r->kind == RQ_SOUND) cg_mixer_play(&a->mixer, &r->sound);
        else if (r->kind == RQ_SONG) cg_mixer_song(&a->mixer, r->song);
        else if (r->kind == RQ_VOLUME) cg_mixer_volume(&a->mixer, r->vol);
        else cg_mixer_stop(&a->mixer);
    }
    __atomic_store_n(&a->tail, t, __ATOMIC_RELEASE);   /* the places are free again */
}

struct CrackFlow {
    CgFlow flow;   /* about 1.5 MB */
    cg_u32 crt[CG_FB_MAX];   /* v2: the frame in CRT colours (cg_crt.h), as crack_frame returns it */
    CrackAudio *audio;
};

static void audio_release(CrackAudio *a)
{
    if (!a) return;
    if (__atomic_sub_fetch(&a->refs, 1, __ATOMIC_ACQ_REL) == 0) free(a);
}

/* hiscore_json: the stored list or NULL; an unreadable list gives the original list; settings_json: the stored
 * settings or NULL (unreadable: the start values) */
CrackFlow *crack_new(uint32_t seed, uint32_t start, const char *hiscore_json, const char *settings_json)
{
    static CgHiEntry stored[100];
    CrackFlow *f = calloc(1, sizeof *f);
    CgFlowData d;
    CgOptions o;
    CgSettings set;
    int has = 0, has_set = 0;
    if (!f) return 0;
    flow_data_embedded(&d);
    d.version = CRACK_VERSION;   /* v2: for ABOUT (Version.xcconfig CRACK_VERSION, port/scripts/version.sh) */
    memset(&o, 0, sizeof o);
    o.stage = 'A'; o.level = 1; o.pic = 1; o.seed = seed; o.difficulty = CG_DIFF_NORMAL;
    if (hiscore_json) has = hiscore_from_json(hiscore_json, stored);
    if (settings_json) has_set = settings_from_json(settings_json, &set);
    if (start > CRACK_START_HISCORE_DEMO) start = CRACK_START_INTRO2;
    if (!cg_flow_init(&f->flow, &d, &o, (int)start, has ? stored : 0, has_set ? &set : 0)) { free(f); return 0; }
    return f;
}

void crack_free(CrackFlow *f)
{
    if (!f) return;
    audio_release(f->audio);
    free(f);
}

/* one 50 Hz frame; the sound and music requests go into the audio queue (taken also without audio: no pile-up) */
void crack_step(CrackFlow *f)
{
    CgSound s[64];
    CgFlowMusic m[64];
    AudioReq r;
    int n, i;
    if (!f) return;
    cg_flow_step(&f->flow);
    memset(&r, 0, sizeof r);
    while ((n = cg_flow_take_sounds(&f->flow, s, 64)) > 0)
        for (i = 0; i < n && f->audio != NULL; i++) {
            r.kind = RQ_SOUND;
            r.sound = s[i];
            audio_push(f->audio, &r);
        }
    while ((n = cg_flow_take_music(&f->flow, m, 64)) > 0)
        for (i = 0; i < n && f->audio != NULL; i++) {
            if (m[i].ev == CG_FM_PLAY) {
                r.kind = RQ_SONG;
                r.song = m[i].song > 1 ? 1 : m[i].song;
            } else if (m[i].ev == CG_FM_VOLUME) {
                r.kind = RQ_VOLUME;
                r.vol = m[i].vol;
            } else {
                r.kind = RQ_STOP;
            }
            audio_push(f->audio, &r);
        }
}

CrackFrame crack_frame(CrackFlow *f) { return crack_frame_at(f, 256); }

CrackFrame crack_frame_at(CrackFlow *f, int32_t a)
{
    CrackFrame r = {0, 0, 0, 1};
    int w, h, xd;
    if (!f) return r;
    const cg_u32 *px = cg_flow_frame_at(&f->flow, (int)a, &w, &h, &xd);   /* first: it sets w, h */
    cg_crt(px, f->crt, w * h);
    r.pixels = f->crt;
    r.w = (uint32_t)w; r.h = (uint32_t)h; r.xdiv = (uint32_t)xd;
    return r;
}

void crack_set_viewport(CrackFlow *f, double w, double h) { if (f) cg_flow_set_viewport(&f->flow, w, h); }

CrackLayout crack_layout(CrackFlow *f)
{
    CrackLayout l = {1.0, 0.0, 0.0};
    if (f) cg_flow_layout(&f->flow, &l.scale, &l.x, &l.y);
    return l;
}

void crack_pointer(CrackFlow *f, double x, double y) { if (f) cg_flow_pointer(&f->flow, x, y); }
void crack_pointer_move(CrackFlow *f, double dx) { if (f) cg_flow_pointer_move(&f->flow, dx); }

void crack_button(CrackFlow *f, uint32_t button, bool down)
{
    int b = button == CRACK_BUTTON_MIDDLE ? CG_PB_MIDDLE : button == CRACK_BUTTON_RIGHT ? CG_PB_RIGHT : CG_PB_LEFT;
    if (f) cg_flow_button(&f->flow, b, down);
}

/* code: CRACK_KEY_* or a Unicode character (>= 0x20, 0x20 = Space); others are ignored */
void crack_key(CrackFlow *f, uint32_t code, bool down, bool repeat)
{
    static const int NAMED[12] = {-1, CG_FK_ESCAPE, CG_FK_ENTER, CG_FK_BACKSPACE, CG_FK_UP, CG_FK_DOWN, CG_FK_PAGEUP,
                                  CG_FK_PAGEDOWN, CG_FK_HOME, CG_FK_END, CG_FK_LEFT, CG_FK_RIGHT};
    int k, ch = 0;
    if (!f) return;
    if (code < 12) k = NAMED[code];
    else if (code == 0x20) k = CG_FK_SPACE;
    else if (code > 0x20 && code <= 0x10FFFF && !(code >= 0xD800 && code <= 0xDFFF)) { k = CG_FK_CHAR; ch = (int)code; }
    else k = -1;
    if (k >= 0) cg_flow_key(&f->flow, k, ch, down, repeat);
}

void crack_wheel(CrackFlow *f, double dy) { if (f) cg_flow_wheel(&f->flow, dy); }
void crack_drag_begin(CrackFlow *f, double x, double y) { if (f) cg_flow_drag_begin(&f->flow, x, y); }
void crack_drag(CrackFlow *f, double dy) { if (f) cg_flow_drag(&f->flow, dy); }

uint32_t crack_screen(CrackFlow *f) { return f ? (uint32_t)cg_flow_screen(&f->flow) : CRACK_SCREEN_INTRO2; }   /* same order */
bool crack_paused(CrackFlow *f) { return f && cg_flow_game_paused(&f->flow); }
bool crack_play_field(CrackFlow *f) { return f && cg_flow_play_field(&f->flow); }
bool crack_ball_in_play(CrackFlow *f) { return f && cg_flow_ball_in_play(&f->flow); }
bool crack_aiming(CrackFlow *f) { return f && cg_flow_aiming(&f->flow); }
bool crack_magnet_on(CrackFlow *f) { return f && cg_flow_magnet_on(&f->flow); }
bool crack_laser_on(CrackFlow *f) { return f && cg_flow_laser_on(&f->flow); }
bool crack_esc_enabled(CrackFlow *f) { return f && cg_flow_esc_enabled(&f->flow); }
bool crack_page(CrackFlow *f) { return f && cg_flow_page(&f->flow); }
bool crack_name_entry(CrackFlow *f) { return f && cg_flow_name_entry(&f->flow); }
void crack_set_stage(CrackFlow *f, uint32_t letter) { if (f && letter < 128) cg_flow_set_menu_stage(&f->flow, (int)letter); }
bool crack_menu_button(double x, double y)
{
    int dir;
    return x >= 0 && y >= 0 && x < CG_MENU_W && y < CG_MENU_H && cg_menu_button_at((int)x, (int)y, &dir) >= 0;
}
bool crack_menu_stage_value(CrackFlow *f, double x, double y)
{
    return f && x >= 0 && y >= 0 && x < CG_MENU_W && y < CG_MENU_H &&
           cg_menu_value_at(&f->flow.menu, (int)x, (int)y) == CG_MI_STAGE;
}
/* v2: the menu font of the built-in menu data (section 4 of menu.bin, as cg_menu_render.c reads it) */
static int menu_font(CgMenuFont *ft)
{
    const uint8_t *bin = asset_data[A_MENU];
    uint32_t o;
    if (!cg_menu_render_check(bin, asset_len[A_MENU])) return 0;
    o = (uint32_t)bin[24] << 24 | (uint32_t)bin[25] << 16 | (uint32_t)bin[26] << 8 | bin[27];
    return o < asset_len[A_MENU] && cg_menu_font_init(ft, bin + o, asset_len[A_MENU] - o);
}

uint32_t crack_font_height(void)
{
    CgMenuFont ft;
    return menu_font(&ft) ? (uint32_t)ft.cell_h : 0;
}

uint32_t crack_crt_rgb(uint32_t rgb) { return cg_crt_rgb(rgb); }

uint32_t crack_font_text(const char *text, uint8_t *mask, uint32_t w, uint32_t h)
{
    CgMenuFont ft;
    int chr[32], cx[32], n, i, r, b, pass;
    uint32_t width = 0;
    if (!text || !menu_font(&ft)) return 0;
    n = cg_menu_font_layout(&ft, text, ft.ox, chr, cx, 32);   /* pen at the origin: the first cell starts at 0 */
    for (i = 0; i < n; i++)
        for (r = 0; r < ft.cell_h; r++) {
            uint32_t bits = cg_menu_font_shadow(&ft, chr[i], r);
            for (b = 0; bits; b++) {
                if ((bits & 0x80000000u) && (uint32_t)(cx[i] + b + 1) > width) width = (uint32_t)(cx[i] + b + 1);
                bits <<= 1;
            }
        }
    if (!mask) return width;
    for (pass = 0; pass < 2; pass++)   /* all shadows, then all letters (cg_menu_render.c text) */
        for (i = 0; i < n; i++)
            for (r = 0; r < ft.cell_h && (uint32_t)r < h; r++) {
                uint32_t bits = pass ? cg_menu_font_letter(&ft, chr[i], r) : cg_menu_font_shadow(&ft, chr[i], r);
                for (b = 0; bits; b++) {
                    uint32_t x = (uint32_t)(cx[i] + b);
                    if ((bits & 0x80000000u) && cx[i] + b >= 0 && x < w) mask[(uint32_t)r * w + x] = (uint8_t)(pass ? 2 : 1);
                    bits <<= 1;
                }
            }
    return width;
}

bool crack_cursor_visible(CrackFlow *f) { return f && cg_flow_cursor_visible(&f->flow); }
bool crack_quit_requested(CrackFlow *f) { return f && cg_flow_quit_requested(&f->flow); }

char *crack_take_saved(CrackFlow *f)
{
    const CgHiEntry *list;
    char *s;
    if (!f || !(list = cg_flow_take_saved(&f->flow))) return 0;
    if (!(s = malloc(HISCORE_JSON_MAX))) return 0;
    hiscore_to_json(list, s, HISCORE_JSON_MAX);
    return s;
}

bool crack_entry_state(CrackFlow *f, int32_t *score, char *name)
{
    cg_s32 s;
    if (!f || !score || !name || !cg_flow_entry_state(&f->flow, &s, name)) return false;
    name[8] = 0;
    *score = (int32_t)s;
    return true;
}

bool crack_resume_entry(CrackFlow *f, int32_t score, const char *name)
{
    char n[8];
    int k, end = 0;
    if (!f || !name) return false;
    for (k = 0; k < 8; k++) {   /* a shorter string: padded with spaces */
        if (!end && !name[k]) end = 1;   /* nothing read past the terminating 0 */
        n[k] = end ? ' ' : name[k];
    }
    return cg_flow_resume_entry(&f->flow, (cg_s32)score, n) != 0;
}

char *crack_take_settings(CrackFlow *f)
{
    const CgSettings *set;
    char *s;
    if (!f || !(set = cg_flow_take_settings(&f->flow))) return 0;
    if (!(s = malloc(SETTINGS_JSON_MAX))) return 0;
    settings_to_json(set, s, SETTINGS_JSON_MAX);
    return s;
}

void crack_string_free(char *s) { free(s); }

/* v2 item 24: the CgFlowSnap's bytes (cg_flow.h) */
bool crack_can_snapshot(CrackFlow *f) { return f && cg_flow_can_snapshot(&f->flow); }

uint8_t *crack_snapshot(CrackFlow *f, const char *build, uint32_t *len)
{
    CgFlowSnap *s;
    if (len) *len = 0;
    if (!f || !len || !cg_flow_can_snapshot(&f->flow) || !(s = malloc(sizeof *s))) return 0;
    if (!cg_flow_snapshot(&f->flow, build, s)) { free(s); return 0; }
    *len = (uint32_t)sizeof *s;
    return (uint8_t *)s;
}

void crack_snapshot_free(uint8_t *p) { free(p); }

/* copied first: the bytes of a file need not be aligned for CgFlowSnap */
bool crack_restore(CrackFlow *f, const uint8_t *data, uint32_t len, const char *build)
{
    CgFlowSnap *s;
    int ok;
    if (!f || !data || len != sizeof *s || !(s = malloc(sizeof *s))) return false;
    memcpy(s, data, sizeof *s);
    ok = cg_flow_restore(&f->flow, s, len, build);
    free(s);
    return ok != 0;
}

void crack_hold(CrackFlow *f) { if (f) cg_flow_hold(&f->flow); }

/* the mixer at the output's sample rate (effects and the music: the C music player of the Amiga version) */
CrackAudio *crack_audio_new(CrackFlow *f, double sample_rate)
{
    CrackAudio *a;
    const cg_u8 *wav[CG_SND_COUNT];
    cg_u32 wav_len[CG_SND_COUNT];
    int i;
    if (!f || !(a = calloc(1, sizeof *a))) return 0;
    for (i = 0; i < CG_SND_COUNT; i++) { wav[i] = asset_data[A_WAV + i]; wav_len[i] = asset_len[A_WAV + i]; }
    if (!cg_mixer_init(&a->mixer, wav, wav_len, asset_data[A_MUSIC], asset_len[A_MUSIC], sample_rate < 1.0 ? 1.0 : sample_rate)) {
        free(a);
        return 0;
    }
    a->refs = 2;   /* the flow and the handle */
    audio_release(f->audio);
    f->audio = a;
    return a;
}

/* audio thread: frames stereo frames into left and right (-1..1) */
void crack_audio_render(const CrackAudio *ca, float *left, float *right, uint32_t frames)
{
    CrackAudio *a = (CrackAudio *)ca;
    uint32_t i;
    if (!left || !right) return;
    for (i = 0; i < frames; i++) left[i] = right[i] = 0.0f;
    if (!a) return;
    audio_drain(a);
    cg_mixer_render(&a->mixer, left, right, (int)frames);
    for (i = 0; i < frames; i++) {
        left[i] = left[i] < -1.0f ? -1.0f : left[i] > 1.0f ? 1.0f : left[i];
        right[i] = right[i] < -1.0f ? -1.0f : right[i] > 1.0f ? 1.0f : right[i];
    }
}

void crack_audio_free(CrackAudio *a) { audio_release(a); }
