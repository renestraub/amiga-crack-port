/* New Amiga version: the coconut game (CCNut / CCNInt of game.s, 1987 Christian Haller, graphics Orlando): Herby Stone
 * catches falling coconuts for 1583 frames. The state and rules are the C core's (port/core/cg_coconut.c, shared with
 * the desktop, iOS and web apps); this file feeds the input and draws.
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
#include "cg_coconut.h"

#define CPL 10880                    /* plane stride */
#define CPAGE_BYTES (5 * CPL)
#define CPAGE0 ((cg_u8 *)0x24000)
#define CPAGE1 ((cg_u8 *)0x31500)
#define CDATA ((cg_u8 *)0x3ea00)     /* the block (ccn.bin), up to $6D798 */
#define CWORK 298                    /* after the display (DIW ends at line 296) */
#define TIMEOUT 1583                 /* Timer: StopCnt */
#define END_WAIT 40                  /* the last picture stays */

static const cg_u8 *cd[CD_COUNT];
#define CW(i) ((const cg_s16 *)cd[i])

static CgCoconut cc;                 /* the state (C core) */

/* what a page shows: the bob places of its last drawing (restored before the next one), sprite lines, colours */
typedef CgCcnSnap Snap;
static Snap snap[2];
static int drawn[2];                 /* the page has bobs to restore */

static cg_u16 ccop[200];
static cg_u16 *cbpl[5], *ccol[32];
static cg_u16 cspr[4][2 + 2 * 16 + 2];   /* sprites 2..5: control words, 16 lines (data, 0), end */
static const cg_u8 SPR_H[4] = {0x46, 0x4c, 170, 176};   /* CCNspr2, CCNspr3, CNTSpr2, CNTSpr1 */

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
    *s = cc.cur;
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
    cg_coconut_init(&cc, cd[CD_HUPF], cd[CD_ANIM], cd[CD_MOVE], cd[CD_PAL], cd[CD_DIGITS], seed);
    cc_copy_bg(cpage[0]); cc_copy_bg(cpage[1]);
    drawn[0] = drawn[1] = 0;
    snap[0] = cc.cur; snap[1] = cc.cur;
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
            *(volatile cg_s32 *)0x130 = cc.h.x; *(volatile cg_s32 *)0x134 = cc.h.img;   /* for the test: Herby, the coconut, */
            *(volatile cg_s32 *)0x138 = cc.n.x; *(volatile cg_s32 *)0x13c = cc.n.img;   /* the count */
            *(volatile cg_s32 *)0x140 = cc.nut_counter;
            *(volatile cg_u32 *)0x120 = ++req;
            while (*(volatile cg_u32 *)0x114 != req) (void)line(); }
        cg_coconut_key(&cc, CG_CK_RIGHT, *(volatile cg_u8 *)0x124); cg_coconut_key(&cc, CG_CK_LEFT, *(volatile cg_u8 *)0x125);
        cg_coconut_key(&cc, CG_CK_JUMP, *(volatile cg_u8 *)0x126);
        cg_coconut_mouse(&cc, *(volatile signed char *)0x127);
#else
        while ((k = read_key()) >= 0) {
            int dn = !(k & 0x80);
            switch (k & 0x7f) {
            case 0x4f: cg_coconut_key(&cc, CG_CK_LEFT, dn); break;          /* cursor left */
            case 0x4e: cg_coconut_key(&cc, CG_CK_RIGHT, dn); break;         /* cursor right */
            case 0x4c: case 0x40: cg_coconut_key(&cc, CG_CK_JUMP, dn); break;   /* cursor up / Space: jump */
            case 0x45: if (dn) cg_coconut_quit(&cc); break;                 /* Esc */
            case 0x19: if (dn) cg_coconut_toggle_pause(&cc); break;         /* P */
            }
        }
        x = REG(JOY0DAT) & 0xff;
        {   int d = (x - oldx) & 0xff; if (d >= 128) d -= 256; oldx = x; cg_coconut_mouse(&cc, d); }   /* AskMouse */
        l = mouse_left();
        if (l != lmb) cg_coconut_button(&cc, l);   /* press: jump (or the end of a pause), release */
        lmb = l;
#endif
        cg_coconut_step(&cc);
        while (--n > 0 && !cc.done) cg_coconut_step(&cc);
        cc_draw_page(back);
#ifdef PROFILE   /* emulator test: the state per frame */
        *(volatile cg_u32 *)0x100 += 1; *(volatile cg_u32 *)0x104 = (cg_u32)cc.timer; *(volatile cg_u32 *)0x108 = (cg_u32)cc.nut_counter;
#endif
    }
    bwait();
    return cc.quit ? 0 : cc.nut_counter;
}
