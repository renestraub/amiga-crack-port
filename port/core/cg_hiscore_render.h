/* Software renderer of the hall of fame (cg_hiscore.h): desktop, iOS, web. Output 320 x 200, 0x00RRGGBB. Data:
 * build/assets/hiscore/bin/hiscore.bin (make_hiscore.py): 0 anim (for cg_hiscore_init), 1 picture 320 x 200, 2 initial
 * colours 32 words, 3 copper events (count, then line, register, value words), 4 list window mask 22 x 160, 5 font,
 * 6 Herby's 23 frames of 64 x 72 (colour index, + 0x80 = drawn), 7 the default list (100 x 8 name characters + score / 10
 * as a big-endian long). */
#ifndef CG_HISCORE_RENDER_H
#define CG_HISCORE_RENDER_H
#include "cg_hiscore.h"

#define CG_HI_W 320
#define CG_HI_H 200

typedef struct {
    cg_u8 t[CG_HI_TW * CG_HI_TH];   /* the text page */
    cg_u32 gen;                     /* the text_gen it was built for */
    cg_u8 built;
    cg_u8 cur[CG_HI_W * CG_HI_H];   /* the picture (colour indices) */
} CgHiscoreRender;

const cg_u8 *cg_hiscore_section(const cg_u8 *bin, int i);
void cg_hiscore_render(const CgHiscore *h, const cg_u8 *bin, CgHiscoreRender *r, cg_u32 *out);

#endif
