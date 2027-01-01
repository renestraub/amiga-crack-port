/* v2 (René 2026-12-30): a recording of a player's input, for the player model (docs/LEVELS.md "Recording your play").
 * The desktop app writes it (--record DIR), the replay tool (port/core/test/replay.c) and the desktop app (--replay
 * FILE) play it back. Only the input is stored: the flow is deterministic, so the same start, the same input calls in
 * the same order between the same steps give the same game (every ball, bonus and event). A recording replays only in
 * the build that made it (the structs below are stored raw); a check every PR_CHECK_STEPS steps finds a replay that
 * went another way.
 *
 * The file:
 *   line 1        "CRACKREC 1 {json}\n": the header for people and Python (build, local start time, stage, level,
 *                 difficulty, seed, start screen, the window at the start: "window" / "pixels" [w, h] in points /
 *                 drawable pixels, "scale" window points per game pixel); not needed by the replay
 *   PrInit        u32 length (sizeof PrInit), then the struct's bytes: what cg_flow_init was given
 *   events        one byte each, then its arguments (little-endian as the machine: the same build):
 *                   0x80 | (n - 1)            n steps (1..128) of cg_flow_step
 *                   PR_VIEWPORT w h           cg_flow_set_viewport
 *                   PR_POINTER x y            cg_flow_pointer
 *                   PR_MOVE dx dy             captured mouse: cg_flow_pointer_move(dx) + cg_flow_mouse_motion(dx, dy)
 *                   PR_MOTION dx dy           cg_flow_mouse_motion
 *                   PR_WHEEL dy               cg_flow_wheel
 *                     (the values above: doubles; with PR_F32 added to the code two floats, when they hold them exactly)
 *                   PR_BUTTON b down          cg_flow_button (u8, u8)
 *                   PR_KEY k ch down repeat   cg_flow_key (u8, s32, u8, u8)
 *                   PR_RELEASE                cg_flow_release_keys
 *                   PR_CHECK steps unix hash  every PR_CHECK_STEPS steps: steps so far (u32), the wall clock (s64, Unix
 *                                             seconds) and pr_hash of the flow then (u32)
 *                   PR_END steps unix         the app ended (u32, s64)
 * Header only (static inline functions): the desktop app and the replay tool include it; no other target builds it. */
#ifndef PLAY_REC_H
#define PLAY_REC_H
#include <stdio.h>
#include <string.h>
#include "cg_flow.h"

#define PR_FORMAT 1
#define PR_CHECK_STEPS 250   /* 5 s */
enum { PR_VIEWPORT = 1, PR_POINTER, PR_MOVE, PR_MOTION, PR_WHEEL, PR_BUTTON, PR_KEY, PR_RELEASE, PR_CHECK, PR_END,
       PR_F32 = 0x20, PR_STEPS = 0x80 };

typedef struct {
    CgOptions opt;
    cg_s32 start, has_set, has_stored;
    CgSettings set;
    CgHiEntry stored[100];
} PrInit;

/* the state the check compares: the screen, and in a game what the play gives (not what the drawing keeps) */
static inline cg_u32 pr_hash(const CgFlow *f)
{
    cg_u32 h = 2166136261u;
    cg_s32 v[12];
    int i, n = 0;
    const CgGame *g = &f->game;
    v[n++] = cg_flow_screen(f);
    if (cg_flow_screen(f) == CG_FS_GAME || cg_flow_screen(f) == CG_FS_DEMO) {
        v[n++] = g->phase; v[n++] = g->level_no; v[n++] = g->score; v[n++] = g->lives;
        v[n++] = g->b.x; v[n++] = g->b.y; v[n++] = g->mous_x; v[n++] = g->raw_x; v[n++] = (cg_s32)g->seed;
        v[n++] = g->xballs; v[n++] = g->size;
    }
    for (i = 0; i < n; i++) {
        cg_u32 x = (cg_u32)v[i];
        int k;
        for (k = 0; k < 4; k++) { h ^= (x >> (8 * k)) & 0xFF; h *= 16777619u; }
    }
    return h;
}

/* ---------------------------------------------------------------- writing */
typedef struct {
    FILE *fp;
    int run;            /* steps not written yet */
    cg_u32 steps;
} PrWriter;

static inline void pr_put(PrWriter *w, const void *p, size_t n) { if (w->fp) fwrite(p, 1, n, w->fp); }
static inline void pr_flush_steps(PrWriter *w)
{
    while (w->run > 0) {
        int n = w->run > 128 ? 128 : w->run;
        unsigned char c = (unsigned char)(PR_STEPS | (n - 1));
        pr_put(w, &c, 1);
        w->run -= n;
    }
}
static inline void pr_op(PrWriter *w, int op)
{
    unsigned char c = (unsigned char)op;
    pr_flush_steps(w);
    pr_put(w, &c, 1);
}
static inline int pr_exact_f32(double a) { return (double)(float)a == a; }
/* op with one or two doubles (n = 1 or 2), as floats when they are exact */
static inline void pr_doubles(PrWriter *w, int op, double a, double b, int n)
{
    if (!w->fp) return;
    if (pr_exact_f32(a) && (n < 2 || pr_exact_f32(b))) {
        float x = (float)a, y = (float)b;
        pr_op(w, op | PR_F32);
        pr_put(w, &x, 4);
        if (n == 2) pr_put(w, &y, 4);
    } else {
        pr_op(w, op);
        pr_put(w, &a, 8);
        if (n == 2) pr_put(w, &b, 8);
    }
}
static inline void pr_button(PrWriter *w, int b, int down)
{
    unsigned char c[2];
    if (!w->fp) return;
    c[0] = (unsigned char)b; c[1] = (unsigned char)(down != 0);
    pr_op(w, PR_BUTTON);
    pr_put(w, c, 2);
}
static inline void pr_key(PrWriter *w, int k, int ch, int down, int repeat)
{
    unsigned char c = (unsigned char)k, d[2];
    cg_s32 x = ch;
    if (!w->fp) return;
    d[0] = (unsigned char)(down != 0); d[1] = (unsigned char)(repeat != 0);
    pr_op(w, PR_KEY);
    pr_put(w, &c, 1); pr_put(w, &x, 4); pr_put(w, d, 2);
}
static inline void pr_time(PrWriter *w, int op, long long unix_s, cg_u32 hash)
{
    if (!w->fp) return;
    pr_op(w, op);
    pr_put(w, &w->steps, 4);
    pr_put(w, &unix_s, 8);
    if (op == PR_CHECK) pr_put(w, &hash, 4);
}
/* after each cg_flow_step */
static inline void pr_step(PrWriter *w, const CgFlow *f, long long unix_s)
{
    if (!w->fp) return;
    w->run++;
    w->steps++;
    if (w->steps % PR_CHECK_STEPS == 0) pr_time(w, PR_CHECK, unix_s, pr_hash(f));
}
static inline void pr_begin(PrWriter *w, FILE *fp, const char *json, const PrInit *in)
{
    cg_u32 n = (cg_u32)sizeof *in;
    w->fp = fp; w->run = 0; w->steps = 0;
    if (!fp) return;
    fprintf(fp, "CRACKREC %d %s\n", PR_FORMAT, json);
    pr_put(w, &n, 4);
    pr_put(w, in, sizeof *in);
}
static inline void pr_finish(PrWriter *w, long long unix_s)
{
    if (!w->fp) return;
    pr_time(w, PR_END, unix_s, 0);
    fclose(w->fp);
    w->fp = 0;
}

/* ---------------------------------------------------------------- reading */
typedef struct {
    FILE *fp;
    int run;            /* steps left of the last step code */
    cg_u32 steps;       /* steps done */
    int bad;            /* the file is cut or damaged */
    cg_u32 checks, check_fail, fail_step;   /* checks compared, of them different, the step of the first (0: none) */
    cg_u32 end_steps;   /* PR_END's steps (0: the file has no end) */
    long long t0, t_last;   /* the wall clock of the first and the last time mark */
    cg_u32 t_last_step;
} PrReader;

static inline int pr_get(PrReader *r, void *p, size_t n)
{
    if (fread(p, 1, n, r->fp) != n) { r->bad = 1; return 0; }
    return 1;
}
/* opens the file: skips the header line, reads PrInit; 0 = not a recording of this build's format */
static inline int pr_open(PrReader *r, FILE *fp, PrInit *in, char *json, size_t json_n)
{
    char line[2048];
    cg_u32 n;
    memset(r, 0, sizeof *r);
    r->fp = fp;
    if (!fp || !fgets(line, sizeof line, fp) || strncmp(line, "CRACKREC 1 ", 11) != 0) return 0;
    if (json && json_n) {
        strncpy(json, line + 11, json_n - 1);
        json[json_n - 1] = 0;
    }
    if (!pr_get(r, &n, 4) || n != sizeof *in || !pr_get(r, in, sizeof *in)) return 0;
    return 1;
}
static inline double pr_get_d(PrReader *r, int f32)
{
    if (f32) { float x = 0; pr_get(r, &x, 4); return x; }
    else { double x = 0; pr_get(r, &x, 8); return x; }
}
/* applies the input up to the next step to f; 1 = do one step now, 0 = the end (or a damaged file) */
static inline int pr_next(PrReader *r, CgFlow *f)
{
    for (;;) {
        int c, op, f32;
        if (r->run > 0) { r->run--; r->steps++; return 1; }
        if ((c = fgetc(r->fp)) == EOF) return 0;
        if (c & PR_STEPS) { r->run = (c & 0x7F) + 1; continue; }
        op = c & ~PR_F32; f32 = (c & PR_F32) != 0;
        switch (op) {
        case PR_VIEWPORT: { double a = pr_get_d(r, f32), b = pr_get_d(r, f32); cg_flow_set_viewport(f, a, b); break; }
        case PR_POINTER: { double a = pr_get_d(r, f32), b = pr_get_d(r, f32); cg_flow_pointer(f, a, b); break; }
        case PR_MOVE: {
            double a = pr_get_d(r, f32), b = pr_get_d(r, f32);
            cg_flow_pointer_move(f, a);
            cg_flow_mouse_motion(f, a, b);
            break;
        }
        case PR_MOTION: { double a = pr_get_d(r, f32), b = pr_get_d(r, f32); cg_flow_mouse_motion(f, a, b); break; }
        case PR_WHEEL: cg_flow_wheel(f, pr_get_d(r, f32)); break;
        case PR_BUTTON: { unsigned char d[2] = {0, 0}; pr_get(r, d, 2); cg_flow_button(f, d[0], d[1]); break; }
        case PR_KEY: {
            unsigned char k = 0, d[2] = {0, 0};
            cg_s32 ch = 0;
            pr_get(r, &k, 1); pr_get(r, &ch, 4); pr_get(r, d, 2);
            cg_flow_key(f, k, ch, d[0], d[1]);
            break;
        }
        case PR_RELEASE: cg_flow_release_keys(f); break;
        case PR_CHECK: case PR_END: {
            cg_u32 st = 0, h = 0;
            long long t = 0;
            pr_get(r, &st, 4); pr_get(r, &t, 8);
            if (op == PR_CHECK) pr_get(r, &h, 4);
            if (r->t0 == 0) r->t0 = t;
            r->t_last = t; r->t_last_step = st;
            if (op == PR_END) { r->end_steps = st; return 0; }
            r->checks++;
            if (st != r->steps || h != pr_hash(f)) {
                if (r->check_fail == 0) r->fail_step = st;
                r->check_fail++;
            }
            break;
        }
        default: r->bad = 1; return 0;
        }
        if (r->bad) return 0;
    }
}

#endif
