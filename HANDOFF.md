# Handoff (2026-12-13: armed magnet pulse + iOS magnet zone / left-handed mode on `feature/magnet-armed`)

## State
- **`main`** = the faithful version, released as `v1.0.0` (GitHub release: `crack-1.0.0.adf`, web zip, macOS zip).
  Fixes only.
- **`v2`** = the improved version, at `c8a9f87` "Docs: item 40 (smooth display, #16) done; the rest split off as
  item 52" (pushed). PRs #1–#16 merged (squash from #4 on). Branches: `main`, `v2` only (merged feature branches
  deleted, local and on GitHub). New work: `feature/<name>` from `v2`, PR back to `v2` (squash).
- **`feature/magnet-armed`** (from `v2` at `9e307c7`): item 50 + the iOS magnet zone, **not committed yet** (René
  asks; commit message draft in the session: "v2: magnet armed indicator + touch magnet zone (item 50, item 28 in
  part)"). Tests and builds pass; tried on René's iPhone with `make ios-run DEVICE=1 START="game --magnet"`.
- **`docs/GAMEPLAY_IMPROVEMENTS.md`** is sorted into Priority / High / Medium / Low / Done (2026-12-12); the item
  numbers stay fixed, new items go to Low unless René says otherwise. Items 1–53.
- **Make targets (#11):** `<app>-build` / `<app>-run` for `desktop`, `web`, `amiga`, `ios` (run = build + start,
  same options); iOS device with `DEVICE=1|"name"`. The old names (`desktop`, `web`, `amiga`, `ios-sim`,
  `ios-device`, `web-rebuild`, `assets`) are gone. `make help` lists everything.
- All platforms run on the one C core: desktop (SDL2), iOS (simulator + device), web (WASM), Amiga (bare metal,
  vAmiga A500 512 KB). `make build`, `make test` (107 + 35 checks on the branch), `make check-assets` pass.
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
  - Paddle mirrors the angle, bent by its movement over the last 4 frames (≤ 20°; since #14: against the movement, "sticky", ≤ 30°); hit = any touch + 2 px, over the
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
- **#14 Sticky paddle bend (items 12, 21 done; René 2026-12-12):** the paddle bends the ball against its movement:
  moving with the ball makes it steeper, against it flatter (angle index `k − d` in `check_pad`), 5° per px/frame of
  the paddle's speed over 4 frames, at most 30°. Chosen after comparing both with a temporary test key B (removed).
  `docs/BALL_MODEL.md` has the original's rule: intended with = flatter, but the left-move branch tests `dy`
  instead of `dx`, so moving left always made the ball steeper (the "sticky" feel René remembered).
- **#15 Minimum angle (TODO item done):** the ball never steeper than 5° from vertical (`K_MIN` = 2 steps,
  `min_angle` in `cg_game.c`: paddle bounce, loop nudge, start aim; the aim pointer jumps from −5° to +5°). No extra
  `rnd()` call. Test `ball_never_steeper_than_5_degrees` (the old core: 1,623 of 21,098 flying frames steeper).
- **#16 Smooth display on the host apps (item 40 done; rest = item 52):**
  - Desktop presents with vsync (SDL Metal; 60 presents / 50 steps per second on a 60 Hz display, gaps ~17 ms).
  - The core keeps the step before's snapshot (`CgGame.prev`, `prev_frame`, host builds only: `CG_VIEW`);
    `cg_render_at` / `cg_flow_frame_at` draw balls, falling bonus, shot, enemy and slide-out a/256 of the way;
    the paddle and a waiting ball at the newest input; no blending across jumps (> 8 px, phase / level change).
  - Desktop every refresh, web every animation frame (`wa_frame_at`), iOS every display frame in the game
    (`crack_frame_at`). Switches: `CRACK_BLEND=0`, `CRACK_FPS=1` (timing log), web `?blend=0` (`docs/BUILD.md`).
    Test `blend_ends_are_the_two_steps`.
- **Game frame settled (2026-12-12, direct to `v2`):** the released frame is `amiga/data/Gfx/Rahmen` (was
  `Rahmen.shipped`), the 1995 folder's file `Gfx/Rahmen.1995` (read by no tool); `converted/gfx/Rahmen.png`. The
  preview tools take the game palette from `converted/gfx/Back.png`. Decision in `docs/TODO.md`.
- **Docs (2026-12-12):** gameplay list sorted by priority; items 14, 15, 17, 31, 49 marked done (menu rework / earlier
  work); game music split off as item 51; TODO done log has #12, #13, #15, #16.
- **Item 50, armed magnet (2026-12-12/13, `feature/magnet-armed`, uncommitted):**
  - While the hold bonus would catch (in play, button held, no ball held by it) the paddle's blue / red ends pulse
    between the plain colours and a bright set (`make_game.py MAG_ARMED`): `CgGame.mag_t` counts the armed frames,
    `cg_magnet_glow` = triangle of 32 frames, level 8 (at once on the press) → 2 → 8; `cg_mix_col`. A steady
    brighter set was tried first; René chose the pulse.
  - C renderer: four extra colour events at y 181, kind 4 (`gfx.bin`), mixed in by the level. Amiga: the magnet
    events are kind 4 in `GD_EVENTS` with the bright set after the list; `build_copper` precomputes 9 levels × 4
    colours, `magnet_values` writes 4 copper words per frame in `update_copper` (no drawing cost, not benched).
    `tools/assets/original.sha256` updated (`gfx.bin`, `magnet.json` change in every build). `emu_compare.py`
    scripts 0 and 2 identical.
  - iOS: the docs' "the finger counts as the held button" was wrong: the paddle finger never holds it, so the
    magnet practically never caught on touch. Now, while the bonus is on (`crack_magnet_on`, test
    `magnet_zone_follows_the_hold_bonus`), an "Arm Magnet" zone fades in opposite the paddle pad; a second finger
    resting there holds the button, a tap there is a click (iPad, no pad: a second finger anywhere). A paddle-finger
    tap while the magnet finger rests: click, then the button is held again after the next step.
  - Left-handed (item 28 in part): Settings app → Crack → Left-handed (`Settings.bundle`, key `left_handed`): the
    picture at the right, the paddle pad on the left strip (margin + left frame), the magnet zone over the score
    panel; `paddleGain` from the pad width (1.6..2.4).
  - Test helpers: headless `--magnet F` (bonus at F, button held from F+20); iOS launch argument `--magnet` (cheat at
    every game start, the bonus kept on).
  - New note item 53 (Low): a humming sound while the magnet is active, also on the Amiga if space permits.

## Amiga numbers now (`make amiga-bench`, 2026-12-11, after #9)
| drawing, raster lines (limit 112) | median | 95 % | 99 % | max | over 112 |
|---|---|---|---|---|---|
| one ball | 41.1 | 43.8 | 59.7 | 63.8 | 0 % |
| two balls | 58.9 | 70.3 | 87.7 | 127.3 | 0.04 % |

(The game plays differently now, so the bench path differs from #8. The frames over 112 are the row-clear brick,
type 14, redrawing up to 11 bricks with two balls: item 39 or a brick-redraw budget. Once one such frame reached
322 of 313 lines in total.)
- Code + data `$12000..$21638` (10.4 KB free below `$24000`, after item 50); BSS
  `$78000..$7B568` (2.4 KB free below `$7BF00`). Not benched since #9 (#14 / #15 change only the logic). Menu: block `$40000..$4DB54`, copper `$4E000`, empty-picture copy `$4E800..$5B000`.
- Game screen memory: 124 KB free at `$4D360..$6C400` (second screen / background buffer would fit; `memmap.txt`).

## Next tasks (René decides; the sections of `docs/GAMEPLAY_IMPROVEMENTS.md`)
0. Open in `docs/TODO.md` (René 2026-12-12): nudge a ball running straight up / down along a side wall (probably
   gone with #15: a ball at ≥ 5° leaves the wall; check in play, then close); remove the laser bonus; three
   difficulties (the menu setting exists, the game does not use it yet); remember the menu settings after quitting;
   a better sound hint in the web app.
   Ball model, to check: the demo / Auto paddle with the sticky bend (it follows the ball, so it now bends it steep);
   the aim pointer colour (colour cycling).
1. Finish `feature/magnet-armed`: René's verdict from the iPhone (resting thumb over the power tower, left-handed
   pad speed, pause / close buttons over the score panel in left-handed mode); check the pulse in vAmiga (C, M,
   hold the button); commit + PR to `v2` when René asks. Priority section is empty after that: René picks.
2. High: 5 (enemies: to be removed), 7 + 37 (distinct falling bonus pictures, bonus type on the brick), 22 (power
   tower warning), 39 (row clear animation + sound; also fixes the two-ball drawing spike), 46 (door bonus cue).
3. Medium: 1 (wider paddle), 3 (bonus fall speed), 6 (level change: right opening only), 9 (speed by level), 11
   (three balls), 32 (reverse paddle bonus), 38 (animate bonus bricks).
4. Low: 13, 19, 20, 23–30 (28: left-hand mode done, paddle sensitivity open), 51 (game music), 52 (smooth display:
   other screens, ProMotion, double refresh), 53 (magnet hum).
- Not yet seen by René on screen: #16 on web and iOS (desktop timing measured), the 5° aim jump of #15, the magnet
  pulse on the Amiga.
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
- Desktop: vsync + blending since #16; every 5–8 s one present waits two refreshes inside SDL / macOS (item 52;
  `CRACK_FPS=1` shows it). A desktop app launched in the background is still throttled by macOS.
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