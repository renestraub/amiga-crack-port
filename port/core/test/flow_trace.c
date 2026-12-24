/* Reference for the web version's test (port/web/app/test_wasm.py): the flow and the mixer as a front end drives them,
 * random input from a simple generator (the test drives the WebAssembly build with the same one), per frame a line
 * with the screen, a hash of the picture and a hash of 882 audio samples (44.1 kHz). Port of the former Rust example
 * crack-core/examples/flow_trace.rs (the same lines).
 *   port/scripts/ctool.sh flow_trace --run <seed> <frames> <start 0..6> */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cg_flow.h"
#include "cg_mixer.h"
#include "assets_embed.h"

static cg_u32 rs;
static cg_u32 rnext(void) { rs = rs * 1664525u + 1013904223u; return rs >> 8; }
static cg_u32 below(cg_u32 n) { return rnext() % n; }
static double rf(double lo, double hi) { return lo + (hi - lo) * ((double)rnext() / 16777216.0); }
static unsigned long long fnv(unsigned long long h, cg_u32 v) { return (h ^ v) * 1099511628211ull; }
static cg_u32 bits(float v) { cg_u32 u; memcpy(&u, &v, 4); return u; }

static CgFlow f;
static CgMixer m;

static void feed(void)
{
    CgSound s[64];
    CgFlowMusic mu[64];
    int n, i;
    while ((n = cg_flow_take_sounds(&f, s, 64)) > 0) for (i = 0; i < n; i++) cg_mixer_play(&m, &s[i]);
    while ((n = cg_flow_take_music(&f, mu, 64)) > 0)
        for (i = 0; i < n; i++) {
            if (mu[i].ev == CG_FM_PLAY) cg_mixer_song(&m, mu[i].song > 1 ? 1 : mu[i].song);
            else if (mu[i].ev == CG_FM_VOLUME) cg_mixer_volume(&m, mu[i].vol);
            else cg_mixer_stop(&m);
        }
}

int main(int argc, char **argv)
{
    static const char *SCREENS[] = {"Intro1", "Intro2", "Menu", "Game", "Demo", "Hiscore", "Loading"};
    static const int KEYS[8] = {CG_FK_ESCAPE, CG_FK_ENTER, CG_FK_SPACE, CG_FK_UP, CG_FK_DOWN, CG_FK_LEFT, CG_FK_RIGHT, CG_FK_BACKSPACE};
    static const char CHARS[10] = {'a', 'c', 'd', 'h', 'k', 'x', 'p', '3', 'A', ' '};
    static float l[882], r[882];
    cg_u32 seed = argc > 1 ? (cg_u32)strtoul(argv[1], 0, 10) : 1;
    long frames = argc > 2 ? atol(argv[2]) : 3000, n;
    int start = argc > 3 ? atoi(argv[3]) : 0, down = 0, i;
    const cg_u8 *wav[CG_SND_COUNT];
    cg_u32 wav_len[CG_SND_COUNT];
    CgFlowData d;
    CgOptions o;
    memset(&d, 0, sizeof d);
    for (i = 0; i < CG_STAGES; i++) d.stages[i] = asset_data[A_STAGE_A + i];
    d.bahn = asset_data[A_BAHN]; d.enemy = asset_data[A_ENEMY]; d.gfx = asset_data[A_GFX]; d.gfx_len = asset_len[A_GFX];
    d.demo = asset_data[A_DEMO];
    d.intro1 = asset_data[A_INTRO1]; d.intro2 = asset_data[A_INTRO2]; d.menu = asset_data[A_MENU];
    d.hiscore = asset_data[A_HISCORE];
    memset(&o, 0, sizeof o);
    o.stage = 'A'; o.level = 1; o.pic = 1; o.seed = seed; o.difficulty = CG_DIFF_NORMAL; o.demo = (cg_u8)(start == CG_START_DEMO);
    if (!cg_flow_init(&f, &d, &o, start, 0, 0)) { fprintf(stderr, "the data is not readable\n"); return 1; }
    for (i = 0; i < CG_SND_COUNT; i++) { wav[i] = asset_data[A_WAV + i]; wav_len[i] = asset_len[A_WAV + i]; }
    if (!cg_mixer_init(&m, wav, wav_len, asset_data[A_MUSIC], asset_len[A_MUSIC], 44100.0)) return 1;
    rs = seed;
    cg_flow_set_viewport(&f, 960.0, 600.0);
    for (n = 0; n < frames; n++) {
        int w, h, xd;
        const cg_u32 *px;
        unsigned long long hp, ha = 14695981039346656037ull;
        if (below(8) == 0) {
            switch (below(9)) {
            case 0: case 1: { double x = rf(0.0, 960.0), y = rf(0.0, 600.0); cg_flow_pointer(&f, x, y); break; }
            case 2: down = !down; cg_flow_button(&f, CG_PB_LEFT, down); feed(); break;
            case 3: {
                int k = KEYS[below(8)], dn = below(3) != 0;
                if (k != CG_FK_ESCAPE || below(5) == 0) cg_flow_key(&f, k, 0, dn, 0);
                feed();
                break;
            }
            case 4: { int c = CHARS[below(10)], dn = below(3) != 0; cg_flow_key(&f, CG_FK_CHAR, c, dn, 0); feed(); break; }
            case 5: cg_flow_wheel(&f, rf(-200.0, 200.0)); break;
            case 6: { double dx = rf(-20.0, 20.0), dy = rf(-20.0, 20.0); cg_flow_mouse_motion(&f, dx, dy); break; }
            case 7: cg_flow_pointer_move(&f, rf(-30.0, 30.0)); break;
            default: { double x = rf(0.0, 960.0), y = rf(0.0, 600.0); cg_flow_drag_begin(&f, x, y); cg_flow_drag(&f, rf(-60.0, 60.0)); break; }
            }
        }
        cg_flow_step(&f);
        feed();
        px = cg_flow_frame(&f, &w, &h, &xd);
        hp = fnv(fnv(fnv(14695981039346656037ull, (cg_u32)w), (cg_u32)h), (cg_u32)xd);
        for (i = 0; i < w * h; i++) hp = fnv(hp, px[i]);
        cg_mixer_render(&m, l, r, 882);
        for (i = 0; i < 882; i++) ha = fnv(fnv(ha, bits(l[i])), bits(r[i]));
        printf("%ld %s %016llx %016llx\n", n, SCREENS[cg_flow_screen(&f) & 7], hp, ha);
    }
    return 0;
}
