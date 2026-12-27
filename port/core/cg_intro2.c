/* Intro 2: see cg_intro2.h. Same functions and order as the former Rust intro2.rs. */
#include "cg_intro2.h"

/* v2: the order the tiles of a Herbie are chipped out in (a fixed shuffle), and how many tiles each of its strikes
 * reveals (12 tiles over its 7 / 6 / 7 strikes before it walks away; the rest at once when it does) */
static const cg_u8 TILE_ORDER[3][12] = {{34, 26, 35, 31, 25, 27, 30, 24, 32, 29, 28, 33},
                                        {20, 14, 21, 23, 12, 22, 16, 13, 18, 15, 19, 17},
                                        {5, 7, 0, 8, 3, 10, 4, 9, 1, 11, 6, 2}};
static const cg_u8 TILES_AT[3][7] = {{2, 2, 2, 1, 2, 2, 1}, {2, 2, 2, 2, 2, 2, 0}, {2, 2, 2, 1, 2, 2, 1}};

/* v2 (René 2026-12-23): intro 2 fades into the menu as soon as Herby 5 has jumped off the screen (WALK_START, about
 * counter 2788, 56 s; before the scroller changes of 2026-12-25 3036); without him (the original version's data) after 1 min 40 s, counter I2_END (the original:
 * 10420, about 3.5 min). WALK_GONE: his picture's left edge past the screen's right edge (screen x = x - 384). */
enum { I2_END = 5000, WALK_GONE = 384 + 320 };
/* v2 (René 2026-12-23): Herby 5 walks through the picture from the left and jumps off at the right as the cracking
 * Herbies do (make_intro2.py: sequence and move list 5), with the scroller's "STARRING: HERBIE STONE": he starts while
 * STARRING scrolls in (counter 2473) and stands (make_intro2.py STARRING_WAIT: 2 s instead of 0.8 s), is about in the
 * middle while HERBIE STONE stands (from about 2629), jumps at about 2742 and is off the screen at about 2788; the
 * scroller's stop after HERBIE STONE (HERBIE_WAIT) lasts until the intro's end. v2 (René 2026-12-25): 248 frames earlier
 * than before (2700), as STARRING comes 248 ticks earlier (make_intro2.py WALK_SHIFT, checked there; the text
 * art/intro2_scroll.json: the credit at the start and two name lines left out, -348; each name stands 1 s, +100); from counter 781 to then only Tarzan (list[0])
 * is in the picture. */
enum { WALK_START = 2700 - 348 + 100 };

/* v2 (René 2026-12-27): CRACK², the superscript 2 (cg_intro2.h CG_I2_TWO_*): # = colour 20 (the outline and the drop
 * shadow, 2 px to the lower right as the logo's letters have), w = 28 (the bevel on the face's top and left edges),
 * Y = 31 (the face, yellow), . = the picture. Shown 4 or 5 pixels per frame (75 frames, 1.5 s) in a fixed shuffle. */
#define TWO_W 19
#define TWO_H 23
static const char TWO_GRID[TWO_H][TWO_W + 1] = {
    "....##########.....",
    "..###wwwwwwww###...",
    ".##wwYYYYYYYYww##..",
    "##wYYYYYYYYYYYYw##.",
    "#wYYYY######wYYYw#.",
    "#wYYYY#######wYYY##",
    "##wYY###...##wYYY##",
    ".#######..##wYYYY##",
    "...####..##wYYYY###",
    "........##wYYYY####",
    ".......##wYYYY####.",
    "......##wYYYY####..",
    ".....##wYYYY####...",
    "....##wYYYY####....",
    "...##wYYYY####.....",
    "..##wYYYY####......",
    ".##wYYYY####.......",
    "##wYYYY###########.",
    "#wYYYYYwwwwwwwwww#.",
    "#wYYYYYYYYYYYYYYY##",
    "#wYYYYYYYYYYYYYYY##",
    "###################",
    "..#################"};

static void two_build(CgIntro2 *s)
{
    cg_u16 *p = s->two_px, t, rng = 0x2b2b;   /* its own xorshift: the chips' rnd16 sequence stays as it was */
    int x, y, n = 0, i, j, mask = 511;
    for (y = 0; y < TWO_H; y++)
        for (x = 0; x < TWO_W; x++) {
            char ch = TWO_GRID[y][x];
            int col = ch == '#' ? 20 : ch == 'w' ? 28 : ch == 'Y' ? 31 : 0;
            if (col && n < CG_I2_TWO_MAX) { *p++ = (cg_u16)(col << 10 | y << 5 | x); n++; }
        }
    s->two_n = (cg_s16)n;
    for (i = n - 1; i > 0; i--) {   /* Fisher-Yates; j in 0..i by rejection (no division: a library call on the 68000) */
        while ((mask >> 1) >= i) mask >>= 1;   /* the smallest 2^k - 1 >= i */
        do {
            rng ^= (cg_u16)(rng << 7); rng ^= (cg_u16)(rng >> 9); rng ^= (cg_u16)(rng << 8);
            j = rng & mask;
        } while (j > i);
        t = s->two_px[i]; s->two_px[i] = s->two_px[j]; s->two_px[j] = t;
    }
}

static void two_step(CgIntro2 *s)
{
    int n = s->two_shown + 4 + (s->counter & 1);
    s->two_shown = (cg_s16)(n < s->two_n ? n : s->two_n);
}

static cg_s16 rdw(const cg_u8 *p, int i) { return (cg_s16)(p[2 * i] << 8 | p[2 * i + 1]); }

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
    b->sc = (cg_s16)(n < 4 ? n - 1 : 0);   /* v2: the three Herbies change their images on different frames (the Amiga redraws a Herbie only when it changes) */
    b->ao = 0; b->pi = 0; b->pause = 0; b->mc = 0; b->slow = 0; b->more = 0; b->tail = 0;
    b->seq = 0; b->nseq = 0; b->mv = 0; b->nmv = 0;
    for (k = 1; k <= 3; k++) { if (k == n) { b->nseq = rdw(a, 0); b->seq = a + 2; } a += 2 + 2 * rdw(a, 0); }
    for (k = 1; k <= 4; k++) { if (k == n) { b->nmv = rdw(a, 0); b->mv = a + 2; } a += 2 + 2 * rdw(a, 0); }
    if (n == 5) {   /* v2: the walker (make_intro2.py: sequence 5, then move list 5; both empty in the original version) */
        b->nseq = rdw(a, 0); b->seq = a + 2; a += 2 + 2 * rdw(a, 0);
        b->nmv = rdw(a, 0); b->mv = a + 2;
    }
}

/* Tarzan's swing starts at counter 800 in the original. The music's "blobb" (note C0A, tick 394 = counter 859) is
 * when the bob's left edge reaches the screen's left edge (x 384, 57 path entries after the start). v2: the swing is
 * slower (3/4, swing_bob), so it starts earlier by the 19 frames it takes longer to get there (57 / 3 * 4 - 57) */
#define TARZAN_START 781
/* René 2026-12-19: from the edge to the drop 0.75 s (the original path 19 frames, at 3/4 speed 25): the hang before the
 * drop lasts HANG_MORE frames longer */
#define HANG_MORE 11

/* v2: Tarzan's swing (bob 4) at 3/4 of the original speed, so it can be seen. Its path is one absolute position
 * (-2, x, y) per frame; the path is walked in quarters of an entry (3 per frame) and the position interpolated between
 * the two entries, so the motion stays smooth. slow = the position in quarters. */
static void swing_bob(CgI2Bob *b)
{
    int e = b->slow >> 2, f = b->slow & 3, n = b->nmv / 3;   /* the entries (the terminator 0, 0 left over) */
    int x, y;
    if (b->pause > 0) { b->pause--; return; }   /* the hang before the drop, see below */
    if (e < n - 1 && !b->more && rdw(b->mv, 3 * e + 2) == 86 && rdw(b->mv, 3 * e + 5) > 86) {
        b->more = 1; b->pause = HANG_MORE;   /* the last entry of the hang at the screen edge: stay a while longer */
        return;
    }
    if (e >= n - 1) {
        e = n - 1;
        f = 0;
    } else b->slow += 3;
    x = rdw(b->mv, 3 * e + 1); y = rdw(b->mv, 3 * e + 2);
    if (f) { x += ((rdw(b->mv, 3 * e + 4) - x) * f) >> 2; y += ((rdw(b->mv, 3 * e + 5) - y) * f) >> 2; }
    if (x == 378 || x == 374) x++;   /* these two x trigger the vine / picture rules of step_main (never hit by the original path) */
    b->x = (cg_s16)x; b->y = (cg_s16)y;
}

static void move_bob(CgI2Bob *b)
{
    cg_s16 w0, w1;
    if (b->speed == 0) { swing_bob(b); return; }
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

/* v2: the hammering of Herbie k: the images 14..18 are the swing (14 lowest); a strike = the low point of the swing */
static void hammer(CgIntro2 *s, int k)
{
    CgSound *e;
    if (s->nsnd >= CG_I2_MAXSND) return;
    e = &s->snd[s->nsnd++];
    e->snd = 0; e->chan = (cg_u8)k; e->frames = 4; e->gain = 256; e->period = (cg_s16)(180 + 12 * k); e->looped = -1; e->pan = -1; e->offset = 0;
}

static int rnd16(CgIntro2 *s)   /* 0..255; xorshift (no multiplication: a 32-bit one on the 68000) */
{
    cg_u16 x = s->rng;
    x ^= (cg_u16)(x << 7); x ^= (cg_u16)(x >> 9); x ^= (cg_u16)(x << 8);
    s->rng = x;
    return x >> 8;
}

static void reveal(CgIntro2 *s, int t)
{
    s->tile_t[t] = (cg_s16)(s->counter + 1);   /* the counter the step ends with: the picture shows it with age 0 */
    if (s->ntile_new < CG_I2_MAXTILE_NEW) s->tile_new[s->ntile_new++] = (cg_u8)t;
}

static void add_chip(CgIntro2 *s, int x, int y, int vx, int vy, int life, int col, int w, int h)
{
    CgI2Chip *c;
    if (s->nchip >= CG_I2_MAXCHIP) return;
    c = s->chip + s->nchip++;   /* (pointers, not indexes: an index is a 32-bit multiplication on the 68000) */
    c->x = (cg_s16)(x * 16); c->y = (cg_s16)(y * 16); c->vx = (cg_s16)vx; c->vy = (cg_s16)vy; c->life = (cg_s16)life;
    c->col = (cg_u8)col; c->w = (cg_u8)w; c->h = (cg_u8)h;
}

/* the chips fly (1/16 px per frame, gravity 6/16) and live their frames; moved before the step's strikes add new ones */
static void chips_step(CgIntro2 *s)
{
    CgI2Chip *c = s->chip, *e = s->chip + s->nchip;
    while (c < e) {
        if (--c->life <= 0) { *c = *--e; s->nchip--; continue; }
        c->x = (cg_s16)(c->x + c->vx); c->y = (cg_s16)(c->y + c->vy); c->vy = (cg_s16)(c->vy + 6);
        c++;
    }
}

/* a strike of Herbie k: the sound, its tiles, the spark and the chips at the first of them */
static void hit(CgIntro2 *s, int k)
{
    static const cg_u8 CHIPCOL[4] = {28, 27, 28, 25};
    int j = s->strikes_done[k]++, n = j < 7 ? TILES_AT[k][j] : 0, t0 = -1, i;
    hammer(s, k);
    for (i = 0; i < n && s->tiles_done[k] < 12; i++) {
        int t = TILE_ORDER[k][s->tiles_done[k]++];
        reveal(s, t);
        if (t0 < 0) t0 = t;
    }
    if (t0 < 0) return;
    {   int ix = 80 + (t0 >> 2) * 16 + 8, iy = 123 + (t0 & 3) * 9 + 4;
        add_chip(s, ix - 3, iy - 1, 0, 0, 2, 28, 7, 3);   /* the spark: 2 frames */
        for (i = 0; i < 3; i++) {
            int r = rnd16(s), r2 = rnd16(s), r3 = rnd16(s);
            add_chip(s, ix, iy, (r & 31) - 16 + ((r >> 5) & 7) - 3, -14 - (r2 & 15) - ((r2 >> 4) & 7),
                     9 + (r3 & 3) + ((r3 >> 2) & 3), CHIPCOL[(r3 >> 4) & 3], 2, 2);
        }
    }
}

/* Herbie k walks away: what it has not chipped out yet appears now */
static void reveal_rest(CgIntro2 *s, int k)
{
    while (s->tiles_done[k] < 12) reveal(s, TILE_ORDER[k][s->tiles_done[k]++]);
}

/* a strike: the swing goes up again from image d, which the swing came down to from image prev (i = the index in the
 * sequence): the images 14..18 are the swing, 14 the lowest */
static int strike(const CgI2Bob *b, int i, int prev, int d)
{
    return d >= 14 && d <= 18 && prev > d && prev <= 18 && i + 1 < b->nseq && rdw(b->seq, i + 1) >= d;
}

#define HAMMER_TAIL 7   /* v2 (René 2026-12-19): images (4 frames each) of sound after a Herbie stops hammering */

static void anim_bob(CgIntro2 *s, CgI2Bob *b, int k)
{
    if (++b->sc != b->speed) return;
    b->sc = 0;
    if (!b->seq) return;
    if (b->tail > 0) {   /* the sound goes on for one second: the last images of the swing once more, not drawn */
        int i = b->vao >> 1, d = rdw(b->seq, i);
        if (strike(b, i, b->vimg, d)) hammer(s, k);
        b->vimg = (cg_s16)d; b->vao += 2; b->tail--;
    }
    for (;;) {
        int i = b->ao >> 1, d;
        if (i >= b->nseq || rdw(b->seq, i) == -1) { b->ao = 0; if (b->nseq == 0) return; continue; }
        d = rdw(b->seq, i);
        if (d == -3) return;
        if (d == 13 && b->img >= 14 && b->img <= 18 && !b->more) {   /* the end of the hammering: the sound's tail starts */
            b->more = 1; b->tail = HAMMER_TAIL; b->vao = (cg_s16)(b->ao - 2 * HAMMER_TAIL); b->vimg = b->img;
            reveal_rest(s, k);
        }
        if (strike(b, i, b->img, d)) hit(s, k);
        b->img = (cg_s16)d; b->ao += 2;
        return;
    }
}

void cg_intro2_reset(CgIntro2 *s)
{
    int k;
    s->phase = CG_I2_BOOT; s->pf = 0; s->counter = 0;
    for (k = 0; k < CG_I2_TILES; k++) s->tile_t[k] = 0;
    for (k = 0; k < 3; k++) s->tiles_done[k] = s->strikes_done[k] = 0;
    s->nchip = 0; s->ntile_new = 0; s->rng = 12345;
    two_build(s); s->two_shown = 0; s->two_from = 0;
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

int cg_intro2_take_sounds(CgIntro2 *s, CgSound *out, int max)
{
    int n = s->nsnd < max ? s->nsnd : max, i;
    for (i = 0; i < n; i++) out[i] = s->snd[i];
    s->nsnd = 0;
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
    if (c > I2_END || (c > WALK_START && s->nlist >= 2 && (s->list[1].img < 0 || s->list[1].x >= WALK_GONE))) {
        start_fade(s);   /* Herby 5 (list[1] from WALK_START on) has jumped off the screen */
        return;
    }
    d0 = b4->x + 4;   /* Liane: the vine follows bob 4 before it moves */
    if (d0 == 378) d0 -= 20;
    d0 -= 246;
    s->vine_on = 1; s->vine_col = (cg_s16)(d0 - 129); s->vine_stop = (cg_s16)(b4->y + 59 > 160 ? 160 : b4->y + 59);
    if (b4->x == 378) b4->img = 24;
    chips_step(s);
    if (c >= CG_I2_TWO_START && s->two_shown < s->two_n) two_step(s);
    s->nsnap = s->nlist;   /* the snapshot: the images as drawn, then the animation step */
    for (k = 0; k < s->nlist; k++) { s->snap[k].x = s->list[k].x; s->snap[k].y = s->list[k].y; s->snap[k].img = s->list[k].img; }
    for (k = 0; k < s->nlist; k++) anim_bob(s, &s->list[k], k);
    for (k = 0; k < s->nlist; k++) move_bob(&s->list[k]);
    if (c >= 900) print_tick(s);
    s->counter++;
    if (s->counter == TARZAN_START) { s->list[0] = s->bob4; s->nlist = 1; s->bob4_in_list = 1; }
    if (s->counter == WALK_START && s->nlist < 3) {   /* Herby 5 after Tarzan (list[0], gone by then) */
        CgI2Bob *w = &s->list[s->nlist];
        mk_bob(s, w, 5, 0, 0, 0);
        if (w->nseq > 0 && w->nmv > 1) { w->x = rdw(w->mv, 0); w->y = rdw(w->mv, 1); w->pi = 2; s->nlist++; }
    }
    if (s->counter == 466) music(s, CG_I2_PLAY, 0);
    if (s->counter == 1051) music(s, CG_I2_PLAY, 1);
}

void cg_intro2_step(CgIntro2 *s)
{
    s->ntile_new = 0; s->scrolled = 0; s->letter = 0; s->two_from = s->two_shown;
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
        /* v2: song B (from counter 1051) plays on into the menu, no volume fade; an earlier end stops song A */
        if (++s->pf >= CG_I2_FADE_OUT) {
            s->phase = CG_I2_DONE;
            if (s->counter < 1051) music(s, CG_I2_STOP, 0);
        }
        break;
    }
    }
}
