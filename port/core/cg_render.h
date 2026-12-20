/* Software renderer of the game screen (desktop, iOS, web): draws the C core's picture (CgView, the snapshot taken at
 * the compose points) and colours it with the copper list of the original (colour changes per line, EHB half bright,
 * fades, power tower, colour cycling), as Game::compose / Game::render of the former Rust port/rust/crack-core/src/game.rs.
 * Output: 320 x 200 pixels 0x00RRGGBB. Graphics: build/assets/game/bin/gfx.bin (make_game.py); the enemy sprites from
 * the core's enemy.bin (CgAssets). Not for the Amiga, which draws with its custom chips (port/amiga/game/game.c). */
#ifndef CG_RENDER_H
#define CG_RENDER_H
#include "cg_game.h"

#define CG_W 320
#define CG_H 200

typedef struct {
    const cg_u8 *sec[16];          /* the sections of gfx.bin (see make_game.py) */
    cg_u32 font_len;
    cg_s16 c1init[16], c2init[32]; /* colour cycling registers before the first step (the copper list's values) */
    cg_s16 n1, n2;
    cg_s16 base_level, base_pic;   /* the background built in base (-1: none) */
    cg_u8 layer_ok;
    cg_u8 z[176], fkeep[176], fade[176], rub[12];   /* the bricks drawn into layer (rub: rub_key of cg_render.c) */
    cg_u8 base[CG_W * CG_H], layer[CG_W * CG_H], idx[CG_W * CG_H];   /* colour indices, + 32 = half bright */
} CgRender;

int cg_render_init(CgRender *r, const cg_u8 *gfx, cg_u32 len);   /* 0: not a gfx.bin */
void cg_render(CgRender *r, const CgGame *g, cg_u32 *out);       /* the frame after the last step (or input) */
/* item 40: the moving objects a / 256 of the way from the step before to the last step (256 = cg_render), for a
 * display faster than 50 Hz: a = the time since the last step / 20 ms */
void cg_render_at(CgRender *r, const CgGame *g, int a, cg_u32 *out);

#endif
