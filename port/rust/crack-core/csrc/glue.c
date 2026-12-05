/* Glue between the C core (port/core: cg_game.c, cg_render.c, cg_music.c) and Rust (src/game.rs, src/music.rs): Rust
 * keeps CgGame, CgRender and CmPlayer opaque (their sizes from here) and reads the few values it needs through these
 * functions instead of mirroring the structs. Host only (snprintf). */
#include <stddef.h>
#include <stdio.h>
#include "cg_game.h"
#include "cg_render.h"
#include "cg_music.h"
#include "cg_menu.h"
#include "cg_intro1_render.h"
#include "cg_intro2_render.h"
#include "cg_hiscore_render.h"
#include "cg_coconut_render.h"
#include "cg_mixer.h"
#include "cg_flow.h"

/* ---- music */
size_t cmg_size(void) { return sizeof(CmPlayer); }
void cmg_volume(CmPlayer *p, unsigned v) { p->volume = (cg_u16)v; }
int cmg_error(const CmPlayer *p) { return p->error; }

/* ---- menu */
size_t cgm_size(void) { return sizeof(CgMenu); }
int cgm_selected(const CgMenu *m) { return m->mouse_pos; }

/* ---- intro 1 */
size_t cgi1_size(void) { return sizeof(CgIntro1); }
size_t cgi1r_size(void) { return sizeof(CgIntro1Render); }
int cgi1_phase(const CgIntro1 *s) { return s->phase; }

/* ---- intro 2 */
size_t cgi2_size(void) { return sizeof(CgIntro2); }
size_t cgi2r_size(void) { return sizeof(CgIntro2Render); }
int cgi2_phase(const CgIntro2 *s) { return s->phase; }
int cgi2_counter(const CgIntro2 *s) { return s->counter; }

/* ---- hall of fame */
size_t cgh_size(void) { return sizeof(CgHiscore); }
size_t cghr_size(void) { return sizeof(CgHiscoreRender); }
int cgh_result(const CgHiscore *h) { return h->result; }
int cgh_cheat(const CgHiscore *h) { return h->cheat; }
int cgh_closed(const CgHiscore *h) { return h->closed; }
int cgh_img_x(const CgHiscore *h) { return h->img_x; }
void cgh_set_blink(CgHiscore *h, int on) { h->blink = (cg_u8)(on != 0); }
int cgh_take_saved(CgHiscore *h) { int s = h->saved; h->saved = 0; return s; }
const CgHiEntry *cgh_entries(const CgHiscore *h) { return h->entries; }

/* ---- coconut game */
size_t cgc_size(void) { return sizeof(CgCoconut); }
size_t cgcr_size(void) { return sizeof(CgCoconutRender); }
int cgc_nuts(const CgCoconut *c) { return c->nut_counter; }
int cgc_paused(const CgCoconut *c) { return c->paused; }
void cgc_probe(const CgCoconut *c, int *o) { o[0] = c->h.x; o[1] = c->h.img; o[2] = c->n.x; o[3] = c->n.img; }

/* ---- flow */
size_t cgf_size(void) { return sizeof(CgFlow); }

/* ---- mixer */
size_t cgx_size(void) { return sizeof(CgMixer); }

/* ---- game */
size_t cgg_size(void) { return sizeof(CgGame); }
size_t cgr_size(void) { return sizeof(CgRender); }

/* read-only values for Rust (Game::probe and the accessors); the order is P_* of src/game.rs */
void cgg_probe(const CgGame *g, cg_s32 *o)
{
    o[0] = g->bx; o[1] = g->by; o[2] = g->fall; o[3] = g->fh; o[4] = g->fv; o[5] = g->size; o[6] = g->revers;
    o[7] = g->autop; o[8] = g->kept; o[9] = g->mous_x; o[10] = g->pad_x; o[11] = g->phase; o[12] = g->lives;
    o[13] = g->laser; o[14] = g->hold; o[15] = g->door; o[16] = g->twoball; o[17] = g->twoschl; o[18] = g->game_paused;
    o[19] = g->demo; o[20] = g->level_no; o[21] = g->score; o[22] = g->sound_on; o[23] = g->quitting;
    o[24] = (cg_s32)g->frame; o[25] = g->pic_no; o[26] = g->power; o[27] = g->power_soll; o[28] = g->stage;
}

static cg_u32 ck8(const cg_u8 *v, int n) { cg_u32 s = 0; int i; for (i = 0; i < n; i++) s += (cg_u32)(i + 1) * v[i]; return s; }
static cg_u32 ck16(const cg_s16 *v, int n) { cg_u32 s = 0; int i; for (i = 0; i < n; i++) s += (cg_u32)(i + 1) * (cg_u32)v[i]; return s; }

/* one line of game state (Game::trace; the format of the former C vs Rust trace comparison) */
int cgg_trace(const CgGame *g, char *buf, int n)
{
    return snprintf(buf, (size_t)n,
        "f%u ph%d b%d,%d,%d,%d b2%d,%d,%d,%d,%d m%d sz%d ext%d dr%d sc%d li%d pw%d/%d sd%08x k%d fa%d,%d,%d,%d sh%d "
        "en%d,%d,%d,%d,%d aw%d lo%d,%d hf%d lc%d cc%d,%d z%08x fl%08x,%08x pc%08x pl%d,%d,%d fn%d ex%d rp%d sl%d",
        g->frame, g->phase, g->bx, g->by, g->bdx, g->bdy, g->twoball, g->b2x, g->b2y, g->b2dx, g->b2dy, g->mous_x, g->size,
        g->ext, g->door, g->score, g->lives, g->power, g->power_soll, g->seed, g->kept, g->fall, g->fh, g->fv, g->bonus_type,
        g->shot_v, g->en_on, g->en_on ? g->en.v : 0, g->en_on ? g->en.h : 0, g->en_on ? g->en.t : 0, g->en_on ? g->en.ps : 0,
        g->away, g->loch_cnt, g->loch_dir, g->hole_frame, g->lcnt, g->c1cnt, g->c2cnt, ck8(g->z, 190), ck8(g->fl, 176),
        ck8(g->fkeep, 176), ck16(g->pw_col, 25), g->place, g->points, g->hi_score, g->fade_n, g->exp_k, g->rp_k, g->slide_x);
}
