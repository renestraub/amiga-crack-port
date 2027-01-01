/* The web version (WebAssembly): the C core's flow and mixer for the JS front end (port/web/app/app.js).
 * Built by port/tools/web/build_web.py with clang --target=wasm32 (no C library: -mbulk-memory makes the memory copies
 * WebAssembly instructions) and wasm-ld, both from wasi-sdk in .buildtools/ (make setup). JS loads the data files into memory taken with wa_alloc, hands them over with
 * wa_file, then calls wa_init; per 50 Hz frame wa_step and wa_frame. The sound: v2 (code review 2026-12-26 L16) the
 * mixer runs in the audio thread, in an instance of its own of this module (app/audio.js, an AudioWorklet: wa_file of
 * the WAVs and the music, wa_audio_init, wa_apply, wa_render); this instance collects the step's sound and music
 * requests (wa_audio_remote; wa_reqs, wa_req_n, wa_req_size, wa_req_clear) and JS posts them there. Without
 * AudioWorklet (old browsers) and in the test: the mixer here, the requests straight into it, the ScriptProcessor calls
 * wa_render. */
#include "cg_flow.h"
#include "cg_mixer.h"
#include "cg_crt.h"
#ifndef CRACK_VERSION
#define CRACK_VERSION "0.0.0"
#endif

#define EXPORT(name) __attribute__((export_name(name)))

static CgFlow flow;     /* about 1.5 MB */
static CgMixer mixer;
static int mixer_ok;
static CgFlowData data;
static const cg_u8 *wav[CG_SND_COUNT], *music;
static cg_u32 wav_len[CG_SND_COUNT], music_len;
static float out_l[4096], out_r[4096];
static int fw, fh, fx;
static double lay[3];

/* ---- memory for the data files: a bump allocator on top of the program's memory */
extern unsigned char __heap_base;
static unsigned long heap_top;

EXPORT("wa_alloc") void *wa_alloc(unsigned long n)
{
    unsigned long p, end, have;
    if (!heap_top) heap_top = (unsigned long)&__heap_base;
    p = (heap_top + 15) & ~15ul;
    if (n > ~0ul - p) return 0;   /* p + n would wrap (32-bit memory) */
    end = p + n;
    have = __builtin_wasm_memory_size(0) * 65536ul;
    if (end > have && __builtin_wasm_memory_grow(0, (end - have + 65535) / 65536) == (unsigned long)-1) return 0;
    heap_top = end;
    return (void *)p;
}

/* file id: 0..4 the stages A..E, 5 Bahn, 6 enemy.bin, 7 gfx.bin, 8 intro2, 9 menu, 10 hiscore (.bin), 11..19
 * the effect WAVs (CG_SND_* order), 20 the music file (v2: no coconut game, no intro 1), 21 the demo level (v2),
 * 22 the start stage (v2 2027-01-01: Stage F, CG_STAGES - 1); the order of FILES in app.js */
enum { WA_STAGES = 5 };   /* the stages A..E; F (CG_STAGES - 1) is the last file */
EXPORT("wa_file") void wa_file(int id, const cg_u8 *p, cg_u32 len)
{
    if (id >= 0 && id < WA_STAGES) { data.stages[id] = p; data.stages_len[id] = len; }
    else if (id == WA_STAGES) { data.bahn = p; data.bahn_len = len; }
    else if (id == WA_STAGES + 1) { data.enemy = p; data.enemy_len = len; }
    else if (id == WA_STAGES + 2) { data.gfx = p; data.gfx_len = len; }
    else if (id == WA_STAGES + 3) { data.intro2 = p; data.intro2_len = len; }
    else if (id == WA_STAGES + 4) { data.menu = p; data.menu_len = len; }
    else if (id == WA_STAGES + 5) { data.hiscore = p; data.hiscore_len = len; }
    else if (id >= WA_STAGES + 6 && id < WA_STAGES + 6 + CG_SND_COUNT) {
        wav[id - WA_STAGES - 6] = p;
        wav_len[id - WA_STAGES - 6] = len;
    }
    else if (id == WA_STAGES + 6 + CG_SND_COUNT) { music = p; music_len = len; }
    else if (id == WA_STAGES + 7 + CG_SND_COUNT) { data.demo = p; data.demo_len = len; }
    else if (id == WA_STAGES + 8 + CG_SND_COUNT) { data.stages[CG_STAGES - 1] = p; data.stages_len[CG_STAGES - 1] = len; }
    data.version = CRACK_VERSION;   /* v2: for ABOUT (build_web.py: port/scripts/version.sh) */
}

/* the settings as one number for JS: stage | difficulty << 8 | music << 16 | effects << 24 (a byte out of range:
 * that value is not stored) */
static cg_u32 settings_pack(const CgSettings *s)
{
    return (cg_u32)(cg_u8)s->stage | (cg_u32)s->difficulty << 8 | (cg_u32)s->music << 16 | (cg_u32)s->effects << 24;
}

/* stored: 0 or 100 entries of 12 bytes (8 name characters, the score / 10 as a 32-bit little-endian number);
 * settings: v2, the stored settings packed (settings_pack), 0xFFFFFFFF = none */
EXPORT("wa_init") int wa_init(int start, cg_u32 seed, int stage, int level, int cheat, const CgHiEntry *stored,
                              cg_u32 settings)
{
    CgOptions o;
    CgSettings s;
    o.stage = (char)stage; o.level = level; o.pic = 1; o.seed = seed; o.cheat = (cg_u8)cheat; o.demo = (cg_u8)(start == CG_START_DEMO);
    o.difficulty = CG_DIFF_NORMAL; o.bonus_s = 0;
    s.stage = (char)(settings & 0xFF);
    s.difficulty = (cg_u8)(settings >> 8);
    s.music = (cg_u8)(settings >> 16);
    s.effects = (cg_u8)(settings >> 24);
    return cg_flow_init(&flow, &data, &o, start, stored, settings != 0xFFFFFFFFu ? &s : 0);
}

EXPORT("wa_audio_init") int wa_audio_init(double rate)
{
    mixer_ok = cg_mixer_init(&mixer, wav, wav_len, music, music_len, rate);
    return mixer_ok;
}

/* a request for the mixer, as the step made them (the same struct in both instances: one build) */
enum { RQ_SOUND, RQ_SONG, RQ_VOLUME, RQ_STOP };
typedef struct {
    int kind;
    CgSound sound;   /* RQ_SOUND */
    int song;        /* RQ_SONG */
    float vol;       /* RQ_VOLUME: 0..1 */
} WaReq;
#define REQ_MAX 256   /* requests waiting for JS (a few per step; JS takes them every animation frame) */
static WaReq reqs[REQ_MAX];
static int req_n, remote;

static void apply(const WaReq *r)
{
    if (r->kind == RQ_SOUND) cg_mixer_play(&mixer, &r->sound);
    else if (r->kind == RQ_SONG) cg_mixer_song(&mixer, r->song);
    else if (r->kind == RQ_VOLUME) cg_mixer_volume(&mixer, r->vol);
    else cg_mixer_stop(&mixer);
}

static void request(const WaReq *r)   /* the mixer here, or kept for the worklet's, or (no sound yet) dropped */
{
    if (mixer_ok) apply(r);
    else if (remote && req_n < REQ_MAX) reqs[req_n++] = *r;
}

static void feed_mixer(void)
{
    CgSound s[64];
    CgFlowMusic m[64];
    WaReq r = {0};
    int n, i;
    while ((n = cg_flow_take_sounds(&flow, s, 64)) > 0)
        for (i = 0; i < n; i++) {
            r.kind = RQ_SOUND;
            r.sound = s[i];
            request(&r);
        }
    while ((n = cg_flow_take_music(&flow, m, 64)) > 0)
        for (i = 0; i < n; i++) {
            if (m[i].ev == CG_FM_PLAY) {
                r.kind = RQ_SONG;
                r.song = m[i].song;
            } else if (m[i].ev == CG_FM_VOLUME) {
                r.kind = RQ_VOLUME;
                r.vol = m[i].vol;
            } else {
                r.kind = RQ_STOP;
            }
            request(&r);
        }
}

/* v2: the page's instance with the worklet: keep the requests for JS (on = 1) */
EXPORT("wa_audio_remote") void wa_audio_remote(int on) { remote = on; req_n = 0; }
EXPORT("wa_reqs") const WaReq *wa_reqs(void) { return reqs; }
EXPORT("wa_req_n") int wa_req_n(void) { return req_n; }
EXPORT("wa_req_size") int wa_req_size(void) { return (int)sizeof(WaReq); }
EXPORT("wa_req_clear") void wa_req_clear(void) { req_n = 0; }
/* the worklet's instance: n requests (posted by the page) into its mixer */
EXPORT("wa_apply") void wa_apply(const WaReq *p, int n)
{
    int i;
    for (i = 0; i < n && mixer_ok; i++) apply(&p[i]);
}

EXPORT("wa_step") void wa_step(void) { cg_flow_step(&flow); feed_mixer(); }
/* item 40: the moving objects a / 256 of the way from the step before to the last one (a = time since the step);
 * v2: in CRT colours (cg_crt.h; wa_frame_hash keeps hashing the raw frame) */
EXPORT("wa_frame_at") const cg_u32 *wa_frame_at(int a)
{
    static cg_u32 crt[CG_FB_MAX];   /* the largest picture */
    const cg_u32 *px = cg_flow_frame_at(&flow, a, &fw, &fh, &fx);   /* first: it sets fw, fh */
    cg_crt(px, crt, fw * fh);
    return crt;
}
EXPORT("wa_frame") const cg_u32 *wa_frame(void) { return wa_frame_at(256); }
EXPORT("wa_frame_w") int wa_frame_w(void) { return fw; }
EXPORT("wa_frame_h") int wa_frame_h(void) { return fh; }
EXPORT("wa_frame_xdiv") int wa_frame_xdiv(void) { return fx; }
EXPORT("wa_viewport") void wa_viewport(double w, double h) { cg_flow_set_viewport(&flow, w, h); }
EXPORT("wa_layout") const double *wa_layout(void) { cg_flow_layout(&flow, &lay[0], &lay[1], &lay[2]); return lay; }
EXPORT("wa_pointer") void wa_pointer(double x, double y) { cg_flow_pointer(&flow, x, y); }
EXPORT("wa_pointer_move") void wa_pointer_move(double dx) { cg_flow_pointer_move(&flow, dx); }
EXPORT("wa_button") void wa_button(int b, int down) { cg_flow_button(&flow, b, down); feed_mixer(); }
EXPORT("wa_wheel") void wa_wheel(double dy) { cg_flow_wheel(&flow, dy); }
EXPORT("wa_drag_begin") void wa_drag_begin(double x, double y) { cg_flow_drag_begin(&flow, x, y); }
EXPORT("wa_drag") void wa_drag(double dy) { cg_flow_drag(&flow, dy); }
EXPORT("wa_mouse_motion") void wa_mouse_motion(double dx, double dy) { cg_flow_mouse_motion(&flow, dx, dy); }
EXPORT("wa_key") void wa_key(int key, int ch, int down, int repeat) { cg_flow_key(&flow, key, ch, down, repeat); feed_mixer(); }
EXPORT("wa_release_keys") void wa_release_keys(void) { cg_flow_release_keys(&flow); }
EXPORT("wa_set_menu_stage") void wa_set_menu_stage(int letter) { cg_flow_set_menu_stage(&flow, letter); }
EXPORT("wa_take_saved") const CgHiEntry *wa_take_saved(void) { return cg_flow_take_saved(&flow); }
/* v2: the settings to store, packed (settings_pack), or 0 */
EXPORT("wa_take_settings") cg_u32 wa_take_settings(void)
{
    const CgSettings *s = cg_flow_take_settings(&flow);
    return s ? settings_pack(s) : 0;
}
EXPORT("wa_screen") int wa_screen(void) { return cg_flow_screen(&flow); }
EXPORT("wa_quit") int wa_quit(void) { return cg_flow_quit_requested(&flow); }
EXPORT("wa_cursor_visible") int wa_cursor_visible(void) { return cg_flow_cursor_visible(&flow); }
EXPORT("wa_paused") int wa_paused(void) { return cg_flow_game_paused(&flow); }

/* n (up to 4096) stereo samples; then wa_out_l / wa_out_r */
EXPORT("wa_render") void wa_render(int n)
{
    int i;
    if (n > 4096) n = 4096;
    if (mixer_ok) cg_mixer_render(&mixer, out_l, out_r, n);
    else for (i = 0; i < n; i++) out_l[i] = out_r[i] = 0.0f;
}
EXPORT("wa_out_l") float *wa_out_l(void) { return out_l; }
EXPORT("wa_out_r") float *wa_out_r(void) { return out_r; }

/* ---- for the test (port/web/app/test_wasm.py): FNV-1a hashes as the Rust reference (examples/flow_trace.rs) */
static cg_u32 bits(float v) { union { float f; cg_u32 u; } x; x.f = v; return x.u; }
static unsigned long long fnv(unsigned long long h, cg_u32 v) { return (h ^ v) * 1099511628211ull; }
EXPORT("wa_frame_hash") unsigned long long wa_frame_hash(void)
{
    const cg_u32 *p = cg_flow_frame(&flow, &fw, &fh, &fx);
    unsigned long long h = fnv(fnv(fnv(14695981039346656037ull, (cg_u32)fw), (cg_u32)fh), (cg_u32)fx);
    int i;
    for (i = 0; i < fw * fh; i++) h = fnv(h, p[i]);
    return h;
}
EXPORT("wa_audio_hash") unsigned long long wa_audio_hash(int n)
{
    unsigned long long h = 14695981039346656037ull;
    int i;
    wa_render(n);
    for (i = 0; i < n; i++) h = fnv(fnv(h, bits(out_l[i])), bits(out_r[i]));
    return h;
}
