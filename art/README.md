# art/ — artwork of the improved version (v2)

The pictures of v2: new ones and v2 reworks of original pictures (the originals of v2), read by the asset generators
(`tools/assets/make_*.py`) on every build. Edit them in any paint program that keeps an **indexed** PNG (8-bit, palette), then
`make web-build` / `make build`; the build checks each file and stops with a message if it does not fit.

Unlike `converted/` (the faithful conversion, made by `make converted`, never edited) and `custom/` (edited copies
of converted files, which replace them everywhere, also on the HTML reference), these files are v2 only: new artwork, or
a rework the v2 code uses while the HTML reference keeps the original. They are used by both the default and the
original build (`ORIGINAL=1`), but only by v2 code.

## Files

### `menu_stone.png` — the main menu picture without its entries (v2 menu)
- 320 × 200 pixels (cut from 320 × 256 on 2026-12-16: the rows below 200 are never shown; `make_menu.py` still accepts
  the 256-row form), the menu picture (`custom/gfx/MenuGfx.png`) with all entries removed: EDITOR, ONE PLAYER, TWO
  PLAYER, BATTLE MODE, STAGE, CONTROL:, PLAYER ONE: / TWO:, MOUSE, MOUSE, JOYSTICK, each with its shadow. The stone
  slab, the title, the Herbies and the ground are unchanged; same palette as the menu picture. The publisher's name
  under the title was painted out on 2026-12-25 (97 pixels, x 228..272, y 28..38, the same way: stone patches matched
  pixel by pixel from the hole's edge).
- Made once on 2026-12-12: the text pixels (colours 26..29, and 1 / 6 inside the MOUSE / CONTROL / PLAYER boxes) grown
  by their shadow and a margin (about 11,400 pixels changed, x 68..264, y 38..162) were filled with the picture's own
  stone: exemplar-based inpainting, 9 × 9 patches of plain slab matched on the grey level, hole edge first.
- Background (2026-12-13, item 54): the sky's colour-13 pixels in rows 0..167 are dithered among colours **13, 27,
  28** (8 × 8 Bayer, baked in once; how much of each per row follows `make_menu.py gradient_events`, which sets the
  three colours per line). Keep them as they are when editing; their colours in the PNG palette are placeholders. The
  picture uses colours 0..25, 27 and 28.
- The menu's picture (v2): `make_menu.py` (section 0 of `menu.bin`, `pic.bin` for the Amiga). The menu draws all its
  texts (labels and values) on it at run time with `menu_font.png`, so texts and positions live in the menu code
  (`port/core/cg_menu.c`).
- v2 (René 2026-12-23): the previous / next buttons of STAGE and DIFFICULTY are carved into the picture (not into
  this file): 12 × 14 squares, the slab's greys two steps darker, a black edge top / left and the lightest grey
  bottom / right; the menu draws the triangles in them. Since 2026-12-27 the menu code carves them at run time
  (`cg_menu_carve`, places `CG_MENU_BTN_*` in `port/core/cg_menu.h`), so the menu's pages can have theirs elsewhere
  (`CG_INFO_BTN_*`); the slab must be plain grey there.
- v2 (René 2026-12-27): the menu's pages ABOUT and HOW TO PLAY reuse this picture (no other picture to load), each
  with a gradient of its own (`make_menu.py PAGE_GRADIENTS`: ABOUT a night blue, HOW TO PLAY an earth brown), texts
  in `menu_font.png` and `menu_small_font.png` and pictures (the bonus bricks, the enemies at frame 0, the paddle, the
  ball). Texts and places: `make_menu.py` (the layout, menu.bin section 9; `port/core/cg_info.h`).

### `menu_font.png` — the main menu's font (v2 menu)
- 858 × 13 pixels: 39 cells of 22 × 13, in the order `ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:-.`.
- The letter starts at cell pixel (1, 1) (`origin` in `menu_font.json`): rows 1..10 are the letter rows (as rows
  40..49 of EDITOR in the slanted font). Around it a 1-px black outline (x 0, row 0 included; rows 0..11). No shadow
  in the picture (René 2026-12-24): the menu code draws it, letter + outline moved 1 px right and 1 px down
  (`cg_menu_font_shadow`; it reaches row 12 and the column after the outline, so the last row and column of each
  cell stay free; `make_menu.py` checks it). Draw all shadows of a line first, then all letters, so a shadow never
  covers the letter before it.
- Spacing: `menu_font.json`. The origin is drawn at the pen position; after a glyph the pen moves by its last letter
  column (from the origin), plus `adjust` (after the char), `adjust_before` (before the next char) and `kerning` (the
  pair). `adjust` / `adjust_before` tuned with René 2026-12-12 (T +1 on both sides, +1 before ":", A −1 before and
  +1 after); a space is 8 px. The kerning of the upright font (2026-12-24) is computed for even spacing: per pair of the
  menu's words the gap between the letters (per row, the rows above / below count as contact) is brought to
  (narrowest + mean) / 2 ≈ 3 px, letters never touching (38 pairs; at most 64, `CG_MENU_FONT_MAXPAIRS`). NORMAL's
  shadow then ends 5 px before its right button (≥ 4).
- Colours: **26** = the letter, **0** = outline (black), **32** = transparent (magenta). No other colours.
  The menu draws the letter colour in a slot only the text uses, so the copper can change it per line (the
  original menu highlights the item under the pointer that way): labels (START, HISCORE, STAGE:, …) slot 26 =
  `$C98`, values (the selected option: A, NORMAL, ON, …) slot 29 = `$ECA`, both white `$FFF` on the line under the
  pointer (René 2026-12-12, variant D3: light letters with an outline read best on the stone; the values in a column
  of their own).
- Made once on 2026-12-12 from the original menu picture (`converted/gfx/MenuGfx.png`, which still has COCONUT-GAME
  ON / OFF): each letter is one connected piece of a menu word (A P L Y N from ONE PLAYER,
  E D I T O R from EDITOR, B M from BATTLE MODE, C ':' from CONTROL:, G from the STAGE column, J K S from JOYSTICK, U
  from MOUSE, W from PLAYER TWO, F from OFF, '-' from COCONUT-GAME); H from the former `menu_stage_letters.png` (the stage letters A..O, 2026-12-10; removed with the menu rework); '.' the colon's
  lower dot. Drawn in the same style (2-px stems slanting 1 px per 2 rows, thin 1-px diagonals, serifs): Q, V, X, Z and
  the digits (0 = the letter O). The picture's own shadows (up and right) were dropped for the outline and the shadow.
- Redrawn upright by hand on 2026-12-24 (René: the slant did not look good), all 39 glyphs: 2-px stems, thin 1-px
  diagonals, serifs, round letters with even bowls, about the same widths as before. The previous / next buttons'
  triangles (`port/core/cg_menu.c` ARROW) are upright too.
- Read by `tools/assets/make_menu.py` (section 4 of `menu.bin`, `menufont.bin` for the Amiga menu block); drawn by
  `port/core/cg_menu_render.c` and `port/amiga/game/menu.c` (layout and texts: `port/core/cg_menu.c`).
- v2 (René 2026-12-27, the pages): 34 more kerning pairs for HOW TO PLAY, ABOUT, MID, VERSION, BACK, PADDLE AND
  BALL, BONUSES, ENEMIES (72 in all, at most 96), by the rule of 2026-12-24 (the narrowest gap on the letters' own
  rows and the mean with the rows above / below as contact, brought to 2.75, a tie to the wider gap: it gives 36 of
  the 38 earlier pairs); digits and '.' (version numbers, any digits) by `adjust` instead of pairs: 2 after a digit,
  3 after '.', 1 before '.'. The font block now carries its chars (`make_menu.py font_block`).

### `menu_small_font.png` — the small font of the menu's pages (v2)
- 400 × 10 pixels: 50 cells of 8 × 10, in the order `ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:-.,/()!'+*=%?`. Capitals only,
  7 rows high (the menu font: 10), 1-px stems, at most 5 px wide (M, W too).
- Same form as `menu_font.png`: the letter starts at cell pixel (1, 1), rows 1..7; colour **26** the letter, **0** its
  1-px outline (8 neighbours), **32** transparent; the code adds the shadow (letter + outline, 1 px right and 1 px
  down), so the last row and column of each cell stay free.
- Spacing (`menu_small_font.json`): `adjust_default` 2 (one free column between two letters, their outlines share
  it), '.' 3 (René 2026-12-27: 1 px more after a full stop), a space 4 px; lines 11 rows apart (`CG_INFO_LINE`).
- Drawn by Claude on 2026-12-27 (René: "small font is great"). Read by `make_menu.py` (section 5 of `menu.bin`,
  `smallfont.bin` for the Amiga menu block); drawn by `port/core/cg_info_render.c` and `port/amiga/game/info.c`.

### `game_pic1.png` … `game_pic12.png` — the game's background pictures (v2)
- 208 × 194 pixels each, placed at x 16, y 6 of the game screen (CopyPic); pixel = colour number 0..31. Shown in turn,
  one per level (`CG_PICS`).
- Source (2026-12-26, René: licence-free pictures in sepia): plates by **Joseph Smit (1836–1929)** in H. N. Hutchinson,
  *Extinct Monsters*, 5th edition, London 1897 = Project Gutenberg eBook 42584
  (https://www.gutenberg.org/ebooks/42584), in the public domain (author's life + 70 years, and in the US). Plates: 1 XII
  pterodactyls, 2 XXIII moa, 3 XX mammoth, 4 X stegosaurus, 5 XVIII ground sloth, 6 IX scelidosaurus, 7 III
  plesiosaur, 8 IV brontosaurus, 9 XI triceratops, 10 VIII iguanodon, 11 XXV Irish deer, 12 VII iguanodon.
- Made by `tools/convert/make_backgrounds.py <folder with the plates>` (by hand, not in the build): the part of the
  plate (`CROPS`), the bare paper at a plate's edge filled, 10 sepia colours + black (21..23 stay free: the enemies' colours), light ordered dither. To move or
  zoom a picture change its `CROPS` line and run it again; it overwrites all 12 files, so do hand edits afterwards.
- They replace the original game's 8 background pictures (`BackPic1..8`), which v2 does not contain for licence reasons
  (2026-12-26); v1 (`main`) keeps them. This is the only note about them on v2.
- Colours: the game takes the pictures' own colours **16, 19, 20, 23..30** from the PNG's palette (12 bit colours; 30
  must stay the darkest: outline and symbol of the bonus coins). Colours 0..4, 6, 7, 17, 18 are the same in every
  picture. Keep 5 (power tower), 8..15 (brick rows), 21 / 22 (enemies) and 31 (cycles) out; the build checks it.
- Read by `tools/assets/make_game.py` (`game_pics_index.png`, `backpic_palettes.json`, `gfx.bin` sections 1 and 2
  for the desktop / iOS / web renderer; Amiga: one packed file per picture, `port/tools/amiga/make_gamedata.py`, at most
  24 KB packed).

### `game_pic_border.png` — the frame part of the background pictures
- 208 × 194: the stone edge, the two bamboo poles and the top edge (the same in every picture), colour 32 (magenta) =
  the picture area, x 16..191, y 1..193. The v2 rework of the original (item 45: the left bamboo 1 pixel left, the bamboo
  openings of the drops closed). Only `make_backgrounds.py` reads it.

### `game_frame.png` — the game frame (v2)
- 320 × 200 pixels, pixel = colour number 0..31 (palette: picture 1's, for viewing only). The picture covers x 16..223,
  y 6..199 of it (there the file has only the plain frame); what shows is the top bar (y 0..5), the power tower and the HUD.
- The original `frame_index.png` with the left bamboo's top end (y 0..5) 1 pixel left, to match the pictures.
- HUD (René 2026-12-24): the SCORE and POINTS label blocks swapped (rows 12..57 ↔ 104..149, x 216..319; SCORE on top),
  the two rows at each seam set to the nearest stone colour of their 3 × 3 mean; the value fields' corner pixels
  likewise (one-pixel rounding). The renderers draw the digits in font rows 1..8 only, so the corners stay.
- Labels (René 2026-12-24): POINTS replaced by **NEXT** (the points to the next hall-of-fame place): the board cleared
  (letters filled from the stone around them), the letters drawn as sticks like the hand-made ones (wood 4 / 6, grey 7
  next to it, black drop shadow down-right; bent sticks, overshooting ends; the E is the labels' rune E: '<' + middle
  bar), 14 rows high; SCORE's sticks 1 px thicker to the left; HISCORE's drop shadow 1 px smaller (3 → 2 px black).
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

### `clock_tick.wav` — the warning tick-tock (v2)
- 8 bit unsigned mono WAV, 19705 Hz (Paula period 180), 23600 bytes: the tick (sharp, high wood, 90 ms) at byte 0, the tock
  (hollower, lower, 110 ms) at byte 2800, each in a block of 2800 bytes with silence after it, then the boom (a
  clock strike, 0.9 s, 18000 bytes) at byte 5600, played when the time is up. A grandfather clock, for
  the last 8 s of a timed bonus (large paddle, door; item 60). Made once on 2026-12-15 by `tools/assets/synth_clock.py`
  (fixed seed); keep the block layout when editing (`WARN_BLOCK`, `WARN_TICK_F`, `WARN_TOCK_F` in `cg_game.c`).
- Read by `tools/assets/make_game.py` (`game/sound/ClockTick.wav`, the C form; the Amiga sound bank via
  `make_gamedata.py`, `SMP` in `game.c`); the HTML reference does not use it.

### `demo_level.json` — the demo's level (v2)
- Level JSON (René 2026-12-23, JSON since 2026-12-24), the format of the stage files (`tools/assets/levels.py`):
  `{"version": 1, "stage": "demo", "levels": [one level]}`; the level has `hits` (0), the 6 brick colours (`"rgb"`) and
  a grid of up to 16 rows × 11 cells, one row per string (`.` empty, `1`..`6` coloured, `X` indestructible, `G<n>` grey
  stone with n hits, `B<n>` bonus type n, `B11` = enlarge). The demo always plays it, whatever stage the menu shows; clearing it ends the demo
  (after the fanfare and the countdown). The demo catches only the enlarge bonus, and goes for it when it can without
  hurrying (`demo_bonus` in `cg_game.c`, docs/BALL_MODEL.md).
- Read by `tools/assets/make_game.py` → `game/stages/Demo.raw` (190 bytes, one level of a stage file; asset id 24
  `A_DEMO`, the Amiga's game block `GD_DEMO`); the HTML reference does not use it.

### `stages/stage_start.json` — the start stage, the game's Stage F (v2)
- Level JSON in the new stage form (René 2027-01-01, `tools/assets/levels.py`): no `"tail"`, 16 levels numbered 1..16,
  each with its own enemies per difficulty (`"enemies": {"NORMAL": [...], "HARD": [...]}`, a difficulty left out: its
  cast), `"first"` (the first enemy after so many s); tuned with the level bot (docs/LEVELS.md).
- Read by `tools/assets/make_game.py` → `game/stages/Start.raw` (6144 bytes like the other stage files: the levels,
  zeros, `STG2` and the level count where the original's tail is; asset id 22 `A_STAGE_F`, the Amiga's `stage5.pk`)
  and the levels' enemies into `game/bin/enemy.bin`; after its last level the game ends. The HTML reference does not
  use it (its F is the converted one).

### `intro2_pic.png` — intro 2's background with the dithered sky (v2)
- 320 × 230, indexed, colours 0..31: the picture of `Intro2_Gfx` with the sky's colour-29 pixels dithered between **29**
  and **30** (8 × 8 Bayer, baked in once, 2026-12-13, item 55). `make_intro2.py sky_events` sets the two colours per
  line (the shade below and above the ramp), so keep sky pixels in 29 / 30 as they are when editing; their colours in
  the PNG palette are placeholders.
- C form and Amiga only (`intro2.bin` section 5, `bg.bin`); the HTML reference keeps the original.

### `intro2_scroll.json` — intro 2's scroller text (v2)
- The credits as they scroll, stored as shown (2026-12-25): `lines` = `[text, frames]` per line, `text` exactly 18
  characters of the game font (space .. `Z`), `frames` = how long the line stands after it has scrolled in (`null`: it
  scrolls on). Shorter than intro2.S's text: the credit lines at the start and two name lines are left out; each name
  stands 50 frames (1 s), the headings 40.
- `make_intro2.py` reads it for the HTML reference and the C form (also with `ORIGINAL=1`); the C form makes
  STARRING: and HERBIE STONE stand longer (`STARRING_WAIT`, `HERBIE_WAIT`). Herby 5's walk starts at a fixed counter
  (`cg_intro2.c WALK_START`) timed to STARRING: if an edit moves STARRING, the build stops (`WALK_SHIFT`) until
  `WALK_START` is moved by the same number of frames.

### `hiscore_sky.json` — the hall of fame's sky gradient (v2)
- The sky (colours 29, 30, 31 of the hall of fame picture, rows 0..106; the original: one magenta, `$A0B` with two
  near-identical shades) as a gradient: `keys` = `[row, "RGB"]` (12-bit hex), linear between them. Now: a sunset,
  `$214` night violet → `$70A` → `$D36` → `$F84` → `$FC7` pale gold at the horizon (René 2026-12-13, proposal A).
- `make_hiscore.py` gives the three colours three neighbouring shades per row (copper events, only where a value
  changes) and dithers the sky pixels among them (8 × 8 Bayer), so the 4-bit copper steps soften. Only the C form
  (`hiscore.bin`: picture, start colours, events; the Amiga block is made from it); the HTML reference keeps the
  original sky.

### `hiscore_water.json` — the hall of fame's water gradient (v2)
- The water and ice (colours 13, 14, 15, 17, 18, 20, rows 108..199; the texture stays) darker towards the horizon:
  `from` × the current colours in row `first` (0.5) to `to` × in row `last` (1.0, the original colours) (René
  2026-12-13).
- Mixing: each water colour gets a free partner (`pairs`: 13–31, 14–30, 15–17, 18–29, 20–19; 29..31 are the sky's,
  free below it, 19 is unused): per row the lower of the two neighbouring 12-bit shades in the water colour, the
  upper in the partner, the colour's pixels dithered between them (8 × 8 Bayer). 17 has the value of 15: its water
  pixels are joined into 15 first (`merge`), which frees it. Copper events from row 108 (up to 11 on a line); only
  the C form (`hiscore.bin`), as the sky.

### `hiscore_pic.png` — the hall of fame picture (v2 rework)
- 320 × 200, indexed, the hall of fame picture (`converted/data/hi_index.png`, the colour numbers as there; the palette
  in the PNG for viewing only) with the notch in the cave's upper left corner filled with stone (René 2026-12-13):
  rows 34..48, up to a diagonal edge from x 167 (row 37) to x 157 (row 48), 85 pixels; each black pixel there took
  the colour of a rock pixel near it (greys 16, 21..28, filled from the rock outwards).
- `make_hiscore.py` uses it for the C form (`hiscore.bin`, also the Amiga block) and narrows the list window's mask
  to the pixels that are still black, so the names pass behind the stone. The sky and water (`hiscore_sky.json`,
  `hiscore_water.json`) are applied on top of it. The HTML reference keeps the original picture.

### `icon.png` — the app icon (v2), the master of every icon
- 1024 × 1024 **RGBA** (not indexed: no game screen shows it), transparent around the shapes: a big "C" in three greys
  ($DDD light top left, $999 face, $555 dark bottom right) with a dark outline ($222), and the paddle drawn flat in front
  of the C's bottom, to the right (a peach body in three bands, the C's greys for the end caps, the same outline). The
  shapes fill 82 % of the square, centred (the margin iOS needs around an icon's content).
- The C is the letter of the font **Rubik Mono One** (Hubert and Fischer, Google Fonts; SIL Open Font License 1.1):
  only rendered into this picture, the font file is not part of the repo or the apps (the licence asks nothing for a
  rendered picture). Chosen by René on 2026-12-25 from several fonts and drafts (variant "v2_bigger": the paddle 74 %
  of the C's width, its left end at 40 % of it, overlapping the C's bottom stroke by a third of its height); before,
  the icon was Herby from intro 1 (256 × 256), which v2 no longer has.
- Background for the opaque forms: **$D8D8D8** (light grey; René tried white and greys on the iPhone, 2026-12-25).
- Every form is made from it at build time (`tools/assets/make_icons.py`, run by `port/scripts/web.sh` with the
  assets; nothing is kept twice): the iOS app icon (`build/work/ios/Assets.xcassets`, 1024 opaque on $D8D8D8; Xcode
  makes the other sizes, iOS rounds the corners), the Linux icon (256, transparent; `desktop.sh` puts it next to the
  program as `build/linux/crack.png` for the AppImage and the Flatpak), the web favicons (32 and 64, transparent, the
  shapes without the margin) and the web app's `apple-touch-icon.png` (180, opaque on $D8D8D8). The Amiga has no icon.

### `enemy_<type>.png` — the v2 enemies (`enemy_bat.png`, `enemy_boulder.png`)
- One indexed PNG per enemy type of `tools/assets/enemies.json`: its frames side by side, each `w` × `h` (bat 16 × 12,
  4 wing beats; boulder 20 × 14, 4 roll frames then 3 crack states, these 7 three times: straight, looking left, looking right). Colour 0 = transparent, 1..3 = the enemy's
  colours: 1 the dark outline, 2 the mid tone, 3 the highlight; the PNG's palette entries 1..3 are its colours (rounded
  to 12 bit), so each type has its own. Up to 32 px wide (two hardware sprites on the Amiga).
- Drawn by Claude as proposals (2026-12-26, `docs/ENEMIES_V2.md` section 6), checked by René.
- Read by `make_game.py foe_block` into the v2 block of `enemy.bin`.
