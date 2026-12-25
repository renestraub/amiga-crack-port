/* v2: CRT colours (René 2026-12-26). The renderers output the Amiga palette as stored (12-bit level x 17); an Amiga
 * monitor (1084, gamma about 2.8) shows the dark levels darker than a modern sRGB screen (gamma 2.2), so the
 * pictures look too bright and flat on desktop, web and iOS. The hosts pass every displayed frame through this
 * curve, vAmiga's CRT model: out = 255 * (in / 255)^(2.8 / 2.2) per component (black and white unchanged, every
 * level stays distinct: 0 8 20 33 47 63 79 97 115 133 152 172 192 213 234 255 for the levels 0..F). Always on, no
 * setting. The renderers, the frames the tests hash and the HTML reference stay raw; the Amiga needs nothing (its
 * monitor does it). */
#ifndef CG_CRT_H
#define CG_CRT_H
#include "cg_game.h"

/* one colour 0x00RRGGBB */
cg_u32 cg_crt_rgb(cg_u32 rgb);
/* n pixels 0x00RRGGBB from src to dst (may be the same buffer) */
void cg_crt(const cg_u32 *src, cg_u32 *dst, int n);

#endif
