/* The C core compiled twice: natively on the Mac (-DHOST) and with vbcc for the 68000 (run in the machine68k
 * emulator by emu_compare.py). Both run the same scripted game and record NF state values per frame (32-bit words,
 * big-endian in the file / in the 68000 memory); the records must be identical.
 *
 * Amiga side: the parameters are 32-bit words at PARAMS, written by emu_compare.py:
 *   0..6 stage files (v2: A..E in 0..4, F = the start stage in 5, CG_STAGES; 6 unused, 0), 7 Bahn, 8 enemy.bin, 9 hiscore scores (100 words), 10 seed, 11 stage letter,
 *   12 level, 13 frames, 14 script (0 follow, 1 wave, 2 catch, v2 item 71: 3 wait = the paddle waves, no click: the ball
 *   waits, the aim pointer swings; 4 wait with brick row 0 only: the longest aim traces), 15 output buffer (NF words per
 *   frame), 16 demo, 17 the demo level (Demo.raw), 18 difficulty + 1 (0 = NORMAL). MARK: 2 f + 1 while frame f's cg_step runs, 2 f + 2 after it (emu_compare.py --steps) */
#include "cg_game.h"

#define NF 32
#define PARAMS 0x70000
#ifdef HOST
static cg_u32 mark_;
#define MARK mark_
#else
#define MARK (*(volatile cg_u32 *)0x6FF10)
#endif

typedef struct {
    CgAssets a;
    CgOptions o;
    cg_s32 frames, script;
    cg_s32 *out;
} EmuRun;

static CgGame g;

static cg_u32 rot(cg_u32 s, cg_u32 v) { return ((s << 1) | (s >> 31)) ^ v; }   /* checksum without multiplication */

static void emu_run(EmuRun *e)
{
    cg_s32 f, t = 0, c250 = 0, k5 = 0, c300 = 0;   /* script counters: no division in the test loop (profiling) */
    int i;
    cg_init(&g, &e->a, &e->o);
    if (e->script == 4) { for (i = 14 + 11; i < 14 + 176; i++) g.z[i] = 0; g.bb_state = 0; }
    for (f = 0; f < e->frames; f++) {
        static const cg_s32 OFF[5] = {0, 4, -4, 8, -8}, T2[6] = {19, 18, 17, 16, 15, 15};
        cg_u32 zs = 0, ps = 0;
        cg_s32 *r = e->out + f * NF;
        if (!e->o.demo) {
            cg_s32 gx;
            if (e->script == 1 || e->script >= 3) gx = 40 + (t < 180 ? t : 360 - t);   /* t = (f * 2) % 360 */
            else if (e->script == 2 && g.fall[0].type && (CG_BALL_Y(&g) < 107 || (g.fall[0].v > 190 && CG_BALL_Y(&g) < 152))) {
                gx = 2 * (g.fall[0].h - 74) - T2[g.size] + 46;
            } else gx = CG_BALL_X(&g) + 4 + OFF[k5];   /* k5 = (f / 250) % 5 */
            cg_pointer(&g, gx * CG_FIX);
            if (e->script < 3 && (f == 10 || (f >= 300 && c300 == 0))) cg_button(&g, 1);   /* c300 = f % 300 */
            if (e->script < 3 && (f == 12 || (f >= 300 && c300 == 2))) cg_button(&g, 0);
        }
        if ((t += 2) == 360) t = 0;
        if (++c250 == 250) { c250 = 0; if (++k5 == 5) k5 = 0; }
        if (++c300 == 300) c300 = 0;
        MARK = (cg_u32)(f + f + 1);
        cg_step(&g);
        MARK = (cg_u32)(f + f + 2);
        for (i = 0; i < 190; i++) zs = rot(zs, g.z[i]);
        for (i = 0; i < 176; i++) zs = rot(zs, g.fl[i] ^ ((cg_u32)g.fkeep[i] << 8));
        zs = rot(zs, (cg_u32)(cg_u16)g.mark[0] ^ ((cg_u32)(cg_u16)g.mark[1] << 16));   /* v2 item 71: the aim trace */
        for (i = 0; i < 25; i++) ps = rot(ps, (cg_u32)g.pw_col[i]);
        r[0] = (cg_s32)g.frame; r[1] = g.phase; r[2] = g.b.x; r[3] = g.b.y; r[4] = g.b.vx; r[5] = g.b.vy; r[6] = g.mous_x;
        r[7] = g.size; r[8] = g.score; r[9] = g.lives; r[10] = g.power; r[11] = g.las_heat; r[12] = (cg_s32)g.seed;
        r[13] = g.kept; r[14] = g.fall[0].type != 0; r[15] = g.fall[0].type ? g.fall[0].h : 0; r[16] = g.fall[0].v; r[17] = g.shot_n ? g.shot[0].v : 0; r[18] = g.en_on; r[19] = g.en.v;
        r[20] = g.en.h; r[21] = g.loch_cnt; r[22] = g.hole_frame; r[23] = (cg_s32)zs; r[24] = (cg_s32)ps; r[25] = g.xballs;
        r[26] = g.xb[0].x; r[27] = g.xb[0].y; r[28] = g.place; r[29] = g.points; r[30] = g.nsnd; r[31] = g.lcnt;
        g.nsnd = 0;   /* sound events are compared in the Rust trace, not here */
    }
}

#ifdef HOST
/* emu_trace --seed N --frames N --script 0..4 [--stage X --level N --demo --difficulty 0|1|2] --out file: records as
 * big-endian words */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const cg_u8 *load(const char *path)
{
    FILE *f = fopen(path, "rb");
    long n;
    cg_u8 *p;
    if (!f) { fprintf(stderr, "cannot open %s\n", path); exit(1); }
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    p = malloc(n);
    if (!p) { fprintf(stderr, "out of memory (%s)\n", path); exit(1); }
    if (fread(p, 1, n, f) != (size_t)n) exit(1);
    fclose(f);
    return p;
}
int main(int argc, char **argv)
{
    static EmuRun e;
    static cg_s32 hi[100];
    const char *out = "emu_host.bin";
    char path[256];
    const cg_u8 *h;
    FILE *fo;
    int i;
    e.o.stage = 'A'; e.o.level = 1; e.o.pic = 1; e.o.seed = 7; e.o.difficulty = CG_DIFF_NORMAL; e.frames = 3000;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--demo") && i + 1 >= argc) { fprintf(stderr, "%s needs a value\n", argv[i]); return 1; }
        if (!strcmp(argv[i], "--seed")) e.o.seed = (cg_u32)strtoul(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--frames")) e.frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--script")) e.script = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--stage")) e.o.stage = argv[++i][0];
        else if (!strcmp(argv[i], "--level")) e.o.level = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--demo")) e.o.demo = 1;
        else if (!strcmp(argv[i], "--difficulty")) e.o.difficulty = (cg_u8)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--out")) out = argv[++i];
        else { fprintf(stderr, "unknown argument %s\n", argv[i]); return 1; }
    }
    for (i = 0; i < CG_STAGES; i++) {   /* v2: F = stages/Start.raw, the start stage */
        if (i == CG_STAGES - 1) snprintf(path, sizeof path, "build/assets/game/stages/Start.raw");
        else snprintf(path, sizeof path, "build/assets/game/stages/Stage_%c.raw", 'A' + i);
        e.a.stages[i] = load(path);
    }
    e.a.bahn = load("build/assets/game/bin/Bahn.raw");
    e.a.enemy = load("build/assets/game/bin/enemy.bin");
    e.a.demo = load("build/assets/game/stages/Demo.raw");
    h = load("build/work/core/hiscore.bin");   /* 100 big-endian words, written by emu_compare.py */
    for (i = 0; i < 100; i++) hi[i] = (cg_s32)(((cg_u32)h[4 * i] << 24) | (h[4 * i + 1] << 16) | (h[4 * i + 2] << 8) | h[4 * i + 3]);
    e.a.hiscore = hi;
    e.out = malloc((size_t)e.frames * NF * 4);
    if (!e.out) { fprintf(stderr, "out of memory\n"); return 1; }
    emu_run(&e);
    fo = fopen(out, "wb");
    if (!fo) { perror(out); return 1; }
    for (i = 0; i < e.frames * NF; i++) {
        cg_u32 v = (cg_u32)e.out[i];
        cg_u8 b[4];
        b[0] = (cg_u8)(v >> 24); b[1] = (cg_u8)(v >> 16); b[2] = (cg_u8)(v >> 8); b[3] = (cg_u8)v;
        fwrite(b, 1, 4, fo);
    }
    fclose(fo);
    return 0;
}
#else
int main(void)
{
    static EmuRun e;
    const cg_u32 *p = (const cg_u32 *)PARAMS;
    int i;
    for (i = 0; i < CG_STAGES; i++) e.a.stages[i] = (const cg_u8 *)p[i];
    e.a.bahn = (const cg_u8 *)p[7];
    e.a.enemy = (const cg_u8 *)p[8];
    e.a.hiscore = (const cg_s32 *)p[9];
    e.a.demo = (const cg_u8 *)p[17];
    e.o.seed = p[10]; e.o.stage = (char)p[11]; e.o.level = (cg_s32)p[12]; e.o.pic = 1; e.o.demo = (cg_u8)p[16];
    e.o.difficulty = p[18] ? (cg_u8)(p[18] - 1) : CG_DIFF_NORMAL;
    e.frames = (cg_s32)p[13]; e.script = (cg_s32)p[14]; e.out = (cg_s32 *)p[15];
    emu_run(&e);
    return 0;
}
#endif
