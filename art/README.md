# art/ — artwork of the improved version (v2)

The pictures of v2: new ones and v2 reworks of original pictures (the originals of v2), read by the asset generators
(`tools/assets/make_*.py`) on every build. Edit them in any paint program that keeps an **indexed** PNG (8-bit, palette), then
`make web-build` / `make build`; the build checks each file and stops with a message if it does not fit.

Unlike `converted/` (the faithful conversion, made by `make converted`, never edited) and `custom/` (edited copies
of converted files, which replace them everywhere, also on the HTML reference), these files are v2 only: new artwork, or
a rework the v2 code uses while the HTML reference keeps the original. They are used by both the default and the
original build (`ORIGINAL=1`), but only by v2 code.

## Files

### `menu_stage_letters.png` — the stage letter after "STAGE:" in the main menu
- 360 × 11 pixels: 15 cells of 24 × 11, the letters A to O from left to right.
- A cell is the place on the menu screen: x 236..259, rows 81..91 (the colon of "STAGE:" ends at x 234, the
  letters "GE:" are on rows 82..91). What is in the cell appears there unchanged.
- Colours (the menu palette): **27** = the letter (the STAGE text's colour; the menu highlights it with the STAGE
  item), **0** = its shadow (black), **32** = transparent (magenta, the picture shows through). No other colours.
- Made once on 2026-12-10 from the menu picture's own lettering (`converted/gfx/MenuGfx.png`): each letter cut
  from a menu word (A B D E M O from BATTLE MODE, C COCONUT, F OFF, G the STAGE column, I EDITOR, J K JOYSTICK,
  L PLAYER, N ONE), H drawn from two I stems and a crossbar; centred in a box as wide as the M; shadow 1–2 px right,
  partly one row up, like the picture's text.
- Read by `tools/assets/make_menu.py` (section 4 of `menu.bin` for the desktop / iOS / web renderer, `stage.bin`
  for the Amiga menu block); drawn by `port/core/cg_menu_render.c` and `port/amiga/game/menu.c`.

### `game_pic1.png` … `game_pic8.png` — the game's background pictures (v2)
- 208 × 194 pixels each, placed at x 16, y 6 of the game screen (CopyPic); pixel = colour number 0..31.
- The v2 rework of the original `BackPic1..8` (made once on 2026-12-11; the original stays in `converted/` and in the
  HTML reference): the left bamboo 1 pixel left (its black gap at x 31 like the right one's at x 208, the picture from
  x 32, without CopyPic's blanked columns), the picture up to the top bamboo (CopyPic's cleared rows y 7, 8 kept, y 6
  = the 1-pixel gap), the bamboo openings of the drops (y 175..190) closed. Details: `docs/GAMEPLAY_IMPROVEMENTS.md`
  item 45.
- The PNG palette is the picture's palette, for viewing only: the game takes the colours from the original picture
  (`backpic_palettes.json`). Colours 0..7 are the same in every picture; 8..15 are changed by the copper (brick rows,
  power tower), 21 / 22 by the enemies, 31 cycles (keep these out of the picture).
- Read by `tools/assets/make_game.py` (`BackPic1-8_index_v2.png`, `gfx.bin` section 1 for the desktop / iOS / web
  renderer; the Amiga game block via `port/tools/amiga/make_gamedata.py`).

### `game_frame.png` — the game frame (v2)
- 320 × 200 pixels, pixel = colour number 0..31 (palette: picture 1's, for viewing only). The picture covers x 16..223,
  y 6..199 of it; what shows is the top bar (y 0..5), the power tower and the HUD.
- The original `frame_index.png` with the left bamboo's top end (y 0..5) 1 pixel left, to match the pictures.
- Read by `tools/assets/make_game.py` (`frame_index_v2.png`, `gfx.bin` section 0; Amiga via `make_gamedata.py`).

### `game_lives.png` — the life icon (v2)
- 15 × 7 pixels, pixel = colour number 0..31, **32** = transparent (magenta in the palette); palette: picture 1's,
  for viewing only (colours 0..7 are the same in every level).
- Made once on 2026-12-11 from the original 16 × 8 icon (`DrawLive`, the Back sheet at x 160; rows 1..7, columns
  1..15, as v2 draws it) without its black pixel (colour 0) at the top of the right cap (René: "small black dots").
  The original stays in `icon.json` for the HTML reference.
- Drawn at x 191 − 17 n, y 191 with a drop shadow 2 pixels down right, computed from the icon's shape (so the
  shadow follows any edit).
- Read by `tools/assets/make_game.py` (`lives.json`, `gfx.bin` section 10; the Amiga via `make_gamedata.py`);
  drawn by `port/core/cg_render.c` and `port/amiga/game/game.c` (`draw_lives`).
