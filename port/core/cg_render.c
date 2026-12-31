/* Software renderer of the game screen: see cg_render.h. Port of build_layer, compose and render of
 * the former Rust port/rust/crack-core/src/game.rs (same names and order); the drawing helpers of the same file in between.
 * v2 (branch v2, not in the original): the ball(s) are bobs with a shadow (draw_ball_at, draw_ball_shadow). */
#include "cg_render.h"

#if !CG_VIEW
#error "cg_render needs the core's view (CG_VIEW 1)"
#endif

#define W CG_W
#define H CG_H
enum { S_FRAME, S_BACKPIC, S_PAL, S_INIT, S_EVENTS, S_CYCLE, S_TILES, S_FLASH, S_DROPS, S_PADDLE, S_ICON, S_EXPL, S_BONUS,
       S_HOLE, S_FONT, S_PADMAG };
/* v2 (René 2026-12-11): the ball's colours, shaded with light from the top left, in colours that are the same in every
 * level and not changed by the copper (the original's sprite colours 17 / 18 were mid-greys, hard to see): cg_ball_col
 * of cg_game.c, one table per shape (v2 ball dent, René 2026-12-31: the round ball and four with a flat side); the
 * Amiga draws the same table (game.c ball_build). */

static cg_u32 rd32(const cg_u8 *p) { return (cg_u32)p[0] << 24 | (cg_u32)p[1] << 16 | (cg_u32)p[2] << 8 | p[3]; }
static cg_s32 rdu16(const cg_u8 *p) { return (p[0] << 8) | p[1]; }
static cg_s32 rd16(const cg_u8 *p) { return (cg_s16)((p[0] << 8) | p[1]); }
static cg_s32 mini(cg_s32 a, cg_s32 b) { return a < b ? a : b; }
static cg_s32 maxi(cg_s32 a, cg_s32 b) { return a > b ? a : b; }

/* ---- enemy data (enemy.bin, as cg_game.c) */
static const cg_u8 *etype(const CgGame *g, cg_s32 t) { return g->a->enemy + 2 + 32 + 128 + 20 * t; }

int cg_render_init(CgRender *r, const cg_u8 *gfx, cg_u32 len)
{
    cg_u32 i, n;
    const cg_u8 *ev;
    unsigned char *p = (unsigned char *)r;
    for (i = 0; i < sizeof(*r); i++) p[i] = 0;
    if (len < 8 || gfx[0] != 'C' || gfx[1] != 'G' || gfx[2] != 'F' || gfx[3] != 'X' || rdu16(gfx + 4) != 1) return 0;
    n = (cg_u32)rdu16(gfx + 6);
    if (n < 16 || len < 8 + 4 * n) return 0;
    for (i = 0; i < 16; i++) {
        cg_u32 o = rd32(gfx + 8 + 4 * i);
        if (o >= len) return 0;
        r->sec[i] = gfx + o;
    }
    r->font_len = rd32(gfx + 8 + 4 * S_PADMAG) - rd32(gfx + 8 + 4 * S_FONT);   /* the font: up to the next section */
    /* the colour cycling registers before the first ColorCycle1: the values of the tagged copper events */
    ev = r->sec[S_EVENTS];
    n = (cg_u32)rdu16(ev);
    for (i = 0; i < n; i++) {
        const cg_u8 *e = ev + 2 + 8 * i;
        cg_s32 t = e[3], k = e[4], v = rdu16(e + 6);
        if (t == 1 && k < 16) { r->c1init[k] = (cg_s16)v; if (k + 1 > r->n1) r->n1 = (cg_s16)(k + 1); }
        if (t == 2 && k < 32) { r->c2init[k] = (cg_s16)v; if (k + 1 > r->n2) r->n2 = (cg_s16)(k + 1); }
    }
    r->base_level = r->base_pic = -1;
    return 1;
}

static cg_u8 font_row(const CgRender *r, int ch, int row)
{
    cg_u32 o = (cg_u32)(maxi(ch - 32, 0) * 10 + row);
    return o < r->font_len ? r->sec[S_FONT][o] : 0;
}

/* ---------------------------------------------------------------- the background (load_level) */
static void build_base(CgRender *r, int level_no, int pic_no)
{
    const cg_u8 *pic = r->sec[S_BACKPIC] + (pic_no - 1) * 194 * 208;
    int x, y, n, row, c;
    char s[2];
    for (x = 0; x < W * H; x++) r->base[x] = r->sec[S_FRAME][x];
    for (y = 0; y < 194; y++)
        for (x = 0; x < 208; x++) r->base[(6 + y) * W + 16 + x] = pic[y * 208 + x];   /* CopyPic */
    s[0] = (char)('0' + level_no % 100 / 10); s[1] = (char)('0' + level_no % 10);
    for (n = 0; n < 2; n++)
        for (row = 0; row < 10; row++) {
            cg_u8 b = font_row(r, s[n], row);
            for (c = 0; c < 8; c++) r->base[(92 + row) * W + (30 + n) * 8 + c] = (b >> (7 - c)) & 1 ? 31 : 0;
        }
    r->base_level = (cg_s16)level_no; r->base_pic = (cg_s16)pic_no;
    r->layer_ok = 0;
}

/* ---------------------------------------------------------------- drawing */
/* v2 (René 2026-12-11): bricks and paddle cast their shadow SHADOW_D pixels down right, as the balls and the life icons
 * (original: bricks 4 by ShadowAll, paddle 3 from the Back sheet's shadow shape): the shape shifted, not on itself */
enum { SHADOW_D = 2 };

/* v2 item 39: what the rubble changes in the brick layer: k = 0..10 the columns' states, 11 the row */
static cg_u8 rub_key(const CgView *v, int k) { return (cg_u8)(!v->rub.on ? 0xff : k < 11 ? v->rub.st[k] : v->rub.row); }

static void build_layer(CgRender *r, const CgView *v)
{
    int i, rr, c, y, x;
    const cg_u8 *t7 = r->sec[S_TILES] + 7 * 128, *t11 = r->sec[S_TILES] + 11 * 128;
    for (i = 0; i < W * H; i++) r->layer[i] = r->base[i];
    for (rr = 0; rr < 16; rr++)
        for (c = 0; c < 11; c++) {
            int tt = v->z[rr * 11 + c] & 31, fk = v->fkeep[rr * 11 + c];
            const cg_u8 *tile;
            if (tt == 0) {   /* v2: a destroyed brick fading out: its tile, the kept pixels by the dither mask */
                int fd = v->fade[rr * 11 + c], sh = (rr * 11 + c) & 7;
                if (!fd) continue;
                tile = r->sec[S_TILES] + v->fade_t[rr * 11 + c] * 128;
                for (y = 0; y < 8; y++)
                    for (x = 0; x < 16; x++)
                        if ((cg_fade_mask[((fd + 1) >> 1) - 1][(y + sh) & 7] >> (15 - x)) & 1) r->layer[(7 + rr * 8 + y) * W + 32 + c * 16 + x] = tile[y * 16 + x];
                continue;
            }
            if (v->rub.on && rr == v->rub.row && v->rub.st[c] != CG_RUB_GONE) {
                /* v2 item 39: as it was, white (colour 1, without the light edge), then cracked: colour 0 where crack tile 11 differs from 7 */
                int st = v->rub.st[c];
                tile = r->sec[S_TILES] + v->rub.tile[c] * 128;
                for (y = 0; y < 8; y++)
                    for (x = 0; x < 16; x++) {
                        int k = y * 16 + x;
                        r->layer[(7 + rr * 8 + y) * W + 32 + c * 16 + x] = st == CG_RUB_WHITE ? (x && y ? 1 : tile[k]) : st == CG_RUB_CRACK && t7[k] != t11[k] ? 0 : tile[k];
                    }
                continue;
            }
            if (CG_IS_BONUS(tt)) {   /* v2: the bonus symbol, fk = the step of the glint over it (white) */
                tile = r->sec[S_TILES] + (tt + CG_BONUS_TILE) * 128;
                for (y = 0; y < 8; y++)
                    for (x = 0; x < 16; x++)
                        r->layer[(7 + rr * 8 + y) * W + 32 + c * 16 + x] = (cg_glint_mask[fk][y] >> (15 - x)) & 1 ? 1 : tile[y * 16 + x];
                continue;
            }
            if (tt == 7) {   /* v2: the grey brick, its crack tile (fade_t), fk = the step of its hit flash (white) */
                tile = r->sec[S_TILES] + v->fade_t[rr * 11 + c] * 128;
                for (y = 0; y < 8; y++)
                    for (x = 0; x < 16; x++)
                        r->layer[(7 + rr * 8 + y) * W + 32 + c * 16 + x] = (cg_hit_mask[fk][y] >> (15 - x)) & 1 ? 1 : tile[y * 16 + x];
                continue;
            }
            if (tt > 8) tt = 9;
            if (fk) tile = fk >= 150 ? r->sec[S_FLASH] + (7 + fk - 150) * 128 : r->sec[S_FLASH] + (fk - 2) * 128;
            else tile = r->sec[S_TILES] + tt * 128;
            for (y = 0; y < 8; y++)
                for (x = 0; x < 16; x++) r->layer[(7 + rr * 8 + y) * W + 32 + c * 16 + x] = tile[y * 16 + x];
        }
    /* the brick shadows: nothing right of x 207, not on bricks. v2 (René 2026-12-21): all 16 brick rows cast one (the
     * original's ShadowAll only rows 0..13, so the low bricks of many levels had none); row 15's falls on y 135..136 */
    for (rr = 0; rr < 16; rr++)
        for (c = 0; c < 11; c++) {
            if (!v->z[rr * 11 + c] && !v->fade[rr * 11 + c]) continue;
            for (y = 0; y < 8; y++)
                for (x = 0; x < 16; x++) {
                    int px = 32 + c * 16 + x + SHADOW_D, py = 7 + rr * 8 + y + SHADOW_D, cr = (py - 7) >> 3;
                    if (px >= 208 || (cr < 16 && (v->z[cr * 11 + ((px - 32) >> 4)] || v->fade[cr * 11 + ((px - 32) >> 4)]))) continue;
                    r->layer[py * W + px] |= 32;
                }
        }
    for (i = 0; i < 176; i++) { r->z[i] = v->z[i]; r->fkeep[i] = v->fkeep[i]; r->fade[i] = v->fade[i]; }
    for (i = 0; i < 12; i++) r->rub[i] = rub_key(v, i);
    r->layer_ok = 1;
}

#define PADDLE_TOP 181   /* v2: the paddle's top row (the original 179; cg_game.c PAD_TOP + 5) */
#define EXPL_TOP 172     /* the explosion's top row (the original 170), + 2 with the paddle */
/* magnet: v2, the hold or the laser bonus is on: the paddle with the coloured ends (make_game.py magnet_paddle; the
 * colours 9..12: blue / red for the magnet, the laser's for the laser) */
static void draw_paddle(CgRender *r, int x0, int ps, int shadow, int magnet)
{
    const cg_u8 *col = (magnet ? r->sec[S_PADMAG] : r->sec[S_PADDLE]) + ps * 384, *mask = r->sec[S_PADDLE] + 6 * 384 + ps * 384;
    int rr, c;
    if (shadow)   /* v2: the mask SHADOW_D down right, without the paddle itself */
        for (rr = 0; rr < 8; rr++)
            for (c = 0; c < 48; c++) {
                int sr = rr + SHADOW_D, sc = c + SHADOW_D, x = x0 + sc;
                if (!mask[rr * 48 + c] || x < 32 || x >= 208) continue;
                if (sr < 8 && sc < 48 && mask[sr * 48 + sc]) continue;
                r->idx[(PADDLE_TOP + sr) * W + x] |= 32;
            }
    for (rr = 0; rr < 8; rr++)
        for (c = 0; c < 48; c++) {
            int x = x0 + c, i;
            if (x < 32 || x >= 208) continue;
            if (!mask[rr * 48 + c]) continue;
            i = (PADDLE_TOP + rr) * W + x;
            r->idx[i] = (cg_u8)((r->idx[i] & 32) | col[rr * 48 + c]);
        }
}

/* a 16 pixel wide sprite: rows of 2 words (planes A, B; big-endian), colour base_col + A + 2B */
static void draw_sprite16(CgRender *r, int sx, int sy, const cg_u8 *rows, int n, int base_col)
{
    int rr, x;
    for (rr = 0; rr < n; rr++) {
        cg_s32 a = rdu16(rows + 4 * rr), b = rdu16(rows + 4 * rr + 2);
        for (x = 0; x < 16; x++) {
            int c = (int)(((a >> (15 - x)) & 1) | (((b >> (15 - x)) & 1) << 1)), px = sx + x, py = sy + rr;
            if (c == 0) continue;
            if (px >= 0 && px < 320 && py >= 0 && py < 200) r->idx[py * W + px] = (cg_u8)(base_col + c);
        }
    }
}

/* v2 (item 7): the falling bonus, a coin with the symbol of its type: two attached sprites, colour 16 + 4 bits
 * (make_game.py bonus_coin) */
static void draw_bonus(CgRender *r, const CgView *v, int i)
{
    const cg_u8 *t = r->sec[S_BONUS] + v->fall[i].pic * CG_FALL_H * 8;
    int rr, x, sx = CG_FALL_X(v->fall[i].h), sy = v->fall[i].v - 44;
    if (!v->fall[i].h) return;
    for (rr = 0; rr < CG_FALL_H; rr++, t += 4) {
        const cg_u8 *o = t + CG_FALL_H * 4;   /* the odd sprite: planes 2, 3 */
        cg_s32 a = rdu16(t), b = rdu16(t + 2), c = rdu16(o), d = rdu16(o + 2);
        for (x = 0; x < 16; x++) {
            int s = 15 - x, col = (int)(((a >> s) & 1) | (((b >> s) & 1) << 1) | (((c >> s) & 1) << 2) | (((d >> s) & 1) << 3));
            int px = sx + x, py = sy + rr;
            if (col && px >= 0 && px < 320 && py >= 0 && py < 200) r->idx[py * W + px] = (cg_u8)(16 + col);
        }
    }
}

/* v2 (not in the original, René 2026-12-09): the ball is a bob instead of hardware sprite 0/1, so it lies in the
 * playfield like the paddle: its pixels (colour 16 + A + 2B = 17..19, the registers the sprite used) clear the
 * shadow bit (René 2026-12-31; before: kept, the ball darkened under brick and paddle shadows, Extra Half Brite, and
 * part of the dent hidden at a brick's underside), and it casts a shadow itself: its
 * shape on the shadow plane, BALL_SHADOW_DX / _DY down right (as bricks and paddle, SHADOW_D),
 * behind the paddles and the balls, not on a brick (René 2026-12-31, on_brick: before, it looked as if the ball
 * had entered the brick). Ball and shadow are clipped to the playing field (x 32..207 as the paddle, y from
 * the top of the background picture). The remaining sprites (enemy, laser shot, falling bonus) stay in front.
 * Ball position (v2 ball model): the visible ball's top-left screen pixel; the BALL rows are the original sprite's
 * (the ball in columns 9..14, rows 1..6), so the sprite is at (x - 9, y - 1). */
enum { BALL_SHADOW_DX = 2, BALL_SHADOW_DY = 2, FIELD_X0 = 32, FIELD_X1 = 208, FIELD_Y0 = 6, PADDLE_Y = PADDLE_TOP };
static int paddle_covers(CgRender *r, int x0, int ps, int px, int py)
{
    const cg_u8 *mask = r->sec[S_PADDLE] + ps * 384 + 6 * 384;
    int c = px - x0, rr = py - PADDLE_Y;
    return c >= 0 && c < 48 && rr >= 0 && rr < 8 && mask[rr * 48 + c];
}
/* does a ball of shape s (CG_DENT) at (x, y) cover screen pixel (px, py) */
static int ball_pixel(int x, int y, int s, int px, int py)
{
    int c = px - x, k = py - y;
    if (c < 0 || c >= 6 || k < 0 || k >= 6) return 0;
    return cg_ball_col[s][k][c] != 0xff;
}
static int in_field(int px, int py) { return px >= FIELD_X0 && px < FIELD_X1 && py >= FIELD_Y0 && py < H; }
/* v2 (René 2026-12-31): is screen pixel (px, py) on a brick (also one still fading out)? A ball's shadow falls on the
 * picture only, as the bricks' own shadows (the ball flies at brick height: its shadow lies under the brick) */
static int on_brick(const CgView *v, int px, int py)
{
    int i;
    if (py < 7 || py >= 7 + 16 * 8 || px < 32 || px >= 32 + 11 * 16) return 0;
    i = ((py - 7) >> 3) * 11 + ((px - 32) >> 4);
    return (v->z[i] & 31) != 0 || v->fade[i] != 0;
}
/* the balls as drawn (n of them, ball 1 first): position (v2 ball dent: on the hit's frame against the brick,
 * cg_ball_dent_at) and shape */
typedef struct { int n, x[1 + CG_XBALLS], y[1 + CG_XBALLS], s[1 + CG_XBALLS]; } Balls;
static void balls_at(const CgView *v, Balls *b)
{
    int n;
    b->n = 1 + v->xballs;
    for (n = 0; n < b->n; n++) {
        b->x[n] = n == 0 ? v->bx : v->xbx[n - 1];
        b->y[n] = n == 0 ? v->by : v->xby[n - 1];
        b->s[n] = n == 0 ? v->bdent : v->xbdent[n - 1];
        if (b->s[n] != CG_DENT_NONE && ((v->dent_at >> n) & 1) != 0) cg_ball_dent_at(b->s[n], &b->x[n], &b->y[n]);
    }
}
static void draw_ball_shadow(CgRender *r, const CgView *v, const Balls *b, int i)
{
    int x = b->x[i], y = b->y[i], s = b->s[i];
    int sx = x + BALL_SHADOW_DX, sy = y + BALL_SHADOW_DY, k, c;
    int x0 = 32 + v->pad_x, n, on;
    for (k = 0; k < 6; k++) {
        int py = sy + k;
        for (c = 0; c < 6; c++) {
            int px = sx + c;
            if (cg_ball_col[s][k][c] == 0xff || !in_field(px, py)) continue;
            if (paddle_covers(r, x0, v->size, px, py)) continue;
            if (on_brick(v, px, py)) continue;
            on = 0;
            for (n = 0; n < b->n && !on; n++) on = ball_pixel(b->x[n], b->y[n], b->s[n], px, py);
            if (on) continue;
            r->idx[py * W + px] |= 32;
        }
    }
}
static void draw_ball_at(CgRender *r, int x, int y, int s)
{
    int k, c;
    for (k = 0; k < 6; k++)
        for (c = 0; c < 6; c++) {
            int px = x + c, py = y + k, col = cg_ball_col[s][k][c];
            if (col != 0xff && in_field(px, py))
                r->idx[py * W + px] = (cg_u8)col;   /* the shadow bit cleared: never darkened */
        }
}

static void draw_enemy(CgRender *r, const CgGame *g, const CgView *v)
{
    const cg_u8 *td;
    cg_s32 h, hd;
    if (!v->en_on || !v->en_data_on || v->en_v == 0) return;
    td = etype(g, v->en_data_t);
    h = rd16(etype(g, v->en_t) + 4);
    hd = rd16(td + 4);   /* the frame has the rows of its own type: take(h) */
    draw_sprite16(r, 2 * v->en_h - 129, v->en_v - 44, g->a->enemy + rdu16(td + 18) + v->en_data_f * hd * 4, mini(h, hd), 20);
}

/* v2 enemies (docs/ENEMIES_V2.md): the pictures of the v2 block (cg_foe_pic: per 16 px column group h rows of 2
 * words), centred on the enemy, as hardware sprites in front of the bobs (not darkened by a shadow). Colour indices
 * 64 + 4 slot + 1..3 (their own colours, cg_render_at: not the picture's 21..23); white (CG_LOOK_WHITE) colour 1; a
 * ghost (CG_LOOK_GHOST) every other row */
#if CG_ENEMY2
/* the mason beetle's scaffold on brick cell c (0..175), stage 0..2: a dotted outline (top / left colour 2, bottom /
 * right colour 7, the bricks' bevel), filled from the bottom (2 rows per stage) in the colour the brick gets (a
 * coloured neighbour's, as foe_build: level colours 8..13) */
static void draw_scaffold(CgRender *r, const CgGame *g, int c, int stage)
{
    static const int NB[4] = {-1, 1, -11, 11};
    int k, col = 1, x, y, x0 = 32 + 16 * (c % 11), y0 = 7 + 8 * (c / 11);   /* the cell as draw_cell (until 2026-12-26 y 6: 1 px high) */
    for (k = 0; k < 4; k++) {
        int j = c + NB[k], t;
        if (j < 0 || j >= 176 || (k < 2 && j / 11 != c / 11)) continue;
        t = g->z[14 + j] & 31;
        if (t >= 1 && t <= 6) { col = t; break; }
    }
    for (y = 0; y < 8; y++)
        for (x = 0; x < 16; x++) {
            int v = 0, edge = y == 0 || y == 7 || x == 0 || x == 15;
            if (edge && !((x + y) & 1)) v = y == 0 || x == 0 ? 2 : 7;
            else if (!edge && y >= 7 - 2 * stage) v = 7 + col;
            if (v) r->idx[(y0 + y) * W + x0 + x] = (cg_u8)v;
        }
}
#endif
static void draw_foes(CgRender *r, const CgGame *g, const CgView *v)
{
#if CG_ENEMY2
    int i;
    for (i = 0; i < CG_FOE_N; i++) if (v->foe[i].bcell >= 0 && v->foe[i].bcell < 176) draw_scaffold(r, g, v->foe[i].bcell, v->foe[i].bstage);
    for (i = 0; i < CG_FOE_N; i++) {
        const cg_u8 *t, *p;
        int w, h, sx, sy, gx, rr, x, look = v->foe[i].look;
        if (look == CG_LOOK_NONE || !(t = cg_foe_type(g, v->foe[i].type)) || !(p = cg_foe_pic(g, v->foe[i].type, v->foe[i].pic)))
            continue;
        w = rdu16(t); h = rdu16(t + 2);
        sx = v->foe[i].x - (w >> 1); sy = v->foe[i].y - (h >> 1);
        for (gx = 0; gx < w; gx += 16, p += 4 * h)
            for (rr = 0; rr < h; rr++) {
                cg_s32 a = rdu16(p + 4 * rr), b = rdu16(p + 4 * rr + 2);
                int py = sy + rr;
                if (py < 0 || py >= 200 || (look == CG_LOOK_GHOST && (py & 1))) continue;
                for (x = 0; x < 16; x++) {
                    int c = (int)(((a >> (15 - x)) & 1) | (((b >> (15 - x)) & 1) << 1)), px = sx + gx + x;
                    if (c == 0 || px < 0 || px >= 320) continue;
                    r->idx[py * W + px] = (cg_u8)(look == CG_LOOK_WHITE ? 1 : 64 + 4 * i + c);
                }
            }
    }
#else
    (void)r; (void)g; (void)v;
#endif
}
static void draw_hole(CgRender *r, const CgView *v)
{
    const cg_u8 *f;
    int rr, c;
    if (v->hole_frame < 0) return;
    f = r->sec[S_HOLE] + v->hole_frame * 336;
    for (rr = 0; rr < 7; rr++)
        for (c = 0; c < 48; c++) {
            int i = rr * W + 96 + c;
            r->idx[i] = (cg_u8)((r->idx[i] & 32) | f[rr * 48 + c]);
        }
}

/* v2 item 46: the gate in the right bamboo (cg_game.h CG_DOOR_*; draw_gate of the Amiga) */
static void draw_gate(CgRender *r, int door_k)
{
    int n = door_k >> 1, rr, c;
    if (!n) return;
    for (rr = CG_DOOR_Y - n; rr < CG_DOOR_Y + n; rr++)
        for (c = 209; c < 214; c++) r->idx[rr * W + c] = 0;
    for (rr = 0; rr < 3; rr++)
        for (c = 208; c < 215; c++)
            r->idx[(CG_DOOR_Y - n - 3 + rr) * W + c] = r->idx[(CG_DOOR_Y + n + rr) * W + c] =
                r->base[(CG_DOOR_NODE + rr) * W + c];
    if (door_k == CG_DOOR_OPEN)
        for (rr = 0; rr < 5; rr++) r->idx[(CG_DOOR_Y - 3 + rr) * W + 210 + (rr < 3 ? rr : 4 - rr)] = 31;
}

/* the digits in colour col: 31 (the copper's colour cycling), v2: 7 ($777 in every level, no copper change) for the
 * frozen score of a continued game and its place and points (only the digits: colour 31 on those lines also colours the coins' ring and the
 * laser shot). v2: only font rows 1..8 (the digits and '-' use rows 1..7): rows 0 and 9 stay the frame's, which keeps
 * the rounded corners of the value fields (the place field's right corners lie in its last cell) */
static void hud_num(CgRender *r, int base, const char *s, int len, int col)
{
    int k, rr, c;
    for (k = 0; k < len; k++) {
        int o = base - k, y0 = o / 40, xb = o % 40;
        for (rr = 1; rr < 9; rr++) {
            cg_u8 b = font_row(r, s[len - 1 - k], rr);
            for (c = 0; c < 8; c++) r->idx[(y0 + rr) * W + xb * 8 + c] = (cg_u8)((b >> (7 - c)) & 1 ? col : 0);
        }
    }
}
/* "{:06}0": n % 1000000 in 6 digits, then a 0 (the scores are kept / 10) */
static void fmt7(cg_s32 n, char *s)
{
    int k;
    n = maxi(n, 0) % 1000000;
    for (k = 5; k >= 0; k--) { s[k] = (char)('0' + n % 10); n /= 10; }
    s[6] = '0';
}
static void draw_hud(CgRender *r, const CgView *v)
{
    char p[7], s[7], h[7], pl[2];
    fmt7(v->points, p); fmt7(v->score, s); fmt7(v->hi_score, h);
    pl[0] = (char)('0' + v->place % 100 / 10); pl[1] = (char)('0' + v->place % 10);
    if (v->place == 0) { pl[0] = '-'; pl[1] = '-'; }   /* v2: below the hall of fame: no place */
    int c = v->frozen ? 7 : 31;   /* v2: a frozen score freezes its place and points too (they follow the score) */
    /* v2 (René 2026-12-24): SCORE on top (line 46), POINTS (to the next place) below the place (line 138) */
    hud_num(r, 5556, p, 7, c);
    hud_num(r, 1876, s, 7, c);
    hud_num(r, 7396, h, 7, 31);
    hud_num(r, 3717, pl, 2, c);
}

/* v2: the text in colour TEXT_COL (original: OR 31, the copper's cycling colour, hard to read) with a drop shadow
 * TEXT_SH pixels down right on the EHB shadow bit, not under the text itself (draw_pause on the Amiga). Colour 1 =
 * $FFF in every level palette, not changed by the copper. */
enum { TEXT_SH = 1, TEXT_COL = 1 };

static void print_text(CgRender *r, const char *s, int x, int y)
{
    int n, rr, c;
    for (n = 0; s[n]; n++)
        for (rr = 0; rr < 10; rr++) {
            cg_u8 b = font_row(r, s[n], rr);
            for (c = 0; c < 8; c++)
                if ((b >> (7 - c)) & 1) r->idx[(y + rr + TEXT_SH) * W + x + n * 8 + c + TEXT_SH] |= 32;
        }
    for (n = 0; s[n]; n++)
        for (rr = 0; rr < 10; rr++) {
            cg_u8 b = font_row(r, s[n], rr);
            cg_u8 *p = r->idx + (y + rr) * W + x + n * 8;
            for (c = 0; c < 8; c++)
                if ((b >> (7 - c)) & 1) p[c] = TEXT_COL;
        }
}

/* v2 item 39: the falling pieces of a cleared row, on the picture (the shadow plane stays), behind everything that moves */
static void draw_rubble(CgRender *r, const CgView *v)
{
    int i, x, y;
    for (i = 0; i < CG_RUB_N; i++) {
        const CgPiece *p = v->rub.p + i;
        const cg_u8 *t = r->sec[S_TILES] + v->rub.tile[CG_RUB_COL(i)] * 128 + ((CG_RUB_UP(i) ? 0 : 4) + p->skip) * 16 + CG_RUB_RIGHT(i) * 8;
        cg_u8 *d = r->idx + p->top * W + 32 + CG_RUB_COL(i) * 16 + CG_RUB_RIGHT(i) * 8;
        for (y = 0; y < p->n; y++, t += 16, d += W)
            for (x = 0; x < CG_RUB_W; x++) d[x] = (cg_u8)((d[x] & 32) | t[x]);
    }
}

static void compose(CgRender *r, const CgGame *g, const CgView *v)
{
    int i, rr, x, lfade_ok;
    if (v->level_no != r->base_level || v->pic_no != r->base_pic) build_base(r, v->level_no, v->pic_no);
    if (r->layer_ok) {   /* the bricks drawn last time: rebuilt only when a cell changed (Rust: bricks_dirty) */
        for (i = 0; i < 176 && r->z[i] == v->z[i] && r->fkeep[i] == v->fkeep[i] && r->fade[i] == v->fade[i]; i++) {}
        if (i < 176) r->layer_ok = 0;
        for (i = 0; i < 12; i++) if (r->rub[i] != rub_key(v, i)) r->layer_ok = 0;
    }
    if (!r->layer_ok) build_layer(r, v);
    for (i = 0; i < W * H; i++) r->idx[i] = r->layer[i];
    if (v->rub.on) draw_rubble(r, v);
    draw_hud(r, v);
    draw_hole(r, v);
    draw_gate(r, v->door_k);
    /* v2: no drops (MakeBlitz): the bamboos' openings are closed in the pictures (make_game.py close_bamboo_v2) */
    lfade_ok = v->phase == CG_LFADE && !v->lv_slide;
    /* not in Hell/PreStore: NextLevel rebuilds the screen, the paddle is drawn again from WaitStart on */
    if (v->phase == CG_PLAY || v->phase == CG_SLIDE || lfade_ok) {
        int sl = v->phase == CG_SLIDE;
        int x0 = sl ? v->slide_x : 32 + v->pad_x, ps = v->size;
        draw_paddle(r, x0, ps, !sl, (v->magnet || v->laser) && !sl);
        if (v->phase != CG_LFADE) {
            for (i = 0; i < 2; i++) {   /* v2 item 71 (EASY): the brick the waiting ball would hit (René 2026-12-25): its
                                         * inside darkened (the halfbrite bit) and its edge pixels white (colour 1, the
                                         * same in every level, no copper change); the Amiga draws the same (game.c
                                         * mark_draw). The cell as draw_cell: x 32 + 16 c, y 7 + 8 r */
                int c = v->mark[i], bx0, by0;
                if (c < 0 || c >= 176) continue;
                bx0 = 32 + 16 * (c % 11); by0 = 7 + 8 * (c / 11);
                for (rr = 1; rr < 7; rr++)
                    for (x = 1; x < 15; x++) r->idx[(by0 + rr) * W + bx0 + x] |= 32;
                for (x = 0; x < 16; x++) { r->idx[by0 * W + bx0 + x] = 1; r->idx[(by0 + 7) * W + bx0 + x] = 1; }
                for (rr = 1; rr < 7; rr++) { r->idx[(by0 + rr) * W + bx0] = 1; r->idx[(by0 + rr) * W + bx0 + 15] = 1; }
            }
            /* v2: the balls as bobs (shadows first, then the balls), the sprites in front of them; hidden while the
             * paddle leaves through the door (René 2026-12-20: they hung frozen in the field) */
            if (!sl) {
                int n;
                Balls bl;
                balls_at(v, &bl);
                for (n = 0; n < bl.n; n++) draw_ball_shadow(r, v, &bl, n);
                for (n = 0; n < bl.n; n++) draw_ball_at(r, bl.x[n], bl.y[n], bl.s[n]);
            }
            if (v->aim_k != CG_AIM_OFF) {   /* v2 start aim pointer: as the laser shot, colour 31 (the Amiga: the shot's sprite 6) */
                cg_s16 dx[CG_AIM_DOTS], dy[CG_AIM_DOTS];
                int k, cx = v->bx + 3, cy = v->by + 3;
                cg_aim_dots(v->aim_k, dx, dy);
                for (k = 0; k < CG_AIM_DOTS; k++)
                    for (rr = 0; rr < 4; rr++) {
                        int px = cx + dx[k] - 1 + (rr & 1), py = cy - dy[k] - 1 + (rr >> 1);
                        if (px >= 0 && px < 320 && py >= 0 && py < 200) r->idx[py * W + px] = 31;
                    }
            }
            for (i = 0; i < v->shot_n; i++) {   /* laser shots (v2: up to CG_SHOTS) */
                static const cg_u16 SHOT[5] = {0x6006, 0xF00F, 0xF00F, 0xF00F, 0x6006};   /* v2 (René 2026-12-24): bolts 4 x 5 (were 3 x 4) */
                int sx = 2 * v->shot[i].h - 129, sy = v->shot[i].v - 44;
                for (rr = 0; rr < 5; rr++)
                    for (x = 0; x < 16; x++) {
                        int px = sx + x, py = sy + rr;
                        if (!((SHOT[rr] >> (15 - x)) & 1)) continue;
                        if (px >= 0 && px < 320 && py >= 0 && py < 200) r->idx[py * W + px] = 31;
                    }
            }
            draw_bonus(r, v, 0);
            draw_enemy(r, g, v);   /* sprite priority: second bonus 0 / 1 over enemy 2 over bonus 4 / 5 over shot 6 */
            draw_foes(r, g, v);    /* v2 enemies: sprites 2 / 3, as the original's */
            draw_bonus(r, v, 1);
        }
    } else if (v->phase == CG_EXPLODE && v->exp_k < 18) {
        const cg_u8 *col = r->sec[S_EXPL] + v->exp_k * 1536, *mask = col + 768;
        int x0 = 32 + v->exp_x, c;
        for (rr = 0; rr < 16; rr++)
            for (c = 0; c < 48; c++) {
                int k = rr * 48 + c;
                if (mask[k]) {
                    int j = (EXPL_TOP + rr) * W + x0 + c;
                    if (j >= 0 && j < W * H) r->idx[j] = (cg_u8)((r->idx[j] & 32) | col[k]);
                }
            }
    }
    {   /* MakeLives: one icon per spare life (max 5); v2: icon 15x7 with a drop shadow 2 down right on the shadow bit
         * in a 32x9 cell (make_game.py lives) at x = 191 - 17 i, y = 191 (original: 16x8 at 192 - 16 i, 192) */
        const cg_u8 *col = r->sec[S_ICON], *mask = col + 288, *shd = col + 576;
        /* from the game state, not the snapshot: the icons move in phases that do not compose (item 58) */
        int n, c, m = g->life_move, l = mini(maxi(g->lives, 0), 5) + (m < 0);   /* + the sinking one */
        for (n = 0; n < l; n++) {
            int dy = n == l - 1 ? CG_LIFE_DY(m) : 0;   /* v2: the newest rises from below, a lost one sinks */
            for (rr = 0; rr < 9 - dy; rr++)
                for (c = 0; c < 17; c++) {
                    int k = rr * 32 + c, j = (191 + dy + rr) * W + 191 - 17 * n + c;
                    if (mask[k]) r->idx[j] = (cg_u8)((r->idx[j] & 32) | col[k]);
                    else if (shd[k]) r->idx[j] |= 32;
                }
        }
    }
    {   /* v2 (René 2026-12-23): the pause / continue prompt (item 23) as a box (cg_game.h CG_BOX_*) */
        int kind = cg_box_kind(v->phase, v->game_paused), y;   /* i, x: compose's (the last block) */
        if (kind != CG_BOX_NONE) {
            for (y = CG_BOX_Y0 + 1; y < CG_BOX_Y1; y++)   /* the inside at half brightness */
                for (x = CG_BOX_X0 + 1; x < CG_BOX_X1; x++) r->idx[y * W + x] |= 32;
            for (x = CG_BOX_X0 + 2; x <= CG_BOX_X1 - 2; x++) { r->idx[CG_BOX_Y0 * W + x] = 1; r->idx[CG_BOX_Y1 * W + x] = 1; }
            for (y = CG_BOX_Y0 + 2; y <= CG_BOX_Y1 - 2; y++) { r->idx[y * W + CG_BOX_X0] = 1; r->idx[y * W + CG_BOX_X1] = 1; }
            r->idx[(CG_BOX_Y0 + 1) * W + CG_BOX_X0 + 1] = 1; r->idx[(CG_BOX_Y0 + 1) * W + CG_BOX_X1 - 1] = 1;   /* the corners */
            r->idx[(CG_BOX_Y1 - 1) * W + CG_BOX_X0 + 1] = 1; r->idx[(CG_BOX_Y1 - 1) * W + CG_BOX_X1 - 1] = 1;
            for (i = 0; i < CG_BOX_LINES; i++) {
                char s[16];
                const char *t = cg_box_text(kind, i);
                int n = 0;
                while (t[n] && n < 15) { s[n] = t[n]; n++; }
                s[n] = 0;
                if (kind == CG_BOX_CONTINUE && i == 0) s[9] = (char)('0' + v->cont_n);
                print_text(r, s, cg_box_line_x(i), cg_box_line_y(i));
            }
        }
    }
}

static cg_u32 rgb(cg_s32 v, int half)
{
    cg_s32 r = (v >> 8) & 15, g = (v >> 4) & 15, b = v & 15;
    if (half) { r >>= 1; g >>= 1; b >>= 1; }
    return (cg_u32)(r * 17) << 16 | (cg_u32)(g * 17) << 8 | (cg_u32)(b * 17);
}

/* a 12-bit colour f steps darker per component (the fade: Dunk / FadeOut) */
static cg_s32 fade_col(cg_s32 c, cg_s32 f)
{
    cg_s32 cr = maxi(((c >> 8) & 15) - f, 0), cg = maxi(((c >> 4) & 15) - f, 0), cb = maxi((c & 15) - f, 0);
    return (cr << 8) | (cg << 4) | cb;
}

/* item 40: a value a / 256 of the way from p to c, if it moved at most lim (else the jump is shown as it is) */
static int lerp(int p, int c, int a, int lim)
{
    int d = c - p;
    if (d > lim || d < -lim) return c;
    return d < 0 ? p - ((-d * a + 128) >> 8) : p + ((d * a + 128) >> 8);   /* rounded to the nearer pixel */
}
/* the picture a / 256 of the way from the step before (prev) to the last step (view): the moving objects in
 * between; everything else (bricks, HUD, the paddle and a ball waiting on it: the newest input, no delay) as in
 * view. Not across a phase or level change, nor when the two pictures are not of neighbouring steps. */
static const CgView *blend_view(const CgGame *g, int a, CgView *o)
{
    const CgView *p = &g->prev, *c = &g->view;
    if (a >= 256 || g->view_frame != g->prev_frame + 1 || p->phase != c->phase || p->level_no != c->level_no ||
        p->pic_no != c->pic_no || c->game_paused)
        return c;
    if (a < 0) a = 0;
    *o = *c;
    if (!c->kept && !p->kept) { o->bx = (cg_s16)lerp(p->bx, c->bx, a, 8); o->by = (cg_s16)lerp(p->by, c->by, a, 8); }
    if (a < 128) {   /* v2 ball dent: the shapes of the nearer step (a = 0: the step before, as it was drawn) */
        int n;
        o->bdent = p->bdent; o->dent_at = p->dent_at;
        for (n = 0; n < CG_XBALLS; n++) o->xbdent[n] = p->xbdent[n];
    }
    {   /* v2: the other balls (a slot taken by another ball jumps: shown as it is, see lerp) */
        int n;
        for (n = 0; n < c->xballs && n < p->xballs; n++) {
            o->xbx[n] = (cg_s16)lerp(p->xbx[n], c->xbx[n], a, 8); o->xby[n] = (cg_s16)lerp(p->xby[n], c->xby[n], a, 8);
        }
    }
    {
        int i;
        for (i = 0; i < CG_FALLS; i++)
            if (c->fall[i].h && c->fall[i].h == p->fall[i].h) o->fall[i].v = (cg_s16)lerp(p->fall[i].v, c->fall[i].v, a, 8);
    }
    {   /* v2: each shot from the one it was a step before (same h, 6 px lower); a new shot is shown as it is */
        int i, j;
        for (i = 0; i < c->shot_n; i++)
            for (j = 0; j < p->shot_n; j++)
                if (p->shot[j].h == c->shot[i].h && p->shot[j].v == c->shot[i].v + 6) {
                    o->shot[i].v = (cg_s16)lerp(p->shot[j].v, c->shot[i].v, a, 12);
                    break;
                }
    }
    if (c->en_on && p->en_on && c->en_v && p->en_v && c->en_t == p->en_t) {
        o->en_h = (cg_s16)lerp(p->en_h, c->en_h, a, 8); o->en_v = (cg_s16)lerp(p->en_v, c->en_v, a, 8);
    }
    {   /* v2 enemies: from where each was a step before (the same type in the same slot) */
        int i;
        for (i = 0; i < CG_FOE_N; i++)
            if (c->foe[i].look && p->foe[i].look && c->foe[i].type == p->foe[i].type) {
                o->foe[i].x = (cg_s16)lerp(p->foe[i].x, c->foe[i].x, a, 8); o->foe[i].y = (cg_s16)lerp(p->foe[i].y, c->foe[i].y, a, 8);
            }
    }
    if (c->phase == CG_SLIDE) o->slide_x = (cg_s16)lerp(p->slide_x, c->slide_x, a, 16);
    return o;
}

void cg_render(CgRender *r, const CgGame *g, cg_u32 *out) { cg_render_at(r, g, 256, out); }

void cg_render_at(CgRender *r, const CgGame *g, int a, cg_u32 *out)
{
    const cg_u8 *pal, *ev = r->sec[S_EVENTS], *cy = r->sec[S_CYCLE];
    cg_s32 st[32], c1v[16], c2v[32], f, fc[4 * CG_FOE_N];
    int i, y, x, k = 0, nev = rdu16(ev), pwn = 0, fading, glow = (int)cg_magnet_glow(g), flash = (int)cg_laser_flash(g);
    if (g->game_paused) {   /* Rust composes again while paused */
        CgView v;
        cg_view(g, &v);
        compose(r, g, &v);
    } else {
        CgView b;
        compose(r, g, blend_view(g, a, &b));
    }
    /* the colours of the level (load_level): frame colours, level colours 8..13, the picture's palette, enemy 21/22 */
    pal = r->sec[S_PAL] + (g->pic_no - 1) * 64;
    for (i = 0; i < 32; i++) st[i] = rdu16(r->sec[S_INIT] + 2 * i);
    for (i = 0; i < 6; i++) st[8 + i] = (g->z[2 + 2 * i] << 8) | g->z[3 + 2 * i];
    for (i = 0; i < 31; i++) if (i < 8 || i >= 16) st[i] = rdu16(pal + 2 * i);
    if (g->en_col_on) { st[21] = g->en_c1; st[22] = g->en_c2; }
    /* colour cycling (ColorCycle1): the registers of the last cycle step */
    for (i = 0; i < r->n1; i++) c1v[i] = r->c1init[i];
    for (i = 0; i < r->n2; i++) c2v[i] = r->c2init[i];
    if (g->frame > 0) {
        cg_s32 n1 = rdu16(cy), end1 = rdu16(cy + 2), n2 = rdu16(cy + 4), end2 = rdu16(cy + 6), ca;
        const cg_u8 *l1 = cy + 8, *l2 = l1 + 2 * n1;
        ca = g->c1cnt / 2;
        for (i = 0; i < 9; i++) {
            if (i < r->n1) c1v[i] = ca < n1 ? rdu16(l1 + 2 * ca) : rdu16(l2 + 2 * (ca - n1));   /* mem1 = list1, list2 */
            if (++ca > end1) ca = 0;
        }
        ca = g->c2cnt / 2;
        for (i = 0; i < 23; i++) {
            if (i < r->n2) c2v[i] = rdu16(l2 + 2 * ca);
            if (++ca > end2) ca = 0;
        }
        (void)n2;
    }
    fading = g->phase == CG_FADE || g->phase == CG_BLACK || g->phase == CG_LFADE || g->phase == CG_HELL;
    f = g->phase == CG_BLACK ? 16 : g->fade_n;
    if (fading)
        for (i = 0; i < 32; i++) st[i] = fade_col(st[i], f);
    for (i = 0; i < 4 * CG_FOE_N; i++) fc[i] = 0;   /* v2 enemies: their own colours (the type's), faded with the screen */
#if CG_ENEMY2
    for (i = 0; i < CG_FOE_N; i++) {
        const cg_u8 *t = cg_foe_type(g, g->view.foe[i].type);
        int c;
        if (t) for (c = 1; c <= 3; c++) fc[4 * i + c] = fading ? fade_col(rdu16(t + 16 + 2 * c), f) : rdu16(t + 16 + 2 * c);
    }
#endif
    for (y = 0; y < H; y++) {
        cg_u32 p[32], ph[32];
        while (k < nev && rdu16(ev + 2 + 8 * k) <= y) {
            const cg_u8 *e = ev + 2 + 8 * k;
            cg_s32 val = rdu16(e + 6), reg = e[2], t = e[3], ti = e[4];
            k++;
            if (t != 1 && t != 2 && reg == 5) {   /* the power tower: the untagged colour 5 events in order */
                val = g->pw_col[++pwn];
                /* v2: while fading the tower keeps its bands and fades with the screen (the original showed the
                 * plain colour 5 of the picture, green, for every event) */
                st[5] = fading ? fade_col(val, f) : val;
            } else if (t == 4) {   /* v2 item 50: the armed magnet's ends, mixed into the plain colour set just before */
                if (!fading && glow) st[reg] = cg_mix_col(st[reg], val, glow);
            } else if (t == 5) {   /* v2: the laser's ends instead of the magnet's, while the laser is on */
                if (!fading && g->laser) st[reg] = val;
            } else if (t == 6) {   /* v2: the laser's muzzle flash, mixed into the laser's ends */
                if (!fading && g->laser && flash) st[reg] = cg_mix_col(st[reg], val, flash);
            } else if (!fading) st[reg] = t == 1 ? c1v[ti] : t == 2 ? c2v[ti] : val;
        }
        for (i = 0; i < 32; i++) { p[i] = rgb(st[i], 0); ph[i] = rgb(st[i], 1); }
        for (x = 0; x < W; x++) {
            cg_u8 v = r->idx[y * W + x];
            out[y * W + x] = v & 64 ? rgb(fc[v & (4 * CG_FOE_N - 1)], (v & 32) != 0) : v & 32 ? ph[v & 31] : p[v & 31];
        }
    }
}
