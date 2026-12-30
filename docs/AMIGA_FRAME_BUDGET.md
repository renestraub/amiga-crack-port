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
  setup and blit do not overlap). Rules for vbcc code in the drawing: no multiplications (it widens them to 32 × 32,
  ~200 cycles: `Y40`, shifts, pointers stepping by `PLANE`), no indexed loops (32-bit index math), a loop needing
  many pointers in a function of its own (else they live on the stack, ~120 cycles per pass), `BWAIT` macro (no
  call). From line 44 the 6-plane DMA slows the CPU further: anything past the limit costs more.
