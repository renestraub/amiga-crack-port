/* The frame CSV of the player model (v2, René 2026-12-30): one line per step of a game, the same for the replay of a
 * player's recording (replay.c --frames) and for the level bot's runs (levelbot.c --trace), so that
 * port/tools/levels/fit_player.py measures both with the same code. The columns: replay.c. Header only (the two
 * tools include it). */
#ifndef FRAME_CSV_H
#define FRAME_CSV_H
#include <stdio.h>
#include "cg_game.h"

static inline int fc_bricks(const CgGame *g)
{
    int i, n = 0;
    for (i = 14; i < 190; i++) if (g->z[i] != 0 && (g->z[i] & 31) != 8) n++;
    return n;
}

static inline void fc_header(FILE *fp)
{
    int i;
    fprintf(fp, "step,game,stage,level,diff,phase,paused,kept,lives,score,bricks,hand,pad,size,door,laser,magnet");
    for (i = 0; i <= CG_XBALLS; i++) fprintf(fp, ",b%don,b%dx,b%dy,b%dvx,b%dvy", i, i, i, i, i);
    for (i = 0; i < CG_FALLS; i++) fprintf(fp, ",f%dtype,f%dx,f%dv,f%ddy", i, i, i, i);
    for (i = 0; i < CG_FOE_N; i++) fprintf(fp, ",e%dtype,e%dx,e%dy", i, i, i);
    fprintf(fp, ",ev\n");
}

/* the step's events (ev, at least 64 bytes) from its sounds and the enemies' ignore counters (ign: kept between the
 * calls, zeroed at a game's start; a hit starts the count) */
static inline void fc_events(const CgGame *g, const CgSound *s, int n, cg_u8 ign[CG_FOE_N][1 + CG_XBALLS], char *ev)
{
    int i, k, e = 0;
    for (i = 0; i < n && e < 40; i++) {
        char c = s[i].snd == CG_SND_PADDLE ? 'P' : s[i].snd == CG_SND_BRICK ? 'K' : s[i].snd == CG_SND_WALL ? 'W' :
                 s[i].snd == CG_SND_SHOT ? 'S' : s[i].snd == CG_SND_EXPLOSION ? 'X' : 0;
        if (c) ev[e++] = c;
    }
#if CG_ENEMY2
    for (i = 0; i < CG_FOE_N; i++)
        for (k = 0; k <= CG_XBALLS; k++) {
            cg_u8 v = g->foe[i].ign[k];
            if (v > ign[i][k] && e < 60) { ev[e++] = 'H'; ev[e++] = (char)('0' + k); }
            ign[i][k] = v;
        }
#else
    (void)g; (void)ign; (void)k;
#endif
    ev[e] = 0;
}

static inline void fc_line(FILE *fp, const CgGame *g, unsigned long step, int game, const char *ev)
{
    int i;
    fprintf(fp, "%lu,%d,%c,%d,%d,%d,%d,%d,%d,%ld,%d,%d,%d,%d,%d,%d,%d", step, game, 'A' + g->stage, g->level_no,
            g->opt.difficulty, g->phase, g->game_paused, g->kept, g->lives, (long)g->score, fc_bricks(g), g->hand_x,
            g->mous_x, g->size, g->door_k, g->laser, g->hold);
    for (i = 0; i <= CG_XBALLS; i++) {
        const CgXBall *b = i == 0 ? &g->b : &g->xb[i - 1];
        double k = g->ball_sub * (8.0 - b->slow) / 8.0 / CG_FIX;
        int on = i == 0 ? (g->phase == CG_PLAY && !g->kept) : i <= g->xballs;
        fprintf(fp, ",%d,%.2f,%.2f,%.3f,%.3f", on, (double)b->x / CG_FIX, (double)b->y / CG_FIX, b->vx * k, b->vy * k);
    }
    for (i = 0; i < CG_FALLS; i++) {
        const CgFall *f = &g->fall[i];
        fprintf(fp, ",%d,%d,%d,%d", f->type, f->type ? CG_FALL_X(f->h) : 0, f->v, f->dy);
    }
    for (i = 0; i < CG_FOE_N; i++) {
#if CG_ENEMY2
        const CgFoe *e = &g->foe[i];
        if (e->on) fprintf(fp, ",%d,%.1f,%.1f", e->type, e->x / 16.0, e->y / 16.0);
        else fprintf(fp, ",255,0,0");
#else
        fprintf(fp, ",255,0,0");
#endif
    }
    fprintf(fp, ",%s\n", ev);
}

#endif
