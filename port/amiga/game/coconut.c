/* New Amiga version: the coconut game (CCNut / CCNInt of game.s, 1987 Christian Haller, graphics Orlando), logic of
 * port/rust/crack-core/src/coconut.rs function by function: Herby Stone catches falling coconuts for 1583 frames.
 *
 * Display as copperlCCN: 320 x 256 lores, 5 planes of 10880 bytes (256 rows + 16 rows for the bobs below the
 * bottom), DIW $2881..$28c1, DDF $38..$d0; colours 28..31 cycle (the waterfall). Sprites 2/3 (colour 21) = the time
 * as a scrolling digit strip at x 11 / 23, sprites 4/5 (colour 25) = the coconut counter at x 211 / 223, all at
 * y 8; as in the original copper list colours 21 / 25 are $fff and 27 $00c from line $10, 21 / 25 the palette
 * values ($666 / $ddd) from line $40.
 * Bobs (DrawBobs2): blitter cookie cut, A = mask, B = image, both shifted by x & 15, no extra word (the last x & 15
 * columns are cut off, x beyond the row runs into the next one). Double-buffered; each page restores its bob areas
 * from the background (the original saved the background under each bob).
 *
 * Memory: the game's screen and data block are reused (the game loads its block again afterwards, as game.s
 * reloaded its data after the coconut game): pages $20000 / $2D500, block $3AA00 (CCN_DISK).
 * Input: mouse (only the direction per frame counts, left button = jump), cursor left / right, cursor up or Space =
 * jump. Not in the original (as the other ports): Esc ends the game (0 coconuts), P pauses. */
#include "hw.h"
#include "gamedata.h"

#define CPL 10880                    /* plane stride */
#define CPAGE_BYTES (5 * CPL)
#define CPAGE0 ((cg_u8 *)0x20000)
#define CPAGE1 ((cg_u8 *)0x2d500)
#define CDATA ((cg_u8 *)0x3aa00)     /* the block (ccn.bin), up to about $6A000 */
#define CWORK 298                    /* after the display (DIW ends at line 296) */
#define TIMEOUT 1583                 /* Timer: StopCnt */
#define END_WAIT 40                  /* the last picture stays */

static const cg_u8 *cd[CD_COUNT];
#define CW(i) ((const cg_s16 *)cd[i])

typedef struct { int x, y, img; } Pos;
static struct {
    Pos h, w, n;                     /* Bob12 Herby, Bob22 snake, Bob32 coconut */
    int w_ac, w_ai, w_mi, w_rem, w_bits;
    int anim_counter, wait_counter, wait_lock, jump_lock, hupf_off, x_off, nut_counter, timer, stop_cnt, end_wait;
    int done, quit, paused, nut22, y1, y2, flag1, cyc_cnt;
    int dx, btn, key_l, key_r, key_j;
    cg_u16 spr2[16], spr3[16], cnt1[16], cnt2[16];
    cg_u16 colbuf[32];
    cg_u32 seed;
} cc;

/* what a page shows: the bob places of its last drawing (restored before the next one), sprite lines, colours */
typedef struct { Pos b[3]; cg_u16 spr[4][16]; cg_u16 col[32]; } Snap;
static Snap snap[2];
static int drawn[2];                 /* the page has bobs to restore */

static cg_u16 ccop[200];
static cg_u16 *cbpl[5], *ccol[32];
static cg_u16 cspr[4][2 + 2 * 16 + 2];   /* sprites 2..5: control words, 16 lines (data, 0), end */
static const cg_u8 SPR_H[4] = {0x46, 0x4c, 170, 176};   /* CCNspr2, CCNspr3, CNTSpr2, CNTSpr1 */

/* ---------------------------------------------------------------- logic (coconut.rs) */
static int cc_rnd(void)
{
    cc.seed = cc.seed * 1664525u + 1013904223u;
    return (int)(cc.seed >> 24);
}
static cg_u16 cc_dw(int i) { return ((const cg_u16 *)cd[CD_DIGITS])[i]; }   /* CCNDigits: 256 lines x 1 word */

static void cc_bls(cg_u16 *a, int d) { int i; for (i = 0; i < 16; i++) a[i] = cc_dw(16 + 16 * d + i); }
static void cc_dospr(cg_u16 *a, cg_u16 line)   /* one line down, the new line from the strip, line 14 cleared */
{
    int i;
    for (i = 15; i > 0; i--) a[i] = a[i - 1];
    a[0] = line;
    a[14] = 0;
}

static void cc_do_the_sprite(void)
{
    if (cc.nut_counter != cc.nut22) {
        int t = 0, u = cc.nut_counter;
        cc.nut22 = cc.nut_counter;
        while (u >= 10) { u -= 10; t++; }   /* no division on the 68000 without the runtime */
        while (t >= 10) t -= 10;
        cc_bls(cc.cnt1, u);
        cc_bls(cc.cnt2, t);
    }
    if (--cc.y1 == 16) { cc.y1 = 176; cc.flag1 = 1; }
    cc_dospr(cc.spr3, cc_dw(cc.y1));   /* units of the timer: one line per frame */
    if (cc.flag1) {   /* tens: scroll for 16 frames after every wrap of the units */
        if (--cc.y2 == 16) cc.y2 = 176;
        if (++cc.flag1 == 17) cc.flag1 = 0;
        cc_dospr(cc.spr2, cc_dw(cc.y2));
    }
}

static void cc_fang(void) { cc.n.y = 0; cc.n.img = 34; }   /* the coconut gone (image 34 = nothing) */

static void cc_logic(void)
{
    int right = cc.dx > 0 || cc.key_r, left = cc.dx < 0 || cc.key_l, fire = cc.btn || cc.key_j, move = 1;
    Pos *h = &cc.h;
    cc.dx = 0;
    if (cc.wait_lock) {   /* caught: everything stands still for 5 frames */
        if (--cc.wait_lock == 0) cc_fang();
        return;
    }
    if (cc.jump_lock) {   /* jump: HupfTab2 (x offset, y), the image advances every 7th frame */
        const cg_s16 *t = CW(CD_HUPF);
        int d1 = t[cc.hupf_off];
        move = 0;
        if (d1 != -1) {
            int x = (h->img > 22 ? d1 : 5 - d1) + cc.x_off;   /* the left jump mirrors the x offset */
            if (x >= 200) x = 210;
            if (x < 10) x = 5;
            h->x = x;
            h->y = t[cc.hupf_off + 1] + 37;
            cc.hupf_off += 2;
        }
        if (++cc.anim_counter == 7) {
            cc.anim_counter = 0;
            if (++h->img == 26 || h->img == 23) {   /* EndJump / EndJump2 */
                cc.jump_lock = 0; cc.hupf_off = 0; move = 1;
                if (h->img == 26) { h->img = 19; cc.anim_counter = 3; }
                else h->img = 0;
            }
        }
    }
    if (move) {
        int d1 = h->img;
        if (right) {
            if (h->x <= 210) h->x += 2;
            if (d1 <= 9) { h->x += 38; d1 = 10; }   /* turn from left to right: sprite offset */
            else if (++cc.anim_counter == 4) { cc.anim_counter = 0; if (++d1 == 20) d1 = 10; }
        }
        if (left) {
            if (h->x >= 3) h->x -= 2;
            if (++cc.anim_counter == 4) {
                cc.anim_counter = 0;
                if (d1 >= 10) { h->x -= 38; if (h->x < 0) h->x = 0; }
                if (++d1 >= 10) d1 = 0;
            }
        }
        h->img = d1;
        if (fire) { cc.x_off = h->x; h->img = h->img >= 10 ? 23 : 20; cc.jump_lock = 1; }   /* jump right / left */
    }
    /* the coconut */
    if (cc.n.img == 34) {
        if (++cc.wait_counter != 50) return;
        cc.wait_counter = 0;
    }
    if (cc.n.y == 0) { cc.n.x = cc_rnd() + 20; cc.n.img = 33; }   /* TakeNewX */
    if (!cc.jump_lock) {   /* caught only while Herby is on the ground */
        int y0 = cc.h.y + 20, x0 = cc.h.x + 5 + (cc.h.img >= 10 ? 50 : 0);
        if (cc.n.y >= y0 && cc.n.y <= y0 + 10 && cc.n.x >= x0 && cc.n.x <= x0 + 33) {
            cc.nut_counter++;
            cc.wait_lock = 5;
            return;   /* (the SoundFX code is commented out in game.s) */
        }
    }
    cc.n.y += 2 + (cc.nut_counter >= 4) + (cc.nut_counter >= 10) + (cc.nut_counter >= 15);
    if (cc.n.y >= 256) cc_fang();   /* missed */
}

/* the rest of DrawBobs2: snake animation and movement (after drawing) */
static void cc_worm_step(void)
{
    const cg_s16 *an = CW(CD_ANIM), *mv = CW(CD_MOVE);
    if (++cc.w_ac == 8) {
        cc.w_ac = 0;
        if (an[cc.w_ai] == -1) cc.w_ai = 0;
        cc.w.img = an[cc.w_ai++];
    }
    if (cc.w_rem == 0) {
        int c = mv[cc.w_mi];
        if (c == -1) { cc.w_mi = 0; return; }
        cc.w_rem = c;
        cc.w_bits = mv[cc.w_mi + 1];
        cc.w_mi += 2;
    }
    cc.w_rem--;
    cc.w.x += (cc.w_bits & 1) - ((cc.w_bits >> 1) & 1);
    cc.w.y += ((cc.w_bits >> 2) & 1) - ((cc.w_bits >> 3) & 1);
}

static void cc_cycle(void)   /* Cycle: the water colours 28..31, every 5th frame */
{
    if (++cc.cyc_cnt == 5) {
        cg_u16 c = cc.colbuf[31];
        cc.cyc_cnt = 0;
        cc.colbuf[31] = cc.colbuf[30]; cc.colbuf[30] = cc.colbuf[29]; cc.colbuf[29] = cc.colbuf[28]; cc.colbuf[28] = c;
    }
}

static Snap cur;   /* the picture of the last step: drawn before the snake and the colours move on */
static void cc_take_snap(void)
{
    int i;
    cur.b[0] = cc.h; cur.b[1] = cc.w; cur.b[2] = cc.n;
    for (i = 0; i < 16; i++) { cur.spr[0][i] = cc.spr2[i]; cur.spr[1][i] = cc.spr3[i]; cur.spr[2][i] = cc.cnt2[i]; cur.spr[3][i] = cc.cnt1[i]; }
    for (i = 0; i < 32; i++) cur.col[i] = cc.colbuf[i];
}

/* one 50 Hz frame (one CCNInt call) */
static void cc_step(void)
{
    if (cc.done || cc.paused) return;
    if (cc.stop_cnt) { cc.done = ++cc.end_wait >= END_WAIT; return; }
    cc_do_the_sprite();
    cc.stop_cnt = ++cc.timer == TIMEOUT;
    cc_logic();
    cc_take_snap();
    cc_worm_step();
    cc_cycle();
}

static void cc_init(cg_u32 seed)
{
    int i;
    const cg_u16 *pal = (const cg_u16 *)cd[CD_PAL];
    for (i = 0; i < (int)sizeof(cc); i++) ((cg_u8 *)&cc)[i] = 0;
    cc.seed = seed;
    cc.h.y = 123;
    cc.w.y = 150; cc.w.img = 29;
    cc.n.img = 33;
    cc.nut22 = 23; cc.y1 = 160; cc.y2 = 160;
    for (i = 0; i < 16; i++) { cc.spr2[i] = cc_dw(cc.y2 + i); cc.spr3[i] = cc_dw(cc.y1 + i); }   /* WSpr */
    for (i = 0; i < 32; i++) cc.colbuf[i] = pal[i];
    cc_take_snap();
}

/* ---------------------------------------------------------------- drawing */
static const struct { int data, nw, h, fbytes; } BOB[3] = {
    {CD_HERBY, 7, 57, 6 * 14 * 57}, {CD_WORM, 5, 28, 6 * 10 * 28}, {CD_NUT, 2, 16, 6 * 4 * 16}};
static const int BOB_IMG0[3] = {0, 26, 33};

static cg_u8 *cc_at(cg_u8 *pg, int x, int y) { return pg + y * 40 + ((x >> 3) & ~1); }

static void cc_restore(cg_u8 *pg, int k, int x, int y)   /* the bob's area from the background (A -> D) */
{
    int p, nw = BOB[k].nw;
    cg_u32 o = (cg_u32)(cc_at(pg, x, y) - pg);
    const cg_u8 *s = cd[CD_BG] + o;
    cg_u8 *d = pg + o;
    bwait();
    REG(BLTCON0) = 0x09f0; REG(BLTCON1) = 0; REG(BLTAFWM) = 0xffff; REG(BLTALWM) = 0xffff;
    REG(BLTAMOD) = (cg_u16)(40 - 2 * nw); REG(BLTDMOD) = (cg_u16)(40 - 2 * nw);
    for (p = 0; p < 5; p++, s += CPL, d += CPL) {
        if (p) bwait();
        bptr(BLTAPTH, s); bptr(BLTDPTH, d);
        REG(BLTSIZE) = (cg_u16)((BOB[k].h << 6) | nw);
    }
}

static void cc_bob(cg_u8 *pg, int k, int img, int x, int y)   /* DrawBobs2: cookie cut ($fca) */
{
    int p, nw = BOB[k].nw, s = x & 15, pl = 2 * nw * BOB[k].h;
    const cg_u8 *b = cd[BOB[k].data] + (img - BOB_IMG0[k]) * BOB[k].fbytes, *m = b + 5 * pl;
    cg_u8 *d = cc_at(pg, x, y);
    bwait();
    REG(BLTCON0) = (cg_u16)((s << 12) | 0x0fca); REG(BLTCON1) = (cg_u16)(s << 12);
    REG(BLTAFWM) = 0xffff; REG(BLTALWM) = 0xffff;
    REG(BLTAMOD) = 0; REG(BLTBMOD) = 0; REG(BLTCMOD) = (cg_u16)(40 - 2 * nw); REG(BLTDMOD) = (cg_u16)(40 - 2 * nw);
    for (p = 0; p < 5; p++, b += pl, d += CPL) {
        if (p) bwait();
        bptr(BLTAPTH, m); bptr(BLTBPTH, b); bptr(BLTCPTH, d); bptr(BLTDPTH, d);
        REG(BLTSIZE) = (cg_u16)((BOB[k].h << 6) | nw);
    }
}

static cg_u8 *cpage[2];

static void cc_draw_page(int k)
{
    cg_u8 *pg = cpage[k];
    Snap *s = &snap[k];
    int i;
    if (drawn[k]) for (i = 0; i < 3; i++) cc_restore(pg, i, s->b[i].x, s->b[i].y);
    *s = cur;
    for (i = 0; i < 3; i++)   /* list order: Herby, snake, coconut */
        if (!(i == 2 && s->b[2].img == 34)) cc_bob(pg, i, s->b[i].img, s->b[i].x, s->b[i].y);
    drawn[k] = 1;
}

static void cc_build_copper(void)
{
    cg_u16 *p = ccop;
    int i;
    for (i = 0; i < 8; i++) {
        cg_u32 a = (cg_u32)(i >= 2 && i <= 5 ? cspr[i - 2] : spr_null);
        p = cmove(p, SPR0PTH + 4 * i, (cg_u16)(a >> 16)); p = cmove(p, SPR0PTH + 4 * i + 2, (cg_u16)a);
    }
    for (i = 0; i < 5; i++) { cbpl[i] = p + 1; p = cmove(p, BPL1PTH + 4 * i, 0); p = cmove(p, BPL1PTH + 4 * i + 2, 0); }
    p = cmove(p, DIWSTRT, 0x2881); p = cmove(p, DIWSTOP, 0x28c1); p = cmove(p, DDFSTRT, 0x38); p = cmove(p, DDFSTOP, 0xd0);
    p = cmove(p, BPLCON2, 0x24); p = cmove(p, BPLCON1, 0); p = cmove(p, BPL1MOD, 0); p = cmove(p, BPL2MOD, 0);
    for (i = 0; i < 32; i++) { ccol[i] = p + 1; p = cmove(p, COLOR00 + 2 * i, 0); }   /* SetCol (ColorBuffer2) */
    p = cmove(p, BPLCON0, 0x5200);
    p[0] = 0x1001; p[1] = 0xfffe; p += 2;            /* Color3 of copperlCCN */
    p = cmove(p, COLOR00 + 2 * 21, 0xfff); p = cmove(p, COLOR00 + 2 * 25, 0xfff); p = cmove(p, COLOR00 + 2 * 27, 0x00c);
    p[0] = 0x4021; p[1] = 0xfffe; p += 2;
    p = cmove(p, COLOR00 + 2 * 21, 0x666); p = cmove(p, COLOR00 + 2 * 25, 0xddd);
    COP_END(p, ccop, 200);
    for (i = 0; i < 4; i++) {   /* VSTART $30 (y 8), 16 lines */
        cg_u16 *s = cspr[i];
        int r;
        spr_pos(s, 0x30, SPR_H[i], 16);
        for (r = 0; r < 16; r++) { s[2 + 2 * r] = 0; s[3 + 2 * r] = 0; }
        s[34] = 0; s[35] = 0;
    }
}

static void cc_show(int k)   /* page k with its sprite lines and colours (after the display) */
{
    const Snap *s = &snap[k];
    cg_u32 a = (cg_u32)cpage[k];
    int i, r;
    for (i = 0; i < 5; i++, a += CPL) { cbpl[i][0] = (cg_u16)(a >> 16); cbpl[i][2] = (cg_u16)a; }
    for (i = 0; i < 4; i++) for (r = 0; r < 16; r++) cspr[i][2 + 2 * r] = s->spr[i][r];
    for (i = 0; i < 32; i++) *ccol[i] = s->col[i];
}

static void cc_copy_bg(cg_u8 *pg)   /* the whole background into a page */
{
    int p;
    for (p = 0; p < 5; p++) {
        bwait();
        REG(BLTCON0) = 0x09f0; REG(BLTCON1) = 0; REG(BLTAFWM) = 0xffff; REG(BLTALWM) = 0xffff;
        REG(BLTAMOD) = 0; REG(BLTDMOD) = 0;
        bptr(BLTAPTH, cd[CD_BG] + p * CPL); bptr(BLTDPTH, pg + p * CPL);
        REG(BLTSIZE) = (cg_u16)((272 << 6) | 20);
    }
    bwait();
}

/* ---------------------------------------------------------------- the screen */
int coconut_run(cg_u32 seed)
{
    int back = 0, lmb, oldx, k;
    music_gone();   /* the pages cover the music player */
    if (load_block(CDATA, CCN_DISK, cd, CD_COUNT)) halt(0xf00);
    cpage[0] = CPAGE0; cpage[1] = CPAGE1;
    cc_init(seed);
    cc_copy_bg(cpage[0]); cc_copy_bg(cpage[1]);
    drawn[0] = drawn[1] = 0;
    snap[0] = cur; snap[1] = cur;
    cc_build_copper();
    cc_show(0);
    wait_line(CWORK);
    set_copper(ccop);
    lmb = mouse_left();
    oldx = REG(JOY0DAT) & 0xff;
    wait_frame(CWORK);
    while (!cc.done && !cc.quit) {
        int n, x, l;
        n = wait_frame(CWORK);   /* frames since the last pass (catch up after an overrun) */
        bwait();
        cc_show(back);
        back ^= 1;
#ifdef CCNTEST   /* port/amiga/test/test_coconut.py: request n at $120, the test answers n at $114, input at $124
                    (vbcc folds a read of a byte the program has just written: the program never writes $114) */
        {   static cg_u32 req;
            *(volatile cg_u32 *)0x10c = (cg_u32)&cc;
            *(volatile cg_u32 *)0x120 = ++req;
            while (*(volatile cg_u32 *)0x114 != req) (void)line(); }
        cc.key_r = *(volatile cg_u8 *)0x124; cc.key_l = *(volatile cg_u8 *)0x125; cc.key_j = *(volatile cg_u8 *)0x126;
        cc.dx = *(volatile signed char *)0x127;
#else
        while ((k = read_key()) >= 0) {
            int dn = !(k & 0x80);
            switch (k & 0x7f) {
            case 0x4f: cc.key_l = dn; break;                 /* cursor left */
            case 0x4e: cc.key_r = dn; break;                 /* cursor right */
            case 0x4c: case 0x40: cc.key_j = dn; break;      /* cursor up / Space: jump */
            case 0x45: if (dn) cc.quit = 1; break;           /* Esc */
            case 0x19: if (dn) cc.paused = !cc.paused; break;   /* P */
            }
        }
        x = REG(JOY0DAT) & 0xff;
        {   int d = (x - oldx) & 0xff; if (d >= 128) d -= 256; oldx = x; cc.dx = d; }   /* AskMouse: the direction */
        l = mouse_left();
        if (cc.paused && l && !lmb) cc.paused = 0;   /* a click ends the pause */
        cc.btn = l;
        lmb = l;
#endif
        cc_step();
        while (--n > 0 && !cc.done) cc_step();
        cc_draw_page(back);
#ifdef PROFILE   /* emulator test: the state per frame */
        *(volatile cg_u32 *)0x100 += 1; *(volatile cg_u32 *)0x104 = (cg_u32)cc.timer; *(volatile cg_u32 *)0x108 = (cg_u32)cc.nut_counter;
#endif
    }
    bwait();
    return cc.quit ? 0 : cc.nut_counter;
}
