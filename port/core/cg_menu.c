/* The main menu: see cg_menu.h. Same functions and order as the former Rust menu.rs. */
#include "cg_menu.h"

static const cg_s16 BANDS[6][2] = {{36, 54}, {54, 64}, {64, 80}, {80, 108}, {108, 148}, {148, CG_MENU_H}};   /* much..much5 (the last to 212 in the 256-row original) */

void cg_menu_init(CgMenu *m, const CgMenuOpt *o)
{
    unsigned char *p = (unsigned char *)m;
    unsigned int i;
    char st = o->stage;
    for (i = 0; i < sizeof(*m); i++) p[i] = 0;
    m->opt = *o;
    if (st >= 'a' && st <= 'z') st = (char)(st - 32);
    m->joy2 = o->joystick; m->ccn = o->coconut;
    m->stage = (cg_u8)(st >= 'A' && st <= 'O' ? st : 'A');
    m->wipe = -1;
    m->verz = 5;
    m->sprite = 1;
}

/* the item under the pointer, -1 = none (title, ground and outside: the selection stays) */
static int item_at(int x, int y)
{
    int k;
    if (x < 0 || x >= CG_MENU_W || y < 0 || y >= CG_MENU_H) return -1;
    if (x >= 205 && y >= 40 && y < 100) return 6;   /* the STAGE column (text + letter sprite) */
    for (k = 0; k < 6; k++) if (y >= BANDS[k][0] && y < BANDS[k][1]) return k;
    return -1;
}

static void pick(CgMenu *m, int x, int y)
{
    int k = item_at(x, y);
    if (k >= 0) m->sel_pos = (cg_s16)k;
}

static void report(CgMenu *m, int choice, int idle)
{   /* EndMenu: sprite off, DelScrLine wipe, then the result is returned */
    if (m->ended) return;
    m->ended = 1;
    m->wipe = 0;
    m->has_result = 1; m->choice = (cg_u8)choice; m->idle = (cg_u8)idle;
    m->res_stage = m->stage; m->res_joy2 = m->joy2; m->res_ccn = m->ccn;   /* the settings now (later changes do not count) */
}

static void press(CgMenu *m)
{
    static const cg_u8 C[4] = {CG_M_EDIT, CG_M_ONE, CG_M_TWO, CG_M_BATTLE};
    if (m->ended) return;
    switch (m->mouse_pos) {
    case 0: case 1: case 2: case 3: report(m, C[m->mouse_pos], 0); break;
    case 4: if (!m->toggle_lock) { m->joy2 = !m->joy2; m->toggle_lock = 1; } break;
    case 5: if (!m->toggle_lock) { m->ccn = !m->ccn; m->toggle_lock = 1; } break;
    case 6: if (!m->stage_active) { m->stage_active = 1; m->verz = 5; m->stage_timer = m->verz + 1; } break;
    }
}

void cg_menu_pointer(CgMenu *m, int x, int y)
{
    m->menu_cnt = 0;
    if (!m->ended) pick(m, x, y);
}

void cg_menu_select(CgMenu *m, int item)
{
    if (!m->ended && item >= 0 && item < 7) m->sel_pos = (cg_s16)item;
}

void cg_menu_down(CgMenu *m, int b, int x, int y)
{
    m->menu_cnt = 0;
    if (b == CG_MB_LEFT && x >= 0 && x < CG_MENU_W && y >= 0 && y < CG_MENU_TITLE_H) { report(m, CG_M_COCONUT, 0); return; }
    if (b == CG_MB_LEFT && x >= CG_MENU_HITEST_X && x < CG_MENU_W && y >= CG_MENU_HITEST_Y && y < CG_MENU_H) {
        report(m, CG_M_HITEST, 0);
        return;
    }
    pick(m, x, y);
    m->mouse_pos = m->sel_pos;
    if (b == CG_MB_LEFT) m->lmb = 1;
    else if (b == CG_MB_RIGHT) m->rmb = 1;
    press(m);
}

void cg_menu_up(CgMenu *m, int b)
{
    if (b == CG_MB_LEFT) m->lmb = 0;
    else if (b == CG_MB_RIGHT) m->rmb = 0;
}

void cg_menu_key(CgMenu *m, int k)
{
    m->menu_cnt = 0;
    switch (k) {
    case CG_MK_DOWN: m->sel_pos = (cg_s16)((m->sel_pos + 1) % 7); break;
    case CG_MK_UP: m->sel_pos = (cg_s16)((m->sel_pos + 6) % 7); break;
    case CG_MK_HISC: report(m, CG_M_HISC, 0); break;
    case CG_MK_COCONUT: report(m, CG_M_COCONUT, 0); break;
    case CG_MK_ENTER: press(m); break;
    case CG_MK_HITEST: report(m, CG_M_HITEST, 0); break;
    }
}

void cg_menu_set_stage(CgMenu *m, char letter)
{
    if (letter >= 'a' && letter <= 'z') letter = (char)(letter - 32);
    if (letter >= 'A' && letter <= 'O') m->stage = (cg_u8)letter;
}

static void step_wipe(CgMenu *m)
{   /* DelScrLine: 128 iterations, each clears one even line from the top and one odd line from the bottom; one WaitTOF
     * per 2 iterations (the rows: cg_menu_wiped). v2: over the CG_MENU_H rows shown (100 iterations, 50 frames) */
    if (++m->wipe >= CG_MENU_H / 4) m->wipe_done = 1;
}

void cg_menu_step(CgMenu *m)
{
    if (!m->ended && m->wipe < 0 && m->opt.idle_frames > 0 && ++m->menu_cnt >= m->opt.idle_frames) {
        report(m, m->opt.idle_next, 1);
        return;
    }
    if (m->wipe >= 0) {
        if (!m->wipe_done) { step_wipe(m); m->sprite = 0; }
        return;
    }
    if (m->ended) return;
    m->sprite = 1;
    m->mouse_pos = m->sel_pos;
    if (m->toggle_lock && !m->lmb && !m->rmb) m->toggle_lock = 0;
    if (m->stage_active && --m->stage_timer <= 0) {   /* 'updown' loop of game.s: wait verz+1 frames, step, speed up */
        if (m->verz > 1) m->verz--;
        if (m->lmb && m->stage > 'A') m->stage--;
        if (m->rmb && m->stage < 'O') m->stage++;
        m->stage_timer = (cg_s16)(m->verz + 1);
        if (!m->lmb && !m->rmb) m->stage_active = 0;
    }
}

int cg_menu_result(const CgMenu *m, int *choice, CgMenuOpt *s, int *idle)
{
    if (!m->wipe_done || !m->has_result) return 0;
    *choice = m->choice;
    *s = m->opt;
    s->stage = (char)m->res_stage; s->joystick = m->res_joy2; s->coconut = m->res_ccn;
    *idle = m->idle;
    return 1;
}

int cg_menu_wiped(const CgMenu *m, int y)
{   /* frame f cleared i = 2f, 2f+1: rows 2i (from the top) and CG_MENU_H - 1 - 2i (from the bottom) */
    int n = m->wipe < 0 ? 0 : 2 * m->wipe;   /* iterations done */
    return (y & 1) ? (CG_MENU_H - 1 - y) / 2 < n : y / 2 < n;
}
