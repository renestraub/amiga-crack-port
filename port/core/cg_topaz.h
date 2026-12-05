/* Hires Topaz-8 glyphs for the copyright lines of the intros (as the former Rust topaz.rs and FONT of
 * port/web/intro1/index.html: read pixel-exact from the Amiga screenshot, '-', '5', 'R', 'e acute', 'u' hand-drawn). */
#ifndef CG_TOPAZ_H
#define CG_TOPAZ_H
#include "cg_game.h"

/* text in Latin-1 (0xA9 = copyright sign, 0xE9 = e acute) into a buffer of w pixels per line at (x0, y0); glyph row r
 * in colour grad[r] (the copper gradient); characters without a glyph are skipped */
void cg_topaz_draw(cg_u32 *out, int w, int h, int x0, int y0, const char *text, const cg_u32 *grad);

#endif
