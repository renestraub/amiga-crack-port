/* Software renderer of the main menu (cg_menu.h): desktop, iOS, web; the Amiga draws with its custom chips. */
#ifndef CG_MENU_RENDER_H
#define CG_MENU_RENDER_H
#include "cg_menu.h"

int cg_menu_render_check(const cg_u8 *bin, cg_u32 len);              /* 1: menu.bin looks right */
void cg_menu_render(const CgMenu *m, const cg_u8 *bin, cg_u32 *out); /* 320 x 200 (CG_MENU_H), 0x00RRGGBB */
/* v2 (2026-12-27), also for the pages (cg_info_render.c): */
cg_u32 cg_menu_rgb(int v);                                           /* $RGB -> 0x00RRGGBB */
void cg_menu_render_pic(const cg_u8 *bin, int sec, cg_u32 *out);     /* the picture, the copper events of section sec */
void cg_menu_render_text(const CgMenuFont *ft, cg_u32 *out, int x, int y, const char *t, cg_u32 colour);
void cg_menu_render_carve(const cg_u8 *bin, cg_u32 *out, int x0, int y0);   /* a button's square (cg_menu_carve) */
void cg_menu_render_triangle(cg_u32 *out, int x0, int y0, int dir, cg_u32 colour);   /* in the square at x0, y0 */

#endif
