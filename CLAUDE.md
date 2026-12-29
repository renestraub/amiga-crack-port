# Crack port

Port of René Straub's 1986 Amiga game **Crack** (68000 asm, Arkanoid clone, hero Herby Stone). One portable C core
runs every target: desktop (C + SDL2), iOS (Swift), web (WebAssembly) and a new Amiga version. The HTML pages
(`port/web/<page>/`) are the hand-ported reference of the original. Current status and next steps: `HANDOFF.md`.
Deeper docs: `docs/C_CORE.md` (core + Amiga version), `docs/BUILD.md`, `docs/PROJECT_STRUCTURE.md`,
`docs/game_analysis.md`, `docs/GAMEPLAY_IMPROVEMENTS.md` (v2 ideas), `TODO.md` (top folder, not in git).

## Working rules
- **Git: do not commit or push unless René asks.** Otherwise give a commit message draft ending with the
  Co-Authored-By line. Releases only when René asks: `make release VERSION=X.Y.Z[-beta.N|-rc.N]` on the Mac (`port/scripts/release.sh`:
  checks, local tag, full build + tests, signed DMG, iOS to TestFlight, draft GitHub release, pushes the tag; the
  workflow adds Linux and publishes; `DRY=1` publishes nothing). Never push a version tag by hand. Versions come from
  git tags (`port/scripts/version.sh`).
- **Before pushing a PR branch / opening a PR:** build from a clean state and run the GitHub workflow's checks
  locally (`.github/workflows/build.yml`, macOS job): `make clean && make build && make test && make check-assets &&
  make converted`, then `git status converted/` must be clean. All must pass. Every push to an open PR costs a CI run (GitHub Actions minutes), so no "fix the CI" pushes. If
  generated assets change on purpose, `port/scripts/check_assets.sh --update-original` and commit
  `tools/assets/original.sha256` with the change.
- **Branches:** `main` = faithful version (baseline `v1.0.0`, fixes only); `v2` = improved version; work on
  `feature/<name>` from `v2`, merged back by PR. Faithful-first applies to `main`; on `v2` René decides.
- Faithful first (main): keep the original behaviour (`amiga/source/game.s`, 1995 state). When source and René's
  observation disagree, follow the observation, note the question in `TODO.md`. René's memory is not always
  reliable: check the source.
- Never hand-edit generated files: `converted/` (make converted; edits go to `custom/`), `build/` (incl.
  `build/assets`), the generated Xcode project. Change generators / page sources, then rebuild.
- `_backup/` and `Kickstarts/` are git-ignored; never delete anything in `_backup/`. Never commit
  `port/ios/Local.xcconfig`. Keep René's personal data private.
- vAmiga: quit the running instance before opening another ADF. René starts GUI apps himself where possible (a
  background-launched desktop app is throttled by macOS).
- Make file changes with the Edit/Write tools (René follows them in VS Code). Reply in English.

## Architecture: core vs. platform
| Layer | Path | Notes |
|---|---|---|
| Portable C core (C99, no libc, no platform calls) | `port/core/cg_*.c/.h` | logic per screen: `cg_game` (game), `cg_intro2`, `cg_menu`, `cg_info` (v2: the menu's pages ABOUT / HOW TO PLAY), `cg_hiscore` (v2: no coconut game, no intro 1; `main` keeps `cg_coconut`, `cg_intro1`); `cg_flow` (screen sequence), `cg_mixer` (Paula-like 4-channel mix), `cg_music` (C port of the original 68000 music player); software renderers `cg_*render.c` → 320×200/256 `0x00RRGGBB` (game: `cg_render.c`); `cg_crt` (v2: CRT colour curve, gamma 2.8 → 2.2; desktop, web and the iOS bridge pass each displayed frame through it, the renderers and test frames stay raw); `cg_data` (v2, code review L20: the data's counts, offsets and image numbers checked against their section's length once at load: `cg_flow_init` on the hosts, each screen's block load on the Amiga) |
| Host glue (desktop, iOS, tests) | `port/host/` | `embed.py` compiles the assets into `assets.c` (ids in `assets_embed.h`), `flow_data.c` (`CgFlowData` with lengths), `hiscore_json.c`, `settings_json.c` (menu settings) |
| Desktop | `port/desktop/main.c` | C + SDL2 (built from source into `.buildtools/`, static); steps `cg_flow` on a 20 ms timer, no vsync; macOS: universal (arm64 + x86_64, macOS 11+), release = `Crack.app` in a DMG, signed + notarized by `make release` on the Mac (`port/scripts/macos_app.sh`, `make macos-app`; bundle id `ing.straub.crack`); Linux release = AppImage and Flatpak (`port/scripts/appimage.sh`, `flatpak.sh` + `port/desktop/flatpak/`, CI only; no Windows version) |
| iOS | `port/ios/` | Swift app over the C bridge `port/ios/CrackCore` (`crack.h`); project from `project.yml` (XcodeGen) |
| Web | `port/web/app/crack.c` + `index.html` | WebAssembly via **wasi-sdk** (clang + wasm-ld, `-nostdlib -mbulk-memory`), JS host loads the C-form assets from `build/web/assets` |
| Amiga (bare metal) | `port/amiga/` (`game/*.c`, `start.s`, `runtime.s`, `music_irq.s`, `link.ld`) | C core compiled with vbcc for 68000, own boot block + trackloader, takes over the machine (no OS); draws with copper / blitter / sprites itself (`game.c`), not with `cg_render.c` |
| Tests | `port/core/test/` | `flow_test.c`, `ios_bridge_test.c` (`make test`), `headless.c` (PNG dumps, scripted input), `emu_compare.py` (68000 vs host build) |

Rule: logic changes go into the core (and, on `main`, the HTML reference first, then `cg_game.c`); visual changes into
`cg_*render.c` **and** the Amiga drawing code (`port/amiga/game/*.c`), which are separate implementations.

## Amiga frame budget (verify every drawing change)
- Display 320×200 lores, 6 bitplanes Extra Half Brite, **one display buffer**. Frame loop (`game.c game_run`, v2
  order): at the start line first draw the bitplanes of the last step, then input + `cg_step`,
  then `update_copper` (colours + sprites into the back one of **two copper lists**, each with its own sprite
  buffers; COP1LC → the copper starts it at the next vertical blank, with the bobs). The bitplane drawing must end
  before the picture starts. Start line per frame (`start_line`, chosen after the logic): usually **235** (`START_HI`,
  below the paddle and its shadow; the beam still shows picture rows 191..199) = **122 lines**, the first 9 slowed by
  the picture's DMA; **245** (`WORK_LINE`, below the picture) = **112 lines** when the next drawing touches rows 191..199
  early (`low_rows_due`: life icons, door, a ball below the paddle, a new screen). The deferral limits (`BRICK_LATE`
  etc.) count from the start line. The logic may run during the picture; start to start = 313 lines.
- Raster bars: key **T** in the game sets `COLOR00` (`$DFF180`) red while drawing, green during the logic; HUD POINTS (v2:
  NEXT, the third field) = max lines of the last second as `drawing*1000 + whole`.
- Bench (no manual play): **`make amiga-bench`** (needs the git-ignored `Kickstarts/kick13.rom`) builds the BENCH disk
  `build/amiga/crack_bench.adf` (straight into Stage A L1, difficulty HARD, program-steered paddle, three balls whenever ball 1
  flies high, bonus test row `all`, cheat = no game over, T on), runs it in the pinned vAmiga core (`vbench`,
  `port/tools/amiga/bench/`, built by `port/scripts/vamiga.sh`) and prints `report.py`: drawing per number of balls
  (median / 95 % / 99 % / max / over its limit, started early), sections, whole frame. **Before / after a drawing change:**
  `make amiga-bench BASE=HEAD` (uncommitted changes vs the last commit; any git ref, built in a worktree, or an ADF);
  `DEMO=1` the demo, `RUBBLE=1` the rubble, `LASER=1` the laser (test level `laser`, laser always on, button held, three
  balls; `summary.txt`: shots fired, frames with 2 / 3 in flight), `ENEMY=1` the v2 enemies (test levels `enemy_bench`;
  `summary.txt`: frames with two out / a wide one, scaffold drawings), `AIM=1` the waiting ball on EASY (item 71: the aim
  trace's logic; `AIM=2` the same on NORMAL, as `BASE=<adf>`), `STACK=1` only the stack's high-water mark of the normal disk (intro, menu, demo, hall of fame), `FRAMES=`, `SNAP=f1,f2` → `snap<f>.ppm`. Output `build/work/bench[-demo|-rubble|-laser|-aim]/`
  (`report.txt`, `summary.txt` with the micro benchmark, the logic line: logic per frame and frames over 313 from `line()`, `$3E0..`, and the stack's high-water mark (`stack:`, also in `report.txt`), `sections.csv`, `frames.csv`, `worst*.ppm`).
  Measures with **beam stamps**: `STAMP(k)` stores VPOSR:VHPOSR at the end of each drawing section, published after
  the drawing (counter `$1C0`, stamps `$1C4..`, balls drawn `$1F0`; counter odd: `$40` further); counters `$1B8` frames with all balls, `$1BC`
  palette rebuilds, `$238` rubble effect (`frames.csv` column `rubble`), `$1F4` / `$1FC` catch-up steps run / overruns
  without one, the start line in the high word of `$1F0` (`sections.csv` column `start`); micro benchmark frames 100–107, one item per frame in the border → longs at `$180`. The colours
  alone mismeasure the drawing: the vertical blank has no picture lines (a drawing ending there counts until line ~26).
- Three-ball test load for manual play: `THREEBALL=1 port/scripts/amiga.sh` → `build/amiga/crack_threeball.adf` (normal
  game; `force_balls` in `game.c` makes three balls whenever ball 1 flies high, as the bench does).
- Cost model (measured in the border, colour clocks, 227 = one line): a blit call ≈ 300 (setup: call, address math,
  register writes, wait); per extra plane with the common registers written once ≈ 220 (the blitter holds the bus,
  setup and blit do not overlap). Rules for vbcc code in the drawing: no multiplications (it widens them to 32 × 32,
  ~200 cycles: `Y40`, shifts, pointers stepping by `PLANE`), no indexed loops (32-bit index math), a loop needing
  many pointers in a function of its own (else they live on the stack, ~120 cycles per pass), `BWAIT` macro (no
  call). From line 44 the 6-plane DMA slows the CPU further: anything past the limit costs more.

## Preserved original behaviour (do not break on `main`; change on `v2` only deliberately)
- Fixed 50 Hz steps (PAL vblank): one `cg_step` per frame, all timings in frames; scores stored /10 (HUD shows 7
  digits with a trailing 0).
- Ball and sprites in hardware-sprite coordinates: screen x = 2·h − 129, y = v − 44; ball state are 8-bit values
  (wrap, signed direction bytes `s8`/`neg8`). Walls: reverse at bx ≤ 79 / ≥ 159, top at by ≤ 53; lost at by > 250;
  random push after a brick hit (`move_ball`). v2: replaced by the ball model of `docs/BALL_MODEL.md` (ball in
  screen pixels × `CG_FIX`, fixed speed per difficulty, velocity table, swept collision, paddle angle by hit position; a launched ball starts at half speed, full after
  0.4 s, `launch_w`); enemy,
  falling bonus and laser shot keep the sprite coordinates.
- Randomness: the original reads CIA-A TOD (`Rnd`, `$BFE801`); the core uses a seeded LCG per screen
  (`seed*1664525+1013904223 >> 24`). The **number and order of `rnd()` calls** define behaviour and the tests.
- Pointer in 1/256 px (`CG_FIX`); Amiga: 2 mouse counts = 1 paddle pixel. Menu selects by absolute pointer position
  (deliberate deviation, René 2026-11-14).
- Division on the Amiga: `runtime.s __divs` is one `divu.w` (~270 cycles with the call and checks) when the divisor and
  quotient fit 16 bits, else a 32-step loop (~1,000). Per-frame code with operands known to fit uses `cg_divu16` (one
  inline `divu.w`, the reason the operands fit stated); none in the drawing; measure logic changes with
  `emu_compare.py --steps` (not the bench: another build plays another game). `div10 = x*205>>11` stays for the tower.
  Core state 16-bit where possible.
- Display semantics: colour index bit 32 = EHB shadow plane (bricks `ShadowAll`, paddle shadow 3 right / 3 down; v2: both
  2 / 2 as balls and life icons);
  copper per-line colours: power tower = colour 5, level colours 8–13, colour cycling (`ColorCycle1`) on 31 (HUD
  digits, the coins' ring, the laser shot; v2: the aim pointer (sprite 6); after a continue the frozen score, place and
  points in fixed grey colour 7; v2 item 71: on EASY the brick the waiting ball would hit is drawn darkened with a
  white outline, fixed colours: halfbrite + colour 1), enemy
  colours 21/22 (v2: the new enemies' colours 21..23 on sprites 2 + 3, the v2 pictures leave them free; colours 9–12 = the magnet paddle's blue / red from the paddle's top row, y 181; they pulse while the
  magnet is armed, `cg_magnet_glow`; the laser's orange ends with a muzzle flash, `cg_laser_flash`); each level picture sets colours 0–7 and 16–30 (incl. sprite / ball colours 17–19; v2:
  the ball bob uses the fixed colours 0–7, `BALLCOL`).
- Ball–enemy collision = emulated `CLXDAT` bit 9 in software (`enemy_hit`, frame just shown) — independent of how the
  ball is drawn.
- Level change: fanfare + power-tower countdown (+2 power / +1 score per frame until > 230), 16-frame Dunk fade,
  coconut game every 3rd level change (`LGameCnt`) when the menu switch is on (v2: removed, René 2026-12-10;
  the HTML reference keeps it); `FlashAll` only after a lost life
  (observed; v2: only the brown bricks, which also shine once at each game / level start, René 2026-12-23; v2: as a wave, one
  brick more per frame, at most 8 at a time); brick flash counter never skips.
- Kept quirks: font glyph '3' looks like '>'; backspace in the name entry writes ',' (v2: a space;
  keys without a font glyph, e.g. '?' '=', are ignored). The name entry's copy of the
  sign into the new list row also drew the board's edges as yellow bars (v2: only the name is copied). Hall of fame
  order: Herby walks in, the name is typed while he chisels (v2, item 70: the name first with a blinking cursor, then
  Herby walks in and hammers it into the row a letter per stroke, René 2026-12-25).
- Deliberate data choices: Stage A = shipped ADF; frame = `Gfx/Rahmen` (the released one; the 1995 folder's = `Rahmen.1995`, unused); enemy colours 21/22 = shipped values;
  hall-of-fame names ` CRACK  `; `CCNGfx` = 1995 folder. 1995 debug leftovers (`Cheat=-1`, `Score=20000`) are NOT
  ported.

## Build & run (`make help`; details `docs/BUILD.md`)
- Scheme: `<app>-build` / `<app>-run` for `desktop`, `web`, `amiga`, `ios` (run = build + start, same options).
- Once: `make setup` (Xcode check, Python venv from `tools/requirements.txt`, SDL2, wasi-sdk 34, vasm/vlink/vbcc,
  XcodeGen, iOS simulator — all pinned into `.buildtools/`).
- `make build` (web + desktop + Amiga + iOS sim) · `make test` · `make check-assets` · `make clean` · `make lint` (static checks, not in CI).
- Amiga: `make amiga-build` → `build/amiga/crack.adf` (vbcc `-c99 -cpu=68000 -O=1`, vasm, vlink `-brawbin1` with
  `port/amiga/link.ld`: code + data + BSS one piece from $1000 (code + data ≤ $24000: the program's room on the disk), then the track
  buffers, then each screen's regions of `memmap.h` placed at link time from `__arena` up to `LOAD_TOP` $7FF00
  (`make_memmap.py` → `build/work/amiga/link.ld`; `check_memmap.py` checks, prints the free bytes per screen). Run in vAmiga:
  A500, Kickstart 1.3, 512 KB chip, PAL — `make amiga-run` (`amiga_run.sh`: writes the workspace
  `build/amiga/crack.vamiga`, quits a running vAmiga, opens it; `ADF=`, `KICK=`, `THREEBALL=1`).
- Desktop: `make desktop-run START=menu|game|demo|hiscore|hiscore-demo` (→ `build/macos/crack`).
- Web: `make web-run` (serve `build/web` on :8000, opens the app `/app/`; `START=menu|game|...` as desktop, `PAGE=flow|game|...`
  opens an HTML reference page instead), `make web-build`.
- iOS: `make ios-build`, `make ios-run START=demo` (simulator); with `DEVICE=1` or `DEVICE="name"` the signed device
  build (needs `port/ios/Local.xcconfig`).
- Original version without `custom/`: any target with `ORIGINAL=1`.
- Headless: `port/scripts/ctool.sh headless --run --seed 7 --script catch --frames 100,300 --out /tmp/c`.
- Bonus test row: `CRACK_TEST_BONUS=all` (or `"col:type,..."`) — export it for every command of the run (each build
  re-makes the assets and drops it otherwise). `CRACK_TEST_LEVEL=n`: Stage A level n played as level 1 (the same way;
  not with `CRACK_TEST_BONUS`); `CRACK_TEST_LEVEL=<name>`: the test level `tools/assets/test_levels/<name>.json` (e.g. `laser`).

## Runtime asset pipeline
`amiga/data` + `amiga/source` → `make converted` (by hand; `tools/convert/`) → **`converted/`** (in git, never edited):
`gfx/*.png` indexed PNG (pixel = colour number, PLTE = original palette, bob sheets slot 32 = transparent) +
`gfx.json` (offsets, `palette_editable`), `tables/*.json` (source tables), `stages/Stage_A-O.json` (level JSON, `tools/assets/levels.py`; also
`art/demo_level.json`, `tools/assets/test_levels/*.json`), `bin/` (Bahn, Music,
maske), `sound/*.wav` + `music_song{A,B}.mp3`, `data/` (frame / menu / hall-of-fame tables and index PNGs).
`custom/<same path>` overrides a converted file (checked: size, mode, editable palette slots). `art/`: v2 artwork, new
(`menu_stone.png`, `menu_font.png` + `.json`: the v2 menu draws its texts at run time) or v2 reworks the HTML reference does not use (`game_frame.png`, `game_lives.png`; `game_pic1..12.png` = the v2 backgrounds, public-domain plates in sepia with their own palettes, made by `tools/convert/make_backgrounds.py`; never bring the original game's background pictures to v2: licence),
hand-edited, read by the generators (`art/README.md`).
→ `tools/assets/make_*.py` (every build, hash-stamped) → **`build/assets/<screen>/`** (not in git): HTML form
(`data/*.json`, `img/*.png`, `sound/*`, `manifest.json`) and C form (`bin/<screen>.bin` = "CGFX" container of sections,
stage files, `Bahn.raw`, `enemy.bin`, effect WAVs, `music.bin`).
Consumers: web — `build_web.py` copies, the WASM app loads the C form at run time; desktop / iOS — `embed.py` compiles
the C form into the binary; Amiga — `port/tools/amiga/make_gamedata.py` converts to planar Amiga blocks, LZ-packed on
the ADF (`disk.h` layout), loaded per screen by `hw.c` (`load_block` / `load_packed`).
`ORIGINAL=1` builds from `converted/` only into `build/original/assets`; `make check-assets` checks it against
`tools/assets/original.sha256`.


## Token & Context Hygiene

- Targeted reads: Use offset/limit or rg when inspecting large files (amiga/source/game.s, cg_game.c, port/amiga/game/*.c); read only the relevant doc in docs/ rather than loading multiple reference docs upfront.
- Compact build & bench output: make build and make amiga-bench produce verbose output—check exit codes and read build/work/bench/summary.txt or pipe compiler/bench logs through tail -n 35 so only errors and timing summaries enter context.
- Session resets: Update HANDOFF.md (status, verified findings, next step) before /clear at milestone or PR boundaries; start fresh sessions by reading HANDOFF.md first.
