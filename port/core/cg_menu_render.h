/* Software renderer of the main menu (cg_menu.h): desktop, iOS, web; the Amiga draws with its custom chips. */
#ifndef CG_MENU_RENDER_H
#define CG_MENU_RENDER_H
#include "cg_menu.h"

int cg_menu_render_check(const cg_u8 *bin, cg_u32 len);              /* 1: menu.bin looks right */
void cg_menu_render(const CgMenu *m, const cg_u8 *bin, cg_u32 *out); /* 320 x 256, 0x00RRGGBB */

#endif
