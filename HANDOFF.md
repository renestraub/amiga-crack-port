# Handoff (2026-12-12, menu rework and intro 2 black on v2)

## State
- **`main`** = the faithful version, released as `v1.0.0` (GitHub release: `crack-1.0.0.adf`, web zip, macOS zip).
  Fixes only.
- **`v2`** = the improved version, at `aef9d27` "v2: intro 2 background, reveal and fade-out black instead of dark
  grey (#13)". PRs #1–#13 merged (squash from #4 on). Branches: `main`, `v2`; the merged `feature/menu-rework` and
  `feature/intro2-black` still exist (local and on GitHub), to be deleted. New work: `feature/<name>` from `v2`, PR
  back to `v2` (squash).
- **Make targets (#11):** `<app>-build` / `<app>-run` for `desktop`, `web`, `amiga`, `ios` (run = build + start,
  same options); iOS device with `DEVICE=1|"name"`. The old names (`desktop`, `web`, `amiga`, `ios-sim`,
  `ios-device`, `web-rebuild`, `assets`) are gone. `make help` lists everything.
- All platforms run on the one C core: desktop (SDL2), iOS (simulator + device), web (WASM), Amiga (bare metal,
  vAmiga A500 512 KB). `make build`, `make test` (101 + 31 checks), `make check-assets` pass on `v2`.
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
- **#5 `make web` (now `make web-run`) opens the app (`/app/`).**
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

- **#9 Ball model (items 8, 36, 12, 48, 2, 21 in part; design and checks: `docs/BALL_MODEL.md`):**
  - Ball in screen pixels × `CG_FIX`, fixed 3.0 px per frame (3 sub-steps), 25 angles of 2.5° (`VEL`), swept
    axis-separated collision; walls at the field edges; a ball side spanning two bricks hits both.
  - Paddle mirrors the angle, bent by its movement over the last 4 frames (≤ 20°); hit = any touch + 2 px, over the
    stretch the paddle moved since the last frame; paddle 2 px lower (y 181).
  - Start aim: a dotted pointer (colour 31, Amiga sprite 6) swings ±50°, the click launches; auto launch after 5 s
    without paddle movement (also with the button held); the ball stays on the moving paddle while the button is
    held.
  - Magnet (hold bonus 12): catches only with the button held, aimed like the start, the game runs on during the
    hold; blue / red paddle ends (colours 9..12 from y 181, `magnet.json`, `gfx.bin` section 15, `GD_PADMAG`).
    Test key: cheat mode C, then M.
  - Loop nudge: after 20 reflections without a brick change the ball is turned by 1..4 angle steps at walls and
    bricks (the enemies are no longer needed to break loops).
  - Amiga: mouse read just before the drawing (paddle 1 frame sooner). Desktop: SDL relative mouse while playing;
    web: pointer lock with a "click to capture the mouse" hint. Cheat mode keeps 3 lives. Life icon without its
    black pixel (`art/game_lives.png`).
  - 68000 build identical to the host (`emu_compare.py`); the logic costs ~4,000 cycles per frame more.

- **README (2026-12-12, direct to `v2`):** introduction, v2 screenshots (`docs/screenshots/v2/`, headless renders),
  v1 / v2, commands. The disk layout and file formats moved to `docs/ORIGINAL_DISK.md`.
- **#11 Make targets (2026-12-12):**
  - The scheme above; `ios_device.sh --build-only` for `make ios-build DEVICE=…` (needs the device connected; not
    tried with a device yet).
  - `make amiga-run`: `amiga_run.sh` writes the vAmiga workspace `build/amiga/crack.vamiga` (`config.retrosh`:
    A500, OCS, 68000, Kickstart 1.3, 512 KB chip, no slow / fast RAM, PAL; `rom.bin`, `df0.adf`), quits a running
    vAmiga and opens it (`ADF=`, `KICK=`, `TWOBALL=1`). Turbo drive by default (`paula dc set SPEED $-1`:
    RetroShell takes `-1` for a flag, and `try` hides the error; loads ~3× faster); `FASTDISK=0` = real timing.
    `*.vamiga/` git-ignored (they contain the ROM).
  - `make desktop-run` closes a running desktop app of this checkout first (SIGTERM = SDL_QUIT).
  - `make web-run` reuses a running server of this checkout, restarts one of another checkout, names a foreign
    program on the port; the server prints no tracebacks.

- **#12 Menu rework (2026-12-12):**
  - Items: START, HISCORE, an empty line, STAGE, DIFFICULTY (EASY / NORMAL / HARD), MUSIC ON / OFF, EFFECTS ON / OFF;
    EDITOR, TWO PLAYER, BATTLE MODE and the CONTROL block removed. Texts and positions in one table in
    `port/core/cg_menu.c` (`LABEL`, `LINE`, `CG_MENU_*_X/Y` in `cg_menu.h`).
  - Art: `art/menu_stone.png` (the menu picture without texts, filled by inpainting from the slab's own stone),
    `art/menu_font.png` + `art/menu_font.json` (A–Z, 0–9, `: - .` cut from the original lettering, Q V X Z and the
    digits drawn; 1-px outline + 1 / 1 shadow; spacing, kerning, colours; tuned with René). `menu_stage_letters.png`
    removed. The menu draws all texts at run time (`cg_menu_font_layout`, shared by both renderers).
  - Colours: labels `$C98` (slot 26), values `$ECA` (slot 29, own column at x 186), the item under the pointer white
    (copper per line, as the original highlight); the original copper list's colour-13 gradient kept.
  - Input: a click changes a value once (right button: DIFFICULTY back), STAGE counts with a held button as before,
    keys up / down / left / right / Enter; a click beside the items chooses nothing.
  - Sound: MUSIC OFF stops the menu music at once and keeps the hall of fame quiet (intro 2 always plays); EFFECTS OFF
    drops the game's sound effects (Amiga: `sound_music` / `sound_effects` in `hw.c`). Restarted music = song B from
    its start.
  - Amiga `menu.c`: texts drawn into the planes by the CPU, a changed value redrawn from a copy of the empty picture
    (`MEM_M_CLEAN` $4E800); copper list moved to `$4E000`.
  - Not yet: DIFFICULTY has no effect; the settings are not saved (both in `docs/TODO.md`). The HTML reference keeps
    the original menu.
- **#13 Intro 2 black (2026-12-12):** COLOR00 `$000` instead of the original `$222` (core renderer and Amiga copper):
  the reveal starts from black, the fade-out ends black. A few picture pixels in another `$222` colour stay. The
  HTML reference keeps `$222`.

## Amiga numbers now (`make amiga-bench`, 2026-12-11, after #9)
| drawing, raster lines (limit 112) | median | 95 % | 99 % | max | over 112 |
|---|---|---|---|---|---|
| one ball | 41.1 | 43.8 | 59.7 | 63.8 | 0 % |
| two balls | 58.9 | 70.3 | 87.7 | 127.3 | 0.04 % |

(The game plays differently now, so the bench path differs from #8. The frames over 112 are the row-clear brick,
type 14, redrawing up to 11 bricks with two balls: item 39 or a brick-redraw budget. Once one such frame reached
322 of 313 lines in total.)
- Code + data `$12000..$21300` (11.5 KB free below `$24000`, after #12); BSS `$78000..$7B50C` (2.5 KB free below
  `$7BF00`). Menu: block `$40000..$4DB54`, copper `$4E000`, empty-picture copy `$4E800..$5B000`.
- Game screen memory: 124 KB free at `$4D360..$6C400` (second screen / background buffer would fit; `memmap.txt`).

## Next tasks (René decides)
0. New in `docs/TODO.md` (René 2026-12-12): the ball must not leave at a 0° angle; nudge a ball running straight up /
   down along a side wall; remove the laser bonus; three difficulties (the menu setting exists, the game does not use
   it yet); remember the menu settings after quitting; a better sound hint in the web app.
   Open on the ball model: item 12 stays open (René not 100 % satisfied with
   the paddle); demo / Auto paddle bend (it bends the ball flat: no bend for them?); aim pointer colour (colour
   cycling, check later); item 21 rest (slow hunts for the last bricks); item 50 (show when the magnet is armed);
   item 49 (menu: selected stage highlighted; probably covered by the menu rework, check).
1. Small, screen polish: item 22 (power tower warning: blink / sound when low), item 46 (door bonus 15 shows
   nothing now: open the bamboo gaps while the door is open).
2. Larger, own branches: items 37 + 7 (bonus type on the brick and distinct falling bonus pictures), 38 (animate
   bonus bricks), 39 (row clear animation + sound; also fixes the two-ball drawing spike), 30 (CRT look), 29 (iPhone side margins), 40 (smooth host display, after item 8).
3. Gameplay improvements left: items 1 (wider paddle), 3 (bonus fall speed), 5 (enemies: to be removed), 9 (speed
   by level, if too easy), 11 (three balls). Done: 2, 8, 36; closed: 10, 47.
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
- Bonus test row: `CRACK_TEST_BONUS` did not reach the headless tool in this session (no catches); scratch
  programs set `g.hold` directly instead. Check before relying on it.
- Sprites (enemy, laser shot, falling bonus) draw in front of the ball bobs; the falling bonus has no shadow.
- Two balls on the Amiga: one ball's shadow can darken the other ball where they overlap (the C core excludes both).
- `gfx.bin` section 8 (drops) and the core's `lcnt` / `cur_d0` counting are unused leftovers on v2 (harmless).
- `port/amiga/test/profile_game.py` no longer links (non-static helper names collide across core files since
  2026-12-05) — fix separately.
- Desktop judder: 50 Hz timer without vsync on 60/120 Hz displays, worse when launched in the background (item 40).
- `ctool.sh` did not rebuild the headless tool after a `git stash` / `git stash pop` round trip (old renderer, same
  pictures): touch the changed source before comparing old and new renders.
- To see the Amiga version without the vAmiga app: `vbench` runs any ADF with snapshots
  (`VBENCH_CLICK=400,1800 .buildtools/vamiga-*/build/vbench Kickstarts/kick13.rom build/amiga/crack.adf 3200 <out>
  2400,3190`: past both intros into the menu).
- `ctool.sh` / `amiga.sh` rebuild `build/assets`; set `CRACK_TEST_BONUS` for every command of a test run, then
  rebuild without it.
- vAmiga keeps disk writes (hall of fame) in its own copy; quit vAmiga before opening another ADF (`make amiga-run`
  does both: fresh workspace, running vAmiga quit). A RetroShell value starting with `-` is read as a flag (write
  `$-1`); test workspace scripts by loading them through the core (errors show in its shell output). Its core is GPL v3:
  test tool only, never shipped; `vbench` needs `Kickstarts/kick13.rom` (git-ignored, local only, not in CI).
- `docs/TODO.md` parked: game frame `Rahmen` (1995) vs `Rahmen.shipped` (released) — "come back later".
