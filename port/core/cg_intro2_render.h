/* Software renderer of intro 2 (cg_intro2.h): desktop, iOS, web. Output 640 x 230 (208 lores rows, each pixel twice,
 * and the hires copyright line below), 0x00RRGGBB. Data: build/assets/intro2/bin/intro2.bin (make_intro2.py): 0 anim,
 * 1 scroll (for cg_intro2_init), 2 font, 3 scroller mask (20 x 18 bytes), 4 palette (32 x R, G, B), 5 the picture
 * 320 x 230, 6 the stone 144 x 36, 7 the Herby sheet 1600 x 72 (colour index, + 0x80 = drawn). */
#ifndef CG_INTRO2_RENDER_H
#define CG_INTRO2_RENDER_H
#include "cg_intro2.h"

#define CG_I2_W 320
#define CG_I2_H 230
#define CG_I2_FB_W (2 * CG_I2_W)
#define CG_I2_VR 208   /* lores rows shown (display window 56..264), the hires text below */

typedef struct { cg_u8 idx[CG_I2_W * CG_I2_VR]; } CgIntro2Render;   /* the picture (scratch) */

const cg_u8 *cg_intro2_section(const cg_u8 *bin, int i);
void cg_intro2_render(const CgIntro2 *s, const cg_u8 *bin, CgIntro2Render *r, cg_u32 *out);

#endif
