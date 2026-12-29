/* The menu's pages ABOUT and HOW TO PLAY: see cg_info.h (v2, René 2026-12-27). */
#include "cg_info.h"

/* ---------------------------------------------------------------- the layout (menu.bin section 9, make_menu.py) */
static int rw(const cg_u8 *p) { return (p[0] << 8) | p[1]; }
static int rs(const cg_u8 *p) { return (cg_s16)((p[0] << 8) | p[1]); }

int cg_info_items(const CgInfo *in, const cg_u8 *lay, CgInfoItem *out)
{   /* the page's list: word n, n x 16 bytes (kind, col, align, arg, hit, flags; x, y, x1, y1; text offset) */
    const cg_u8 *p;
    int n, k, m = 0;
    if (!lay || in->page >= rw(lay)) return 0;
    p = lay + rw(lay + 2 + 2 * in->page);
    n = rw(p); p += 2;
    for (k = 0; k < n && m < CG_INFO_MAXITEMS; k++, p += 16) {
        CgInfoItem *t = &out[m];
        int fl = p[5], to = rw(p + 14);
        if ((fl & 2) && !in->beta[0]) continue;   /* only with a pre-release line */
        t->kind = p[0]; t->col = p[1]; t->align = p[2]; t->arg = p[3]; t->hit = (cg_s8)p[4];
        t->x = (cg_s16)rs(p + 6); t->y = (cg_s16)rs(p + 8); t->x1 = (cg_s16)rs(p + 10); t->y1 = (cg_s16)rs(p + 12);
        if (in->beta[0]) t->y = (cg_s16)(t->y + ((fl & 1) ? 5 : 0) + ((fl & 4) ? 3 : 0));
        t->text = to == 0 ? 0 : to == 1 ? in->title : to == 2 ? in->beta : (const char *)(lay + to);
        m++;
    }
    return m;
}

/* ---------------------------------------------------------------- the version */
static int put(char *d, int i, int max, const char *s)
{
    while (*s && i < max - 1) d[i++] = *s++;
    d[i] = 0;
    return i;
}
void cg_info_version(const char *v, char *title, int tmax, char *beta, int bmax)
{   /* "2.0.0-beta.1+5.gabc1234" -> "VERSION 2.0.0", "BETA 1" (the build metadata after '+' is not shown) */
    int i = put(title, 0, tmax, "VERSION "), j = 0;
    if (!v || !*v) v = "0.0.0";
    for (; *v && *v != '-' && *v != '+'; v++)
        if (((*v >= '0' && *v <= '9') || *v == '.') && i < tmax - 1) title[i++] = *v;
    title[i] = 0;
    if (*v == '-')
        for (v++; *v && *v != '+' && j < bmax - 1; v++) {
            char c = *v;
            if (c >= 'a' && c <= 'z') c = (char)(c - 32);
            if (c == '.') c = ' ';
            beta[j++] = c;
        }
    beta[j] = 0;
}

/* ---------------------------------------------------------------- state */
void cg_info_init(CgInfo *in, int page, const char *version)
{
    unsigned char *p = (unsigned char *)in;
    unsigned int i;
    for (i = 0; i < sizeof(*in); i++) p[i] = 0;
    in->page = (cg_u8)(page >= 0 && page < CG_PAGES ? page : CG_PAGE_ABOUT);
    in->hover = CG_IH_NONE;
    cg_info_version(version, in->title, (int)sizeof in->title, in->beta, (int)sizeof in->beta);
}

int cg_info_hit_at(const CgInfo *in, int x, int y)
{
    int x0 = CG_INFO_CX - CG_INFO_BACK_W / 2;
    if (y >= CG_INFO_BACK_Y - 3 && y <= CG_INFO_BACK_Y + 12 && x >= x0 - 2 && x <= x0 + CG_INFO_BACK_W + 2) return CG_IH_BACK;
    if (in->page == CG_PAGE_ABOUT || y < CG_INFO_BTN_Y - 1 || y > CG_INFO_BTN_Y + CG_MENU_BTN_H) return CG_IH_NONE;
    if (x >= CG_INFO_BTN_PREV_X - 1 && x <= CG_INFO_BTN_PREV_X + CG_MENU_BTN_W) return CG_IH_PREV;
    if (x >= CG_INFO_BTN_NEXT_X - 1 && x <= CG_INFO_BTN_NEXT_X + CG_MENU_BTN_W) return CG_IH_NEXT;
    return CG_IH_NONE;
}

static void turn(CgInfo *in, int d)
{   /* HOW TO PLAY: the next / previous page, going round */
    if (in->page == CG_PAGE_ABOUT) return;
    if (d > 0) in->page = (cg_u8)(in->page == CG_PAGE_HOWTO3 ? CG_PAGE_HOWTO1 : in->page + 1);   /* no % (the Amiga) */
    else in->page = (cg_u8)(in->page == CG_PAGE_HOWTO1 ? CG_PAGE_HOWTO3 : in->page - 1);
    in->drawn = 0;
}
static void act(CgInfo *in, int h)
{
    if (h == CG_IH_BACK) in->ended = 1;
    else if (h == CG_IH_PREV) turn(in, -1);
    else if (h == CG_IH_NEXT) turn(in, 1);
}

void cg_info_step(CgInfo *in)
{
    if (!in->ended && ++in->idle >= CG_INFO_IDLE) in->ended = 1;
}
void cg_info_pointer(CgInfo *in, int x, int y)
{
    in->idle = 0;
    in->hover = (cg_s8)cg_info_hit_at(in, x, y);
}
void cg_info_down(CgInfo *in, int left, int x, int y)
{
    in->idle = 0;
    if (!left || in->ended || in->lmb) return;
    in->lmb = 1;
    if (x >= 0) in->hover = (cg_s8)cg_info_hit_at(in, x, y);
    act(in, in->hover);
}
void cg_info_up(CgInfo *in, int left) { if (left) in->lmb = 0; }
void cg_info_key(CgInfo *in, int k)
{
    in->idle = 0;
    if (in->ended) return;
    switch (k) {
    case CG_IK_ESC: in->ended = 1; break;
    case CG_IK_LEFT: turn(in, -1); break;
    case CG_IK_RIGHT: turn(in, 1); break;
    case CG_IK_ENTER: act(in, in->hover); break;
    }
}
int cg_info_result(const CgInfo *in)
{
    if (!in->ended) return -1;
    return in->page == CG_PAGE_ABOUT ? CG_MI_ABOUT : CG_MI_HOWTO;
}

/* ---------------------------------------------------------------- the pixels of paths and arrows */
int cg_info_path(const CgInfoItem *it, cg_s16 *xs, cg_s16 *ys, int max)
{   /* Bresenham from (x, y) to (x1, y1), each point 2 px wide */
    int x = it->x, y = it->y, dx = it->x1 - x, dy = it->y1 - y, sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1, e, n = 0;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    e = dx - dy;
    for (;;) {
        int e2 = 2 * e;
        if (n + 2 > max) break;
        xs[n] = (cg_s16)x; ys[n] = (cg_s16)y; n++;
        xs[n] = (cg_s16)(x + 1); ys[n] = (cg_s16)y; n++;
        if (x == it->x1 && y == it->y1) break;
        if (e2 > -dy) { e -= dy; x += sx; }
        if (e2 < dx) { e += dx; y += sy; }
    }
    return n;
}
int cg_info_arrow(const CgInfoItem *it, cg_s16 *xs, cg_s16 *ys, int max)
{   /* a shaft of 2 x 14 px (rows y, y + 1) and a head of 4 steps, 2 px each, at the end it points to */
    enum { N = 14 };
    int k, n = 0, d = it->arg ? 1 : -1;
    for (k = 0; k < N && n + 2 <= max; k++) {
        xs[n] = (cg_s16)(it->x + k); ys[n] = it->y; n++;
        xs[n] = (cg_s16)(it->x + k); ys[n] = (cg_s16)(it->y + 1); n++;
    }
    for (k = 1; k <= 4 && n + 4 <= max; k++) {
        int xx = it->x + (d > 0 ? N - 1 - k : k);
        xs[n] = (cg_s16)xx; ys[n] = (cg_s16)(it->y - k); n++;
        xs[n] = (cg_s16)(xx - d); ys[n] = (cg_s16)(it->y - k); n++;
        xs[n] = (cg_s16)xx; ys[n] = (cg_s16)(it->y + 1 + k); n++;
        xs[n] = (cg_s16)(xx - d); ys[n] = (cg_s16)(it->y + 1 + k); n++;
    }
    return n;
}

/* ---------------------------------------------------------------- the pictures */
int cg_info_pic(const cg_u8 *sec, int id, CgInfoPic *p)
{
    const cg_u8 *r;
    cg_u32 o;
    if (!sec || id < 0 || id >= rw(sec)) return 0;
    o = (cg_u32)rw(sec + 2 + 4 * id) << 16 | (cg_u32)rw(sec + 4 + 4 * id);
    r = sec + o;
    p->w = rw(r); p->h = rw(r + 2); p->ncol = rw(r + 4);
    p->rgb = r + 6;
    p->amiga = p->rgb + 2 * p->ncol;
    p->pix = p->amiga + ((p->ncol + 1) & ~1);
    return p->w > 0 && p->h > 0 && p->w <= 32 && p->h <= CG_MENU_H;   /* h: code review L19 */
}
