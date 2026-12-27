/* Software renderer of the menu's pages (cg_info.h): desktop, iOS, web; the Amiga draws them with its custom chips. */
#ifndef CG_INFO_RENDER_H
#define CG_INFO_RENDER_H
#include "cg_info.h"
#include "cg_menu_render.h"

void cg_info_render(const CgInfo *in, const cg_u8 *bin, cg_u32 *out);   /* 320 x 200 (CG_MENU_H), 0x00RRGGBB */

#endif
