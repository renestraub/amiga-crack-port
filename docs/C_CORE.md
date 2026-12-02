# C core and new Amiga version (prototype, branch `c-core`)

Goal (René, 2026-12-02): one game core in portable C as the base for all versions (desktop, iOS, web, and a new
Amiga version), so that features and bug fixes reach every platform. Decision: the core is C instead of Rust; the
Rust apps keep their front ends (window, audio, iOS) and later call the C core. Until then the Rust core is the
reference.

## Layout
- `port/core/cg_game.h`, `cg_game.c`: the game screen logic (all phases, ball, bricks, bonuses, laser, enemies,
  power tower, lives, level change, coconut game hand-over), translated function by function from
  `port/rust/crack-core/src/game.rs`. C99, no system headers, no `malloc`, no floating point (pointer positions in
  1/256 pixel, rounded like Rust's `f64::round`). The state is one struct (`CgGame`), the data is passed in as memory
  blocks (`CgAssets`: stage files, `Bahn.raw`, `enemy.bin`, hall of fame scores). No drawing: the core keeps the
  display model (grid, flash frames, sprite positions, power tower colours, hole frame, counters, a list of the
  brick cells changed since the platform last drew them: `dirty`, `dirty_n`, `dirty_all`) and reports sound
  events. State fields are 16-bit where the values allow it (32-bit: scores, pointer positions, seed, frame,
  `waiter`, ShapCNT); on the 68000 a 32-bit access costs two bus cycles.
- `port/assets/game/bin/enemy.bin`: the enemy data for C (big-endian words, written by `make_game.py`).
- `port/amiga/`: Amiga side. `boot/boot.s` = bootblock (like the original: `AllocAbs` $11000-$7C000, loads the
  program from block 2 to $12000 with trackdisk, jumps to it with a1 = IORequest, a6 = ExecBase); `start.s` =
  program start (keeps a1/a6, clears the BSS, calls `main`); `runtime.s` = `__divs` (vbcc's 32-bit division) and
  the OS calls `td_read`, `td_motor_off`, `forbid`; `test/colours.c` = boot test (colour bars, left click = green
  screen); `game/main.c` = the game screen (see "Amiga game screen"), `game/gamedata.h` = its data entries.
- `port/tools/amiga/make_gamedata.py`: the game data block from `port/assets/game` in Amiga format (bitplanes,
  palettes, copper events, colour cycle lists, tiles, paddle, font, stages, paths, enemies, hiscore, bonus sprite,
  life icon), 350 KB. `make_adf.py`: bootable ADF (bootblock + checksum + program, `--data` block at disk offset
  `$10000`). `port/scripts/amiga.sh` builds `build/amiga/colours.adf` and `build/amiga/crack.adf` and checks that
  program + BSS end below the screen ($1A000).

## Tools (built from source in `.tools/src`, git-ignored)
vasm (`vasmm68k_mot`, GitHub mirror StarWolf3000/vasm-mirror), vlink (mirror Leffmann/vlink), vbcc
(`www.ibaug.de/vbcc/vbcc.tar.gz`, `make TARGET=m68k`; answer the type questions: `int` for 32 bit, `long` for 64
bit on the Mac). The official vasm/vlink server (sun.hasenbraten.de) answered 403 on 2026-12-02. C for the 68000:
`vbccm68k -c99 -cpu=68000 -O=1 -I<dir>` -> vasm `-Fvobj` -> `vlink -brawbin1 -Ttext 0x12000` (start.o first).
machine68k (68000 emulator, `.tools/venv`) for the emulator test below.

## Tests
- `port/core/test/compare_trace.sh [--seed N --frames N --script follow|wave|catch|catch-even --keys f:k,...
  --coconut --demo --stage X --level N]`: C core (Mac build) against the Rust core, one state line per frame
  (`trace.c` / `crack-core/examples/trace.rs`, Rust `Game::trace()`), including sound events.
  Result 2026-12-02: identical in all runs, about 280,000 frames: stages A, C, F, O; follow/wave/catch scripts;
  demo; the bonus test row (`CRACK_TEST_BONUS=all`: bonuses 9, 11, 12, 17 caught, laser); keys (cheat, next and
  previous level, pause, lose life, sizes, door, enemy, sound, restart, quit); coconut game with bonus count.
  Covered: 205 enemies, level changes, slide-outs, game over, every phase.
- `port/core/test/emu_compare.py [--seed --frames --script 0|1|2 --stage --level --demo]`: the same C code compiled
  with vbcc runs in the 68000 emulator and is compared with the Mac build (32 values per frame,
  `test/emu_trace.c`). Result: identical (3000 frames, seed 7). `__divs` checked against Python: 20,013 cases.

## Amiga game screen (`port/amiga/game/main.c`, 2026-12-02)
Runs at 50 Hz on vAmiga (A500, Kickstart 1.3, 512 KB chip RAM, PAL), confirmed by René.
- Start: the program loads the data block (table first, then all of it) to $26000 with trackdisk while the OS runs,
  switches the motor off, `Forbid`, interrupts and DMA off, blitter DMA on at once (the first screen build blits),
  then bitplanes, copper and sprites. Memory: program + BSS $12000..about $18600, screen (6 planes x 8000) $1A000,
  data $26000..$7B800 (inside the $11000..$7C000 the bootblock reserves).
- Display as in game.s: 320 x 200 lores, 6 bitplanes = Extra Half Brite (plane 6 = shadow). Copper list: palette
  at the top, then the colour events of `frame_data` per line (power tower, colour cycling), written each frame
  into the list; the static palette (base, level colours, picture, enemy colours 21/22, fade) only when it changes.
  Fades: faded palette, no per-line changes (copperl2).
- Blitter: picture copies (screen build, empty brick cells, paddle background, life icons; `restore`), clearing the
  shadow plane (`clear6`), the paddle (cookie cut with shift as `DrawSchlaeger`, 5 colour planes + shadow D = A|C;
  4-word blit with BLTALWM = 0, clipped at x 208 by a narrower blit whose last word is masked to the visible bits so
  the shifter carries nothing into the next row). CPU: brick tiles, HUD digits (only changed characters), level
  number, life icons, shadows, the paddle while it slides out on the left. `bwait()` before every blit and before
  the CPU draws into the screen.
- Shadows: `ShadowAll` at a level start and whenever a brick appears in an empty cell (restart, new level with the
  same picture); for removed bricks one `Shadow` pass per changed row, as `DrawBlock` of game.s. Tested in Python on
  all levels of stages A-G: one pass per row equals `ShadowAll` for removed bricks (5,178 single, 2,884 multiple
  changes); for added bricks it does not (old shadow bits stay), hence `ShadowAll` there.
- Sprites as in game.s: 0/1 balls, 2 enemy, 6 laser shot, 7 falling bonus (data copied each frame).
- Input: mouse counter JOY0DAT (2 counts = 1 paddle pixel, `cg_pointer_rel`), left button CIA-A PRA bit 6.
- Time measurement (like `IFD TIME`): the border is red while the frame's work runs; the POINTS field shows the
  most raster lines one frame needed during the last second (debug, not the points).
- Not yet: explosion, side drops, enemy hole, slide-out picture, texts (GAME PAUSED, game over), the coconut game
  and its bonus screen, sound, keyboard, other screens (intros, menu, hall of fame). After a game over a new game
  starts by itself (like the Rust core).
- `port/amiga/test/profile_game.py [--frames N --slow [cycles] --lose F]`: the game built with `-DPROFILE=N` (no OS,
  data preloaded, the mouse follows the ball, `--lose F`: from frame F the paddle stays left -> game over, restart)
  runs in the 68000 emulator: cycles per function, the slowest frames, and with `--slow` the frames above a limit
  with their game phase and hot functions. The emulator has no blitter (blits do nothing, `clear6` uses the CPU in
  this build) and no DMA. The build writes the frame number, phase and the address of the game state to
  $100/$104/$108.
- Speed (CPU cycles per frame, without DMA): first version 345,000 on average (the game ran about 5 times too slow
  on vAmiga); now 34,200 on average, slowest frame 69,900, 99 % below 52,800. The work starts after the last
  display line; until the next picture starts there are about 50,000 cycles without bitplane DMA, so most frames
  finish there. Steps: paddle and backgrounds with the blitter, no hidden division in the register macro, palette
  only on changes, shadows per row, HUD per character, 16-bit core state, data addresses fetched once, the changed-
  cell list instead of scanning 176 cells.

## Size and speed of the core (68000, vbcc -O=1)
- Code of the core about 10.5 KB, state 2.3 KB.
- `emu_compare.py --profile` samples the program counter (a copy built without `static`, so every function has a
  symbol) and reports the core's cycles per frame without the test loop. The emulator counts CPU cycles only; a real
  A500 also loses cycles to the bitplane DMA.
- 2026-12-02: 50,300 cycles per frame before, **10,400 after** the optimisations (7 % of a PAL frame of 141,800
  cycles; average over 3000 frames, seed 7). Optimisations, all checked with both comparisons (Rust: 14 runs incl.
  the bonus test row; 68000: 6 runs):
  - `flash_step` skips the 176-brick loop while no brick flashes (`fl_any`);
  - `update_score` recomputes place / points only when the score changed (`pos_score`);
  - `power_step` rewrites the 25 tower colours only when the shown level changes (`pw_d0`; every other change of
    `pw_col` resets it);
  - no 32-bit division at run time: pointer rounding with shifts, `div10()` (x * 205 >> 11, exact up to 1028),
    `pic_no & 7`, `home()` with a shift;
  - `enemy_hit`: one mask comparison per ball row instead of a function call per pixel (the enemy always lies
    inside the window horizontally, so only rows are clipped).
- vbcc `-O=2` makes the code twice as large and slower (18,100 cycles), `-O=3` gains nothing (10,300): stay at `-O=1`.
- The 16-bit state (see Layout) and the changed-cell list came later; both comparisons still identical (2026-12-02).

## Next (to decide)
1. The rest of the game screen on the Amiga (explosion, drops, enemy hole, texts, sound with Paula, keyboard),
   then the other screens.
2. Switching the desktop / iOS apps (and maybe the web version as WebAssembly) to the C core, with a software
   renderer for the display model; the pixel comparison against the Rust core decides.
