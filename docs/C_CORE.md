# C core and new Amiga version (prototype, branch `c-core`)

Goal (René, 2026-12-02): one game core in portable C as the base for all versions (desktop, iOS, web, and a new
Amiga version), so that features and bug fixes reach every platform. Decision: the core is C instead of Rust; the
Rust apps keep their front ends (window, audio, iOS) and later call the C core. Until then the Rust core is the
reference.

## Layout
- `port/core/cg_game.h`, `cg_game.c`: the game screen logic (all phases, ball, bricks, bonuses, laser, enemies,
  power tower, lives, level change, coconut game hand-over), translated function by function from
  `port/rust/crack-core/src/game.rs` (which now wraps it). C99, no system headers, no `malloc`, no floating point (pointer positions in
  1/256 pixel, rounded like Rust's `f64::round`). The state is one struct (`CgGame`), the data is passed in as memory
  blocks (`CgAssets`: stage files, `Bahn.raw`, `enemy.bin`, hall of fame scores). No drawing: the core keeps the
  display model (grid, flash frames, sprite positions, power tower colours, hole frame, counters, a list of the
  brick cells changed since the platform last drew them: `dirty`, `dirty_n`, `dirty_all`) and reports sound
  events. State fields are 16-bit where the values allow it (32-bit: scores, pointer positions, seed, frame,
  `waiter`, ShapCNT); on the 68000 a 32-bit access costs two bus cycles.
- `port/core/cg_flow.c/.h`, `cg_mixer.c/.h`: the screen flow and the sound output of the desktop, iOS and web
  versions, see "Flow and mixer in C".
- `port/core/cg_intro2`, `cg_menu`, `cg_hiscore` (`.c/.h`, each with `_render.c/.h`): the other screens
  (v2: no `cg_intro1`, René 2026-12-25, and no `cg_coconut`; `main` keeps both), see "The screens in C".
- `port/core/cg_render.h`, `cg_render.c`: the software renderer of the game screen (desktop, iOS, web; not the Amiga),
  see "Software renderer". `cg_game.h`: `CgView`, the snapshot of what is drawn (`CG_VIEW`, off on the Amiga).
- `port/core/cg_music.h`, `cg_music.c`: the music player in C (intro 2, menu, hall of fame), a port of
  `port/amiga/music/player.s`, see "Music player in C". `cg_game.h` also gives the byte order of the target,
  `CG_BIG_ENDIAN` (from `__BYTE_ORDER__` of GCC / Clang; vbcc has no such macro, its `__M68K__` means big-endian;
  unknown: 0; `-DCG_BIG_ENDIAN=0/1` overrides it).
- `build/assets/game/bin/enemy.bin`: the enemy data for C (big-endian words, written by `make_game.py`).
- `port/amiga/`: Amiga side. `boot/boot.s` = bootblock (trackdisk reads the program from
  block 2 into free chip memory, then the OS is shut down and the program copied to $1000: "Boot" below); `start.s` =
  program start (clears the BSS from `__bss`, calls `main`); `link.ld` = linker script template (code, data
  and BSS in one piece from $1000; the build adds the regions of `memmap.h`: "Memory map" below); `runtime.s` = `__divs` (vbcc's 32-bit division; there is no `__divu`, so no `/` or
  `%` on unsigned values), `fault` (magenta screen: an exception nobody handles),
  `music_level4` (the level 4 interrupt handler of the C music player) and `lz_unpack` (the unpacker, 68000 asm); `test/colours.c` = boot test
  (colour bars, left click = green screen). `game/`: `main.c` = start and screen flow, `hw.h` / `hw.c` = registers,
  memory map, disk layout and shared helpers (blitter wait, keyboard, mouse buttons, copper, taking over the machine,
  disk access, packed loading, frame counting), `game.c` = the game screen, `menu.c` = main menu, `hiscore.c` =
  hall of fame, `intro2.c` = the intro (v2: no `intro1.c`), `gamedata.h` = the entries of the data blocks (see "Amiga
  screens and flow").
- `port/tools/amiga/make_gamedata.py --out-dir DIR`: the data blocks in Amiga format, one per screen: `game.bin`
  (bitplanes, palettes, copper events, colour cycle lists, tiles, paddle, font, stages, paths, enemies, hiscore,
  bonus sprite, life icon, explosion, drops, hole, the sample bank = the original `SoundFX` rebuilt from the effect
  WAVs in `build/assets/game/sound`; the 12 background pictures each LZ-packed; all from `build/assets`), `menu.bin` (picture,
  palette, copper bars with labels, font; 52.5 KB), `hisc.bin` (picture, palette, copper events, list window mask,
  font, Herby's 23 frames, animation tables; 124.7 KB), `intro1.bin` (page, Herby's 16 frames, logo, copyright
  bitmap, fade / star tables), `intro2.bin` (picture, stone, Herby's 25 frames, palette, scroller
  mask, font and text, animation tables), `hilist.bin` (the default list, 1536 bytes like the original `Hiscore`
  file). Each block is also written packed (`*.pk`, `port/tools/amiga/lzpack.py`), plus the music (`music.pk`, the
  original music file unchanged, from `build/assets/intro2/sound/music.bin`), the disk layout for C (`disk.h`) and for the ADF (`disk.txt`).
  `make_adf.py`: bootable ADF (bootblock + checksum + program, `--blob FILE@OFFSET` for the blocks, overlaps are refused). `port/scripts/amiga.sh` builds
  `build/amiga/colours.adf` and `build/amiga/crack.adf` and checks the memory map (`check_memmap.py`: every screen's regions fit, code + data within the program's room on the disk, $1000..$24000).
- `port/tools/amiga/lzpack.py`: LZ packer (LZ4-like: token = literal count << 4 | match length - 4, 15 = more
  bytes follow; 16-bit big-endian offset; the last sequence has literals only). A packed file = 16-byte header
  (unpacked size, packed size, `need` = the least distance between packed source and destination for unpacking in
  place, checksum = the sum of the data's big-endian longs, v2 since 2026-12-29: code review L14) + data (padded to
  a multiple of 4).

## Tools (built from pinned sources into `.buildtools/`, git-ignored)
`port/scripts/amiga_tools.sh` (`make setup`, `make amiga-build`): vasm 2.0f (`vasmm68k_mot`, GitHub mirror
StarWolf3000/vasm-mirror at a fixed commit), vlink 0.17a (mirror Leffmann/vlink, fixed commit), vbcc 0.9i
(`www.ibaug.de/vbcc/vbcc.tar.gz`, pinned by its sha256; `make TARGET=m68k`; the type questions of dtgen get their
default answers, which are right on 64-bit hosts: `int` for 32 bit, `long` for 64 bit). Links in `.buildtools/amiga/`
(`vasmm68k_mot`, `vlink`, `vbccm68k`) are what `amiga.sh` and the tests use. Same ADF as the hand-built tools of
2026-12-02 (checked 2026-12-05). The official vasm/vlink server (sun.hasenbraten.de) answered 403 on 2026-12-02. C for the 68000:
`vbccm68k -c99 -cpu=68000 -O=1 -I<dir>` -> vasm `-Fvobj` -> `vlink -brawbin1 -T port/amiga/link.ld` (start.o
first; rawbin pads the file up to the BSS, `amiga.sh` cuts it at the end of the data). Test and profile builds
drop `static`, so function names must be unique over all files (prefixes `menu_`, `hi_`, `i1_`, `i2_`).
machine68k (68000 emulator, `.buildtools/venv`) for the emulator test below.

## Tests
- Until 2026-12-05 `port/core/test/compare_trace.sh` compared the C core (Mac build, `trace.c`) with the Rust core
  (`crack-core/examples/trace.rs`) frame by frame, including sound events: identical in all runs, about 280,000
  frames (stages A, C, F, O; follow/wave/catch scripts; demo; the bonus test row; all keys; coconut game). Then the
  C core with its renderer against the Rust core picture by picture (about 246,000 frames, identical), and the Rust
  game logic was removed (the Rust apps run the C core now); the trace tools went with it.
- `make test` (`port/scripts/test.sh`): `port/core/test/flow_test.c` (the screens and the flow driven like a front end:
  game ends, menu, hall of fame entry and drag, demo, touch control, intro 1 clicks, coconut game; 20 tests, the former
  Rust tests `flow.rs` and `flow_screens.rs`) and `ios_bridge_test.c` (the iOS app's C interface on the Mac, the
  former `crack-ffi` tests). Built with `port/scripts/ctool.sh <name> [--run args]` -> `build/work/ctools/<name>`.
  v2 (2026-12-28, code review): both run a second time with AddressSanitizer + UndefinedBehaviorSanitizer
  (`CBUILD_SANITIZE=1 port/scripts/ctool.sh ...` -> `build/work/ctools-asan/`, objects in `build/work/cobj-asan`).
- `port/core/test/headless.c`: scripted runs with PNG dumps for `port/tools/compare` (the former Rust example
  `headless.rs`: the same options and input; checked: 225 pictures of 15 runs (game scripts, demo, coconut level
  change, intros, coconut game, menu, hall of fame) identical, also the game state lines). `flow_trace.c`: the web
  test's reference (the former `flow_trace.rs`; 21 runs of 8000 frames identical).
- `port/core/test/emu_compare.py [--seed --frames --script 0|1|2 --stage --level --demo]`: the same C code compiled
  with vbcc runs in the 68000 emulator and is compared with the Mac build (32 values per frame,
  `test/emu_trace.c`). Result: identical (3000 frames, seed 7). `__divs` checked against Python: 20,013 cases.
- `port/core/test/compare_music.py`: the C music player (Mac build, `test/music_trace.c`) against the original
  player in the 68000 emulator, Paula register write by write (song A 899 ticks, song B 12,000 ticks, cleanup).
- `port/core/test/bench_music.py [--profile] [--original] [-D...]`: the C music player built with vbcc in the
  emulator (`test/music_bench.c`): code size, cycles per tick, its Paula writes against the Mac build; `--profile`
  per routine and the most expensive ticks, `--original` the original player.
- `port/core/test/test_div128.py`: the player's `DIV128` (v / 128 without a division) against the real division,
  Mac and 68000 (`test/div128_test.c`).
- `make amiga-bench` (`port/scripts/amiga_bench.sh`, 2026-12-10): the frame time of the game screen on an emulated
  A500. machine68k has no custom chips, so this runs the whole BENCH disk in the vAmiga core: `port/scripts/vamiga.sh`
  builds vAmiga (pinned commit, pinned CMake; GPL v3, a test tool only) and `vbench`
  (`port/tools/amiga/bench/vbench.cpp`), which runs the disk frame by frame in warp mode (Kickstart 1.3 from
  `Kickstarts/`, OCS, 512 KB chip). The BENCH build of `game.c` publishes per frame the beam position at the end of
  each drawing section (`STAMP`, VPOSR:VHPOSR, $1C4..) and the number of balls drawn ($1F0), every other frame $40 further (two slots: a drawing
  over 68 lines ends after the frame boundary, the next one must not overwrite it); vbench resolves the read
  races of VPOSR / VHPOSR at a line change, writes `sections.csv` (colour clocks per section) and `frames.csv` (the
  whole frame from the timing colours of the border), keeps the 3 slowest pictures. `port/tools/amiga/bench/report.py`
  prints the statistics, with `BASE=` two runs side by side (a git ref is built in a worktree of
  `build/work/bench-base-src`, sharing `.buildtools/`). Usage: `docs/BUILD.md`; numbers: `HANDOFF.md`; the budget:
  `CLAUDE.md` "Amiga frame budget". Since #50 (2026-12-24/25) also: the drawing's start line in the high word of $1F0
  (`sections.csv` column `start`; each frame checked against its own limit 313 - start + 44, 245 on older disks), the
  rubble effect per frame ($234 marker, $238 state, $23C frames; `frames.csv` column `rubble`, `report.py` splits the
  whole frame by it), catch-up counters ($1F4 steps run, $1FC overruns without one). An A/B test of a game.c change
  without a commit: build the base disk yourself (`BENCH=1 port/scripts/amiga.sh`, copy the ADF), then `BASE=<adf>`;
  compare runs on the same game path only (`frames with all three balls drawn` equal), else the counts are noise.
  v2 item 71: `AIM=1` the waiting ball on EASY (never launched, the paddle sweeps 300 of 400 frames: the aim trace in
  the logic line), `AIM=2` the same on NORMAL (no trace): `AIM=2 make amiga-bench`, copy `build/amiga/crack_bench_aim.adf`,
  then `AIM=1 make amiga-bench BASE=<that adf>`. `emu_compare.py --difficulty 0..2`, `--script 3` (the same wait) /
  `4` (only brick row 0: the longest traces) with `--steps`: the trace's 68000 cycles; the record includes the marks.

## Software renderer (`port/core/cg_render.c`, 2026-12-05)
- The plan (René, 2026-12-05: "it's time to move everything to the C core"): 1. the game screen on the C core in the
  Rust apps, with a renderer in C; 2. the other screens (intros, menu, hall of fame, coconut game) as portable C
  modules, the Amiga screens on the same logic; 3. the flow and the mixer (Paula model) in C, Rust only a thin front
  end; 4. the web version on the C core as WebAssembly (clang's wasm32 target, linked with rust-lld); 5. the Rust
  screens go, the HTML pages stay as the reference. Step 1 done.
- The Rust core composed its indexed picture at fixed points inside a step (before `exp_k` counts on in the explosion,
  before `slide_x` moves ...) and coloured it at render time. The C core has an empty `compose(g)` at the same points;
  with `CG_VIEW` (default except vbcc on the 68000) it copies what is drawn into `g->view` (`CgView`: positions,
  frames, HUD values, the brick cells and kept flash frames). `cg_render` draws that view (`build_base` = load_level's
  background with the level number, `build_layer` = bricks + their shadows (v2: 2 down right, `main`: ShadowAll), rebuilt when a cell changed; `compose`: HUD,
  hole, drops (v2: none), paddles, bonus, shot, enemy, balls, explosion, life icons, GAME PAUSED) and colours it from the state at
  render time (frame colours, level colours from z[2..13], the picture's palette, enemy colours 21/22, colour cycling
  from the cycle counters, the copper events per line with the power tower, fades); while paused it takes the view
  anew, as Rust did. Output 320x200 0x00RRGGBB. `CgRender` holds three 64,000-byte index buffers.
- Graphics: `build/assets/game/bin/gfx.bin` (432 KB, `make_game.py`): "CGFX", version, 15 section offsets; frame picture,
  background pictures, palettes, initial colours, copper events, cycle lists, brick tiles, flash frames, drops (v2: unused), paddles,
  life icon, explosion, falling bonus, hole frames, font (layout in make_game.py). Enemy sprites from `enemy.bin`.
- Check: see Tests (C core with renderer = Rust core, every pixel, about 246,000 frames).

## The screens in C (step 2, 2026-12-05, confirmed by René on the desktop and on vAmiga)
- Intro 1, intro 2, menu, hall of fame and coconut game are C modules shared by all platforms: `cg_intro1.c`,
  `cg_intro2.c`, `cg_menu.c`, `cg_hiscore.c`, `cg_coconut.c` (state and rules, function-by-function ports of the
  former Rust screens, which were ports of the HTML pages), each with a software renderer `cg_<screen>_render.c`
  (desktop, iOS, later web; data `build/assets/<screen>/bin/<screen>.bin` from the generators, the "CGFX" container of
  `assetlib.py`, not in the HTML manifests); v2: intro 2 without its copyright line (René 2026-12-25). The Amiga screens
  (`port/amiga/game/*.c`) feed the input and draw from the modules' state with copper, blitter and sprites.
  Sprite x: the renderers draw a sprite of the original's h at screen x 2 h − 129; on the Amiga (display window from
  `$81`) a sprite shows at x = HSTART − 128, so the game and the menu set HSTART = x + `SPR_X0` (128, `hw.h`; the
  laser shot HSTART 2 h − 1). Until 2026-12-31 x + 129: every sprite (laser shot, aim pointer, falling coin, enemies,
  menu pointer) showed 1 px right of the playfield (vAmiga snapshots against the bobs). Intro 2 has its own offsets.
- The platform keeps its input conversion: the menu is chosen by pointer position (Rust, HTML behaviour) or by the
  mouse counter zones (Amiga, `cg_menu_select`, the original); the hall of fame takes logical keys (the Amiga maps
  its raw codes through `CodeTabelle`) and whole mouse counts (the Rust wrapper accumulates mouse / drag / wheel
  distances); the coconut game takes the mouse movement (only its sign per frame counts) and button edges.
- What a platform with its own pages needs from a step: intro 2 reports the stone row, the
  scroll and the letter, the music requests (`cg_intro2_take_music`); the hall of fame counts text page changes
  (`text_gen`, the blank row) and builds the page for both platforms (`cg_hiscore_build_text`); the coconut game keeps
  the picture of the last step (`cur`, as the Amiga's double buffering needed it). Snapshots only the software
  renderer needs (intro 2's scroller buffer, the hall of fame's `CgHiView`) are under `CG_VIEW`.
- Checked before the Rust screens were removed: Rust and C side by side with random input (pointer / mouse moves,
  buttons, taps between frames, keys, typed names incl. AMIGA 88, pauses, resets, idle timers), every frame every
  pixel and the screen's state: menu about 2 million frames (one difference found: the settings in the result are
  taken when the menu ends), intro 1 124,000, intro 2 234,000 (22 runs to counter 10420, incl. the music requests),
  hall of fame 618,000, coconut game 465,000; all identical. On the 68000: the intros end after 1907 frames with the
  same Paula writes as before, the hall of fame runs a name entry to the jump, the coconut game ends with 12
  coconuts after 1623 frames (the same counts as the Rust apps at 17 frames).
- Changes on the Amiga: code + data end at $2162C (10.6 KB free), the BSS at $7B8C0 (the hall of fame list in the
  core); the disk layout and the hall of fame copper list moved (see the memory map); a click that ends the pause of
  the coconut game no longer makes Herby jump (as the Rust apps; the pause is not in the original).
- Intro 2's music starts as in intro2.S (the VBlankInt with Counter is added after CopyToScr, ticks from Counter > 465,
  song B from Counter > 1050); the ports compare after counting up, one frame earlier. René (2026-12-05) found it
  early by ear; not compared with the shipped disk yet (see TODO).

## Flow and mixer in C (step 3, 2026-12-05, confirmed by René on the desktop)
- `cg_mixer.c`: the sound output of the desktop, iOS and web versions, port of the former Rust mixer.rs / music.rs:
  the effect voices (4 Paula-like channels, cut after N frames, a new effect restarts the channel, the looping score
  sound), the music (the C player `cg_music.c` on the Paula model with the audio interrupt, ticked every 1/50 s of
  output); it reads the effect WAV files itself. Checked against the Rust mixer: about 54 million stereo samples (four
  output rates, random effect and music requests, random block sizes), identical bit for bit.
  v2: the whole mix is scaled by `MASTER_GAIN` 0.35 (about -9 dB; full-scale samples are far louder than other apps'
  audio at the same device volume). History: 1.0, then 0.2 (-14 dB, -10 dB was too loud on the iPad, René
  2026-12-21), 0.35 (René 2026-12-24: 0.2 a bit too low on iPhone, iPad and macOS, 0.28 still; checked against the
  music player). Stereo: each side gets part of the other (`SIDE_NEAR` 0.75).
- `cg_flow.c`: the screen flow of the desktop, iOS and web versions (not the Amiga: `main.c`), port of the former Rust
  flow.rs: the screen order, the loading pauses, the decisions (menu choice, DoHiScore, the idle toggle, HiStufe, the
  cheat flag, the game parked for the coconut game), the layout (letterbox) and the input routing, including what the
  Rust screen interfaces did with the input (the game pointer in 1/256 pixels, the menu pointer rounded down, the
  hall of fame's mouse counts accumulated, the name characters, the coconut mouse in 1/65536 pixels). It drives the C
  screens directly and gives the picture (in its own 712 x 284 buffer), the layout, the sound and music requests
  (queues of 256: a fade sends one per frame), the saved list and the flags. The hall of fame default list is
  section 7 of `hiscore.bin` (the game's and the hall of fame's default lists were the same). Checked against the
  Rust flow: about 620,000 frames, 81 runs with random input (start screens, options, stored lists, viewport sizes,
  pointer, buttons, keys with auto repeat, name entry incl. AMIGA 88, wheel, drags, mouse, stage letters; every
  screen incl. the demo and the coconut game in a game): every frame the screen, every pixel, the layout, the requests,
  the saved list and the flags identical.
- Floating point (host-only modules: flow layout and pointer coordinates in doubles, the mixer's resampling): the same
  operations in the same order as Rust and `-ffp-contract=off` (no fused multiply-add; Clang contracts by default)
  give bit-identical results; no `<math.h>` (also for WebAssembly without a C library): rounding and floor in cg_flow.c.
- (Until step 5:) Rust was left with the iOS bridge `crack-ffi` (the desktop front end `crack-app` was replaced by the SDL app below and removed), the interfaces
  `flow.rs` / `mixer.rs` and `assets.rs`; the old screen interfaces (`game.rs`, `intro1.rs` ...) are only used by
  the tests and the headless example (step 5 removes them).
- The coconut game's counters are white as in the original (copperlCCN: colours 21 / 25 $fff from line $10, $666 / $ddd
  from line $40, 27 $00c for the whole picture), now also in the software renderer (René, 2026-12-05).

## Rust removed, iOS on the C core (step 5, 2026-12-05, René: "do B")
All apps for today's machines are now a thin front end around the C core; the Rust port (`port/rust`: `crack-core`,
`crack-ffi`, the tests and the headless example) is gone, and with it the Rust toolchain (rustup, `make ios-lib`).
- iOS: `port/ios/CrackCore/crack.c` implements the same `crack.h` as the former `crack-ffi` (Swift unchanged:
  `import CrackCore` through `module.modulemap`, `SWIFT_INCLUDE_PATHS`): the flow, the mixer behind a mutex shared by
  the flow and the audio handle (reference count: either may be freed first), the hall of fame as the same JSON
  (`port/host/hiscore_json.c`). The Xcode project (`port/ios/project.yml`) compiles `port/core`, `port/host`,
  `port/ios/CrackCore` and the data (`build/work/ios/assets.c`, written by its "Built-in data" step with
  `port/host/embed.py`), `-std=c99 -ffp-contract=off`. New in the bridge: `crack_play_field` (`cg_flow_play_field`):
  false on the black page that adds the coconut game's bonus, so the touch pad is hidden there (René 2026-12-05); `crack_ball_in_play` (`cg_flow_ball_in_play`): the pad is bright
  while the ball is not in play (start, lost life, next level).
- v2 item 24 (2026-12-25), save and resume on iOS: `cg_flow_snapshot` fills a `CgFlowSnap` (`cg_flow.h`): a header
  (magic "CGSV", `CG_SNAP_VERSION`, size, layout fingerprint = sizes / offsets of the saved structs + `CG_VIEW` + byte
  order + pointer size, FNV-1a checksum), the host's build text, the flow's options, menu settings, list scores and
  best level, and the whole `CgGame` as raw bytes with its three pointers (`a`, `vel`, `mb`) zeroed (no addresses in
  the file). `cg_flow_restore` checks all of it (a mismatch: refused, the flow unchanged), copies the game in, sets
  the pointers again (`cg_relink`), shows the game screen without the black pause (not `set_screen`: an earlier pointer
  would move the paddle), stops a playing song, drops the queued requests and builds the renderer again
  (`cg_render_init`): the following steps and pictures are exactly those after the save (test
  `snapshot_restore_is_exact`). `cg_flow_hold` / `cg_hold`: the restored game waits, paused as by P (at the continue
  prompt the countdown starts again at 9), no button or key held. Saved only on the game screen (not the demo), any
  phase but the end's `CG_FADE` / `CG_BLACK` (so also the level change, the explosion, the game over's wait and the
  continue prompt); not the other screens (the name entry neither). `CG_SNAPSHOT` (`cg_game.h`) is 0 for vbcc: the
  Amiga build has no `cg_relink` / `cg_hold`. Bridge: `crack_can_snapshot`, `crack_snapshot` / `crack_snapshot_free`,
  `crack_restore` (copies the bytes to an aligned buffer first), `crack_hold`. Swift (`GameView.swift`): on
  `willResignActive` (after the auto pause) and `didEnterBackground` the game goes to `game.save` in Application
  Support (no game: the file is removed); the build text is the app's version, build number and the executable's date.
  At the start (without a `--start` argument) a valid save starts the game screen at once, paused (`crack_new` with
  `CRACK_START_GAME`, `crack_restore`, `crack_hold`); a refused one is deleted. The file is deleted at the first step in
  which the game runs (the pause ended, the continue prompt counts) or none can be saved (it ended, the menu).
- The tests and tools moved to C in `port/core/test` (see Tests), each checked against the Rust original before it was
  removed; the pixel comparison scripts moved to `port/tools/compare` (they call `ctool.sh headless`), the Amiga
  coconut test and the web test (`test_wasm.py`) use the C tools.
- The web version's compiler and linker: wasi-sdk 34 (clang + wasm-ld, pinned release, sha256 checked) in `.buildtools/`,
  installed by `make setup` (`port/scripts/wasi.sh`, René 2026-12-05); no Rust toolchain needed. Same frames and audio as
  the Mac build (`test_wasm.py`, starts 0/2/3/4/5, 8000 frames).

## Desktop app in C with SDL2 (`port/desktop`, 2026-12-05)
The desktop front end is C now, replacing the Rust `crack-app` (winit, softbuffer, cpal; removed after René's check): `port/desktop/main.c`
on SDL2 around `cg_flow` and `cg_mixer`, as the web version's `crack.c`. Same behaviour as `crack-app`, except the window: 1280 x 800 (4x; v2 2027-01-01, before 960 x 600; smaller whole scales when the
display's usable area is too small), resizable with a fixed 16:10 ratio (320 x 200, every screen's size; v2 2026-12-25, before 5:4 = 320 x 256, the full PAL screen; macOS: NSWindow `contentAspectRatio` through
the Objective-C runtime, SDL2 has no call for it; elsewhere corrected after a resize; René 2026-12-05) (Retina: viewport and pointer in drawable pixels), the picture as an SDL texture scaled at the
flow's layout (nearest), 50 Hz steps from the performance counter (at most 5 behind, then skip), keys as
`crack-app` (named keys; character keys take their character from the text event, so Shift and the keyboard layout
count, key up from the key event; keypad digits), mouse pointer, buttons, wheel (x 100), relative motion for the
hall of fame and the coconut game, the system pointer only when the flow wants it, the sound in SDL's audio callback
(float stereo; the flow's requests go into the mixer under the audio lock), the hall of fame in the same
`hiscore.json` as before (macOS `~/Library/Application Support/Crack`, Linux `$XDG_DATA_HOME/crack`), the same
command line (`--start --stage --level --pic --seed --cheat --mute --resethi --help`).
- The data is built in: `port/host/embed.py` writes `build/work/cobj/assets.c` (the 32 files of the web version, same
  ids, `port/host/assets_embed.h`); the hall of fame JSON is `port/host/hiscore_json.c` (shared with iOS).
  `port/host/flow_data.c` fills `CgFlowData` from it, each file with its length: `cg_flow_init` refuses cut or foreign
  data (stages, the CGFX containers, enemy.bin's tables; the web passes the fetched lengths through `wa_file`). The
  desktop writes its files whole or not at all (`<file>.tmp`, flushed, renamed over the old one).
- v2 (2026-12-24): the stored files carry a format version. The hall of fame:
  `{"version":1,"entries":[[name, score / 10], ...]}` (`hiscore_json.c`; the former bare list and other versions are
  not read: the original list); the web app writes the same JSON in localStorage `crack.hiscore.v2` (JS converts the
  core's 100 x 12 bytes).
- v2 (2026-12-24): the menu's settings (stage, difficulty, music, effects) are stored too: `cg_flow_init` takes them
  (`CgSettings`, or 0; a value out of range keeps its start value), `cg_flow_take_settings` hands them out once after
  a change (`CG_SETTINGS_WAIT` = 25 frames after the last change, so a held STAGE button writes once, or at once when
  the menu ends). Desktop and iOS: `settings.json` (`port/host/settings_json.c`,
  `{"version":1,"stage":"A","difficulty":"normal","music":true,"effects":true}`), next to `hiscore.json`; web: the
  same JSON in localStorage `crack.settings.v1` (written by JS from `wa_take_settings`). The Amiga stores nothing.
- SDL2 2.32.10 from the source release, static, in `.buildtools/sdl2-2.32.10` (`port/scripts/sdl.sh`: pinned sha256,
  `configure` with `PKG_CONFIG=false` so no Homebrew library is found). The program (3.7 MB) links only system
  frameworks. SDL2 instead of SDL3: SDL3 needs CMake (here only from Homebrew).
- `port/scripts/desktop.sh` compiles with `cc` (`-std=c99 -ffp-contract=off`, `port/scripts/cbuild.sh`), objects in
  `build/work/cobj`, rebuilt when a source, a header or the script is newer (full build about 2 s).

## Amiga screens and flow (`port/amiga/game/main.c`, 2026-12-03)
Intros, menu, game, demo and hall of fame run on vAmiga (A500, Kickstart 1.3, 512 KB chip RAM, PAL), confirmed by
René (intros 2026-12-04).
- Flow (like `flow.rs`): intro 2 -> menu -> game (v2, René 2026-12-25: no intro 1; the bootblock's loading screen stays
  while the music and intro 2's block load) (v2 menu, 2026-12-12: START; the original's ONE PLAYER,
  TWO PLAYER and BATTLE all started the same game; MUSIC / EFFECTS set `sound_music` / `sound_effects`) -> hall of fame if the
  score makes the list (DoHiScore; cheat mode: never) -> menu. Menu H: the hall of fame to browse (v2; the original and v1: Space). Menu idle for
  4800 frames (96 s): the demo (from HiStufe, the best level reached) and the hall of fame (attract, 750 frames) in
  turns. Menu N (not in the original): the name entry with the score of list place 99 (test, as the hit area of the
  other ports). The name AMIGA 88 turns cheat mode on. The coconut game: every 3rd level change when the menu's
  coconut switch is on (never in the demo), then the bonus screen; menu C (not in the original) starts it on its
  own.
- Loading per screen, as the original loaded its parts from floppy: each screen loads its block when it starts
  (`load_block`; the black copper list shows meanwhile). All blocks are LZ-packed on disk: the packed file is read to the top
  of the free memory (`LOAD_TOP` $7FF00 minus its size; until 2026-12-27 $78000) and unpacked in place downwards into the destination (`lz_unpack`,
  68000 asm; errors: 98 = does not fit, `need` not met; 99 = wrong table). The game block is 99 KB packed instead of
  137 KB. Since 2026-12-19 every transfer is the own loader's (`rawdisk.c`, no OS, retries): see "Own disk loader".
- Hall of fame list: 128 x 12 bytes (format of the original `Hiscore` file: 8 name characters, score / 10). Until
  2026-12-26 one copy at disk offset $23400 (until 2026-12-20 $13400), read at the start, not written back since
  2026-12-19 (SaveHiScore went with the OS). **v2 2026-12-26:** two copies at the end of the disk, track 159 and track
  158 (from the end downwards, `HL_DISK1` / `HL_DISK2`), each with a header (magic `CRH1`, sequence, length, a
  Fletcher-like checksum: `hilist.h`), written back after a name entry by the own writer (`rawdisk.c rd_write`): see
  "Own disk writer". `make_gamedata.py` puts the default list into both copies (sequence 0) and into the program
  (`hilist_def.h`: the list when no copy is good); it refuses a layout that reaches track 158. The menu settings are
  not saved on the Amiga (René 2026-12-26).
- Memory map: every region is in `port/amiga/game/memmap.h` (since 2026-12-10), with per-phase annotations. **v2
  2026-12-27: placed at link time** instead of fixed addresses. Fixed stay only what hardware and boot fix: the vectors,
  the loading screen $410, the stack $600..$1000, the program at $1000, `TIMING` / `LOADLOG` at $7FF00. Code, data and
  BSS are one link from $1000 (`port/amiga/link.ld`, the template), then the track buffers (`MEM_TRACKS`, phase `all`),
  then from `__arena` each screen's regions one after the other in the order of memmap.h, every screen from `__arena`
  again (they overlay each other), up to `LOAD_TOP` $7FF00. The music is the first region of intro 2, menu and hall of
  fame, so it has one address in all three and stays from one to the next (the C player reads the file's pointers as
  offsets from `MUSIC_BASE` $20000: the file runs at any address unchanged, no relocation). `port/scripts/amiga.sh` runs
  `port/tools/amiga/make_memmap.py` before the link (the sizes: numbers in memmap.h or the built blocks): it writes
  `build/work/amiga*/link.ld` with `_mem_m_cop = __arena + 0x...;` lines, so the regions are link-time constants and
  the code addresses them as absolute addresses, exactly as fixed ones (bench 2026-12-27: no difference). After the
  link `port/tools/amiga/check_memmap.py` checks the result against the link map (no overlaps within a phase, every
  region inside its range, the music at one address, the regions a load keeps clear of its read area below
  `LOAD_TOP`, code + data within the program's room on the disk) and writes the map with the free gaps to
  `build/work/amiga*/memmap.txt`; `amiga.sh` prints the free bytes per screen. The emulator tests
  (`port/amiga/test/*.py`) link with the build's link script and take the regions' addresses from their link map.
  Before, every region had a fixed address and code + data had to end below `MEM_CODE_TOP` $1DC00 (the track buffers
  behind it, the screens from $24000), the BSS at $78000..$7E000: the program ran out of room with 40-60 KB free in
  every screen. 2026-12-27 (without the About pages): code + data $1000..$1D94C, BSS ..$228B8, track buffers
  ..$28CB8; free: intro 2 57,200 bytes (the tightest), menu 157,144, hall of fame 70,312, game 112,400. The list below
  is the history; memmap.h and memmap.txt are current.
- Memory until 2026-12-27 ($400..$7FFFF, the OS is gone): stack $400..$1000 (v2 2026-12-24: the boot code's end loop at $400, the loading screen
  at $410, the stack $600..$1000), code + data $1000..$13F74 (since 2026-12-20 from $1000, was $11000 and full; 64 KB free below the limit $24000, where
  the screens' memory starts; until 2026-12-04 $20000, the fixed address of the music player); BSS $78000..$7B788 (`link.ld`, limit $7BF00: the time measurement lay above; since 2026-12-21 limit $7E000 = `MEM_BSS_TOP`, the rubble work arrays at $7E000, the time measurement at $7FF00). Screen buffers and copper
  lists lie at fixed addresses per screen:
  - game: screen (6 planes x 8000) $24000, block $30000..$52F94 (GDATA, 2026-12-20 + 6 KB coin pictures, with the samples; 137 KB since the explosion frames were boxed, 2026-12-18), disk track buffer $54000 (since 2026-12-22 the common `MEM_TRACKS` $1DC00), next picture $58000, the chosen stage file
    $6C400 (STAGEBUF, `amiga.sh` checks that the block ends below), the current picture $6E000..$74284 (PICBUF);
    a packed file is read just below $78000 before it is unpacked, so nothing that must survive a load lies there
    (the bonus screen band $76000 is built after the loads);
  - menu: music player $24000..$3F800 (its relocation table after it while it is patched), block $40000 (its
    picture is the screen), copper list $4E000 and its full-brightness copy $4E800 (the fade, 2026-12-18), the empty-picture copy $4F000 (the staging buffer is gone);
  - hall of fame: music player $24000..$3F800, block $3FC00..$5E2F0, screen $5E400 (5 planes x 200 rows x 60
    bytes; since 2026-12-16 40 bytes; now $56800 after the block $3FC00..$560F8, 2026-12-18), text page $6D000..$76218 (22 x 1700 bytes; now $60800), copper list $76B00 (the full-brightness copy $6A000, the fade; until 2026-12-05 at $76200, inside
    the text page: harmless while only the name row was rewritten, a broken picture once the shared module rebuilt the
    whole page after the name entry); the list itself is in the core's state (BSS) since then;
  - intro 1: block $24000 (until 2026-12-18 $2A000; 104 KB since the trim, was 166 KB), two pages $3E000 (until 2026-12-18 $53000; 5 x 44 x 207 each, only what is shown; until 2026-12-16 5 x 64 x 232), copper list $77400, star sprite $77620;
  - intro 2: music player $24000..$3F800, copper list $3F800, vine sprite $3FA80, block $3FC80..$58B78 (2026-12-19: + 1600 bytes of
    BallStein for the hammering), scroller buffer $58E00, two pages $59600..$6D970, chip sprite list $6E000 (400 bytes) (5 x 40 x 207 each; since 2026-12-18, was $5E800 / $5F000, the block 100.5 KB with the background cut to its 207 rows; until 2026-12-16 $77A00);
  - coconut game (inside the game: it overwrites the game's screen, block, picture and stage; the game reads its
    block, the stage and the picture again afterwards): two pages $24000 / $31500 (5 x 10880 each), block
    $3EA00..$6D798.
  Disk (`disk.txt`, generated): program from $400 up to $23400 (as much as it may take in memory, $1000..$24000;
  until 2026-12-20 up to $13400), the hall of fame list $23400 (v2 2026-12-26: tracks 159 and 158, $23400 unused), the packed blocks from
  $24000 in load order, each on a track boundary where that saves a track (since 2026-12-22: intro 1, music, intro 2,
  menu, hall of fame, game, the 5 stage files, the 12 pictures; see "Disk layout and load speed"); used up to $B5000 of
  $D9400 (the hall of fame from there; 2026-12-29). A list saved on an older ADF is not taken over.
- Copper lists are built at run time; `COP_END(p, list, n)` stops with a magenta screen if one is longer than its
  space (the hall of fame list once overwrote Herby's animation pointers).
- Frame pacing: the screens wait for a raster line below the display (`wait_line`). The intros use `wait_frame`,
  which also returns the frames since the last call (CIA-B TOD counts the lines, also while the blitter holds the
  bus): when the drawing overran a frame, the logic steps twice, so the speed (and the intro 2 music tempo) stays
  right. With an exact line wait alone, one overrun cost a whole frame and intro 1 ran at 25 Hz.
- Intro 2, v2: **25 Hz on purpose** from counter 260 to 560 (`SLOW_FROM` / `SLOW_TO`, `intro2.c`), the logo chipping
  (tiles, chips, Herbie redraws: up to ~430 lines a frame). Each pass there waits two frames, steps twice and draws
  once, so every page shows for two frames and the music (from counter 466) gets its ticks in pairs at a fixed rhythm;
  the overrun count there counts frames beyond the planned two. Before (50 Hz throughout): 100 overruns at counter
  ~290..550, the animation at a random 25..50 Hz and the music ticks paired at random. A new logo tile can still show
  one frame before its page (`i2_draw_page` blits it into both pages, the shown one too), as at 50 Hz. The host ports
  stay at 50 Hz.
- Time measurement of the intros (`timing_end`, hw.c): in the main phase, per frame the raster lines from the
  return of `wait_frame` to the end of the work (blitter idle), at $7BF00 (intro 1) and $7BF0C (intro 2; since 2026-12-21 $7FF00 / $7FF0C): word
  most lines, word overrun frames, long frames, long sum (313 lines = one PAL frame). Read them in the emulator's
  memory view after the intros. Measured on vAmiga 2026-12-04:
  intro 1 at most 262 lines, no overruns; intro 2 before the changes below on average 368 lines (overran about
  every second frame, worst 1903 lines). After the scroller / stone blits (vAmiga, 2026-12-04): intro 1 332 frames,
  0 overruns, average 248, at most 262 lines; intro 2 3443 frames (about 69 s, including the song B init at counter
  1051), 0 overruns, average 119, at most 294 lines (19 lines = 6 % to spare in the worst frame). The 1903-line spike
  is gone (it came with the overruns, not from the song B init alone). Kept for later checks: 24 bytes at `TIMING` (memmap.h).
  2026-12-22 (`vplay`, no input, the whole intro 2 into the menu): with the chipped logo at 50 Hz 10,322 passes, 100
  overruns, at most 426 lines, average 123; with the 25 Hz window 10,272 passes, 0 overruns, at most 426 lines.
  Command: `vplay Kickstarts/kick13.rom build/amiga/crack.adf 16000 <dir> "" "" 7ff0c,7ff0e,7ff10,7ff12,7ff14,7ff16`
  (`.buildtools/vamiga-*/build/vplay`; shorter frame counts show when overruns happen).

### Screens and memory per phase (2026-12-16; current: `port/amiga/game/memmap.h`, `build/work/amiga/memmap.txt`)
Bytes = width / 8 x height x planes. "Shown" = what the display fetches / the window shows (DIW, DDF, the copper). Every bitmap is in chip RAM, 5 planes (32 colours) except the game (6
planes, Extra Half Brite).

| Phase | Bitmap | Width x height (px) | Planes | Bytes | Shown |
|---|---|---|---|---|---|
| Intro 1 | 389,312 (88.8 %) | 48,960 | $6E600..$77400 (36 KB) |
| Intro 2 | 385,396 (87.9 %) | 52,876 | $6D370..$78000 (43 KB) |
| Menu | 286,396 (65.3 %) | 151,876 | $58C40..$78000 (125 KB) |
| Menu | clean copy `MEM_M_CLEAN` (values drawn again from it) | 320 x 200 | 5 | 40,000 | not shown |
| Hall of fame | 372,964 (85.1 %) | 65,308 | $6AA28..$76B00 (48 KB) |
| Hall of fame | text page (source of the list window) | 176 x 1700 | 1 | 37,400 | window 176 x 160 at (144, 13) |
| Game | 336,728 (76.8 %) | 101,544 | $5B400..$6C400 (68 KB) |
| Game | background picture `PICBUF` (5 x 26 x 194 bytes) | 208 x 194 | 5 | 25,220 | the playfield window |
| Intro 2 | scroller buffer | 160 x 20 | 5 | 2,000 | through the oval mask |

Until 2026-12-16 the pages and screens had margins for bobs (intro 1 page 512 x 232 = 148,480 bytes for two; intro 2
384 x 210 = 100,800; hall of fame 480 x 200 = 60,000; menu picture 320 x 256 = 51,200). The bobs are clipped at word
borders instead (`i1_draw_bob`, `i2_draw_bob`, `hi_bob_blit`: words left of the screen skipped, the blit started at
word -1 with BLTAFWM = low s bits; the barrel shifter carries the last word of a row into the next row, so BLTALWM
always masks it: 0 for the shift word, 0xffff << s where a bob is cut at the right), the menu picture is cut to the 200 rows shown.

State until 2026-12-20, before the program moved to $1000 (since then every phase has 64 KB more free at $14000..$24000 and 16 KB
at $7BF18..$80000; current: `memmap.txt`). Memory of a phase (of the $11000..$7C000 the bootblock reserved = 438,272 bytes; code + data 72 KB and BSS 14 KB are in
every phase; the packed loads read below $78000 and are not counted):

| Phase | Used | Free | Largest free piece |
|---|---|---|---|
| Intro 1 | 281,946 (64.3 %) | 156,326 | $543C8..$77400 (140 KB) |
| Intro 2 | 385,126 (87.9 %) | 53,146 | $6D370..$78000 (43 KB) |
| Menu | 286,014 (65.3 %) | 152,258 | $58C40..$78000 (125 KB) |
| Hall of fame | 372,582 (85.0 %) | 65,690 | $6AA28..$76B00 (48 KB) |
| Game | 336,746 (76.8 %) | 101,526 | $5B400..$6C400 (68 KB) |

The layout of each phase (one character = 8 KB; the current one is drawn into `build/work/amiga/memmap.txt` with the
exact addresses):

```
Each character = 8 KB, $11000 (start of the memory the bootblock reserves) .. $7C000. Current build.
                 $20000  $30000  $40000  $50000  $60000  $70000
intro1  |CCCCCCCCCDDDDDDDDDDDDDPPPPPPpppppp·················bbb|  64.3 % used, 153 KB free
intro2  |CCCCCCCCCMMMMMMMMMMMMMMDDDDDDDDDDDDDPPPPPpppppp····bbb|  87.9 % used, 52 KB free
menu    |CCCCCCCCCMMMMMMMMMMMMMMPPPPPDD·KKKKK···············bbb|  65.3 % used, 149 KB free
hiscore |CCCCCCCCCMMMMMMMMMMMMMMDDDDDDDDDDDDPPPPPTTTTT······bbb|  85.0 % used, 64 KB free
game    |CCCCCCCCCPPPPPPGGGGGGGGGGGGGGGGGttNNNN·······LBBBB·bbb|  76.8 % used, 99 KB free

C code + data (72 KB)   b BSS + timing (14 KB)   M music player + song (110 KB)   D data block of the phase
P main screen (the picture shown; intros: the first of the two pages, which one is shown changes every frame;
menu: the picture at the start of the block)   p double buffer (the second intro page)   r intro 2 scroller   K menu clean copy   T hall of fame text page
G game block (with the 87.5 KB of samples)   t disk track buffer   N next level's picture   L stage
B level picture   · free   (copper lists and sprites are under 3 KB each: not drawn; the game has one display
buffer, only its two copper lists are double)
```

The tightest phase is intro 2 (music 110 KB + block 98 KB + pages 81 KB), then the hall of fame (music 110 KB + block
89 KB + screen 40 KB + text page 37 KB; the block was 123 KB until the Herby frames were trimmed, 2026-12-18). The game keeps 87.5 KB of its 134 KB block for the sound samples (the explosion frames are stored as their used rows only since 2026-12-18: 10.4 -> 2.4 KB).

### Intro 1 (`intro1.c`, logic since 2026-12-05 in `port/core/cg_intro1.c`)
- Display as the copper list on the shipped ADF (the 1995 source has DIW $3881..$16c1 / DDFSTOP $dc, which cuts the
  big L of the picture at the right): 5 planes, DIW $3871..$16c8, DDF $30..$df (22 words, lines 56..262 = 207 rows). The
  original showed a page of 512 x 230 (64-byte rows, modulo 20, pointers 20 bytes in): a bob at x >= 352 ran off the
  row into the hidden 20 bytes of the next one and entered at the left: that is how Herby pushes the logo in from the
  left. Here (2026-12-16) the page is 44 x 207 per plane and the bobs are clipped at word borders (screen x = x - 512,
  one row lower; words left of the screen are not drawn, the blit starts at word -1 with BLTAFWM = low s bits so the
  carry reaches word 0; a bob entirely outside is skipped): pictures identical, the page 28,700 bytes smaller (both
  pages 57,400), drawing per frame 253 -> 178 lines on average (vplay, TIMING[0]). From line 263 a hires 1-plane bitmap with
  the copyright line (the disk version's 1988 publisher line), colour 1 changing per line. The star is
  sprite 0.
- Double-buffered (the original restores saved backgrounds in a copper interrupt): each page restores its last bob
  areas from the picture, then Herby and the logo (cookie cut). Only the used part of the frames is blitted:
  Herby columns 2..58, rows 9..61 (5 words x 53 rows instead of 7 x 72), the logo columns 1..134, rows 4..45
  (10 x 42 instead of 12 x 50); `make_gamedata.py` checks this. The full frames did not fit one frame next to the
  5-plane display. Since 2026-12-18 the block holds only that box: Herby 16 frames x 6 planes x 53 rows x 10 bytes
  (50,880 instead of 82,944), the logo 5,040 instead of 6,600, the picture as shown (5 x 44 x 207 = 45,540 instead of
  5 x 64 x 230 = 73,600): block 165,940 -> 104,256 bytes, `intro1.pk` 16,150 -> 15,792 (`box_sheet` in `make_gamedata.py`).
- Phases and deviations as the other ports (shorter wait after PRESENTS, fade to black). Left button, Esc, Space
  or Return: end the animation or the wait.

### Intro 2 (`intro2.c`, logic since 2026-12-05 in `port/core/cg_intro2.c`)
- Display: v2 (René 2026-12-25) DIW $3c81..$04c1, DDF $38..$d0, lines 60..259 = page rows 4..203, 200 rows of 320 px like the
  other screens (the desktop, iOS and web frame the same rows, `CG_I2_TOP`); the original: DIW $3881..$14c1, lines 56..262 = 207
  rows, then the copyright line. The original's pages had
  48-byte rows shown from byte 8 with modulo 8: a bob at x >= 320 ran into the hidden margin and entered at the left of
  the next row (x >= 704: two rows down). Since 2026-12-16 the pages are 40 x 207 per plane (what is shown) and the bobs are
  clipped at word borders as in intro 1 (`i2_draw_bob`; a bob cut at the right ends in word 19 with BLTALWM = 0xffff << s,
  because the blitter's barrel shifter carries the last word's bits into the next row's first word); both pages
  100,800 -> 82,800 bytes, drawing 118 -> 113 lines on average; copper: COLOR00 $222 from line $38, the sky gradient in COLOR29, COLOR31 $950 from line $76 (v2: no
  copyright line, René 2026-12-25; the original: from line 263 the hires line "(c) 1988-95 by René Straub").
- Phases boot / reveal / main / fade (v2, 2026-12-18: reveal = the picture fades in over 16 frames, fade = it fades out over 16: every 4-bit colour component rises / falls by 1 per frame, `cg_fade_comp`; the original's interlaced row reveal and row clearing are gone: the whole picture is in both pages from the start, `cg_intro2_fade_up` / `_down` give the step and `i2_show` changes the copper's colours by it; the desktop, iOS and web renderers fade the frame the same way). Three Herbies (64 x 72 cookie-cut bobs, the fourth from counter 800), the
  stone writing (rows copied into the picture and into each page), the vine (sprite 4), the scroller from counter
  900 in a 160 x 20 buffer through the oval mask. Fade at counter 10420 or on a left click.
- Memory (about 310 KB of the 352 KB screen area): music 110 KB, block 105 KB (background 45 KB, Herby 49.5 KB,
  rest 10 KB), two pages 2 x 49 KB, scroller buffer, copper list, vine sprite. Two pages = double buffering (one
  shown, one drawn, swapped every frame); the background picture is the restore source for the bobs and the
  scroller window and the source of the reveal; the stone writing is copied into it as it appears, so it is the
  scene without the bobs.
- Herby frames trimmed (2026-12-04, confirmed on vAmiga): each frame stored as its used box only (the mask's words
  and rows; walking about 3 words x 50 rows of the 4 x 72), table per frame (first word, words, first row, rows,
  data offset; `trimmed_sheet` in make_gamedata.py): 86.4 KB -> 49.5 KB. Drawn one word wider than the box for
  the shift (A / B modulo -2, BLTALWM 0); the generator checks that every frame ends 16 px before the frame width,
  so nothing is shifted beyond 64 px as with the full frames. Each page restores the box (+ the shift word) of
  what it drew last, every Herby on his own (one surrounding box would often be larger: the Herbies walk apart).
- Speed (the scroller stuttered): the scroll is the original's blitter scroll (per plane A = buffer + 2 shifted by
  13 -> D = buffer, 3 px left; the bits carried into row 0 are hidden by the mask), only the new letter is
  written by the CPU. A stone row is one blit for all 5 planes (the planes as
  the blit's rows, the plane stride as modulo). The copper colours are written only when the brightness changes, the
  vine sprite rows once (only its end marker moves), and the blit loops set the constant registers once per bob.
  CPU time per frame in the 68000 emulator profile: 72,000 -> 25,500 cycles on average (music about 5,000).
- At the fade the scroller window (rows 62..81, words 9..17 = x 80..223) is restored from the picture in both
  pages; restoring only words 9..13 left the right part of the scroller, 3 px apart in the two pages, flickering.
- Music: song A (ticked 50 Hz from counter 466), song B from counter 1051, the master volume faded with the
  picture; since 2026-12-05 the C player (`music_start(0)`, `music_song(1)`, `music_tick`, `music_volume`,
  `music_stop`, see "Music player in C"); before, the original player's entries (+4 / +8 / +$c / +$14, volume word
  +$18). The program saves and restores the level 4 vector $70 and switches the audio DMA and volumes off at the end
  (the cleanup only disables the interrupts).

### Music player relocation (`port/tools/amiga/music_reloc.py`, 2026-12-04, confirmed on vAmiga)
- The player with its songs (112 KB) is absolute code for $20000. Layout: entry branches $0..$17, variables
  $18..$2D7, code $2D8..$933, patterns $934..$175F, lists of pattern pointers from $1760, samples from $19B4. Song A
  ends after 649 ticks (every channel on the end pattern $934, wait 65535 ticks); song B repeats its patterns for a
  long time (its lists advance about every 160,000 ticks).
- Relocation table (323 long words): the absolute long operands of the code that point into the file (42, linear
  disassembly), and the long words of the data that the player reads as pointers into the file before it writes
  there itself (281, collected while song A plays to its end and song B 12,000 ticks: its last new pointer comes at
  tick 9,729, none in the next 790,000). A scan by value is wrong: two pattern words can look like a pointer, and
  patching one made the copy hang.
- Check: the original at $20000 and a copy relocated to $60000 in the 68000 emulator (machine68k, one after the
  other; it has one 68000), 12,902 calls: every memory access inside the file (including the instruction fetches)
  and every custom chip write the same, addresses relative to the load address. Negative test: each entry left out
  once must give a difference (still running at the commit of 2026-12-04; result to be added).
- MUSIC is $24000: every screen's memory starts at $24000 (game screen, coconut pages, the player), so the code may
  grow to $24000: 19 KB free instead of 2.8 KB. (First the table followed the music file on the disk and
  `music_load` patched the player after loading; now the player is assembled from source, see below.)

### Music player source (`port/amiga/music/player.s`, 2026-12-04, confirmed on vAmiga 2026-12-05)
- Reconstructed from the file by `port/tools/amiga/music_source.py` with the relocation table: code disassembled,
  every address inside the file a label (the 323 table entries and the branch targets), structure fields and
  hardware registers as equates, patterns as macros (one command per line, notes with names), samples as `incbin`
  of the original file cut at every referenced start or loop, the modulator tables at the end. Assembled at $20000
  it is the original file byte for byte; at $24000 the original relocated, plus 4 pointers the player never reads
  and the table therefore lacks: the instrument pointers of the two unreferenced patterns ($D7E, $F04), the table
  pointer of `env_curve` ($9FE, no instrument calls it) and of an unused instrument after `instr_AC0` ($AE0,
  `instr_ADA_unused`: a fade-in at volume level 54). The generator finds them statically (pattern commands, absolute
  operands of the instrument code) and writes them as labels. Until 2026-12-06 `make_gamedata.py`
  assembled it with vasm for `MUSIC_ADDR` ($24000); since then the Amiga version loads the original file unchanged
  (the C player corrects its pointers, see "Music player in C"), and `player.s` is the documented source only.
- Documented in the source (header and per routine), the basis for a C implementation: 4 channels (CH_SIZE $A4)
  with 5 chained modulators each (MOD_SIZE $14; a modulator steps through a 256-byte table, value = table * depth /
  128, written to its target every tick; volume chain M3 -> M0 -> CH_VOL, period chain M4 (arpeggio) -> M1
  (vibrato) -> CH_PER), patterns of word commands (end, note sequence, route, instrument, wait, note = Paula
  period), pattern lists per channel (song B starts inside song A's lists after its end pattern), 20 instrument
  routines (68000 code called by the patterns: sample, loop, volume level, modulators) with 5 helpers, one note
  sequence. A tick: patterns, note sequences, modulators, Paula. A new sample: a tick with DMA off, then sample +
  length with the channel's audio interrupt on; the interrupt gives Paula the loop part. The modulation is
  software (volume and period per tick), no Paula hardware modulation.
- Also in the file: the original stand-alone demo (entry +$00, with its own vertical blank interrupt; entry +$10 is
  its fade-out), a debug trap for unknown pattern commands (an endless loop counting the word at $180).
- Song use: intro 2 song A from counter 466 (it would end after 649 ticks), song B from counter 1051; menu and hall
  of fame song B. Samples: 8.7 KB song A only, 72.8 KB song B only, 23.5 KB both (including the longest, $3BAE,
  19.7 KB, played by instr_B06 / instr_B46 with a 2 s fade-in and looped almost whole: a sustained sound, not the
  Tarzan yell).
- The Tarzan yell (René 2026-12-19: "most likely"): sample `$2F34` (3194 bytes, 0.16 s, then it loops its last part
  `$2F80`), played by `instr_A60` / `instr_A3C` (A3C = A60 with a rising volume envelope) in the opening phrase of song
  A (intro 2 from counter 466; patterns `pat_0D94` / `pat_0DF4`, channels A0 and A1): D#3 (period 180, 19705 Hz), then
  C#3 (period 202, 17559 Hz), then D#3 again; `instr_A92` (sample `$19B4`, 5504 bytes) plays at the same pitches in
  between, so it may be part of the yell. The yell is the one sample played at different pitches; intro 2 has no
  other sound source (`intro2.S` only calls the player). Found by reading the pattern data, confirmed by ear only
  from the WAV dumps of the samples.
- Instruments (2026-12-05): the generator runs every instrument routine in the 68000 emulator on a channel as
  chan_init left it and writes a comment from the fields it sets (sample, then silence or loop, tied, volume level,
  envelope with its volume range and length, pitch shimmer) and from the patterns (songs and channels, uses,
  notes). 16 instruments, instr_A10 = rest (the silent sample), instr_AC0 / instr_AF4 = modifiers (no sample: a
  fade-in / fade-out of the current one), instr_A92 sets no mods_off (the other modulators keep running).
  `arp_on` is a fast pitch shimmer (period +0 / +4 / +1), not a chord; `env_curve` and `tab_curve` are not used.
  Amounts (levels, depths, speeds, lengths, divisors) are written in decimal, masks and flags in hex; the channel
  structures field by field (their values are left over in the file; only CH_SAMPLE_OLD is read before written).
- The C implementation: see "Music player in C". `player.s` stays as reconstructed (René, 2026-12-05: no cleanup
  of the leftover values or unused code there; that belongs to the C version).

### Music player in C (`port/core/cg_music.c`, 2026-12-05)
- A port of `player.s` routine by routine (names and order kept): `cm_init(p, music, len, base, write, ctx)`
  (`base` = the address the file's pointers are for, $20000 for the original; takes over the left-over channel
  values of the file: CH_SAMPLE_OLD and CH_TIE_OLD decide how a channel's first instrument starts), `cm_song(p, 0/1)`
  (init_a / init_b), `cm_tick` (50 Hz), `cm_cleanup`, `cm_audio_irq(p, hw)` (Paula channel hw took its sample:
  the loop part, as the original's level 4 interrupt). The song format is kept (René, 2026-12-05): patterns, lists,
  note sequence, tables and samples are read from the original music file; the 20 instruments (68000 code in the
  file) are C functions, selected by the file offset of a pattern's instrument pointer (`switch`). A bad pattern
  command (the original hangs) sets `p->error` and stops the player.
- Output: the Paula register writes in the order of the original. `CM_DIRECT` 1 (default for vbcc on the 68000,
  the Amiga): the player writes the custom chips itself (LC = address of the loaded file + offset); 0 (elsewhere):
  through the callback `write(ctx, reg, width, value)` (LC = offset in the file), for a software mixer.
- Check: `compare_music.py`, 12,902 calls, 165,904 Paula writes identical to the original; a changed instrument
  level is found (call 2238). The vbcc build (direct and callback) is identical to the Mac build
  (`bench_music.py`, 49,124 writes).
- Speed on the 68000 (vbcc -O=1, intro 2's sequence: song A 899 ticks + song B 3000, `bench_music.py`):

  | Step | Code | Cycles per tick | Max |
  |---|---|---|---|
  | First port (callback, byte reads, loops) | 5,208 B | 18,057 | 45,564 |
  | Defines for the reads, direct register writes | 5,244 B | 10,854 | 27,200 |
  | `DIV128`: v / 128 as a shift (no `__divs`: 1,624 cycles a call, the shift 74) | 5,244 B | 9,240 | 25,716 |
  | Channels (and modulators) through a pointer stepping down instead of `ch[d0]` (`muls.w #136`) | 5,224 B | 7,698 | 24,174 |
  | `MULS16`: table x depth with one `muls.w` | 5,208 B | 7,550 | 24,030 |
  | `do_modulators` unrolled (`MOD_STEP` with its fixed target, no `switch`), M2 skipped | 5,748 B | 5,596 | 22,070 |
  | Native big-endian reads (`CG_BIG_ENDIAN`) | 5,460 B | 5,545 | 16,724 |
  | One modulator pointer for all steps; `do_paula` with a pointer to the channel's registers, `MULU16` | 5,216 B | 4,884 | 16,000 |
  | `PTR` as a macro | 5,224 B | **4,892** | **15,012** |
  | Original assembler | 2,696 B | 5,753 | 10,544 |

  4,892 cycles are 3.4 % of a PAL frame (141,800). The peak ticks are pattern starts on 3-4 channels at once
  (`do_patterns` about 4,500, `instrument`'s compare chain up to 1,700, `next_pattern` about 400 a call, `mods_off`
  about 330 a call); 15,000 cycles = 2.1 ms. Profile now: `do_modulators` 37 %, `do_paula` 33 %, `do_patterns`
  13 %, `do_sequences` 9 %. Good enough for now (René, 2026-12-05).
- Findings about vbcc (-O=1, the setting of the whole Amiga build; it is register allocation only, the optimizer
  is bit 1, value 2, of `-O`):
  - It ignores `inline`; it inlines by size only (`-inline-size`) and only with the optimizer and bit 4096 of `-O`.
    With `-O=4287 -inline-size=20` the first port got 15 % faster but 60 % larger; macros are the way.
  - It widens 16 x 16 multiplications to 32 x 32 (three `mulu.w`), also with the optimizer: inline assembler
    functions (`cm_muls16` / `cm_mulu16`, `__reg("d0")`, inserted without a call).
  - It recomputes a macro argument like `&c->m[k]` at every use; a pointer variable per macro use gets a register
    of its own (the others then spill to the stack): one shared pointer variable is fastest.
  - Locals holding `p->d` / `p->len` were slower (11,179 instead of 10,854): with two registers taken, the loop
    counter went to the stack. A global player instead of `p` gains 1 % (absolute long addresses cost what the
    parameter saves); `p` stays.
  - The `switch` on the 22 instrument offsets is a compare chain (30-480 cycles); for dense values 0..21 vbcc
    builds a jump table (about 50). Not done: the song format stays, instruments run about once every 35 ticks.
  - The optimizer (`-O=191`) made the player slower (11,838 instead of 10,854 at that step).
- Code size: twice the original's, mostly `cm_init` (736 B: the original has these values as data), the
  instrument `switch` (488 B), the unrolled modulators (+670 B) and stack arguments in the instruments.
- On the Amiga since 2026-12-05 (confirmed on vAmiga by René: intro 2, menu, hall of fame): linked once into the
  program (`hw.c`: `CmPlayer music_player`, `music_start(song)`, `music_song`, `music_tick` once per frame from the
  main loop, `music_volume`, `music_stop`; `music_call` and the fixed entry offsets are gone). It reads the original
  music file unchanged at MUSIC $24000 with base `MUSIC_BASE` $20000 (since 2026-12-06; before: `player.s` assembled
  for $24000, base $24000; `disk.h` `MUSIC_LEN`); its 68000 code part (about 2.7 KB) is not run. `cm_init` runs only when the file is loaded (`music_load`), so the player state
  goes on from screen to screen as the original's did in its file. `compare_music.py --c-music
  build/work/amiga/music.bin` (base $20000): identical to the original (2026-12-06; also with the relocated file). Code + data now end at $2099C (+5.3 KB),
  the player state is 572 bytes of BSS. Later, if wanted: a music file without the code (needs a converter for the
  file offsets `cg_music.c` uses).
- In the Rust / iOS mixer since 2026-12-05 (callback output, a Paula model, the menu and hall of fame music too).
- Interrupts (2026-12-05): the Amiga program takes the machine over with all interrupts off and calls the tick
  from its main loop once per frame (`wait_line`, then the tick); song start, cleanup and the volume fade (master
  volume, intro 2 and hall of fame) run in the same loop, so nothing interrupts a tick half-way. The original's VBL
  server in the music file belongs to its stand-alone demo and is not used. The only interrupt is the audio
  interrupt (level 4, the player enables it: INTENA $C780). It writes no player state: `cm_audio_irq` (original
  `audio_int_work`) reads `irq_src`, `loop`, `looplen` and writes Paula registers only. Single fields are safe
  (the 68000 takes interrupts between instructions; vbcc writes `loop` with one `move.l`). The player has no
  mutable `static` data (reentrant, all state in `CmPlayer`).
  - Inherited race, kept (faithful, the same write order as the original): an instrument writes `sample`, `loop`,
    `len`, `looplen` one after the other; with a tied note (DMA still running) Paula takes the new values only at
    the end of the current loop, which can fall into a later tick's `do_patterns`, so the interrupt can give Paula
    a new loop with the old loop length for one pass. In `do_paula`, between the INTREQ clear and the LC write, the
    end of a running loop delivers the loop part too early and the interrupt turns itself off (the new sample then
    repeats whole). At most a rare wrong loop or click; closing it (the channel's audio interrupt off around the
    instrument change) would change the Paula write sequence.
  - The level 4 handler `music_level4` (`runtime.s`, vector $70): saves d0/d1/a0/a1 (the registers a vbcc
    function may change), takes the first audio request bit 7..10 of INTREQR (channel 0 first; a bit counts even
    when its interrupt is disabled, as in the original's `audio_int_work`), calls `cm_audio_irq(&music_player,
    channel)` (loop part into AUDxLEN / AUDxLC, INTREQ clear, INTENA off), `rte`; one channel per interrupt, a
    further pending one enters again at once. `music_start` sets the vector before `cm_song` (which enables the
    interrupts); `music_stop`: `cm_cleanup`, DMA and volumes off, the OS vector back. If the tick ever moves into
    the VBL interrupt: `cm_song` / `cm_cleanup` from the main loop need
    VERTB off around them or a request flag; the master volume (one `move.w`) stays safe; a main loop waiting for
    something the interrupt changes needs `volatile` (vbcc folds such loops).
  - Desktop / iOS (callback): the mixer calls `cm_tick` and `cm_audio_irq` on its audio thread one after the other
    (no race); song changes from the UI thread go through the mixer (lock or message), not straight into `CmPlayer`.

### Coconut game (`coconut.c`, logic since 2026-12-05 in `port/core/cg_coconut.c`, 2026-12-04)
- Display as copperlCCN: 320 x 256, 5 planes of 10880 bytes (256 rows + 16 rows for bobs below the bottom),
  DIW $2881..$28c1, DDF $38..$d0; colours 28..31 cycle (waterfall). Sprites 2/3 (colour 21) = the time as a
  scrolling digit strip at x 11 / 23, sprites 4/5 (colour 25) = the coconut counter at x 211 / 223, y 8. As in the
  original copper list colours 21 / 25 are $fff and 27 $00c from line $10, 21 / 25 = $666 / $ddd from line $40
  (the Rust and HTML ports draw the digits in the palette colours).
- Bobs as DrawBobs2: blitter cookie cut, A = mask, B = image, both shifted by x & 15, no extra word. Double-buffered;
  each page restores its bob areas from the background (the original saved the background under each bob).
- Block `ccn.bin` (192 KB, 65 KB packed): background in the page layout (the restore source), Herby 26 x 112 x 57,
  snake 7 x 80 x 28, coconut 32 x 16 (each 5 planes + mask), digit strip, palette, HupfTab2, AnimSeq22, MovePrg22.
- Input: mouse direction per frame, left button = jump; cursor left / right, cursor up or Space = jump; Esc ends it
  (0 coconuts) and P pauses (both not in the original, no pause text). Afterwards the game reloads its data
  (black pause), `cg_coconut_done`, then the bonus screen and the next level with the same picture. The reload
  takes about 10 s on vAmiga (221 KB packed from disk, 268 KB unpacked): see the Next list.
- Bonus screen (A7, `bonus_frame` in game.c, 2026-12-04, confirmed on vAmiga) as after CCNut in game.s: black,
  "ADDING BONUS TO YOUR SCORE" at (56, 73) and the score at (136, 98) as '0' + 5 digits + '0', colour $ff0
  (copperl5, CopCol5+6); one step per frame (+5, score sound); then ENDCCNCNT: bitplanes off, 30 black frames.
  Its own copper list with one plane only for the 35-row band of the two lines ($76000, free in the game). No
  coconuts: straight to the next level.

### Menu (`menu.c`, logic since 2026-12-05 in `port/core/cg_menu.c`)
- 320 x 256, 5 planes (v2: 320 x 200, 5 x 8000 bytes; the stored picture is cut to 200 rows since 2026-12-16), the picture of the block shown directly; the copper bars of `copper.json` with value slots
  for the labelled registers (selected item, joystick / mouse, coconut on / off). Stage letter = sprite 4 (font glyph
  doubled in x and y, colour 27).
- Mouse as in game.s: the vertical mouse counter selects the item (8 zones of 32 counts from the start position,
  zone 7 = 6); left / right button choose (edges; a button held from the last screen does not count); on STAGE they
  count the letter down / up, faster while held (`updown`). v2: a pointer instead of the counter zones (#50; 2 counts
  = 1 px, moves of 10+ counts per frame count twice, René 2026-12-21: 1 count = 1 px was too fast), and STAGE as the
  other items: a press steps at once, left on, right back, going round; held it counts on, stopping at A / G. Keys: H hall of fame (v2; the original: Space), cursor up / down, Return or Space (v2) chooses / steps the value,
  N name entry test. v2 (2026-12-18): the picture fades in from black (16 frames) and out when leaving (16 frames, the music fades with it) instead of the opening of rows and the DelScrLine wipe (4 lines per frame): `cg_menu_fade_up` / `_down` give the step (every 4-bit colour component rises / falls by 1 per frame, `cg_fade_comp` in `cg_game.c`: min(c, up), then minus down; this keeps the dithered colours apart), `fade_set` changes every colour move of the live copper list from `MEM_M_COPB` (the list at full brightness), no staging buffer; the desktop, iOS and web renderers fade the output the same way.
- Music (2026-12-04, confirmed on vAmiga) as on the shipped disk; the 1995 source has it commented out (`;; jsr
  $20008` in Menu, `; jsr $2000c` in MenuInt). The shipped Game_code: clear the volumes, LoadSound (reads Music
  unless it is there, checksum), song B (`jsr $20008`), the player ticked in a vertical blank interrupt, cleanup
  (`jsr $20014`) when the menu ends. The port ticks it once per frame, also during the wipe. The player is read
  again (`music_load`) when a game, the hall of fame or the coconut game has used its memory (`music_gone`).
  Shared with intro 2: `music_start` / `music_stop` in hw.c (volumes, the OS's level 4 vector).
- The hall of fame plays song B as well (see there).
- v2 (René 2026-12-27, `feature/about-screen`): eight items (HOW TO PLAY and ABOUT after HISCORE, three groups 16 rows
  apart), NORMAL shown as MID, all texts 10 px further in; the buttons' squares carved at run time (`cg_menu_carve`,
  `menu_carve` from `MEM_M_CLEAN`). HOW TO PLAY / ABOUT open the pages below.

### The menu's pages ABOUT and HOW TO PLAY (v2, `info.c`, logic in `port/core/cg_info.c`, 2026-12-27)
- `cg_info`: the page (ABOUT; HOW TO PLAY 1..3, turned with the previous / next buttons beside BACK or the keys left /
  right, going round), the hit areas (BACK, the buttons), leaving with BACK or Esc (not the right button) or after
  `CG_INFO_IDLE` frames; the version text cut into "VERSION X.Y.Z" and "BETA N" / "RC N" (`cg_info_version`; the hosts
  pass `crack_version`: desktop `cbuild.sh`, web `-DCRACK_VERSION` from `build_web.py`, iOS `Version.xcconfig`
  `CRACK_VERSION`, the Amiga `amiga.sh` `version.c`).
- The layout is data (menu.bin section 9, `make_menu.py layout_block`): per page draw items (big / small text,
  picture, the ball's path, arrow, button; colour, alignment, hit area). `cg_info_render.c` and the Amiga's `info.c`
  draw the same items. Pictures: menu.bin section 8 (true colours for the hosts, the Amiga's colour numbers).
- Flow: `S_INFO` between the menu and the menu, no loading pause, no fade; the menu comes back with
  `cg_menu_init_back` (no fade in, the item selected; the absolute pointer then picks the item under it).
- Amiga: the page is drawn by the CPU into a page screen not shown (`MEM_M_PAGE0` / `1`, first a copy of the
  whole empty picture `MEM_M_CLEAN`: nothing else writes the page screens), then shown with its own copper list (`MEM_M_PCOP`, built below the picture); the menu's picture stays,
  so the way back is a switch of the copper list. Colours 14..18 (used by the picture only in the ground) carry the
  page colours: 17 = $DDD, 18 = $FFF, 14..16 per enemy row its three colours. The pages' code (about 5.7 KB)
  did not fit below the old `MEM_CODE_TOP`; it fits since the link-time memory map (#80). With the pages (#81):
  code + data `$1000..$1EF74` (20,620 bytes free in the program's room on the disk); free per screen: intro 2 48,192,
  menu 56,664, hall of fame 61,304, game 103,392 bytes.

### Hall of fame (`hiscore.c`, logic since 2026-12-05 in `port/core/cg_hiscore.c`)
- Music (2026-12-04, confirmed on vAmiga) as on the shipped disk (René commented it out in the source later, tired
  of the music): every entry runs through DoHiScore -> ShowScore, which starts song B at its end (all modes:
  browse, attract, new score); HiscoreInt ticks the player; FMenu2 lowers the master volume by 2 per frame
  (64 frames, the screen stays), then the cleanup. The port does the same (not in the name entry test build).
- Screen rows of 40 bytes (until 2026-12-16 60: 64 px invisible margin left and 96 px right, so Herby walked in and
  jumped out without clipping). Herby (64 x 72 bob, cookie cut over 5 planes, shift x & 15, the shifted-out bits
  dropped with BLTALWM as in hiscore.rs) is clipped at word borders: x runs from 0 (left of the screen) to 388 (right of
  it); words left of the screen are skipped and the blit starts at word -1 (BLTAFWM = low s bits, so the carry reaches
  word 0; word -1 is written back unchanged); cut at the right the last word is 19 (BLTALWM drops what would go into
  word 20); entirely outside: not drawn. The screen shrank from 60,000 to 40,000 bytes. The list: text page (font bytes, Write_Text); the 176 x 160 window shows planes 3 + 4 := mask ? text :
  picture (blitter cookie cut, CopyToPic). Drawn only where something changes: the window when the list scrolls,
  the rows under the bob, the sign (PrintName, CPU), the new list row (the sign copied into planes 3 + 4), the eye.
- Input: vertical mouse counter scrolls (1 count = 3 rows, as MouseHandler); keys Esc, cursor up / down, H or
  HELP (hidden credits); name entry with `CodeTabelle` of game.s (raw key code -> character, Backspace writes ',';
  v2: no '=' / '?', Backspace writes a space, the empty name is spaces, not '.': `GAMEPLAY_IMPROVEMENTS.md` item 67).
  v2 (item 70): the name is typed first (a blinking cursor under the sign's next cell: `print_name` redraws the sign
  when the name or `cg_hiscore_cursor` changes), then Herby walks in and hammers it into the row a letter per stroke
  (`hi_overlay(row_n)`: the sign copy (n + 2) / 2 words wide, the last word's mask by n odd / even).
  Attract: any key or button, or 750 frames.

## Own disk loader (`port/amiga/game/rawdisk.c`, 2026-12-15; the only disk access of the game since 2026-12-19, `feature/loading-time`)
No OS for disk access: the machine stays ours during a load, the music goes on. `rawdisk.c` reads the ADF layout straight
from the drive: CIA-B for motor / step / side, one disk DMA per track (12.8 KB buffer, WORDSYNC `$4489`), the CPU
decodes the MFM sectors and checks both checksums, 3 retries per track (the second recalibrates; v2: each track its own
count, also the one read ahead while the one before is decoded; a calibration running for one track goes on when the
other fails). Asynchronous:
`rd_start`, `rd_poll` (a call takes about 3 ms at most), delays with CIA-B timer B, no interrupt. Read only.
Two track buffers (since 2026-12-22): while the CPU decodes one track, the head steps to the next track of the request
and its DMA runs into the other buffer (`rd_poll` advances the drive first, then the decoder: a scan or one sector).
A decode failure stops the running DMA (a step's or the settling's delay runs on) and reads the track again.
`hw.c` builds the load functions on it (all return 0 or an error; the callers stop with the error screen, `disk_check`;
before v2 a red screen, `halt(0xf00)`):
- `load_packed(dst, offset)`: a packed file (LZ, `port/tools/amiga/lzpack.py`): header, then the file to the top of
  the memory (`LOAD_TOP` $7FF00 minus its size; until 2026-12-27 $78000), unpacked in place downwards. The black copper list shows meanwhile
  (the unpacking overwrites memory the shown screen may use). `load_block(dst, offset, tbl, n)`: the same for a
  data block with its entry table. `disk_read(buf, offset, length)`: plain blocks, the screen stays.
- v2: before unpacking, the packed data's checksum is checked (`lz_sum` in `runtime.s`, ~18.5 cycles a long: ~13 ms
  for a picture, ~60 ms for the music); a wrong one is error 97 (`DISK_E_SUM`), a read error like the others (a
  damaged file whose sectors read fine, not a crash; `make amiga-faulttest` cases `menu-damaged`, `pic-damaged`).
- A failed load is tried again up to 3 times (`RAW_RETRIES`, the head calibrated again; error 98 = the file does
  not fit: no retry), counters `raw_ok`, `raw_fail`, `raw_err`, `raw_retries` (BSS, read from the map by the tests).
- v2: the error screen (`disk_fail`): the bootblock's loading screen (`MEM_BOOTSCR`, kept in every phase) with
  `READ ERROR TRACK n` in place of its text (the game's font, glyph rows 1..7 from `err_font.h`, made by
  `make_gamedata.py`; the track 0..159 = cylinder x 2 + side, from `rd_info`; without it for the errors that have no
  track: 97 / 98 / 99 / no drive), the bar red, interrupts (the music), audio, sprite and disk DMA off, the motor off; the
  machine stays there. The bootblock's own read (trackdisk) still ends with a red screen (no room in the bootblock).
- `bg_start` / `bg_start_ex`, `bg_poll`, `bg_finish`: a packed file in the background, advanced once per frame (at most
  about 3 ms: one sector decode or one track scan), unpacked at the end.
- The two track buffers are one region for every phase: `MEM_TRACKS` (25.6 KB, `RD_BUFS_SIZE`), since 2026-12-27
  placed by the build right after the BSS, below the screens' memory (until then fixed at $1DC00..$24000, between the
  code, limit `MEM_CODE_TOP` $1DC00, and the screens' memory). Until 2026-12-22 every call passed one 12.8 KB buffer
  in memory that was free at that moment (`MEM_PRE_TRACK` $54400, `MEM_I2_PAGES`, `MEM_M_CLEAN`, `MEM_H_SCREEN`,
  `MEM_G_TRACK` $54000).

**Two buffers, measured** (2026-12-22, vAmiga at real drive speed, before the change per state of the loader): a track's
DMA takes 190-200 ms (one revolution), its decoding about 30 ms (11 sectors x 2.7 ms), the scan under 1 ms, stepping
and settling about 10 ms per track on average, the spin-up 500 ms per screen; the unpacking 0.5-0.8 s for the large
files. So the second buffer hides the decoding (about 10 % of a blocking load), not more. Load log one buffer -> two:
game 6.25 -> 5.80 s, music 5.79 -> 5.35 s, intro 2 3.87 -> 3.57 s, menu 2.55 -> 2.41 s, hall of fame 2.86 -> 2.70 s;
`make amiga-loadtest` 100 KB read 276 -> 232 frames, polled read 218 -> 177. The big gain is the music's background
load in intro 1: the decoder waits there for free time in the frames (6.8 s of 10.9 s were spent waiting with
the drive idle); now the drive reads on meanwhile, and the wait after a full intro 1 went from 2.27 s to 1.02 s
(mostly the 0.8 s unpacking). Intro 1's frame budget: at most 304 lines (302 before), 0 overruns.
The music's background load leaves the motor on when it ends (`bg_keep`, since 2026-12-22; the level pictures' load
switches it off, the game plays on): intro 2 reads its block right after it without the 500 ms spin-up (3.57 -> 3.06 s);
intro 2's `disk_idle` switches it off. If the music was read long before intro 1 ends, the motor runs until then.

### What is loaded when, and what is preloaded (state 2026-12-19; the track buffer column until 2026-12-22, since then `MEM_TRACKS` for all)
| When | File (packed) | How | Track buffer | Preload? |
|---|---|---|---|---|
| program start | hall of fame list, 1.5 KB at $23400 | `disk_read` | `MEM_PRE_TRACK` $54400 | no |
| intro 1 start | `intro1.pk` 15.8 KB | `load_block` | `MEM_PRE_TRACK` | no |
| **during intro 1** | `music.pk` 92.9 KB | `music_preload` (`bg_start_ex`: staged in `MEM_PRE_BUF` $57600), polled in each frame until line `PRE_LINES` (since 2026-12-22; before once per frame) | `MEM_PRE_TRACK` | **yes** |
| intro 1 end (since 2026-12-22; before: intro 2 start) | `music.pk` | `music_load`: `bg_finish` waits for the rest (the loading text meanwhile) and unpacks the staged file to `MUSIC` $24000; if the background load failed or was cut off, the blocking `load_packed` | `MEM_PRE_TRACK` | (the result of the preload) |
| intro 2 start | `intro2.pk` 58.4 KB | `load_block` | `MEM_I2_PAGES` | no (does not fit with the music) |
| menu start | `menu.pk` 34.2 KB; `music.pk` only when it is not in memory (after a game) | `load_block`, `music_load` | `MEM_M_CLEAN` $4F000 | no |
| hall of fame start | `hisc.pk` 37.0 KB; `music.pk` when not in memory | `load_block`, `music_load` | `MEM_H_SCREEN` $56800 | no |
| game start | `game.pk` 99.3 KB, `stage<A..F>.pk` 0.9-2.8 KB | `load_block`, `load_packed` | `MEM_G_TRACK` $54000 | no |
| game start | `pic<0..11>.pk` 16-22 KB | `load_pic`: starts the load and waits (`bg_start` / `bg_finish`) | `MEM_G_TRACK` | no |
| **level change** | next `pic<n>.pk` | `bg_start` at the start of the level end (`CG_PDOWN`, v2: 69 frames, the fanfare's length, then the 16 frame fade): staged in `MEM_G_NEXT` $58000, `bg_poll` every frame in the logic part; `load_pic` -> `bg_finish` waits for the rest (about 1.2 s + spin-up for 20 KB if the countdown was shorter) and unpacks into `PICBUF`; the old picture stays usable until then | `MEM_G_TRACK` | **yes** |

Only these two preloads exist: the music during intro 1 and the next level's picture during a level change. Not
preloaded: the intro 2 block (intro 1 has 143 KB free: the music's 93 KB + the block's 58 KB + the 12.8 KB buffer do not
fit), the hall of fame block (the menu has 125 KB free, 28 KB are left after the game block), the stage file (small,
nothing to gain). The menu block (from intro 2) and the game block (from the menu) fitted and were preloaded too
(2026-12-18, the menu block in two parts: the tail while the screen runs, the head when wanted; 1.6 s and 5.6 s
saved), but only the OS read path took such a file, so they were deleted with it; they can come back on the blocking
path if load times matter again. The hall of fame block from the menu was tried and not kept: the music plays on into
the hall of fame, and with only 28 KB left a 9.7 KB head had to be read when wanted (about 0.4 s saved; most of the
black screen there is the screen set-up).

**Polling budget.** `music_preload_poll` runs after `i1_draw_page` in a frame whose work ended before line `PRE_LINES`
after `wait_frame`: a poll takes up to 47 lines (one sector decode; a track scan more) and intro 1's drawing takes up to
263 of 313. Measured (`TIMING[0]`, 332 main-phase frames, one poll per frame): no check 352 lines at most and 13
overruns; limit 240: 335 / 4; 200: 301 / 0; 150: 264 / 0 (without the preload 263 / 0). The game polls the picture load
every frame in the logic part (no line check, the bench is unchanged).

**(History: intro 1 was removed on v2, 2026-12-25; the music now loads under the bootblock's loading screen.)**
**Intro 1 ends with the music in memory (v2, René 2026-12-22, `feature/intro1-loading`).** Intro 2 cannot start without
the music, and its unpacking overwrites intro 1's block and pages (`MUSIC` $24000..$3F800), so it is done at the end of
`intro1_run` (`music_load`; intro 2's call then finds it there). If the background load still reads then (a click ended
the intro early, or the reading was too slow), `i1_loading` shows LOADING. PLEASE WAIT (the game font, block entry
`I1_LOADING`, made by `make_gamedata.py font_bitmap`; copied with its own copper list to `MEM_I1_LOAD` $6E600, outside the
music's memory) until the music is unpacked; else a black screen (`screen_black`). Measured 2026-12-22 (vAmiga):
- one poll per frame (before): about half the file was still unread at the end of a full intro 1 (about 460 frames;
  the main phase's drawing averages 248 lines, so almost no frame ended before line 150): 2.7 s of reading + 0.8 s of
  unpacking at the start of intro 2;
- the polls now repeat until the limit (several sector decodes per frame), and the limit is 200 (`PRE_LINES`; 220 gave an
  overrun): `TIMING[0]` at most 302 lines, 0 overruns; the wait at the end of a full intro 1: 2.3 s (1.5 s of reading +
  0.8 s of unpacking), so the text shows then too; after two clicks in intro 1: 1.65 s.

### Tests and results
- `make amiga-loadtest` (`port/scripts/amiga_loadtest.sh`): disk `build/amiga/loadtest.adf` (pattern from `$10000` to the
  end), program `port/amiga/test/loadtest.c`, runner `vload` (`port/tools/amiga/bench/vload.cpp`, pinned vAmiga core) with
  real drive speed, the DSKSYNC helpers off: 1 sector, 1 track, 100 KB, the end of the disk (seek over 70 cylinders) and
  back, 60 KB with a frame loop running. 2026-12-15: all correct, 100 KB in 290 frames (about 18 KB/s, the same class as
  trackdisk's 294 frames), 60 KB with the frame loop 201 frames; 2026-12-19: 7 tests pass.
- `vplay` (`port/tools/amiga/bench/vplay.cpp`): scripted clicks / keys at frames, pictures, memory words at the end. A full
  run (intro 1 and 2 clicked through, menu, hall of fame and back, game, Esc, menu again): `raw_ok` 12, `raw_fail` 0, no OS
  access, all blocks identical to the old OS path (words compared). Retries checked by making the first tries fail: 2 failed
  tries -> loaded on the third; 4 failed tries -> 3 retries, then the red screen.
- v2, faked read errors (`-DRD_FAULT`, `rawdisk.h` `rd_fault`: the next n reads of a track fail, `data` = the request's
  last sector of the track missing, `sync` = no sync mark, at once): `make amiga-loadtest` tests 8..14 (a track's own
  retries, the recalibration, the errors with `rd_info`, two tracks of one request each with 3 failures while the
  second is read ahead: failed with the old shared count); `make amiga-faulttest` (`port/tools/amiga/faulttest.py`):
  game disks built with `FAULT=track:count[:data|sync],...` (`port/scripts/amiga.sh`, `crack_fault.adf`), run with
  `vplay`: the start (the high score list, the music: the track's retries, the load's second try, fatal), intro 2's
  block (sync, the track read ahead), the menu block (the music playing), the level picture (the background load
  fails, then the blocking one recovers / fails); checked: the counters, the error screen's text and red bar from the
  picture, DMACON / INTENA (no sound, no interrupts).
- Not verified: a real drive (timing margins: spin-up 500 ms + /RDY, 4 ms per step, 20 ms settle), the error paths with a
  corrupted track (only faked errors), no disk, the level change while a background load runs (`bg_abort`).

### Disk layout and load speed (2026-12-22, `feature/disk-layout`)
A track read costs about 215 ms (one revolution + the wait for the first sync) however few of its 11 sectors are
needed; a cylinder step costs 4 ms + 20 ms settle, so the number of tracks counts, the seeks hardly. Three changes:
- **Layout** (`make_gamedata.py` `ORDER`, `track_align`): the files in the order of a normal run (intro 1, music, intro 2,
  menu, hall of fame, game, stages, pictures 1..12); a file starts on a track boundary when it would otherwise touch one
  track more than its size needs (every stage file 1 track, was 1 or 2; pictures 3..4, were 4..5). The build prints
  the tracks per load and per screen change (`load_cost`). The program and the hall of fame list ($23400) stay.
- **One-track cache** (`rawdisk.c` `cache_ok` / `cache_trk`): a packed load reads its header sector, then the rest; the
  rest's first track is the header's and is decoded from the buffer instead of read again. Valid while the buffer holds
  the scanned track: `rd_init` (a new load, maybe another buffer) and every DMA start clear it.
- **Motor on through a screen's loads** (`hw.c` `raw_finish`, `disk_idle`): a blocking load leaves the motor on (no spin-up
  of 500 ms for the next one); each screen calls `disk_idle()` after its last load (intro 1 after starting the music's
  background load, intro 2, menu, hall of fame, `load_pic` in the game), which switches it off unless a background load
  runs (`bg_end` does it then). `rd_init` keeps the motor state. A failed read still switches it off.

Measured in vAmiga (`vplay`, no input but a click that ends intro 2; the load log below; seconds, sum of the loads):

| Screen change | Before | Layout | + cache | + motor on |
|---|---|---|---|---|
| start (list, intro 1, wait for the music, intro 2, menu) | 14.3 | 13.7 | 12.8 | 12.0 |
| menu -> game (block, stage, picture 1) | 9.5 | 9.1 | 8.5 | 7.5 |
| game -> menu (music, menu) | 9.0 | 8.8 | 8.4 | 7.9 |

What is left is mostly the data (game block 19 tracks, music 17, intro 2 11) and the CPU: the MFM decode runs between
the track reads, and the unpacking after them (the game block: about 4.1 s of reads in 6.3 s). Next: the second track
buffer (decode while the next track is read; "Own disk loader, performance" in TODO). Also seen: at the change from
intro 1 to intro 2 `music_load` waited 3.5 s after a full intro 1 (2.7 s of reading the rest of the background music
load + 0.8 s of unpacking); since 2026-12-22 intro 1 ends with the music in memory and polls more ("Intro 1 ends with
the music in memory" above).

**Load log** (`hw.c load_log`, `LOADLOG` $7FF18, `hw.h LoadLog`, kept like `TIMING`): per blocking load (`load_packed`,
`disk_read`) and per `bg_finish` (offset with bit 30 set: the wait for the rest of a background load + the unpacking) the
disk offset and the raster lines from the start to the end of the unpacking (313 per frame), the last 16 loads; word 0 =
the number of loads. Read with `vplay ... "" "<peek addresses>"` (66 words from $7FF18) and `disk.txt` for the names.

### Findings of the loading work (2026-12-19)
- **Black screen during blocking loads.** The unpacking overwrites memory the shown screen uses (the hall of fame block
  lands on the menu's picture and copper list): without the black copper list (`set_copper(cop_black)` in `load_packed`)
  random red pixels showed for about 2 s. A scan of a full run: noisy frames 8 -> 0.
- **Music ticks.** Ticking by hand while waiting for the disk (a new frame detected by the raster line: VPOSR and VHPOSR are
  read one after the other, so across line 255 / 256 a read gave line 0: 25 % too many ticks) and in the screens' loops left
  holes (the set-up of the hall of fame screen: about 100 frames without ticks, also in the OS version). Now the menu and
  the hall of fame tick the music from a vertical blank interrupt of our own (`music_start_irq`; `music_irq.s music_vbl_irq`,
  level 3, vector 27, only VERTB enabled), as the original's player: exactly 20 ticks per 20 frames through menu -> hall of
  fame -> menu (counter `music_ticks`). Intro 2 ticks by hand (its counter decides when the song starts; `music_tick` is a
  no-op while the interrupt runs). The OS's level 3 / 4 vectors are saved and put back in `music_stop`. Not registered as
  an OS server: the OS's vertical blank chain holds graphics.library's server (it reloads the copper list from GfxBase)
  and the scheduler, and `sys_takeover` switches the OS's interrupts off.
- **Boot (2026-12-20, `boot/boot.s`): the OS is gone before the program starts.** trackdisk.device reads the program into free chip
  memory (`AllocMem`, `DoIO`; the fixed `AllocAbs` block $11000..$7C000 was not free on an A1200 with Kickstart 3.1: red screen); it runs before the takeover, so it costs no memory, and the ROM's driver handles any drive: no own
  loader is needed in the bootblock. Then a copy of the rest of the boot code (behind the program) enters supervisor mode through
  `Supervisor()` and never returns: interrupts and DMA off, BEAMCON0 / BPLCON3 / BPLCON4 / FMODE to their A500 state (ECS / AGA), VBR 0 on a 68010+, SSP $1000, the stack filled with $A5, the
  program copied to $1000, the caches flushed on a 68020+ (CACR; `cpusha` on a 68040+), SR `$2000`, jump. (The SR must let interrupts through: with
  `$2700` left from the copy the audio and vertical blank interrupts of the music never came: intro 2 broken, menu silent.
  Check music changes with `music_ticks` and the audio bits of INTREQR / INTENAR, not with pictures.) `sys_init` points the
  vectors 2..47 to `fault` (magenta screen). The whole program runs in supervisor mode, interrupts share its stack.
  Checked in vAmiga (`vplay`, `VPLAY_CPU=68010|68020`): intros, menu, demo, hall of fame, demo on 68000, 68010 and 68020: 15 loads, 0
  failed, music ticks and audio interrupts as before the change. Stack: at most 752 of 3,072 bytes used. Also (2026-12-20)
  Kickstart 1.2, 1.3 and 3.1 (40.63) on an A500 and vAmiga's A1200 (`VPLAY_MODEL=A1200`, `make amiga-run MODEL=A1200`; its AGA is
  partial). Our `Kick20.rom` does not start in vAmiga even with a blank disk. Not tested: a real Amiga, 68030 / 68040.
- **Loading screen (v2, 2026-12-24, idea René 2026-12-23):** instead of the Kickstart's screen (and the black screen after
  it) LOADING. PLEASE WAIT (the game font, colour $AAF, line $8C, as intro 1's later loading text) and under it a bar of
  160 x 4 pixels (line $9C; done $AAF, to do $333), from the bootblock's first read until intro 1. Copper only plus 1-2
  bitplanes of 160 pixels (DDFSTRT $60), the bar = one row of 20 bytes repeated by the modulo -20, a second plane of $FF
  the bar's background. `boot.s`: the screen (`scr`, 376 bytes: the bar's row, the background row, the text 20 x 10 from
  `make_gamedata.py` `boot_text.bin`, the copper list at `BOOT_COP`) is copied into the first 4 KB of the AllocMem block
  (unused: the program lies above), the OS's display goes with graphics `LoadView(NULL)` + 2 x `WaitTOF`, COP1LC points to
  ours. The program is read one track per `DoIO` (the first read to the end of track 0) and the bar grows by `BOOTSTEP`
  (`make_adf.py`: `BOOT_BAR_PX` x 256 / reads) to 120 pixels. Stage 2 copies the screen to `MEM_BOOTSCR` ($410, between the end
  loop at $400 and the stack, now $600..$1000) and keeps copper and bitplane DMA on. The program (`main`): after
  `sys_takeover`, `boot_screen()` turns them on again; while it is on, the blocking loads keep it (no black copper list)
  and `raw_read` fills the bar from 120 to 160 by `BAR_STEP` per track (`hw.c`: tracks of the high score list and intro 1's
  packed file, compile time); `intro1_run` ends it after its load. The addresses and offsets are in `memmap.h`;
  **v2 2026-12-25 (no intro 1):** the screen stays until intro 2: the bar counts the high score list, `music.pk` and
  `intro2.pk` (`TRK_PK`), `intro2_run` ends it after its loads (`boot_screen_end`). The text has a colour gradient per
  line as intro 2's former copyright line (`$EEE $CCE $BBE $99E $77E $55E $33E`, bar done `$55E`); only the font's glyph rows
  1..7 are stored (20 x 7 bytes, line $8D; `BOOT_COP` 180) to make room for the 6 copper waits + moves in the bootblock
  (986 -> 926 bytes of code + data);
  `make_adf.py` reads them from there, `boot.s` checks the copper list's offset and the stack's limit. Bootblock: 938
  bytes of code + data, 1024 with the `$VER` string. Checked in vAmiga (`vplay`, pictures every 20 frames): KS 1.3 (the
  screen from about frame 220 to 580, the bar full before intro 1), KS 1.2, KS 3.1, A1200 68020, 68010: same loads as before;
  `make amiga-loadtest` and `test_intros.py` pass.
- Removed with the OS: every OS read, `sys_release`, `td_*`, `disk_keep`, `gfx_open`, `forbid`, `get_vbr`, `exec_base`, the OS
  vertical blank server for the music, and the hall of fame save (the OS's `disk_write`; the old code is in the parent
  of `54cf319`). v2 2026-12-26: the save is back with the own writer (next section).
  `rd_park` in `rawdisk.c` is unused now.
- vAmiga note: an Xcode update can remove the SDK the cached CMake configuration points to; `vamiga.sh` configures again.

### Own disk writer and the hall of fame save (v2, 2026-12-26)
- `rawdisk.c rd_write(src, track)`: a whole track, blocking (spin-up if the motor is off, seek, one revolution:
  0.3..1.3 s), no read back of its own. `mfm.c mfm_track` encodes the 5632 bytes into the first track buffer
  (`MEM_TRACKS`; the data may lie in the second, `DISK_WBUF`): a pre-gap of 700 bytes of $AA, the 11 sectors in
  rawdisk.c's read format (header with track / sector / sectors to the gap, label 0, header and data checksums, clock
  bits incl. the long borders and the first clock after a 1), a post-gap of 132 bytes: 12800 bytes, longer than a
  revolution at 300 rpm (12500; vAmiga 12668; -2 %: 12755), so the write's end overwrites only its own pre-gap and no
  old sector survives, whatever the rotation it starts at (no index sync). Write DMA: ADKCON MFMPREC + FAST, no
  WORDSYNC, precompensation 140 ns from cylinder 40 (as trackdisk), DSKLEN with the WRITE bit twice; after DSKBLK 2 ms
  before the DMA goes off (Paula still sends the last word, the erase head trails).
- Checks, in this order: /CHNG (CIA-A PRA bit 2) before any step (a disk taken out since the last access: a step with a
  disk in would clear the flag), then after the seek /CHNG again (an empty drive reports /WPRO low: without it a disk
  taken out during the seek would look write protected) and /WPRO (bit 3), the DMA's end (600 ms), /CHNG after the
  write. Errors `RD_E_CHANGE`, `RD_E_WDMA`, `RD_E_NODISK` (no track 0), `RD_E_WPROT` (nothing written).
- The save (`main.c list_save`, after `hiscore_run` reported a new name, as the old OS save): SAVING HALL OF FAME on the
  loading screen, then copy 1 (track 159) with the sequence + 1, read back (`disk_read`, its retries) and compared
  (`hl_equal`), then copy 2 (track 158) the same. Write protected: DISK WRITE PROTECTED / CLICK TO CONTINUE (every 1.5 s)
  until a click, the list stays in memory (copy 2 protected after copy 1 was written: copy 1 is the newer one). A write
  error: WRITE ERROR AT n (red bar, everything stops until a reset; the 20-character line has no room for WRITE ERROR
  TRACK nnn); a read back that fails or differs: READ ERROR TRACK n. A failure at any point leaves at least one good
  copy: the other one, untouched. The load (`list_load`) reads both, takes the good one with the later sequence
  (`hl_newer`, across a wrap), else the default list; an unreadable copy is no error screen. A good copy also needs
  plausible entries (names in the font's characters 0 / 32..90, scores >= 0 and falling), as the screens use them
  unchecked. Cost: the start reads two more tracks at cylinder 79 (about 0.7 s more before intro 2).
- The messages share `hw.c msg_text` (the loading screen's line, the glyphs of all message characters from
  `err_font.h`, generated) with the read error screen (`disk_fail`).
- Tests: `make test` (`port/amiga/test/disksave_test.c`, host: the encoder written onto simulated circular tracks of
  three lengths over an old track at several rotations, read back bit by bit as the DMA with WORDSYNC does and decoded
  with rawdisk.c's scan / decode; MFM validity; the copy format: every single-byte change, a copy mixed from two saves,
  plausibility, the choice). `make amiga-loadtest` tests 15..34: writes on both heads, outer / inner cylinders, the
  neighbours unchanged, faked errors (`RD_F_WPROT`, `RD_F_CHANGE`, `RD_F_WDMA`, `RD_F_WBAD`, `RD_F_WSKIP`), real ones by
  vload at checkpoints (write protect, unprotect, eject during a write, a write without a disk, the disk in again), and
  the disk vload exports checked against the written patterns (vAmiga's own MFM decoder reads them). `make
  amiga-faulttest` (`SAVE_CASES`): a name entry saved, the exported disk's copies, boots of it (copy 1 destroyed, a newer
  copy 2, both destroyed), saving again, write protect (also only copy 2), eject before the save, faked change / DMA /
  skip / bad bit; the FAULT kinds `wprot change wdma wbad wskip`.

## Amiga game screen (`port/amiga/game/game.c`, 2026-12-02)
Runs at 50 Hz on vAmiga, confirmed by René.
- Start (`game_run`): the game block is loaded, the screen built while the display is off, then bitplanes, copper
  and sprites. The game ends at the black phase (`cg_result`): game over, Esc, demo end.
- Display as in game.s: 320 x 200 lores, 6 bitplanes = Extra Half Brite (plane 6 = shadow). Copper list: palette
  at the top, then the colour events of `frame_data` per line (power tower, colour cycling), written each frame
  into the list; the static palette (base, level colours, picture, enemy colours 21/22, fade) only when it changes.
  Fades: faded palette, no per-line changes (copperl2). v2 (#50): two copper lists (the back one written in the
  logic phase); the cycle slots per list with the source lists' wrap written out (`c1s` / `c2s`, `cyc1` / `cyc2`), the
  tower and magnet colours only when they differ from what that list holds (`tw_have` / `mg_have`, cleared by fades
  and `build_copper`); sprite control words by `SPR_SET` in place, an off sprite not rewritten (`spr_fall_off`).
- Frame loop (v2, `game_run`): at the start line first the bitplanes of the last step, then input, `cg_step`,
  `update_copper`. Start line per frame (#50): 235 (`START_HI`, below the paddle) unless the next drawing touches
  picture rows 191..199 early (`low_rows_due`: 245, `WORK_LINE`); the deferral limits (`BRICK_LATE` ...) count from
  it. After a lost frame (`wait_frame` > 1) a catch-up step: two `cg_step` before the next drawing, not twice in a row,
  not while the rubble runs (`rub_lists` makes one set of draw lists per step).
- Blitter: picture copies (screen build, empty brick cells, paddle background, life icons; `restore`), clearing the
  shadow plane (`clear6`), the paddle (cookie cut with shift as `DrawSchlaeger`, 5 colour planes + shadow D = A|C;
  4-word blit with BLTALWM = 0, clipped at x 208 by a narrower blit whose last word is masked to the visible bits so
  the shifter carries nothing into the next row; nothing at all when wholly right of x 208, since a BLTSIZE width of
  0 means 64 words), the explosion (same cookie cut, 48 x 16), the side drops (`MakeBlitz`, shift 8; v2: removed). CPU: brick
  tiles, HUD digits (only changed characters), level number, life icons, shadows, enemy hole, GAME PAUSED, the paddle
  while it slides out on the left (the blitter cannot clip on the left: the mask applies before the shift; only the
  visible words, with pointers: array indexing made vbcc multiply and cost more than a frame). `bwait()` before
  every blit and before the CPU draws into the screen.
- Shadows (v2: 2 pixels down right; `main` keeps game.s's `ShadowAll` / `Shadow` with 4): an empty cell's 8 plane-6
  words follow from its upper-left, upper and left neighbours (`shade_cell`); after a cell changed between empty and
  brick that cell and the 3 its shadow falls on (`shade_around`); at a level start or a full redraw `shade_all`
  (blitter clear, then only the cells with shadow bits). Paddle shadow: the mask for 2 (`make_gamedata.py`), drawn
  2 lines lower.
- Sprites as in game.s: 0/1 balls, 2 enemy, 6 laser shot, 7 falling bonus (v2: the balls are bobs;
  the two bonuses are the attached pairs 4 / 5 and 0 / 1, their pictures copied when they change; 6 also the aim
  pointer; 3 and 7 unused). v2 item 71, EASY: the brick the waiting ball would hit is drawn into the bitplanes
  (`mark_paint`: plane 6 = the inside darkened, the edge pixels colour 1 = white; 8 rows x 6 planes of CPU writes, the
  cell's words aligned), taken away by drawing the brick anew (`mark_clear`: `brick_cell` + `shade_cell`); drawn
  again when `brick_cell` redraws the cell under it (`mark_update`, after the bricks).
- Input: mouse counter JOY0DAT (2 counts = 1 paddle pixel, `cg_pointer_rel`), left button CIA-A PRA bit 6 (right
  button POTINP bit 10: ends the demo, like the left one).
  Keyboard without the OS: CIA-A serial register (ICR bit 3), handshake KDAT low for 3 raster lines (CRA bit 6),
  raw code = ~byte rotated right; keys as in the other ports: Esc (v2: pause and ask, again: end), P (v2: pause; was Space), Space / Return / Enter, v2 also cursor up / W (the left mouse button, held), v2 cursor left / right and A / D (the paddle, accelerating: `cg_keys`), C, S; in cheat mode only (v2) X, Y/Z, M, F, O, H, B (lose a life; was D), E/N, 0-5, L, K, R, `.` (v2 frame step: stops the game, then one step per press; P runs it again).
- Time measurement (like `IFD TIME`), key T: the border is red while the frame's work runs and the POINTS field
  shows the most raster lines one frame needed during the last second. Off at the start (POINTS = the points). v2:
  the field is labelled NEXT and sits third, below the LEVEL / place row (SCORE on top).
- Data block (120.5 KB, 84 KB packed): the frame is LZ-packed inside the block and unpacked into the screen at a
  level start; the samples of `SoundFX` (66 KB, without NussFangen) are in the block. The stages and pictures are
  not: the 6 stage files A..E and F (v2: not the original's F..O, on the released disk copies of one template; F = the
  start stage, `stages/Start.raw`, 16 levels: `cg_stage_levels`) are packed files of their own on
  the disk (`STAGE_DISK` in `disk.h`), the game loads the chosen one at the start; the 12 background pictures are
  packed files too (`PIC_DISK`, 16-22 KB each, at most 24 KB = `BG_MAX`, 25,220 bytes unpacked), the current one is read at a level start
  with a new picture (`load_pic` in `draw_screen`; the screen is black then; afterwards
  the game's or the bonus screen's copper list is set again, the disk access showed the black one). 2026-12-04:
  first the stages (room for the samples), then the pictures (the reload after the coconut game: 10 s -> 8 s, a
  level change 1-2 s on vAmiga).
- Sound (`snd_frame`, after `cg_step`), as `SoundOn*` / `Soundi` of game.s: an effect switches its channel off, sets
  sample, length and period and switches it on again (a new one restarts the channel); one frame later the 2-word
  silence `Leer` is set as the next loop (Paula would repeat the sample; game.s does the same at the level end);
  a counter per channel (SoundcNT1-4) switches it off after the effect's frames. Level end: Harve on all 4
  channels (0 and 3 from byte 2000), runs to its end. Score count: ScoreSound loops on channels 0 and 1 (from byte
  500) with the changing period until period 0. Volume `vol1` = 60 on all channels every frame, cursor right / left
  change it (0..64) as in the original (v2: `=` / `-` and keypad `+` / `-`; the cursor keys move the paddle). Cost: about 1,800 CPU cycles per frame. The core plays the caught falling
  bonus (SoundOn7) with period 170 as the original (the Rust and HTML ports still use 180).
- `port/amiga/test/profile_game.py [--frames N --slow [cycles] --lose F --door F]`: the game built with
  `-DPROFILE=N` (no OS, data preloaded, the mouse follows the ball, `--lose F`: from frame F the paddle stays left ->
  game over, restart; `--door F`: at frame F the door opens and the paddle goes left -> slide-out)
  runs in the 68000 emulator: cycles per function, the slowest frames, and with `--slow` the frames above a limit
  with their game phase and hot functions. The emulator has no blitter (blits do nothing, `clear6` uses the CPU in
  this build) and no DMA. The build writes the frame number, phase and the address of the game state to
  $100/$104/$108.
- `port/amiga/test/test_hiscore.py [--frames N --every N --keys f:code,...]`: the name entry (built with
  `-DPROFILE -DHITEST=N`, block and list preloaded) in the emulator with scripted raw key codes; prints Herby's
  position, frame and the phase (v2: also the hammered letters and the cursor cell). Checks the logic (no blitter in the emulator). In test builds `wait_line` returns at
  once, the keyboard handshake does not wait and the CIA flag is cleared by the program.
- `port/amiga/test/test_intros.py [--click N]`: intro 2 (v2: no intro 1; built with `-DPROFILE -DINTROTEST`; the music with its relocation table when the program enters `intro2_run` (`music_load` patches it, so
  the relocated player runs), intro 2's block at its `load_block`: it covers the end of the table) in the emulator:
  phases and counters, a left click at intro 2 counter N, then the music volume after the fade and vector $70.
  Checks the logic and that nothing hangs.
- `port/tools/amiga/music_reloc.py [--out FILE]`: the music player's relocation table and its check (see "Music
  player relocation"), about 5 s.
- `port/amiga/test/test_coconut.py [--seed N --every N --no-host]`: the coconut game (built with `-DPROFILE
  -DCCNTEST`, block preloaded) with the scripted input of the headless tool (`--screen coconut`); the
  coconut counts are compared with its host build (until 2026-12-05 the Rust headless example). Result 2026-12-04, seed 7: 12 coconuts, the same counts at
  all 17 checkpoints, end after 1623 frames as in Rust. The input handshake: the program posts a request number at
  $120 and waits for the same number at $114 (input bytes at $124); vbcc folds a wait loop on a byte the program has
  just written into an endless loop, even with `volatile`.
- Speed (CPU cycles per frame, without DMA): first version 345,000 on average (the game ran about 5 times too slow
  on vAmiga); now 34,200 on average, slowest frame 69,900, 99 % below 52,800. The work starts after the last
  display line; until the next picture starts there are about 50,000 cycles without bitplane DMA, so most frames
  finish there. Steps: paddle and backgrounds with the blitter, no hidden division in the register macro, palette
  only on changes, shadows per row, HUD per character, 16-bit core state, data addresses fetched once, the changed-
  cell list instead of scanning 176 cells. 2026-12-03, with explosion, drops and hole: 48,100 on average in the
  profile, of which about 8,800 is the CPU `clear6` of the test build, so about 39,000 on the real machine; the drops
  first took 68,000 on the CPU, with the blitter 3,800. Left slide-out: at most 70,000 per frame (was 206,000).

## Amiga: missing features (work list, 2026-12-03)
Reference: the Rust core / HTML game (`compose()`, `render()`, sound events, `flow.rs`). The core already computes
all of the game screen's logic; most items below are only display, sound or input on the Amiga side.

Game screen, display (A1-A6 and I1 done and confirmed on vAmiga, 2026-12-03):
- [x] A1 Paddle explosion after a lost life: 18 frames 48 x 16 at x = 32 + exp_x, y 170 (data: `explosion.json`,
      cookie cut like the paddle), in the phase `CG_EXPLODE`.
- [x] A2 Side drops (MakeBlitz): the two animated drops at the bottom left / right (`drop.json`, window `cur_d0`,
      frozen while the door is open), and the cleared shadow byte column next to the right one.
- [x] A3 Enemy hole in the top border: hole frame `hole_frame` (48 x 7 at x 96, y 0, `enemy.json` hole), stays.
- [x] A4 "GAME PAUSED" text (colour 31, OR into all 5 planes at 80, 150) while paused; removed afterwards.
- [x] A5 POINTS field: the real points again; the time measurement on key T.
- [x] A6 Picture during level changes: check the order (fade out, new picture, fade in) against the HTML game;
      the slide-out through the side openings (paddle leaves behind the frame).
- [x] A7 Coconut bonus screen ("ADDING BONUS TO YOUR SCORE", black, count, `CG_CCNBONUS`; 2026-12-04).

Game screen, sound (S1, S2 done and confirmed on vAmiga, 2026-12-04):
- [x] S1 Sound effects of the core's events: brick, wall, paddle, explosion (2 channels), bonus caught (Harve),
      laser shot, enemy (SpritePlopp, periods 180 / 120), each cut after its frame count, a new one on the same
      channel restarts it.
- [x] S2 Level end: Harve on all 4 channels (2 with offset 2000), score count sound after the coconut game (looping,
      changing period; heard only once A7 / F6 exist).

Input:
- [x] I1 Keyboard (CIA-A serial port, raw key codes): Esc (end the game), Space (pause), and the test keys of the
      ports (cheat C, X/Y levels, M magnet bonus (v2), O three balls (v2; was the second paddle), D, E/N, 0-5, L, K, S, R).
- [x] I2 Mouse: 2 counts = 1 paddle pixel, as MouseHandler; the speed feels right on vAmiga (René, 2026-12-04).

Other screens and the flow (F1-F5 done and confirmed on vAmiga, 2026-12-03 / 04):
- [x] F1 Flow like `flow.rs`: intro 1 -> intro 2 -> menu -> game -> hall of fame -> menu; idle menu: demo and hall
      of fame in turns; loading pauses (2026-12-04).
- [x] F2 Intro 1 and intro 2 as C ports of the Rust screens with the original display setup; intro 2 music with
      the original player (2026-12-04, confirmed on vAmiga).
- [x] F3 Main menu (stage selection, options, idle timer), menu music (2026-12-04).
- [x] F4 Hall of fame: list, scrolling, new high score with Herby and the name entry; saving the list to disk
      (trackdisk write, like SaveHiScore).
- [x] F5 Demo mode (the core has it: `CgOptions.demo`).
- [x] F6 Coconut game (the core hands over in `CG_COCONUT`): C port of `coconut.rs` with the original display
      (`coconut.c`, 2026-12-04, confirmed on vAmiga); reuses the game's memory, the game reloads its data.

Technical:
- [x] T1 Disk access after the take-over: the OS gets the machine back for each transfer (`hw.c`).
- [x] T2 Memory: one data block per screen, loaded when the screen starts. All blocks LZ-packed on disk
      (2026-12-04); the game's pictures and stages are separate packed files, read when needed.
- [x] T3 Inspect the memory use (2026-12-04: about 29 KB of $11000..$7C000 free in the game, about 18 KB in intro 2;
      largest free piece under 10 KB). Done: the game's pictures as separate files (the game has about 150 KB free,
      139 KB of it at $496B4..$6C400), the intro 2 Herby frames trimmed (86 KB -> 49.5 KB; intro 2 has about 39 KB
      free, mostly $59550..$5E800), the music player relocated to $24000 and the code limit raised to $24000 (code +
      data end at $1F4FC: 19 KB free). $11000..$12000 (checked 2026-12-05): unused, 4 KB.
      The bootblock reserves $11000..$7C000 like the original, whose bootblock loaded intro 1 to $11000 (intro 2
      and the game to $12000); our program starts at $12000, the intro 1 block lies at $24000. The stack is the
      one the OS gave the boot code (start.s sets none); the AllocAbs of the range only succeeds when no part is
      allocated, so it lies outside (the $11F00 of the emulator tests is their own). $100..$126 are used by the
      emulator test builds only (HITEST, CCNTEST, PROFILE), $7C000 by the hall of fame test only. Done 2026-12-16: the program
      starts at $11000 (+4 KB: LOADADR, link.ld, the cut in amiga.sh, the test harnesses, the hall of fame list and
      the blocks 4 KB further up the disk). If code space gets short again: tables into the data blocks, code loaded per screen, 16-bit variables. Since the C music player
      (2026-12-05) code + data end at $2099C: 13.9 KB free below $24000.

## Size and speed of the core (68000, vbcc -O=1)
- Code of the core about 10.5 KB, state 2.3 KB.
- `emu_compare.py --profile` samples the program counter (a copy built without `static`, so every function has a
  symbol) and reports the core's cycles per frame without the test loop. The emulator counts CPU cycles only; a real
  A500 also loses cycles to the bitplane DMA. `--profile --worst N`: the N slowest `cg_step` frames, each with its
  functions in raster lines (454 cycles), then those frames' functions together (where the logic peaks go).
- 2026-12-02: 50,300 cycles per frame before, **10,400 after** the optimisations (7 % of a PAL frame of 141,800
  cycles; average over 3000 frames, seed 7). Optimisations, all checked with both comparisons (Rust: 14 runs incl.
  the bonus test row; 68000: 6 runs):
  - `flash_step` skips the 176-brick loop while no brick flashes (`fl_any`);
  - `update_score` recomputes place / points only when the score changed (`pos_score`; v2 #27: a rising score steps
    the place up from the last one, `position_up`, instead of searching the list from place 1);
  - `power_step` rewrites the 25 tower colours only when the shown level changes (`pw_d0`; every other change of
    `pw_col` resets it);
  - no 32-bit division at run time: pointer rounding with shifts,
    `pic_no & 7`, `home()` with a shift;
  - `enemy_hit`: one mask comparison per ball row instead of a function call per pixel (the enemy always lies
    inside the window horizontally, so only rows are clipped).
- 2026-12-31 (`emu_compare.py --profile`, HARD script 1 seed 7): 10,289 cycles per frame. The slowest frames: a level
  start, ~297 lines, almost all `load_level` (263; one lost frame per level: a candidate to prepare during the level
  end's fade); in play at most ~100 lines (`row_empty` / `brick_box` 27, `move_ball` 9, `brick_hit` 6). The brick
  counter (`CgGame.nbrk`, #134): `bricks_left` / `foe_few` without a scan, `foe_few` no second box a frame: 99 % of
  `cg_step` −8,000 cycles (script 0, HARD seed 11). The Amiga's logic peaks (bench: 306..312 lines) are mostly not the
  core: the display's DMA, the catch-up step's second `cg_step`, copper / sprites / colours / sound (not measured
  apart yet: stamps in the logic phase would show it).
- vbcc `-O=2` makes the code twice as large and slower (18,100 cycles), `-O=3` gains nothing (10,300): stay at `-O=1`.
- The 16-bit state (see Layout) and the changed-cell list came later; both comparisons still identical (2026-12-02).

## Next (to decide)
0. Moving everything to the C core: steps 1 (game screen), 2 (the other screens) and 3 (flow and mixer) done
   2026-12-05; step 5 (Rust removed, iOS on the C bridge) done 2026-12-05; step 4, the web version on WebAssembly,
   done 2026-12-05 (René: "web version looks ok"; built with wasi-sdk, see TODO). The desktop front end is C on SDL2 since 2026-12-05 (`crack-app` removed); iOS is
   Swift over the C bridge `port/ios/CrackCore`.
1. The rest of the Amiga version: the reload after the coconut game (T3 memory done 2026-12-05).
   Reload after the coconut game (René on vAmiga, 2026-12-04): 10 s with the pictures in the game block; 8 s with
   the pictures as separate files (level change 1-2 s); 6 s with the motor on between the reads (`disk_keep`). Estimates per step: game block 84 KB packed about 3 s (at most about 27 KB/s from the disk),
   stage about 0.5 s, picture about 1 s, motor spin-up about 0.5-1 s per read (now once), unpacking about 0.5 s.
   Options for later:
   - Reload only the samples: the samples first in the game block and a packed file of their own (about 50 KB);
     the coconut game covers only the game screen + the samples ($20000..$3C1CA: its two pages) and the memory
     above the block ($496B4..$78000: its block, also PICBUF / STAGEBUF). Afterwards only the samples, the stage
     and the picture are read (about 70 KB instead of 105 KB, about 1-1.5 s less). Tight: the coconut block must
     shrink by about 3 KB (background without the 16 spare rows: the restore then needs its own plane stride) and it
     needs a loader that reads the packed file into the free page area (no room above the block to unpack in place).
   - The coconut game single-buffered (one page, drawn in the vertical blank before the beam reaches Herby): 54 KB
     less; flicker risk, the original is double-buffered.
   - Restore the coconut bobs from saved backgrounds as DrawBobs2 does (about 12 KB) instead of the background copy
     (54 KB): the background loaded straight into a page and copied into the other.
   - Disk layout: the game block, stage files and pictures next to each other (fewer seeks; small gain).
   - An own MFM track loader instead of trackdisk.device (full tracks, no OS hand-over): the fastest, much work.
2. The C music player: on the Amiga and in the desktop / iOS / web app mixer since 2026-12-05; the HTML pages play
   MP3s rendered from it (intro 2 songs A / B; song B also in the menu and the hall of fame, `port/web/index.html`).
   Options for the peak ticks if needed: `do_patterns` itself, instrument numbers (a jump table; needs a song
   format change, not wanted for now).
3. Done for the game screen (2026-12-05, see "Software renderer"); next: the other screens in portable C (step 2),
   the flow and the mixer (step 3), the web version as WebAssembly (step 4). Before: switching the desktop / iOS apps (and maybe the web version as WebAssembly) to the C core, with a software
   renderer for the display model; the pixel comparison against the Rust core decides.
