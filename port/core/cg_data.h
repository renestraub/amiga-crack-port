/* The data's inner structure checked against the length of its section (code review L20, v2 2026-12-29). The readers
 * (cg_render, cg_intro2, cg_hiscore, cg_menu, cg_info and the Amiga's screens) take counts, offsets and image numbers
 * from inside a section without its end; these checks prove once, when the data is loaded, that every count,
 * offset and image number the readers use stays inside the section (and inside the section or picture it selects).
 * Each function: 1 = the data is good. The desktop, web and iOS hosts call them through cg_flow_init (data_ok: the
 * sections of the CGFX containers, cg_cgfx_len), the Amiga after loading each screen's block (its own (offset,
 * length) table). The data comes from our own generators (tools/assets/make_*.py, port/tools/amiga/make_gamedata.py):
 * defence in depth, nothing here changes what good data does. cg_cgfx_len, cg_gfx_events_ok and cg_gfx_cycle_ok: the
 * hosts only (CG_VIEW; the Amiga's game block has formats of its own, game.c game_data_ok). */
#ifndef CG_DATA_H
#define CG_DATA_H
#include "cg_game.h"

/* the length of section i of a CGFX container (tools/assets/assetlib.py cgfx) of len bytes, already checked to have
 * its sections in order and inside the file (cg_flow.c cgfx_ok): up to the next section or the file's end */
cg_u32 cg_cgfx_len(const cg_u8 *bin, cg_u32 len, int i);

/* a word n (at most max), then n records of rec bytes */
int cg_list_ok(const cg_u8 *p, cg_u32 len, cg_u32 rec, cg_u32 max);
/* copper events of the menu, the pages and the hall of fame: n, then n x (line, register, colour) words, register < 32 */
int cg_colour_list_ok(const cg_u8 *p, cg_u32 len);
/* the game's copper events (gfx.bin section 4, make_game.py): n, n x 8 bytes (line word; register, kind, index, 0
 * bytes; value word); register < 32, a colour cycling index inside cg_render.c's tables (kind 1: 16, kind 2: 32) */
int cg_gfx_events_ok(const cg_u8 *p, cg_u32 len);
/* the colour cycling lists (gfx.bin section 5): n1, end1, n2, end2, then list 1 (n1 words) and list 2 (n2 words); the
 * indices cg_render.c reads (from the counters' start, up to the end index) inside the lists */
int cg_gfx_cycle_ok(const cg_u8 *p, cg_u32 len);
/* intro 2's animation (intro2.bin section 0): the sequences of bobs 1..3, the move lists of bobs 1..4, sequence and
 * move list 5 (v2, empty in the original version), each a count and that many words; images below nimg; bob 4's
 * move list (Tarzan's swing, read by entries of 3 words) at least one entry */
int cg_intro2_anim_ok(const cg_u8 *p, cg_u32 len, int nimg);
/* the scroller's text (intro2.bin section 1): n, n words: characters (32 .. 31 + nglyph), -1 and a pause, 0 = the end
 * (the reader starts again there): a 0 before the list's end, every pause with its value */
int cg_intro2_scroll_ok(const cg_u8 *p, cg_u32 len, int nglyph);
/* the hall of fame's animation (hiscore.bin section 0): sequences 1..3 (count + words), move lists 1..2 (count + 3
 * words each); images below nframes */
int cg_hiscore_anim_ok(const cg_u8 *p, cg_u32 len, int nframes);
/* the pages' pictures (menu.bin section 8, cg_info_pic): all CG_PP_COUNT of them inside the section */
int cg_info_pics_ok(const cg_u8 *p, cg_u32 len);
/* the pages' layout (menu.bin section 9, cg_info_items): CG_PAGES pages, their items and texts (each ending in a 0)
 * inside the section; a picture item's number below its count, a button's square inside the picture (the carve and
 * the triangle are not clipped) */
int cg_info_layout_ok(const cg_u8 *p, cg_u32 len);

#endif
