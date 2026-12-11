# Handoff (2026-12-11, game screen polish merged into v2)

## State
- **`main`** = the faithful version, released as `v1.0.0` (GitHub release: `crack-1.0.0.adf`, web zip, macOS zip).
  Fixes only.
- **`v2`** = the improved version, at `2b50435` "v2: game screen polish (#8)". PRs #1–#8 merged (squash from #4 on).
  No feature branch open; working tree clean. New work: `feature/<name>` from `v2`, PR back to `v2` (squash).
- All platforms run on the one C core: desktop (SDL2), iOS (simulator + device), web (WASM), Amiga (bare metal,
  vAmiga A500 512 KB). `make build`, `make test` (31 checks), `make check-assets` pass on `v2`.
- Asset pipeline: `converted/` (reproducible by `make converted`, never edited) → `custom/` (edited copies, replace
  converted files everywhere) → `art/` (v2 artwork, used by v2 code only; `art/README.md`) → `build/assets` (made by
  every build, not in git). `ORIGINAL=1` + `tools/assets/original.sha256` keep the faithful assets checked.

## v2 so far (details: `docs/GAMEPLAY_IMPROVEMENTS.md`, the item numbers)
- **#1 Ball shadow (item 4):** the ball is a bob with a 2 / 2 shadow (C core `cg_render.c`; Amiga `game.c`: per
  ball a 6-plane save-under box, shadow on plane 6). Frame loop: draw at line 245 → input + logic →
  `update_copper` into the back one of two copper lists. Memory map `port/amiga/game/memmap.h`, checked by
  `check_memmap.py` (`build/work/amiga*/memmap.txt`).
- **#2 Power tower fades with the screen (item 41).**
- **#3 `make amiga-bench`** (CLAUDE.md "Amiga frame budget", `docs/BUILD.md`).
- **#4 Menu 320 × 200, stage letter in the menu font (items 42, 43;** `art/menu_stage_letters.png`).
- **#5 `make web` opens the app (`/app/`).**
- **#6 Coconut game removed (item 44;** the HTML reference keeps it).
- **#8 Game screen polish (item 45, 2026-12-10/11):**
  - Bricks fill their 16 × 8 cell (the black line was colour 0 in column 0 of every tile); softer bevel (edges
    colour 2 `$DDD` / 7 `$777` instead of 1 / 6).
  - Shadows 2 / 2 for bricks and paddle as for the balls (C core computes them from the shapes; Amiga
    `shade_cell` / `shade_around` / `shade_all` per brick cell, paddle shadow data from `make_gamedata.py
    pad_shadow`).
  - Life icons with a 2 px shadow at x 191 − 17 n, y 191.
  - "GAME PAUSED" in colour 1 (white, not cycled) with a 1 px shadow (`TEXT_COL`, `TEXT_SH`).
  - Ball shaded in the fixed colours 0..7 (`BALLCOL` in `cg_render.c` and Amiga `game.c`), same shape.
  - Side drops (`MakeBlitz`) removed; the bamboo openings closed.
  - Background pictures and frame are v2 artwork: `art/game_pic1..8.png`, `art/game_frame.png` (left bamboo 1 px
    left, picture from x 32 and up to the top bamboo with a 1 px gap, openings closed). `make_game.py` only checks
    and reads them (palette in the PNG for viewing only); `port/scripts/web.sh` lists them as inputs.
  - Tools: headless `--pause F`; `web.sh` serves with `Cache-Control: no-store` (the browser kept old builds).
  - The HTML reference keeps the original graphics (`frame_data.json`, `flash.json`, `icon.json`,
    `BackPic1-8_index.png`, `frame_index.png`).

## Amiga numbers now (`make amiga-bench`, 2026-12-11, after #8)
| drawing, raster lines (limit 112) | median | 95 % | 99 % | max | over 112 |
|---|---|---|---|---|---|
| one ball | 40.1 | 41.3 | 58.6 | 64.0 | 0 % |
| two balls | 57.8 | 68.8 | 69.1 | 105.7 | 0 % |

(Before #8: two balls median 72, 99 % 123, 1.6 % over. The cheaper brick shadows and the removed drops did it.)
- Code + data `$12000..$204B0` (15.2 KB free below `$24000`); BSS `$78000..$7B510` (2.5 KB free below `$7BF00`).
- Game screen memory: 124 KB free at `$4D360..$6C400` (second screen / background buffer would fit; `memmap.txt`).

## Next tasks (René decides)
1. Small, screen polish: item 22 (power tower warning: blink / sound when low), item 46 (door bonus 15 shows
   nothing now: open the bamboo gaps while the door is open).
2. Larger, own branches: items 37 + 7 (bonus type on the brick and distinct falling bonus pictures), 38 (animate
   bonus bricks), 39 (row clear animation + sound), 47 (ball with a black outline, with the gameplay
   improvements), 30 (CRT look), 29 (iPhone side margins), 40 (smooth host display, after item 8).
3. Gameplay improvements (items 1–3, 5, 8–12, 21, 36 …): not started.
- For any drawing change on the Amiga: `make amiga-bench BASE=HEAD` before committing; check visually with
  headless renders (`port/scripts/ctool.sh headless --run …`; run through `ctool.sh`, the bare binary may be stale)
  and in vAmiga.

## Later: drawing optimisation (when the falling bonus becomes a bob or more bobs come)
- Each bob ≈ 18 lines (save 6 planes, shadow, 5-plane cookie cut, put back). With the headroom from #8 a bonus bob
  might fit; measure first.
- c. **Interleaved bitplanes:** 1 blit per object instead of 5–6; copper modulos, the Amiga data converter (masks
  repeated per plane), all CPU drawing; full-screen blits split (1024-row limit); plane 6 shares BPL2MOD.
- d. **Double buffering:** the drawing gets the whole frame instead of 112 lines; bricks / hole / HUD into both
  screens; optionally a clean background screen (erase = copy).
- c and d combine well (interleaved first). Cheaper: draw the bottom zone (paddles, lives) after the top; postpone
  HUD / brick updates by a frame when the drawing is late.
- Later on v2 (René): falling bonus → bob, enemies removed, two-ball bonus stays.

## Known issues / watchouts
- **Amiga raster budget:** one display buffer, 112 lines for all drawing. Level changes (disk loads) are expected
  outliers in the bench; the base build of a `BASE=` comparison may not record them (max not comparable).
- Bonus 15 (door) has no visual cue since the drops are gone (item 46).
- Sprites (enemy, laser shot, falling bonus) draw in front of the ball bobs; the falling bonus has no shadow.
- Two balls on the Amiga: one ball's shadow can darken the other ball where they overlap (the C core excludes both).
- `gfx.bin` section 8 (drops) and the core's `lcnt` / `cur_d0` counting are unused leftovers on v2 (harmless).
- `port/amiga/test/profile_game.py` no longer links (non-static helper names collide across core files since
  2026-12-05) — fix separately.
- Desktop judder: 50 Hz timer without vsync on 60/120 Hz displays, worse when launched in the background (item 40).
- `ctool.sh` / `amiga.sh` rebuild `build/assets`; set `CRACK_TEST_BONUS` for every command of a test run, then
  rebuild without it.
- vAmiga keeps disk writes (hall of fame) in its own copy; quit vAmiga before opening another ADF. Its core is GPL v3:
  test tool only, never shipped; `vbench` needs `Kickstarts/kick13.rom` (git-ignored, local only, not in CI).
- `docs/TODO.md` parked: game frame `Rahmen` (1995) vs `Rahmen.shipped` (released) — "come back later".
