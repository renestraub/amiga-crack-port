/* Software renderer of the coconut game (cg_coconut.h): desktop, iOS, web. Output 320 x 256, 0x00RRGGBB. Data:
 * build/assets/coconut/bin/coconut.bin (make_coconut.py): 0 hupf, 1 anim, 2 move, 3 palette, 4 the digit strip (for
 * cg_coconut_init), 5 background 320 x 256, 6 Herby 26 x 112 x 57, 7 snake 7 x 80 x 28, 8 coconut + blank 2 x 32 x 16
 * (colour index, 255 = transparent), 9 the game font (pause text). */
#ifndef CG_COCONUT_RENDER_H
#define CG_COCONUT_RENDER_H
#include "cg_coconut.h"

#define CG_CCN_W 320
#define CG_CCN_H 256

typedef struct { cg_u8 scr[CG_CCN_W * CG_CCN_H]; } CgCoconutRender;   /* the picture (scratch) */

const cg_u8 *cg_coconut_section(const cg_u8 *bin, int i);
void cg_coconut_render(const CgCoconut *c, const cg_u8 *bin, CgCoconutRender *r, cg_u32 *out);

#endif
