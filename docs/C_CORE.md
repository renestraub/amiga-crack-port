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
  display model (grid, flash frames, sprite positions, power tower colours, hole frame, counters) and reports
  sound events.
- `port/assets/game/bin/enemy.bin`: the enemy data for C (big-endian words, written by `make_game.py`).
- `port/amiga/`: Amiga side. `boot/boot.s` = bootblock (like the original: `AllocAbs` $11000-$7C000, loads the
  program from block 2 to $12000 with trackdisk, jumps to it with a1 = IORequest, a6 = ExecBase); `start.s` =
  program start (keeps a1/a6, clears the BSS, calls `main`); `runtime.s` = `__divs` (vbcc's 32-bit division);
  `test/colours.c` = boot test (colour bars, left click = green screen).
- `port/tools/amiga/make_adf.py`: bootable ADF (bootblock + checksum + program); `port/scripts/amiga.sh` builds
  `build/amiga/colours.adf`.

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

## Size and speed (68000, vbcc -O=1)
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
- Not measured yet: the worst frame (e.g. a level start); the average is what the emulator gives so far.

## Next
1. Amiga backend for the game screen: copper list with the palette and colour changes, bitplanes (frame, picture,
   bricks with the blitter), hardware sprites (ball, bonus, enemy, shot), mouse, loading the data from disk;
   timing per frame on vAmiga.
2. Then decide how to continue (other screens, sound, switching the desktop / iOS apps to the C core).
