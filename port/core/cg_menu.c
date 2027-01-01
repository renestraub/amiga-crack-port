/* The main menu: see cg_menu.h. v2 menu rework (René 2026-12-12). */
#include "cg_menu.h"

/* ---------------------------------------------------------------- layout and texts */
static const char *const LABEL[CG_MENU_ITEMS] = {"START", "HISCORE", "HOW TO PLAY", "ABOUT", "STAGE", "DIFFICULTY", "MUSIC",
                                                 "EFFECTS"};   /* v2: no colons (René 2026-12-23, room for the buttons) */
static const char *const STAGES[CG_STAGES] = {"A", "B", "C", "D", "E", "F"};   /* v2: F = the start stage */
static const char *const DIFF[3] = {"EASY", "MID", "HARD"};   /* v2 (René 2026-12-27): MID, was NORMAL */

int cg_menu_item_y(int item)
{   /* START, HISCORE, CG_MENU_GAP1 rows, HOW TO PLAY, ABOUT, CG_MENU_GAP rows (before 2026-12-21 a whole empty line),
     * STAGE .. EFFECTS */
    if (item < 0 || item >= CG_MENU_ITEMS) item = 0;
    return CG_MENU_TEXT_Y + CG_MENU_LINE_H * item + (item >= CG_MI_HOWTO ? CG_MENU_GAP1 : 0) + (item >= CG_MI_STAGE ? CG_MENU_GAP : 0);
}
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
 * CG_MENU_BAND_UP rows above its letters (the outline and the room between the lines, the letters in its middle) */
int cg_menu_item_at(int x, int y)
{
    int k;
    if (x < CG_MENU_SLAB_X0 || x >= CG_MENU_SLAB_X1) return -1;
    for (k = 0; k < CG_MENU_ITEMS; k++) {
        int y0 = cg_menu_item_y(k) - CG_MENU_BAND_UP;
        if (y >= y0 && y < y0 + CG_MENU_LINE_H) return k;
    }
    return -1;
}

/* v2 (René 2026-12-23): the previous / next buttons of STAGE and DIFFICULTY */
int cg_menu_button_x(int item, int dir)
{
    if (item != CG_MI_STAGE && item != CG_MI_DIFFICULTY) return -1;
    if (dir < 0) return CG_MENU_BTN_PREV_X;
    return item == CG_MI_STAGE ? CG_MENU_BTN_STAGE_X : CG_MENU_BTN_DIFF_X;
}

/* a hit: the square and one pixel around it (the gaps to the texts are 2..3 pixels) */
int cg_menu_button_at(int x, int y, int *dir)
{
    int item, d;
    for (item = CG_MI_STAGE; item <= CG_MI_DIFFICULTY; item++) {
        int y0 = cg_menu_item_y(item) - CG_MENU_BTN_UP;
        if (y < y0 - 1 || y > y0 + CG_MENU_BTN_H) continue;
        for (d = -1; d <= 1; d += 2) {
            int x0 = cg_menu_button_x(item, d);
            if (x >= x0 - 1 && x <= x0 + CG_MENU_BTN_W) { *dir = d; return item; }
        }
    }
    return -1;
}

/* v2 (René 2026-12-25): a click on STAGE, DIFFICULTY, MUSIC or EFFECTS counts only on a button or on the value's
 * letters, not on the label or the gaps. The values' ink (letter, outline, shadow) from the pen at CG_MENU_VALUE_X:
 * columns -1 .. VALUE_INK (the last one) in the menu font; flow_test.c checks the table against art/menu_font.png. */
static const cg_u8 STAGE_INK[CG_STAGES] = {12, 10, 10, 10, 9, 9};   /* A..F */
static const cg_u8 DIFF_INK[3] = {42, 30, 47};                          /* EASY, MID, HARD */
enum { ON_INK = 22, OFF_INK = 29 };
int cg_menu_value_ink(const CgMenu *m, int item)
{
    switch (item) {
    case CG_MI_STAGE: return m->opt.stage >= 'A' && m->opt.stage <= CG_STAGE_LAST ? STAGE_INK[m->opt.stage - 'A'] : STAGE_INK[0];
    case CG_MI_DIFFICULTY: return DIFF_INK[m->opt.difficulty <= CG_DIFF_HARD ? m->opt.difficulty : CG_DIFF_NORMAL];
    case CG_MI_MUSIC: return m->opt.music ? ON_INK : OFF_INK;
    case CG_MI_EFFECTS: return m->opt.effects ? ON_INK : OFF_INK;
    default: return -1;
    }
}

/* a hit: the ink and one pixel around it, the rows of the buttons' squares (+ one around, as cg_menu_button_at) */
int cg_menu_value_at(const CgMenu *m, int x, int y)
{
    int item;
    for (item = CG_MI_STAGE; item <= CG_MI_EFFECTS; item++) {
        int y0 = cg_menu_item_y(item) - CG_MENU_BTN_UP;
        if (y < y0 - 1 || y > y0 + CG_MENU_BTN_H) continue;
        if (x >= CG_MENU_VALUE_X - 2 && x <= CG_MENU_VALUE_X + cg_menu_value_ink(m, item) + 1) return item;
    }
    return -1;
}

/* the upright triangles (as the menu font, René 2026-12-24), placed in the 12 x 14 square: back columns 3..6, on 4..7
 * (with the shadow one right both are centred) */
static const cg_u16 ARROW[2][CG_MENU_ARROW_H] = {
    {0x0200, 0x0600, 0x0e00, 0x1e00, 0x0e00, 0x0600, 0x0200},   /* back */
    {0x0800, 0x0c00, 0x0e00, 0x0f00, 0x0e00, 0x0c00, 0x0800}};  /* on */
unsigned cg_menu_arrow_row(int dir, int r) { return r >= 0 && r < CG_MENU_ARROW_H ? ARROW[dir > 0][r] : 0; }

/* v2 (2026-12-27; was make_menu.py carve): the slab's greys dark to light (fixed colours, the copper never changes them) */
static const cg_u8 GREYS[8] = {0, 21, 22, 23, 24, 25, 12, 19};
int cg_menu_carve(int c, int x, int y)
{
    int k;
    if (y == 0 || x == 0) return 0;
    if (y == CG_MENU_BTN_H - 1 || x == CG_MENU_BTN_W - 1) return 19;
    for (k = 0; k < 8; k++)
        if (GREYS[k] == c) return GREYS[k > 2 ? k - 2 : 0];
    return c;
}

/* ---------------------------------------------------------------- state */
void cg_menu_init_back(CgMenu *m, const CgMenuOpt *o, int item)
{
    cg_menu_init(m, o);
    m->appear = CG_MENU_FADE_IN;
    if (item >= 0 && item < CG_MENU_ITEMS) { m->sel_pos = (cg_s16)item; m->mouse_pos = (cg_s16)item; }
}

void cg_menu_init(CgMenu *m, const CgMenuOpt *o)
{
    unsigned char *p = (unsigned char *)m;
    unsigned int i;
    CgMenuOpt opt = *o;   /* first: o may lie inside m (the Amiga passes &m->res) */
    char st = opt.stage;
    for (i = 0; i < sizeof(*m); i++) p[i] = 0;
    m->opt = opt;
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
    if (choice == CG_M_HOWTO || choice == CG_M_ABOUT) m->wipe_done = 1;   /* v2: the page at once, no fade */
}

/* v2 (René 2026-12-21): a STAGE press steps at once (left button on, right back, going round as the other items);
 * held, it repeats after STAGE_HOLD frames, faster and faster, and stops at A / G (the original's 'updown' loop: left
 * back, right on, the first step only after 6 frames held, so a short click did nothing) */
enum { STAGE_HOLD = 20, STAGE_VERZ = 5 };

/* a value one step on (dir +1) or back (-1): the stage stops at A / G (round: goes round), the others go round */
static void change_round(CgMenu *m, int item, int dir, int round)
{
    switch (item) {
    case CG_MI_STAGE:
        if (dir > 0) m->opt.stage = m->opt.stage < CG_STAGE_LAST ? (char)(m->opt.stage + 1) : round ? 'A' : m->opt.stage;
        if (dir < 0) m->opt.stage = m->opt.stage > 'A' ? (char)(m->opt.stage - 1) : round ? CG_STAGE_LAST : m->opt.stage;
        break;
    case CG_MI_DIFFICULTY: m->opt.difficulty = (cg_u8)((m->opt.difficulty + (dir > 0 ? 1 : 2)) % 3); break;
    case CG_MI_MUSIC: m->opt.music = !m->opt.music; break;
    case CG_MI_EFFECTS: m->opt.effects = !m->opt.effects; break;
    }
}
static void change(CgMenu *m, int item, int dir) { change_round(m, item, dir, 0); }

static void press(CgMenu *m, int button)
{
    if (m->ended) return;
    switch (m->mouse_pos) {
    case CG_MI_START: report(m, CG_M_START, 0); break;
    case CG_MI_HISCORE: report(m, CG_M_HISC, 0); break;
    case CG_MI_HOWTO: report(m, CG_M_HOWTO, 0); break;
    case CG_MI_ABOUT: report(m, CG_M_ABOUT, 0); break;
    case CG_MI_STAGE:   /* one step now, the buttons held count on (cg_menu_step) */
        if (!m->stage_active) {
            change_round(m, CG_MI_STAGE, button == CG_MB_RIGHT ? -1 : 1, 1);
            m->stage_active = 1; m->verz = STAGE_VERZ; m->stage_timer = STAGE_HOLD;
        }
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
    if (b == CG_MB_LEFT && x >= CG_MENU_HITEST_X0 && x < CG_MENU_HITEST_X1 && y >= CG_MENU_HITEST_Y0 && y < CG_MENU_HITEST_Y1) {
        report(m, CG_M_HITEST, 0);
        return;
    }
    pick(m, x, y);
    m->mouse_pos = m->sel_pos;
    if (b == CG_MB_LEFT) m->lmb = 1;
    else if (b == CG_MB_RIGHT) m->rmb = 1;
    else return;
    if (x >= 0 && cg_menu_item_at(x, y) < 0) return;   /* v2: a click beside the items chooses nothing (the Amiga: x < 0) */
    if (x >= 0 && !m->ended) {   /* v2: a previous / next button, with either mouse button */
        int dir, item = cg_menu_button_at(x, y, &dir);
        if (item == CG_MI_STAGE && !m->stage_active) {   /* one step now; held, it counts on (cg_menu_step) */
            change_round(m, item, dir, 1);
            m->stage_active = 1; m->btn_dir = (cg_s8)dir; m->verz = STAGE_VERZ; m->stage_timer = STAGE_HOLD;
        }
        if (item == CG_MI_DIFFICULTY && !m->toggle_lock) { change(m, item, dir); m->toggle_lock = 1; }
        if (item >= 0) return;
        /* v2 (René 2026-12-25): on a line with a value only the value's letters count (the label, the gaps: nothing;
         * the line still lights up under the pointer); START and HISCORE: the whole line */
        if (m->mouse_pos >= CG_MI_STAGE && cg_menu_value_at(m, x, y) != m->mouse_pos) return;
    }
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
{   /* the original: the DelScrLine wipe (128 iterations, 2 per frame); v2: the fade out, CG_MENU_FADE_OUT frames */
    if (++m->wipe >= CG_MENU_FADE_OUT) m->wipe_done = 1;
}

void cg_menu_step(CgMenu *m)
{
    if (m->wipe < 0 && m->appear < CG_MENU_FADE_IN) m->appear++;   /* v2: the fade in */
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
    if (m->stage_active && !m->lmb && !m->rmb) { m->stage_active = 0; m->btn_dir = 0; }   /* let go: the next press steps at once */
    else if (m->stage_active && --m->stage_timer <= 0) {   /* held ('updown' of game.s): step, wait verz+1 frames, faster */
        if (m->verz > 1) m->verz--;
        if (m->btn_dir) change(m, CG_MI_STAGE, m->btn_dir);   /* v2: on a button: its direction, any mouse button */
        else if (m->lmb) change(m, CG_MI_STAGE, 1);
        if (!m->btn_dir && m->rmb) change(m, CG_MI_STAGE, -1);
        m->stage_timer = (cg_s16)(m->verz + 1);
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

int cg_menu_fade_up(const CgMenu *m) { return m->appear; }
int cg_menu_fade_down(const CgMenu *m) { return m->wipe < 0 ? 0 : m->wipe; }

int cg_menu_music_volume(const CgMenu *m)
{   /* 16 fade out frames, squared (ear-shaped) curve: 128 * (1 - wipe/16)^2, 0 at the end */
    int r;
    if (m->wipe < 0 || m->choice == CG_M_HISC || m->choice == CG_M_HITEST || m->choice == CG_M_HOWTO ||
        m->choice == CG_M_ABOUT) return -1;
    r = CG_MENU_FADE_OUT - m->wipe;   /* 16..0 */
    if (r <= 0) return 0;
    return (int)(((unsigned)r * (unsigned)r) >> 1);
}

/* ---------------------------------------------------------------- the menu font (v2 2026-12-27: and the small font) */

static int rdw(const cg_u8 *p) { return (p[0] << 8) | p[1]; }
static cg_u32 rdl(const cg_u8 *p) { return (cg_u32)p[0] << 24 | (cg_u32)p[1] << 16 | (cg_u32)p[2] << 8 | p[3]; }

int cg_menu_font_init(CgMenuFont *ft, const cg_u8 *d, cg_u32 len)
{
    cg_u32 o;
    int n;
    if (len < 18) return 0;
    n = rdw(d);
    if (n < 1 || n > 64) return 0;
    ft->nchars = n; ft->cell_w = rdw(d + 2); ft->cell_h = rdw(d + 4); ft->ox = rdw(d + 6); ft->oy = rdw(d + 8);
    ft->space = rdw(d + 10);
    ft->col_label = (cg_u16)rdw(d + 12); ft->col_value = (cg_u16)rdw(d + 14); ft->col_hover = (cg_u16)rdw(d + 16);
    o = 18;
    ft->chars = (const char *)(d + o); o += (cg_u32)n;   /* make_menu.py font_block: the chars, padded to even */
    o = (o + 1) & ~1u;
    if (o + 2u * (cg_u32)n > len) return 0;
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

static int font_index(const CgMenuFont *ft, char c)
{
    int i;
    if (!c) return -1;
    for (i = 0; i < ft->nchars; i++) if (ft->chars[i] == c) return i;
    return -1;
}

int cg_menu_font_layout(const CgMenuFont *ft, const char *t, int x, int *chr, int *cx, int max)
{
    int n = 0;
    for (; *t; t++) {
        int c = font_index(ft, *t), nx, k;
        if (*t == ' ') { x += ft->space; continue; }
        if (c < 0) continue;
        if (n < max) { chr[n] = c; cx[n] = x - ft->ox; n++; }
        x += ft->adv[c];
        nx = font_index(ft, t[1]);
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

int cg_menu_font_width(const CgMenuFont *ft, const char *t)
{   /* the first glyph's first letter column to the last glyph's last one (cell columns: bit 31 = column 0) */
    int chr[48], cx[48], n = cg_menu_font_layout(ft, t, 0, chr, cx, 48), r, last = 0;
    cg_u32 a = 0, b = 0;
    if (n <= 0) return 0;
    for (r = 0; r < ft->cell_h; r++) { a |= rdl(ft->rows + 8 * (chr[0] * ft->cell_h + r)); b |= rdl(ft->rows + 8 * (chr[n - 1] * ft->cell_h + r)); }
    while (b && !(b & 1)) { b >>= 1; last++; }
    last = 31 - last;   /* the last letter column of the last glyph */
    r = 0;
    while (a && !(a & 0x80000000u)) { a <<= 1; r++; }
    return cx[n - 1] + last - (cx[0] + r) + 1;
}

cg_u32 cg_menu_font_letter(const CgMenuFont *ft, int c, int r) { return rdl(ft->rows + 8 * (c * ft->cell_h + r)); }
cg_u32 cg_menu_font_outline(const CgMenuFont *ft, int c, int r) { return rdl(ft->rows + 8 * (c * ft->cell_h + r) + 4); }
/* v2 (René 2026-12-24): the picture has no shadow; it is letter + outline, 1 px right and 1 px down */
cg_u32 cg_menu_font_shadow(const CgMenuFont *ft, int c, int r)
{
    const cg_u8 *p = ft->rows + 8 * (c * ft->cell_h + r);
    cg_u32 s = rdl(p) | rdl(p + 4);
    if (r > 0) s |= (rdl(p - 8) | rdl(p - 4)) >> 1;
    return s;
}
