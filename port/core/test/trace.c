/* State trace of the C core, same format and scripts as port/rust/crack-core/examples/trace.rs.
 *   cc -O2 -I port/core port/core/cg_game.c port/core/test/trace.c -o build/work/core/trace
 *   build/work/core/trace --seed 7 --frames 3000 --script follow
 * Reads the game data from port/assets/game (run from the project root). Host program: uses the C library. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cg_game.h"

static cg_u8 *load(const char *path)
{
    FILE *f = fopen(path, "rb");
    long n;
    cg_u8 *p;
    if (!f) { fprintf(stderr, "cannot open %s\n", path); exit(1); }
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    p = malloc(n + 1);
    if (fread(p, 1, n, f) != (size_t)n) exit(1);
    p[n] = 0;
    fclose(f);
    return p;
}

/* hiscore_default.json: [["name", score], ...] -> the 100 scores */
static void load_hiscore(cg_s32 *hi)
{
    const char *s = (const char *)load("port/assets/game/data/hiscore_default.json");
    int n = 0, inq = 0;
    for (; *s && n < 100; s++) {
        if (*s == '"') inq = !inq;
        else if (!inq && *s == ',' && s[-1] == '"') hi[n++] = (cg_s32)strtol(s + 1, NULL, 10);
    }
    if (n != 100) { fprintf(stderr, "hiscore list: %d entries\n", n); exit(1); }
}

static cg_u32 ck8(const cg_u8 *v, int n)
{
    cg_u32 s = 0;
    int i;
    for (i = 0; i < n; i++) s += (cg_u32)(i + 1) * v[i];
    return s;
}

static cg_u32 ck32(const cg_s32 *v, int n)
{
    cg_u32 s = 0;
    int i;
    for (i = 0; i < n; i++) s += (cg_u32)(i + 1) * (cg_u32)v[i];
    return s;
}

int main(int argc, char **argv)
{
    static CgGame g;
    static CgAssets a;
    static cg_s32 hi[100];
    CgOptions o = {'A', 1, 1, 0x12345678, 0, 0, 0, 0};
    long frames = 3000, f;
    const char *script = "follow", *keys = "";
    char path[256];
    int i;
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--seed")) o.seed = (cg_u32)strtoul(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--frames")) frames = atol(argv[++i]);
        else if (!strcmp(argv[i], "--script")) script = argv[++i];
        else if (!strcmp(argv[i], "--stage")) o.stage = argv[++i][0];
        else if (!strcmp(argv[i], "--level")) o.level = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--demo")) o.demo = 1;
        else if (!strcmp(argv[i], "--coconut")) { o.coconut = 1; o.lgame = 2; }
        else if (!strcmp(argv[i], "--keys")) keys = argv[++i];
        else { fprintf(stderr, "unknown argument %s\n", argv[i]); return 1; }
    }
    for (i = 0; i < 15; i++) {
        sprintf(path, "port/assets/game/stages/Stage_%c.raw", 'A' + i);
        a.stages[i] = load(path);
    }
    a.bahn = load("port/assets/game/bin/Bahn.raw");
    a.enemy = load("port/assets/game/bin/enemy.bin");
    load_hiscore(hi);
    a.hiscore = hi;
    cg_init(&g, &a, &o);
    for (f = 0; f < frames; f++) {
        CgSound s[CG_MAXSND];
        cg_s32 n, k;
        if (!o.demo) {
            long gx;
            if (!strcmp(script, "wave")) {
                long t = (f * 2) % 360;
                gx = 40 + (t < 180 ? t : 360 - t);
            } else if (!strncmp(script, "catch", 5)) {   /* compare_game.py CATCH */
                static const long OFF[5] = {0, 4, -4, 8, -8}, T2[6] = {19, 18, 17, 16, 15, 15};
                long t;
                int bonus = g.fall && g.fh > 0 && (g.by < 150 || (g.fv > 190 && g.by < 195));
                t = bonus ? 2L * (g.fh - 74) - T2[g.size] : 2L * g.bx - 162 + OFF[(f / 250) % 5];
                if (!strcmp(script, "catch-even") && bonus) t &= ~1L;
                gx = (g.revers ? 148 - t : t) + 46;
            } else {
                static const long OFF[5] = {0, 4, -4, 8, -8};
                gx = 2L * g.bx - 162 + 46 + OFF[(f / 250) % 5];
            }
            cg_pointer(&g, (cg_s32)gx * CG_FIX);
            if (f == 10 || (f >= 300 && f % 300 == 0)) cg_button(&g, 1);
            if (f == 12 || (f >= 300 && f % 300 == 2)) cg_button(&g, 0);
        }
        {   /* --keys f:k,... */
            const char *p = keys;
            while (*p) {
                long kf = strtol(p, (char **)&p, 10);
                char kc = p[1];
                p += 2;
                if (*p == ',') p++;
                if (kf != f) continue;
                switch (kc) {
                case 'c': cg_key(&g, CG_KEY_CHEAT); break;
                case 'x': cg_key(&g, CG_KEY_NEXTLEVEL); break;
                case 'y': cg_key(&g, CG_KEY_PREVLEVEL); break;
                case 'd': cg_key(&g, CG_KEY_LOSELIFE); break;
                case 'e': cg_key(&g, CG_KEY_ENLARGE); break;
                case 'n': cg_key(&g, CG_KEY_NORMAL); break;
                case 'l': cg_key(&g, CG_KEY_DOOR); break;
                case 'k': cg_key(&g, CG_KEY_ENEMY); break;
                case 'p': cg_key(&g, CG_KEY_PAUSE); break;
                case 'r': cg_key(&g, CG_KEY_RESTART); break;
                case 'q': cg_key(&g, CG_KEY_QUIT); break;
                case 's': cg_key(&g, CG_KEY_SOUND); break;
                default:
                    if (kc >= '0' && kc <= '5') cg_key(&g, CG_KEY_SIZE0 + kc - '0');
                    else { fprintf(stderr, "unknown key %c\n", kc); return 1; }
                }
            }
        }
        if (g.phase == CG_COCONUT) cg_coconut_done(&g, 3);
        cg_step(&g);
        printf("f%u ph%d b%d,%d,%d,%d b2%d,%d,%d,%d,%d m%d sz%d ext%d dr%d sc%d li%d pw%d/%d sd%08x k%d fa%d,%d,%d,%d sh%d "
               "en%d,%d,%d,%d,%d aw%d lo%d,%d hf%d lc%d cc%d,%d z%08x fl%08x,%08x pc%08x pl%d,%d,%d fn%d ex%d rp%d sl%d",
               g.frame, g.phase, g.bx, g.by, g.bdx, g.bdy, g.twoball, g.b2x, g.b2y, g.b2dx, g.b2dy, g.mous_x, g.size, g.ext,
               g.door, g.score, g.lives, g.power, g.power_soll, g.seed, g.kept, g.fall, g.fh, g.fv, g.bonus_type, g.shot_v,
               g.en_on, g.en_on ? g.en.v : 0, g.en_on ? g.en.h : 0, g.en_on ? g.en.t : 0, g.en_on ? g.en.ps : 0, g.away,
               g.loch_cnt, g.loch_dir, g.hole_frame, g.lcnt, g.c1cnt, g.c2cnt, ck8(g.z, 190), ck8(g.fl, 176), ck8(g.fkeep, 176),
               ck32(g.pw_col, 25), g.place, g.points, g.hi_score, g.fade_n, g.exp_k, g.rp_k, g.slide_x);
        n = cg_take_sounds(&g, s, CG_MAXSND);
        for (k = 0; k < n; k++)
            printf(" s%d,%d,%d,%d,%d,%d,%d", s[k].snd, s[k].chan, s[k].frames, s[k].offset, s[k].gain, s[k].period, s[k].looped);
        printf("\n");
    }
    return 0;
}
