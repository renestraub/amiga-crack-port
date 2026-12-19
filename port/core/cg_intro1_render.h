/* Software renderer of intro 1 (cg_intro1.h): desktop, iOS, web. Output 712 x 284 (each lores pixel twice, plus the
 * hires copyright line), 0x00RRGGBB. Data: build/assets/intro1/bin/intro1.bin (make_intro1.py): 0 the tables, 1 the page
 * 512 x 230, 2 Herby's 16 frames side by side (1536 x 72), 3 the logo (176 x 50); pixels: colour index, + 0x80 = drawn. */
#ifndef CG_INTRO1_RENDER_H
#define CG_INTRO1_RENDER_H
#include "cg_intro1.h"

#define CG_I1_W 356          /* visible frame, lores */
#define CG_I1_H 284
#define CG_I1_FB_W (2 * CG_I1_W)

typedef struct { cg_u8 buf[512 * 232]; } CgIntro1Render;   /* the page with the bobs (scratch) */

const cg_u8 *cg_intro1_tables(const cg_u8 *bin);   /* section 0: for cg_intro1_init */
/* text: 0 = v2: the text of intro 2 (the disk version had "(c) 1988 by LINEL Switzerland"), 1 = 1995 source "(c) 1988-95 by Rene Straub" */
void cg_intro1_render(const CgIntro1 *s, const cg_u8 *bin, int text, CgIntro1Render *r, cg_u32 *out);

#endif
