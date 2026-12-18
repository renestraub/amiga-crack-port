/* Intro 2: see cg_intro2.h. Same functions and order as the former Rust intro2.rs. */
#include "cg_intro2.h"

static const cg_u8 S_ORDER[36] = {1, 34, 2, 33, 4, 31, 6, 29, 8, 27, 10, 25, 12, 23, 14, 21, 16, 19, 18, 17, 20, 15, 22,
                                  13, 24, 11, 26, 9, 28, 7, 30, 5, 32, 3, 34, 1};

static cg_s16 rdw(const cg_u8 *p, int i) { return (cg_s16)(p[2 * i] << 8 | p[2 * i + 1]); }
int cg_intro2_stone_order(int k) { return S_ORDER[k < 0 ? 0 : k > 35 ? 35 : k]; }

static void music(CgIntro2 *s, int ev, int arg)
{
    if (s->nmusic >= CG_I2_MAXMUSIC) return;
    s->music[s->nmusic][0] = (cg_s16)ev; s->music[s->nmusic][1] = (cg_s16)arg;
    s->nmusic++;
}

static void mk_bob(const CgIntro2 *s, CgI2Bob *b, int n, int x, int y, int img)
{
    const cg_u8 *a = s->anim;
    int k;
    b->x = (cg_s16)x; b->y = (cg_s16)y; b->img = (cg_s16)img; b->speed = (cg_s16)(n == 4 ? 0 : 4);
    b->sc = 0; b->ao = 0; b->pi = 0; b->pause = 0; b->mc = 0;
    b->seq = 0; b->nseq = 0; b->mv = 0; b->nmv = 0;
    for (k = 1; k <= 3; k++) { if (k == n) { b->nseq = rdw(a, 0); b->seq = a + 2; } a += 2 + 2 * rdw(a, 0); }
    for (k = 1; k <= 4; k++) { if (k == n) { b->nmv = rdw(a, 0); b->mv = a + 2; } a += 2 + 2 * rdw(a, 0); }
}

static void move_bob(CgI2Bob *b)
{
    cg_s16 w0, w1;
    if (++b->mc != 1) return;
    b->mc = 0;   /* MoveSpeed 1 */
    if (b->pi + 1 >= b->nmv) return;
    w0 = rdw(b->mv, b->pi); w1 = rdw(b->mv, b->pi + 1);
    if (w0 == 0 && w1 == 0) return;
    if (w0 == -2) { b->x = w1; b->y = b->pi + 2 < b->nmv ? rdw(b->mv, b->pi + 2) : 0; b->pi += 3; return; }
    if (w0 == -1) { b->pi += 2; b->pause = w1; }
    if (b->pause) { b->pause--; return; }
    if (w0 == b->x && w1 == b->y) b->pi += 2;
    if (w0 != b->x) b->x += w0 > b->x ? 1 : -1;
    if (w1 != b->y) b->y += w1 > b->y ? 1 : -1;
}

static void anim_bob(CgI2Bob *b)
{
    if (++b->sc != b->speed) return;
    b->sc = 0;
    if (!b->seq) return;
    for (;;) {
        int i = b->ao >> 1, d;
        if (i >= b->nseq || rdw(b->seq, i) == -1) { b->ao = 0; if (b->nseq == 0) return; continue; }
        d = rdw(b->seq, i);
        if (d == -3) return;
        b->img = (cg_s16)d; b->ao += 2;
        return;
    }
}

void cg_intro2_reset(CgIntro2 *s)
{
    int k;
    s->phase = CG_I2_BOOT; s->pf = 0; s->counter = 0; s->stone_k = 0; s->stone_n = 0;
    s->timer = 0; s->tcnt = 0; s->tp = 0; s->nsnap = 0; s->vine_on = 0;
#if CG_VIEW
    for (k = 0; k < 160 * 20; k++) s->sbuf[k] = 1;   /* plane 0 all ones (InitSource) */
#endif
    s->nlist = 3;
    for (k = 0; k < 3; k++) {
        CgI2Bob *b = &s->list[k];
        mk_bob(s, b, k + 1, 0, 0, 0);
        b->x = b->nmv > 0 ? rdw(b->mv, 0) : 0; b->y = b->nmv > 1 ? rdw(b->mv, 1) : 0; b->pi = 2;
    }
    mk_bob(s, &s->bob4, 4, 720, 0, 23);
    s->bob4_in_list = 0;
    music(s, CG_I2_STOP, 0);
}

void cg_intro2_init(CgIntro2 *s, const cg_u8 *anim, const cg_u8 *scroll, const cg_u8 *font)
{
    unsigned char *p = (unsigned char *)s;
    unsigned int i;
    for (i = 0; i < sizeof(*s); i++) p[i] = 0;
    s->anim = anim; s->scroll = scroll; s->font = font;
    cg_intro2_reset(s);
}

int cg_intro2_take_music(CgIntro2 *s, cg_s16 (*out)[2], int max)
{
    int n = s->nmusic < max ? s->nmusic : max, i;
    for (i = 0; i < n; i++) { out[i][0] = s->music[i][0]; out[i][1] = s->music[i][1]; }
    s->nmusic = 0;
    return n;
}

static void print_tick(CgIntro2 *s)
{   /* Print / scroll / WriteLetter */
    const cg_u8 *t = s->scroll + 2;   /* after the count */
    cg_s16 ch;
    if (s->timer > 0) { s->timer--; return; }
    s->scrolled = 1;   /* 3 px to the left; the 13 left columns become background (plane 0) */
#if CG_VIEW
    {   int r, x;
        for (r = 0; r < 20; r++) {
            cg_u8 *row = s->sbuf + r * 160;
            for (x = 0; x < 144; x++) row[x] = row[x + 3];
            for (x = 0; x < 13; x++) row[x] = 1;
        } }
#endif
    if (++s->tcnt <= 1) return;
    s->tcnt = 0;
    if (rdw(t, s->tp) == 0) s->tp = 0;
    if (rdw(t, s->tp) == -1) { s->timer = rdw(t, s->tp + 1); s->tp += 2; return; }
    ch = rdw(t, s->tp);
    s->tp++;
    s->letter = ch;
#if CG_VIEW
    {   const cg_u8 *g = s->font + (ch - 32) * 10;
        int r, b;
        for (r = 0; r < 10; r++)
            for (b = 0; b < 8; b++)
                if ((g[r] >> (7 - b)) & 1) s->sbuf[(5 + r) * 160 + 128 + b] = 31;
    }
#endif
}

static void start_fade(CgIntro2 *s)
{   /* the frozen picture of the fade has no bobs and no scroller (the HTML port switches the phase before its snapshot) */
    s->phase = CG_I2_FADE; s->pf = 0;
}

int cg_intro2_fade_up(const CgIntro2 *s)
{   /* the fade in's frame (black before and after the picture's phases) */
    switch (s->phase) {
    case CG_I2_REVEAL: return s->pf;
    case CG_I2_MAIN: case CG_I2_FADE: return 16;
    default: return 0;
    }
}

int cg_intro2_fade_down(const CgIntro2 *s) { return s->phase == CG_I2_FADE ? s->pf : 0; }

void cg_intro2_click(CgIntro2 *s)
{
    if (s->phase == CG_I2_MAIN) start_fade(s);
}

static void step_main(CgIntro2 *s)
{
    CgI2Bob *b4 = s->bob4_in_list ? &s->list[0] : &s->bob4;
    int c = s->counter, k, d0;
    if (c > 10420) { start_fade(s); return; }
    d0 = b4->x + 4;   /* Liane: the vine follows bob 4 before it moves */
    if (d0 == 378) d0 -= 20;
    d0 -= 246;
    s->vine_on = 1; s->vine_col = (cg_s16)(d0 - 129); s->vine_stop = (cg_s16)(b4->y + 59 > 160 ? 160 : b4->y + 59);
    if (b4->x == 378) b4->img = 24;
    if (c >= 365 && c <= 436) {   /* DrawBobs: the stone rows (CopyListe) */
        int k2 = s->stone_k > 35 ? 35 : s->stone_k;
        s->stone_row = S_ORDER[k2];
        if (k2 + 1 > s->stone_n) s->stone_n = (cg_s16)(k2 + 1);
        if ((c & 1) == 0) s->stone_k++;
    }
    s->nsnap = s->nlist;   /* the snapshot: the images as drawn, then the animation step */
    for (k = 0; k < s->nlist; k++) { s->snap[k].x = s->list[k].x; s->snap[k].y = s->list[k].y; s->snap[k].img = s->list[k].img; }
    for (k = 0; k < s->nlist; k++) anim_bob(&s->list[k]);
    for (k = 0; k < s->nlist; k++) move_bob(&s->list[k]);
    if (c >= 900) print_tick(s);
    s->counter++;
    if (s->counter == 800) { s->list[0] = s->bob4; s->nlist = 1; s->bob4_in_list = 1; }
    if (s->counter == 466) music(s, CG_I2_PLAY, 0);
    if (s->counter == 1051) music(s, CG_I2_PLAY, 1);
}

void cg_intro2_step(CgIntro2 *s)
{
    s->stone_row = -1; s->scrolled = 0; s->letter = 0;
    switch (s->phase) {
    case CG_I2_BOOT:
        if (++s->pf >= 40) { s->phase = CG_I2_REVEAL; s->pf = 0; }
        break;
    case CG_I2_REVEAL:   /* the original: CopyToScr, two interlaced rows per iteration, two iterations per frame; v2: fade in */
        if (++s->pf >= CG_I2_FADE_IN) { s->phase = CG_I2_MAIN; s->pf = 0; }
        break;
    case CG_I2_MAIN:
        step_main(s);
        break;
    case CG_I2_FADE: {
        int v = 128 - (s->pf << 3);   /* 0 after 16 frames */
        if (v < 0) v = 0;
        music(s, CG_I2_VOLUME, v * v);   /* / 16384: (v / 128) squared */
        if (++s->pf >= CG_I2_FADE_OUT) { s->phase = CG_I2_DONE; music(s, CG_I2_STOP, 0); }
        break;
    }
    }
}
