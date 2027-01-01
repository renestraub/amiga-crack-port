# Amiga frame budget and bench (verify every drawing change)

Moved from `CLAUDE.md` (2026-12-30), which keeps the short form. Bench usage: also `docs/BUILD.md` "Amiga frame bench".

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
  setup and blit do not overlap with nasty on, see below). Rules for vbcc code in the drawing: no multiplications (it widens them to 32 × 32,
  ~200 cycles: `Y40`, shifts, pointers stepping by `PLANE`), no indexed loops (32-bit index math), a loop needing
  many pointers in a function of its own (else they live on the stack, ~120 cycles per pass), `BWAIT` macro (no
  call). From line 44 the 6-plane DMA slows the CPU further: anything past the limit costs more.

## Drawing speed-ups measured (2026-12-31; B built 2027-01-01, the others not)
Measured on `bench/blit-setup` (local; the experiment as a patch: `_backup/bench_blit_setup_2026-12-31.patch`, git
ignored: `bench_micro` items, `ball_copy_b` / `ball_blit_b`, the interleaved scratch blits at `$70000`, the free-box
counter `bench_free` at `$160`, the `vbench.cpp` line; its `emu_compare.py --profile --worst N` is merged, #143).
Colour clocks per call, ball 1's box (2 words × 9 rows), in the border:

| Job | planar now | setup tuned | interleaved (1 blit) |
|---|---|---|---|
| ball copy (save / put back, 6 planes), nasty on | 1064 | 978 | 594 |
| same, nasty off | 991 | 910 | 549 |
| ball cookie cut (6 planes), nasty on | 1289 | 1161 | 815 |
| same, nasty off | 1205 | 1169 | 788 |
| paddle restore (8 × 4 words, 5 planes), nasty on / off | 1166 / 1144 | | 523 / 574 |

- **Blitter nasty** (`DMACON` `$8640`, set once in `sys_takeover`, never changed): off, the CPU computes the next
  blit's addresses while a copy (A→D) runs: whole-game drawing −2.5 lines a frame with three balls (both benches);
  the cookie cut (ABCD, every bus cycle) gains nothing; a long single blit (interleaved) is slower with nasty off
  (the wait loop takes its cycles). Per blit type if at all.
- **Setup tuning:** the blitter registers as a struct through one pointer (`volatile BlitRegs *`, pointer fields, no
  `(cg_u32)` casts) makes vbcc write `move.l a5,(16,a2)`; per-ball values read once; a count-down loop. −8 / −10 %
  per call, ~1–1.5 lines per ball. A byte pointer with offsets made vbcc worse (`lea` + indirect writes): check the asm.
- **B: put back from the picture.** A ball box away from the bricks lies on the picture alone (5 planes of `MEM_G_PIC`,
  plane 6 empty there): put back from the picture + clear plane 6, no save. Measured (`bench_free`): 86–88 % of all
  drawn boxes are free, 85 % in frames with three balls, 70–78 % of the frames with a ball need no save at all.
  Saves ~4.7 lines per free box (the 6-plane save), ~12 lines a frame with three balls. Not free: a brick (also
  fading), the scaffold or an EASY mark in a cell under the box or 2 px up / left (the bricks' shadows), y < 9 (top
  wall, hole), rows 191..199 (life icons), the pause / continue box, the rubble effect. The box never reaches word 13
  (the gate). Paddle and explosion are put back and drawn after the balls every frame: no conflict. Rule to keep:
  nothing lasting may be drawn into a free box between its save and its put back. Redrawing the bricks under the box
  instead of saving does not pay (≥ 6 blits a cell).
  **Built 2027-01-01** (`game.c`: `ball_src` set in `ball_box`, `ball_pic_back`, `ball_back`; while a scaffold stands
  every box in the brick area is saved, which is cheaper than comparing cells). Bench vs the version before, drawing
  with three balls: plain −6.6 lines average / −7.1 median, laser + enemies −6.9 / −8.5; one ball about −3. Frames
  over 313 lines without the rubble effect: plain 28 → 16, laser + enemies 103 → 87. Less than the ~12 estimated:
  the blits do save 11.5 lines, but the free test costs part of it (as a function of its own 5.3 lines for three
  balls; now inside `ball_box`, only the cells its brick lookup has not read). Frames that save every box
  (rubble, pause) pay the extra code without the gain: the `RUBBLE=1` bench draws +2..+4 lines at its 95 % / 99 % /
  max. Checked with a temporary comparison of every free box with the picture (five bench modes, ~56,000 boxes, 0
  wrong; 220 wrong with the brick test switched off).
- **`ball_box` cheaper** (built 2027-01-01): one struct per ball (`BallBox`, fields at `d16(An)`) instead of an array per
  value, 16-bit math (`cg_u16`, every shift cast back: else vbcc widens to 32 bits), the usual box as constants. Three
  calls 17.6 → 12.1 lines, the put backs, shadows and balls ~2.5 lines less too. Bench, drawing with three balls: plain
  84.8 → 74.9 lines, laser + enemies 88.2 → 79.0, one ball −3..−4; `RUBBLE=1` frames over 313 lines during the
  effect 182 → 112. Same values as before: 36 million positions on the host, 169,000 calls in the emulator. The rest
  (~1,300 cycles a ball: arguments, saved registers, field writes) needs assembler.
- **Interleaved screen** (a row's 6 planes one after another: plane offset 40, row stride 240, `BPL1MOD` / `BPL2MOD`
  200; memory: the same 48 KB screen, only the masks ×6): one blit instead of one per plane, −35..−55 % per job,
  ~6 lines per ball, ~18 lines a frame with three balls; plane-6-only jobs (shadow, `clear6`) gain nothing; CPU writes
  get `d16(An)` per plane. The ball's plane 6 (`D = ~A & C`) is the cookie cut with an empty image plane: one blit.
- **Lost frames** (`frames.csv` of the `v2` benches, each frame shortened by the saving): plain 52 → 41 (−12 lines) /
  34 (−18); laser + enemies 180 → 131 / 114. They are over by a median of 28–30 lines (up to 74): most need the logic
  cheaper too (see `docs/C_CORE.md`; the brick counter #134 took −8,000 cycles off the 99 % of `cg_step`).
- **`BWAIT`'s dummy read** (checked 2027-01-01): vbcc dropped the first `(void)REG(DMACONR)` (none of the 42 waits in
  `game.s` had it). It does not matter: between any `BLTSIZE` write and the next busy test lie at least 8
  instructions (~40 CPU cycles; the early Agnus sets BBUSY one cycle late). The macro now has the single read only
  (same `game.s`, same ADF); a wait straight after a `BLTSIZE` write would need a real `tst.w`.

### Pre-checks before building one of them
- B (done 2027-01-01, patch `_backup/bench_ball_free_precheck_2027-01-01.patch`): 85–86 % of the boxes free, 83–84 %
  with three balls, 84–85 % in a screen's first 1500 frames; put back from the picture 874 clocks, from the buffer 1063.
- Interleaved: the experiment's items 1..6 again; `SNAP` pictures of the current build as the reference (every step of
  the conversion must give identical pictures); `check_memmap.py` with the repeated masks.
- Both: `make amiga-bench BASE=HEAD` plain and `LASER=1 ENEMY=1`, compared per number of balls (`report.txt`), not by
  the overall average (another build plays another game).

### Plan (René 2026-12-31: after the level-bot alignment; it does not change the game, only the Amiga's timing)
1. B in `ball_box` / `update_display`: done 2027-01-01.
2. Interleaved, in steps with identical `SNAP` pictures after each: screen layout + copper (bitplane pointers,
   modulos), then balls, paddle / explosion, bricks + shadows, HUD / lives / gate / hole, `rubble.s`, the frame and
   picture data (`tools/assets/make_*.py` for the Amiga, `lz_unpack`, the background loading of the next picture).
3. Nasty and the setup tuning per blit type, measured on the interleaved code.
