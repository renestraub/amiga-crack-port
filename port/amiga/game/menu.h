/* New Amiga version: what the main menu (menu.c) and its pages ABOUT / HOW TO PLAY (info.c; v2, René 2026-12-27) share:
 * the menu block, the menu font, the copper list's head and the drawing of texts and triangles into a 5-plane picture
 * (320 x 200, 40 bytes per row, plane after plane). */
#ifndef MENU_H_INCLUDED
#define MENU_H_INCLUDED
#include "hw.h"
#include "gamedata.h"
#include "cg_info.h"

#define MPLANE 8000              /* the picture's plane: 320 x 200 (v2; the original's 256 rows were cut, 2026-12-16) */
#define MCOP_N 520               /* words of a copper list (the menu's MEM_M_COP, the pages' MEM_M_PCOP) */

extern const cg_u8 *md[MD_COUNT];   /* the menu block's sections */
extern CgMenuFont menu_ft;          /* the menu font (MD_FONT) */

int menu_row40(int y);                                   /* y * 40 without a multiplication */
cg_u16 *menu_cwait(cg_u16 *p, int ln);                   /* wait for picture line ln */
/* the head of a copper list for a picture: display window, its bitplanes, the sprites (the pointer: 6 + 7), the 32
 * colours (the text colours 26 / 29, the pointer's 20 / 30 / 31) */
cg_u16 *menu_cop_head(cg_u16 *p, const cg_u8 *pic);
/* the text t in font f from pen position x, letters' top row y, in colour col: all shadows (colour 0), then letters */
void menu_text(cg_u8 *pic, const CgMenuFont *f, int x, int y, const char *t, int col);
/* the triangle of a previous / next button (dir -1 / 1) in its square at x0, y0, in colour col, with its shadow */
void menu_triangle(cg_u8 *pic, int x0, int y0, int dir, int col);
/* a button's square carved into the slab at x0, y0 (cg_menu_carve) */
void menu_carve(cg_u8 *pic, int x0, int y0);
/* one pixel of colour c (0..31) */
void menu_plot(cg_u8 *pic, int x, int y, int c);
int menu_pixel(const cg_u8 *pic, int x, int y);

/* info.c: a page drawn into pic (a copy of the empty picture first), its copper list into MEM_M_PCOP; *lab / *val:
 * the copper's COLOR26 / COLOR29 values of the BACK line (white while the pointer is on BACK / a page button) */
void info_draw(const CgInfo *in, cg_u8 *pic);
void info_copper(const CgInfo *in, const cg_u8 *pic, cg_u16 **lab, cg_u16 **val);

#endif
