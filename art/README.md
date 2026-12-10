# art/ — artwork of the improved version (v2)

Hand-made pictures that are not in the original game, read by the asset generators (`tools/assets/make_*.py`)
on every build. Edit them in any paint program that keeps an **indexed** PNG (8-bit, palette), then
`make web-build` / `make build`; the build checks each file and stops with a message if it does not fit.

Unlike `converted/` (the faithful conversion, made by `make converted`, never edited) and `custom/` (edited copies
of converted files), these files have no counterpart in the original. They are used by both the default and the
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
