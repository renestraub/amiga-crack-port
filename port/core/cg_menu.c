/* The main menu: see cg_menu.h. v2 menu rework (René 2026-12-12). */
#include "cg_menu.h"

/* ---------------------------------------------------------------- layout and texts */
static const cg_u8 LINE[CG_MENU_ITEMS] = {0, 1, 3, 4, 5, 6};   /* line 2 stays empty */
static const char *const LABEL[CG_MENU_ITEMS] = {"START", "HISCORE", "STAGE:", "DIFFICULTY:", "MUSIC:", "EFFECTS:"};
static const char *const STAGES[CG_STAGES] = {"A", "B", "C", "D", "E", "F", "G"};
static const char *const DIFF[3] = {"EASY", "NORMAL", "HARD"};

int cg_menu_item_line(int item) { return item >= 0 && item < CG_MENU_ITEMS ? LINE[item] : 0; }
int cg_menu_item_y(int item) { return CG_MENU_TEXT_Y + CG_MENU_LINE_H * cg_menu_item_line(item); }
const char *cg_menu_label(int item) { return item >= 0 && item < CG_MENU_ITEMS ? LABEL[item] : ""; }

const char *cg_menu_value(const CgMenu *m, int item)
{
    switch (item) {
    case CG_MI_STAGE: return m->opt.stage >= 'A' && m->opt.stage <= CG_STAGE_LAST ? STAGES[m->opt.stage - 'A'] : "A";
    case CG_MI_DIFFICULTY: return DIFF[m->opt.difficulty <= CG_DIFF_HARD ? m->opt.difficulty : CG_DIFF_NORMAL];
    case CG_MI_MUSIC: return m->opt.music ? "ON" : "OFF";
    case CG_MI_EFFECTS: return m->opt.effects ? "ON" : "OFF";
    default: return 0;
    }
}

/* the item under the pointer, -1 = none (title, ground, beside the slab: the selection stays); a line's band starts
 * 3 rows above its letters (the outline and the room between the lines) */
int cg_menu_item_at(int x, int y)
{
    int k;
    if (x < CG_MENU_SLAB_X0 || x >= CG_MENU_SLAB_X1) return -1;
    for (k = 0; k < CG_MENU_ITEMS; k++) {
        int y0 = cg_menu_item_y(k) - 3;
        if (y >= y0 && y < y0 + CG_MENU_LINE_H) return k;
    }
    return -1;
}

/* ---------------------------------------------------------------- state */
void cg_menu_init(CgMenu *m, const CgMenuOpt *o)
{
    unsigned char *p = (unsigned char *)m;
    unsigned int i;
    char st = o->stage;
    for (i = 0; i < sizeof(*m); i++) p[i] = 0;
    m->opt = *o;
    if (st >= 'a' && st <= 'z') st = (char)(st - 32);
    m->opt.stage = st >= 'A' && st <= CG_STAGE_LAST ? st : 'A';
    if (m->opt.difficulty > CG_DIFF_HARD) m->opt.difficulty = CG_DIFF_NORMAL;
    m->opt.music = m->opt.music != 0; m->opt.effects = m->opt.effects != 0;
    m->wipe = -1;
    m->verz = 5;
}

static void pick(CgMenu *m, int x, int y)
{
    int k = cg_menu_item_at(x, y);
    if (k >= 0) m->sel_pos = (cg_s16)k;
}

static void report(CgMenu *m, int choice, int idle)
{   /* EndMenu: DelScrLine wipe, then the result is returned */
    if (m->ended) return;
    m->ended = 1;
    m->wipe = 0;
    m->has_result = 1; m->choice = (cg_u8)choice; m->idle = (cg_u8)idle;
    m->res = m->opt;   /* the settings now (later changes do not count) */
}

/* a value one step on (dir +1) or back (-1): the stage stops at A / G, the others go round */
static void change(CgMenu *m, int item, int dir)
{
    switch (item) {
    case CG_MI_STAGE:
        if (dir > 0 && m->opt.stage < CG_STAGE_LAST) m->opt.stage++;
        if (dir < 0 && m->opt.stage > 'A') m->opt.stage--;
        break;
    case CG_MI_DIFFICULTY: m->opt.difficulty = (cg_u8)((m->opt.difficulty + (dir > 0 ? 1 : 2)) % 3); break;
    case CG_MI_MUSIC: m->opt.music = !m->opt.music; break;
    case CG_MI_EFFECTS: m->opt.effects = !m->opt.effects; break;
    }
}

static void press(CgMenu *m, int button)
{
    if (m->ended) return;
    switch (m->mouse_pos) {
    case CG_MI_START: report(m, CG_M_START, 0); break;
    case CG_MI_HISCORE: report(m, CG_M_HISC, 0); break;
    case CG_MI_STAGE:   /* the buttons held count the letter (cg_menu_step) */
        if (!m->stage_active) { m->stage_active = 1; m->verz = 5; m->stage_timer = m->verz + 1; }
        break;
    default:            /* one change per press */
        if (!m->toggle_lock) { change(m, m->mouse_pos, button == CG_MB_RIGHT ? -1 : 1); m->toggle_lock = 1; }
        break;
    }
}

void cg_menu_pointer(CgMenu *m, int x, int y)
{
    m->menu_cnt = 0;
    if (!m->ended) pick(m, x, y);
}

void cg_menu_select(CgMenu *m, int item)
{
    if (!m->ended && item >= 0 && item < CG_MENU_ITEMS) m->sel_pos = (cg_s16)item;
}

void cg_menu_down(CgMenu *m, int b, int x, int y)
{
    m->menu_cnt = 0;
    if (b == CG_MB_LEFT && x >= CG_MENU_HITEST_X && x < CG_MENU_W && y >= CG_MENU_HITEST_Y && y < CG_MENU_H) {
        report(m, CG_M_HITEST, 0);
        return;
    }
    pick(m, x, y);
    m->mouse_pos = m->sel_pos;
    if (b == CG_MB_LEFT) m->lmb = 1;
    else if (b == CG_MB_RIGHT) m->rmb = 1;
    else return;
    if (x >= 0 && cg_menu_item_at(x, y) < 0) return;   /* v2: a click beside the items chooses nothing (the Amiga: x < 0) */
    press(m, b);
}

void cg_menu_up(CgMenu *m, int b)
{
    if (b == CG_MB_LEFT) m->lmb = 0;
    else if (b == CG_MB_RIGHT) m->rmb = 0;
}

void cg_menu_key(CgMenu *m, int k)
{
    m->menu_cnt = 0;
    if (m->ended) return;
    switch (k) {
    case CG_MK_DOWN: m->sel_pos = (cg_s16)((m->sel_pos + 1) % CG_MENU_ITEMS); break;
    case CG_MK_UP: m->sel_pos = (cg_s16)((m->sel_pos + CG_MENU_ITEMS - 1) % CG_MENU_ITEMS); break;
    case CG_MK_HISC: report(m, CG_M_HISC, 0); break;
    case CG_MK_ENTER:
        m->mouse_pos = m->sel_pos;
        if (m->mouse_pos == CG_MI_STAGE) m->opt.stage = m->opt.stage < CG_STAGE_LAST ? (char)(m->opt.stage + 1) : 'A';
        else press(m, CG_MB_LEFT);
        break;
    case CG_MK_LEFT: case CG_MK_RIGHT:
        m->mouse_pos = m->sel_pos;
        change(m, m->sel_pos, k == CG_MK_RIGHT ? 1 : -1);
        break;
    case CG_MK_HITEST: report(m, CG_M_HITEST, 0); break;
    }
}

void cg_menu_set_stage(CgMenu *m, char letter)
{
    if (letter >= 'a' && letter <= 'z') letter = (char)(letter - 32);
    if (letter >= 'A' && letter <= CG_STAGE_LAST) m->opt.stage = letter;
}

static void step_wipe(CgMenu *m)
{   /* DelScrLine: 128 iterations, each clears one even line from the top and one odd line from the bottom; one WaitTOF
     * per 2 iterations (the rows: cg_menu_wiped). v2: over the CG_MENU_H rows shown (100 iterations, 50 frames) */
    if (++m->wipe >= CG_MENU_H / 4) m->wipe_done = 1;
}

void cg_menu_step(CgMenu *m)
{
    if (m->wipe < 0 && m->appear < CG_MENU_H / 4) m->appear++;   /* v2: the opening, 4 rows per frame */
    if (!m->ended && m->wipe < 0 && m->opt.idle_frames > 0 && ++m->menu_cnt >= m->opt.idle_frames) {
        report(m, m->opt.idle_next, 1);
        return;
    }
    if (m->wipe >= 0) {
        if (!m->wipe_done) step_wipe(m);
        return;
    }
    if (m->ended) return;
    m->mouse_pos = m->sel_pos;
    if (m->toggle_lock && !m->lmb && !m->rmb) m->toggle_lock = 0;
    if (m->stage_active && --m->stage_timer <= 0) {   /* 'updown' loop of game.s: wait verz+1 frames, step, speed up */
        if (m->verz > 1) m->verz--;
        if (m->lmb) change(m, CG_MI_STAGE, -1);
        if (m->rmb) change(m, CG_MI_STAGE, 1);
        m->stage_timer = (cg_s16)(m->verz + 1);
        if (!m->lmb && !m->rmb) m->stage_active = 0;
    }
}

int cg_menu_result(const CgMenu *m, int *choice, CgMenuOpt *s, int *idle)
{
    if (!m->wipe_done || !m->has_result) return 0;
    *choice = m->choice;
    *s = m->res;
    *idle = m->idle;
    return 1;
}

int cg_menu_shown(const CgMenu *m, int y)
{   /* the wipe's rows, in the same order: after frame f rows 2i and CG_MENU_H - 1 - 2i for i < 2f */
    int n = 2 * m->appear;
    return (y & 1) ? (CG_MENU_H - 1 - y) / 2 < n : y / 2 < n;
}

int cg_menu_music_volume(const CgMenu *m)
{   /* 50 wipe frames: 41 / 16 per frame, 128 at the end */
    int v;
    if (m->wipe < 0 || m->choice == CG_M_HISC || m->choice == CG_M_HITEST) return -1;
    v = 128 - ((m->wipe * 41) >> 4);
    return v > 0 ? v : 0;
}

int cg_menu_wiped(const CgMenu *m, int y)
{   /* frame f cleared i = 2f, 2f+1: rows 2i (from the top) and CG_MENU_H - 1 - 2i (from the bottom) */
    int n = m->wipe < 0 ? 0 : 2 * m->wipe;   /* iterations done */
    return (y & 1) ? (CG_MENU_H - 1 - y) / 2 < n : y / 2 < n;
}

/* ---------------------------------------------------------------- the menu font */
static const char FONT_CHARS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:-.";   /* make_menu.py FONT_CHARS */

static int rdw(const cg_u8 *p) { return (p[0] << 8) | p[1]; }
static cg_u32 rdl(const cg_u8 *p) { return (cg_u32)p[0] << 24 | (cg_u32)p[1] << 16 | (cg_u32)p[2] << 8 | p[3]; }

int cg_menu_font_init(CgMenuFont *ft, const cg_u8 *d, cg_u32 len)
{
    cg_u32 o;
    int n;
    if (len < 18) return 0;
    n = rdw(d);
    if (n != (int)sizeof(FONT_CHARS) - 1) return 0;
    ft->nchars = n; ft->cell_w = rdw(d + 2); ft->cell_h = rdw(d + 4); ft->ox = rdw(d + 6); ft->oy = rdw(d + 8);
    ft->space = rdw(d + 10);
    ft->col_label = (cg_u16)rdw(d + 12); ft->col_value = (cg_u16)rdw(d + 14); ft->col_hover = (cg_u16)rdw(d + 16);
    o = 18;
    ft->adv = (const cg_s8 *)(d + o); o += (cg_u32)n;
    ft->before = (const cg_s8 *)(d + o); o += (cg_u32)n;
    o = (o + 1) & ~1u;
    if (o + 2 > len) return 0;
    ft->npairs = rdw(d + o); o += 2;
    if (ft->npairs > CG_MENU_FONT_MAXPAIRS) return 0;
    ft->pairs = d + o; o += 4u * (cg_u32)ft->npairs;
    ft->rows = d + o;
    return o + 8u * (cg_u32)(n * ft->cell_h) <= len && ft->cell_w <= 32;
}

static int font_index(char c)
{
    int i;
    for (i = 0; FONT_CHARS[i]; i++) if (FONT_CHARS[i] == c) return i;
    return -1;
}

int cg_menu_font_layout(const CgMenuFont *ft, const char *t, int x, int *chr, int *cx, int max)
{
    int n = 0;
    for (; *t; t++) {
        int c = font_index(*t), nx, k;
        if (*t == ' ') { x += ft->space; continue; }
        if (c < 0) continue;
        if (n < max) { chr[n] = c; cx[n] = x - ft->ox; n++; }
        x += ft->adv[c];
        nx = font_index(t[1]);
        if (nx >= 0) {
            x += ft->before[nx];
            for (k = 0; k < ft->npairs; k++) {
                const cg_u8 *p = ft->pairs + 4 * k;
                if (p[0] == c && p[1] == nx) x += (cg_s8)p[2];
            }
        }
    }
    return n;
}

cg_u32 cg_menu_font_letter(const CgMenuFont *ft, int c, int r) { return rdl(ft->rows + 8 * (c * ft->cell_h + r)); }
cg_u32 cg_menu_font_shadow(const CgMenuFont *ft, int c, int r) { return rdl(ft->rows + 8 * (c * ft->cell_h + r) + 4); }
