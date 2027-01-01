# v2 ball model (items 8, 12, 36 of GAMEPLAY_IMPROVEMENTS.md)

Branch `feature/ball-model` (from `v2`). Status: **implemented** (C core, software renderer, Amiga), to be tried by
playing. Decisions (René 2026-12-11): v2 replaces the original ball behaviour (the classic one is `main` / v1.0.0, no
switch); the paddle sets the angle by the hit position only; one fixed speed, 3.0 px per frame (a bit slower than
the original's typical 3.6); walls at the field edges; a leading side on two bricks hits both; the ball stays 6 × 6
(item 47, the 8 × 8 outline ball, comes later and adapts the collision).

## What the original does (summary of `ball_physics.md`)
- Position in hardware-sprite units: x in 2-pixel steps, y in 1-pixel steps, 8-bit wrap.
- dx is always ±1 (2 px per frame), dy 1..5 px per frame: about 5 directions, and the speed depends on the angle
  (2.2 to 5.4 px per frame). With so few directions the ball falls into repeating paths (items 2, 21).
- Two probe points per frame, the second skipped after a hit; a random ±1 push after a hit; one extra pixel down
  per destroyed brick; columns 11, 12 alias into the next row.
- Paddle: only the two edge positions change the angle (dx = ±1); the paddle's movement changes dy.
- The visible ball (sprite columns 9..14) bounces at x 38 and x 203, i.e. 6 px / 4 px inside the 32..207 field.

## The new model

### State
- Each ball is a `CgXBall` (`cg_game.h`): ball 1 is `g->b`, the others (v2: up to two more) `g->xb[]` (`xballs` of
  them). Position `x, y`: the visible ball's top-left pixel in screen coordinates, in 1/256 px (`CG_FIX`, `cg_s32`);
  velocity `vx, vy`: 1/256 px per sub-step (`cg_s16`, at most 256); `slow`, `acc`, `base`: the slowing (below);
  v2 `dent`: the ball dent, drawing only (frames left << 4 | the shape drawn now, `CG_DENT_HIT`; the end of the frame
  counts down and switches the shape, so the Amiga's drawing reads it with one AND, 2026-12-31). 16 bytes in all.
  `move_ball` and its helpers take the ball as a pointer (2026-12-24, #50; before, every other ball was swapped into
  ball 1's fields and back each frame); `swap_balls` only where a ball becomes ball 1 (ball 1 lost, the magnet catches
  another ball). `g->mb` = the ball being moved, for the falling coin's speed (`begin`).
- `CG_BALL_X(g)` / `CG_BALL_Y(g)` give whole pixels; `CgView` gets them; renderers and the Amiga `ball_box` use
  screen pixels directly (no `2h − 129`). The drawn image is still the original sprite's (ball in columns 9..14,
  rows 1..6), drawn at (x − 9, y − 1).

### Speed and directions
- One fixed speed per difficulty (René 2026-12-13, the menu's DIFFICULTY): `g->ball_sub` sub-steps per frame of
  `g->vel` each. EASY and NORMAL: `CG_BALL_SUB` (3) × 1 px (`VEL`) = 3.0 px per frame (150 px/s; EASY at 2.55 px was too easy,
  René 2026-12-13); HARD: 4 × 0.85 px (`VEL85`, 218/256) = 3.4 px. To tune it, change the sub-steps or scale a table (its comment has
  the one-line generator); every sub-step stays ≤ 1 px and the x components distinct and rising (`ball_k`).
- Exception (René 2026-12-21, item 66 of GAMEPLAY_IMPROVEMENTS.md): on EASY and NORMAL a ball turned towards the
  paddle low in the field by a brick (not a side wall) is slowed (`low_slow`): fewer sub-steps per frame, `(ball_sub * 8 − slow) / 8` on average,
  so that it needs at least 24 (EASY) / 18 (NORMAL) frames to the paddle line, down to 2 / 2.5 px per frame at most;
  flying up it gets the full speed back, 1 eighth of a sub-step per frame.
- Directions: `VEL[k] = {vx, vy}` per sub-step for k × 2.5°, k = 0..24 (0..60° from vertical; sign = direction,
  so 49 directions). The ball is never flatter than 30° from horizontal.
- **Never (nearly) vertical** (René 2026-12-12): at least `K_MIN` = 2 steps (5°) from vertical, so 45 directions are
  used. A ball at 0° was turned by no wall and mirrored straight back by a still paddle. `min_angle(k, side)` in the
  three places that can make a steeper angle: the paddle bounce (`k − d`; at 0 to the side the bend pushes it), the
  loop nudge (at 0 to the nudge's side), the start aim (the pointer jumps from −5° to +5° and back; also the start
  angle of a ball held by the magnet). New balls (bonus 16 / 17) and the enemy hit start at 10° or more; reflections keep the
  angle. No extra `rnd()` call. Test: `flow_test` `ball_never_steeper_than_5_degrees` (the aim swing; 20,000 demo
  frames and a game with a paddle swinging around the ball: before, 1,623 of 21,098 flying frames were steeper).
- **The demo paddle steers the angle** (René 2026-12-22/23, `demo_paddle`): following the ball, it bent every bounce
  steeper (the sticky bend) down to 5°: 348 of 396 demo bounces were within 15° of vertical, up to 27 in a row. Now it
  moves with a speed of its own (`demo_pv`), at most 5 px per frame (`DEMO_VMAX`), changing by at most 0.75 px per
  frame (`DEMO_ACC`), braking in time before the field's edges. Ball flying up: it follows the ball. Ball falling
  (within `DEMO_AHEAD` = 100 frames of the paddle line, `ball_land`, side walls mirrored): it goes to the landing
  point less `DEMO_LINE` = 10 frames of a sweep and waits, then sweeps through the landing point at s px per frame, so
  it is under the ball in the hit frame; the bend counts the last 4 frames of the sweep: s against the ball = 2 s steps
  flatter (s < 0 with it: steeper). s steers towards a target angle that sweeps 20..50° from vertical (steps 8..20)
  and back in about 20 s (`demo_steer`, from the frame counter: no `rnd()` call), |s| ≤ 3 (15° per bounce); a ball
  within 15° of vertical (`DEMO_STEEP` = 6) at least 2 px flatter, one 35° or less from horizontal (`DEMO_FLAT` = 22)
  at least 2 px steeper. Tries before: holding still in the last 4 frames (the bounce mirrors): 300 of 335 bounces at
  the launch angle; moving only in the last 4 frames and jumping back under the ball in the hit frame: jumpy (René).
  Demo only (the bonus auto paddle 13 and the ball waiting on the paddle: centred under the ball). Test: `flow_test`
  `demo_steers_the_angle` (15 demos, 326 bounces at 17.5..55°, none steep, at most 1 flat in a row, no ball missed;
  the paddle at most 5 px per frame, its speed changing by at most 2 px between frames).
- **The demo level and its length** (René 2026-12-23): the demo plays `art/demo_level.json` (art/README.md). It ends
  after 120 s (`DEMO_T` = 6000 frames, René 2026-12-24; before: when its power ran out, one step every 20 frames, at
  most about 96 s; the original: 10 frames, about 48 s), on a key or button press, or when the level is cleared (after
  the fanfare, the countdown and the fade). Its power tower works as in the game on NORMAL (the timed enlarge
  bonus).
- **The demo goes for the enlarge bonus** (`demo_bonus`; the only bonus it catches): when a falling enlarge bonus can
  be reached at `DEMO_VBONUS` = 3 px per frame or less and the ball's landing point after that, again at 3 px per
  frame, with `DEMO_LINE` frames left for the sweep. The landing point is known for a ball falling below the lowest
  brick row; otherwise (flying up: turned at the first brick in its way or the top wall, `ball_turn`, one brick row a
  step; among the bricks: straight down at the soonest) only about when it is back, which must leave time to cross to
  the far end of the field. While going for it the paddle moves at most 3 px per frame. Caught: 31 of 38 (by luck
  alone, longer runs: 82 of 138), no ball lost.
- **Computed, not stepped** (René 2026-12-23: the demo lagged on the Amiga while a bonus fell): where and when the
  ball reaches the paddle line (`demo_land`) and the bonus its catch rows come from the straight flight, with shift
  and subtract (`frames_for`, `udiv`) and shift and add (`times`), the side walls folding x; the first version stepped
  the ball frame by frame up to 250 frames ahead, every frame. 68000 (`emu_compare.py --demo --steps`, cg_step only,
  no DMA slowdown): frames with a falling bonus median 61,320 -> 33,080 cycles, max 91,746 (202 lines) -> 51,978 (114
  lines); all demo frames median 24,600 (the game with the catch script: 16,250, max 36,402).
- Walls, bricks and paddle reflect by negating `vx` or `vy`, so the speed stays exactly constant and no
  multiplication runs during play, which keeps the Amiga cheap.

### Movement and brick collision (sweep)
Per frame and ball, the move is split into `g->ball_sub` sub-steps of at most 1 px. Each sub-step:
1. Move x by `vx / n`. If the ball's leading side (right edge when moving right, left edge otherwise) enters a
   brick cell (at most 2 cells: the ball spans at most 2 rows), hit those bricks, undo the x move and negate `vx`
   (unless every brick hit was destroyed under `smash`). The bricks are tested only when the leading side enters
   another column (x) / row (y) (#50): the cells the ball covers hold nothing it could hit and bricks never appear
   during play, so a side still in its cells finds nothing; the same result, far fewer tests.
2. The same for y with the top / bottom edge (at most 2 columns).
3. Walls: left at x 32, right at x 208 (the field edges, where the bricks end), top at y 6 (top of the picture).
   Reflect by negating, as for bricks.
- Brick cells: 16 × 8 px, column c from x 32 + 16 c, row r from y 7 + 8 r (`BRICK_T`), exactly where every target
  draws the bricks (`cg_render.c`, the Amiga's `game.c`). René 2026-12-31: until then the logic's rows started at
  y 6 + 8 r, 1 px above the drawn bricks. A ball from below turned with its top row on the brick's bottom row, a
  ball from above 1 px early, and a side hit counted 1 px above the brick and missed its bottom row (checked pixel
  by pixel in 30,000 rendered frames: 292 ball pixels on bricks before, none after). The ball is a 6 × 6 box (its
  drawn corners are rounded off); a ball still in the fading picture of a destroyed brick is no overlap.
  The laser shot (`laser_step`, `bolt_hit`) the same: its top pixel (screen y v − 44) in these rows (before 1 px
  high: a shot flew on with its top row on a brick's bottom row), and each 4 × 5 bolt (rounded: rows 0 and 4 only
  the middle 2 px) tests the brick under its middle (row of its top) and, at the 2 of 8 positions where it spans two
  columns, under its other edge (the row below); before, only under its outer pixel, so a bolt hit with 1 px while
  3 px flew through the brick beside. 628 shots at bricks in 5 levels: each with a bolt pixel on it, no shot
  flying on with a pixel on a brick.
- After a reflection the ball leaves the cell, so a brick is not hit twice in a row. A corner hit reflects only on
  the axis that collided, as the moves are separate; a ball entering a corner exactly gets x first, then y.
- Brick effects as before (`brick_hit`, was `check_block2`; also used by the laser shot: destroy / multi-hit / indestructible flash / bonus brick starts the
  falling bonus / row clear, score, sounds), without the original's reflection side effects.
- A grazing hit does not count (René 2026-12-30/31): a side hit (step 1) of a ball steeper than angle step
  `GRAZE_K` = 4 (10° from vertical: `|vx|` below `vel[4][0]`, i.e. steps 2 and 3) only reflects the ball, as a wall
  does (wall sound, `loop_turn`; no `low_slow`): no `brick_hit`, so no break, score, flash or loop progress, for every
  brick type. Top / bottom hits (step 2) always count: at the flattest angle (60°) the ball still moves down at half
  its speed. In `BALL_SUB_STEP` (`side_any` finds the brick without changing anything), so the EASY aim mark and the
  wisp's `path_brick` follow the same rule: their trace goes on past a grazed brick. Test
  `grazing_hit_does_not_count`; 68000 logic cost unchanged (one compare when the side enters a column in the brick box).
- Removed: the random pushes (and their `rnd()` calls), the extra pixel down after a hit, the two-probe scheme, the
  column 11/12 aliasing, the 8-bit wraps.

### Paddle
- Paddle 2 px lower than the original's (René 2026-12-11: a little more time to react): top y 181 instead of 179;
  the ball heights, the bonus catch window, the laser start and the explosion moved with it (+ 2). Its shadow ends at
  y 190, just above the life icons, so 2 px is the most without moving them.
- Hit when the ball moves down with its top at y 178..181 (the original's window + 2, checked in every sub-step that
  moves y) and it touches the paddle (x 32 + MousX, `PW` wide) or comes within `PAD_TOL` = 2 px of its ends, **over
  the whole stretch the paddle moved since the last frame** (from MousX one frame ago to now: a fast paddle cannot
  jump over the ball). René 2026-12-11 (in vAmiga the ball was sometimes hard to hit: short moves too short or
  overshooting); the original and the first v2 version: the paddle now, at least 2 px overlap. The ball is put at
  y 176 (on the paddle).
- EASY (René 2026-12-21, item 65 of GAMEPLAY_IMPROVEMENTS.md): the window reaches y 183 (`PAD_Y1_EASY`), and the
  paddle pulls up to 4 px towards a ball that would just miss it, 1 px per frame in the last 6 frames before the
  landing, then goes back under the hand (`pull_step`; `mous_x` = hand + pull, `dist` = the hand's movement only).
- Amiga input delay (same report): the mouse is read just before the drawing and the paddle (and the ball waiting
  on it, and the aim pointer) is drawn at that newest MousX (`pad_now`, `ball0_x` in `game.c`): 1 frame less from
  the hand to the screen (about 1.6 -> 0.6 frames plus the display); the logic uses the same input as before.
  vAmiga adds its own delay and probably the host's mouse acceleration: check its mouse settings / a real Amiga.
- **The bounce mirrors the angle (out = in, upward), wherever the ball hits** (René 2026-12-11, after a first
  try with the hit position alone: too different from the original, the in / out mirroring was missing), **bent by
  the paddle's movement, against the direction it moves ("sticky")**: moving with the ball makes it steeper,
  against it flatter. 2 angle steps (5°) per px/frame of the paddle's average speed over the last 4 frames (`dist`
  = MousX now − 4 frames ago, `mhist`; angle index `k − d`), at most `SPIN_MAX` = 12 steps (30°), within 60° of
  vertical (a strong move with a steep ball turns it to the other side). René 2026-12-12, after comparing both with
  a test key: the sticky bend, stronger (before: in the direction the paddle moves, 1 step per px/frame, at most 8
  steps = 20°). First try: the movement of the hit frame alone, 1 step per 2 px, at most 4: René saw hardly any
  effect (and on the hosts the pointer updates at the display rate, so a single 50 Hz frame often has no movement).
  The original: any movement in the frame changes dy by one step (10..30°), moving left always makes the ball
  steeper. The original's second paddle (bonus 17; v2: removed, 17 = one more ball) does not bend it (`dist2` is never updated).
- The original's rule in detail (`checkball`, game.s; the ball moves 2 px sideways per frame, `dy` 1..5 vertical):
  paddle moving right with a right-going ball `dy − 1` (flatter, slower), against a left-going ball `dy + 1`
  (steeper, faster: 1..4 → 3, 4 → 5); moving left is meant to be the mirror, but tests `d4` (dy) instead of `d3`
  (dx), so moving left always makes the ball steeper, also with a left-going ball. Intended: with = flatter,
  against = steeper; in play, the left moves feel "sticky" (with the ball = steeper), which v2 now does both ways.
- Effect on the program-steered paddle (demo, auto bonus 13, the test scripts): it follows the ball, so it moves
  with the ball at the hit and now bends it steeper (with the bend in the paddle's direction, before 2026-12-12,
  more than half of its hits in 20 test runs ended at 60°).
- Not used (first try, replaced): the hit position picking the angle (centre straight up, the ends 60°).
- Hold bonus (12), v2 (René 2026-12-11): **it catches only while the mouse button is held** when the ball meets the
  paddle; otherwise the ball bounces as usual. A caught ball leaves with the next click (letting go of the button
  held for the catch does not launch it), or by the auto launch. On touch (iOS, René 2026-12-13) a second finger is
  the held button: while the bonus is on, a magnet zone appears on the side opposite the paddle pad (`GameView.swift`,
  `crack_magnet_on`; iPad: drawn over the picture, René 2026-12-21); a finger resting there holds the button. (Before: the paddle
  finger never holds the button, a tap is a click, so the magnet practically never caught on touch.)
- Magnet indicator (René 2026-12-11): while the hold bonus is on, the paddle's ends are blue (left) and red
  (right), as on a magnet: each end with its ring in a light and a dark shade (`make_game.py magnet_paddle`). Colours
  9..12 (brick row colours, unused below the bricks), set by four extra copper events at the paddle's top row (y 181;
  `magnet.json`); `cg_render.c` draws the paddle from `gfx.bin` section 15, the Amiga from `GD_PADMAG` (6 × 240 bytes,
  mask and shadow from `GD_PADDLE`): no extra drawing cost.
- Armed magnet (item 50, René 2026-12-12): while the magnet would catch now (bonus on, button held, no ball held by
  it, in play, not paused) the ends pulse between the plain colours (blue `$6AF` / `$24A`, red `$F66` / `$A22`) and
  a bright set (`$ADF` / `$58F`, `$FBB` / `$F44`, `make_game.py MAG_ARMED`): `CgGame.mag_t` counts the armed frames,
  `cg_magnet_glow` = a triangle of 32 frames (0.64 s), level 8 (bright, at once when the button goes down) to 2 and
  back, 0 = not armed; `cg_mix_col` mixes plain and bright by level / 8. `gfx.bin`: four more events at y 181,
  kind 4 (the bright set), mixed in by `cg_render.c`; Amiga: the magnet events are kind 4 in `GD_EVENTS` with the
  bright set after the list, `build_copper` precomputes the 9 levels × 4 colours, `game.c magnet_values` writes the
  level's 4 into their copper slots every frame (`update_copper`, not the drawing). Touch: armed while the second finger rests on the magnet zone.
  Headless: `--magnet F` (hold bonus at F, button held from F+20).
- Hold bonus (12): the ball sticks at its hit position and is aimed as at the start (René 2026-12-11): the
  pointer starts at the angle the ball would leave at (the mirrored, bent hit direction, within 50°) and swings
  towards vertical first; same release and auto release. Before: it left in the direction of that hit.
  The game runs on while the ball is held (René 2026-12-11; before, and the original: everything stopped):
  enemies, falling bonus, hole, power tower, the other balls; the enemy does not collide during the hold (it would
  turn the held ball). Another ball reaching the paddle during the hold bounces; when the hold catches one of the
  other balls, it becomes ball 1 and the others fly on. The start wait still stops the game (as WaitStart).
- Launch from the start position (beta tester, René 2026-12-11: some levels are hard to start when the ball always
  leaves the same way): **the player aims**. A pointer of 4 dots (2 × 2 px, 6..18 px from the ball's centre) above
  the waiting ball swings between 50° left and 50° right of vertical, one 2.5° step every 2 frames (1.6 s side to
  side), starting at the old launch angle 32.5° right (`LAUNCH_K`) and moving towards vertical. The click freezes its
  angle (while the button is held; the ball and the pointer still move with the paddle, René 2026-12-11: they
  stayed behind before) and the release launches at its angle. Auto launch after 15 s (`WAIT_AUTO`, 750
  frames, all difficulties; René 2026-12-24: 5 s, as in the original, and EASY's 10 s were too early) counted only while the paddle stands still: any paddle movement restarts the count, so the
  player is never rushed while moving to a spot. The count also runs while the button is held (angle locked) and
  launches then too (René 2026-12-11; before, as the original: only after the release). Not for the demo and the Auto paddle (fixed `LAUNCH_K`, as before).
  Also for a ball held by the hold bonus (see below). Hidden while a laser shot still flies (same sprite on the
  Amiga; possible when the hold bonus replaced the laser). No `rnd()` calls.
  Drawing: `cg_aim()` / `cg_aim_dots()` (core), `cg_render.c` in colour 31 (the cycling colour, as the laser
  shot); Amiga: hardware sprite 6 (the laser shot's: never both, the laser is cleared before every start), image
  rebuilt in the logic phase only when the angle changes, 1-pixel exact x (H0 bit): no cost in the drawing budget.
  The paddle 2 px lower (see Paddle) moves the waiting ball and the pointer with it.
  The dots may reach over the bamboo frame next to a wall (sprites are in front, as the shot).
- **EASY: the brick the waiting ball would hit** (item 71 of GAMEPLAY_IMPROVEMENTS.md, René 2026-12-24/25): while the
  pointer shows, `aim_trace` (from `ready_step`) moves a copy of ball 1 at the pointer's angle through the model until
  its first brick: `BALL_SUB_STEP`, the sub-step code of `move_ball` (a macro with hooks for the effects: walls,
  bricks, paddle line), so the trace cannot drift from the real path; bricks by `brick_ci` (as `brick_hit`), no
  effect, no `rnd()` call. Result `CgGame.mark[2]` (the cells, two when the side enters two bricks at once), drawn
  as the brick darkened with a white outline, steady (`cg_aim_mark`; Amiga: drawn into the bitplanes). No mark if
  the ball returns to the paddle line first, if the loop breaker could turn it at a wall, or after 1024 sub-steps.
  Stretches of 32 / 8 sub-steps where nothing can happen are taken at once (exact). Test `easy_aim_marks_the_brick_hit`.

### Other users of the ball
- Enemy collision (`enemy_hit`, `CLXDAT` emulation) unchanged, in pixel coordinates; the "shake" after an enemy
  hit picks random `VEL` entries and directions (`rnd()` calls as before: one per ball).
- Slow-ball bonus (v2, René 2027-01-01, bonus 18, `docs/BONUS_STATUS.md`): every ball at least `g->slo` eighths
  slower (30 %, `ball_base(g, 2)`), a floor next to `slow` and `wake` in `move_ball`; the EASY pull and the demo's
  landing predictions use it too (`BALL_SLOW`). 30 s (EASY 60 s), then an eighth every 12 frames back to full speed.
- Multi-ball bonus (v2, GAMEPLAY_IMPROVEMENTS.md item 11; the original's 16: one second ball, mirrored x, random
  `VEL` entry): 16 adds two balls, 17 one, up to three in all (`add_balls`). They start at ball 1's place, upward,
  10..47.5° from vertical, the first to the other side than ball 1, the second to its side. With more than one ball
  they fly at 90, 80 and 70 % of the speed (`base` of each ball: the floor of its `slow`); the last ball left
  gets its full speed back. A lost ball is gone; the last one costs a life.
- Lost: the ball's top is below y 200 (off screen; the original: sprite y > 250).
- Auto paddle (bonus 13) and demo: the paddle centre `auto_off` px beside the ball's (a new random offset −8..7
  at each paddle hit, one `rnd()` call; with the centre always under the ball, it would only go straight up).
- Amiga bench / three-ball steering (`force_balls`, `PROFILE_*`), headless and `emu_trace` scripts: in pixels.

### Platforms
- C core `cg_game.c` (logic), `cg_render.c` (ball and shadow at pixel positions); Amiga `game.c` (`ball_box`,
  steering helpers). The HTML reference pages stay the original.
- Amiga cost: logic only (≈ 3 sub-steps × 2 axes × ≤ 2 cell lookups per ball, shifts and adds, `row * 11` by
  shifts); the drawing is unchanged. Check the whole frame stays < 313 lines with `make amiga-bench`.
- Tests: `flow_test` checks behaviour, not exact scores; the demo and seeded runs change (fewer `rnd()` calls).
  `emu_compare.py` (68000 vs host build of the same code) stays valid.

## Checked (2026-12-11)
- `make test` (80 + 31 checks); `emu_compare.py` scripts 0 and 2: 68000 build identical to the host build.
- Invariants over 20 seeded runs × 30,000 frames (various stages and levels, a steered paddle, cheat on): the ball
  never inside a brick, never past a wall, speed constant (|v|² = 256² ± rounding).
- Logic cost on the 68000 (`emu_compare.py`, 1 ball, incl. the test loop): 159,220 cycles per frame vs 155,352 on
  `v2`, i.e. ~3,900 cycles (~9 raster lines) more; it runs during the picture.
- `make amiga-bench BASE=HEAD`: drawing per ball count unchanged (1 ball median 40.2, 2 balls 57.9 lines), whole
  frame max 287 < 313. One frame of 7,542 with two balls drew 124.8 lines: a row-clear brick (type 14: up to 11
  bricks redrawn in one frame, ~37 lines) together with the hole and the HUD. Not the ball model: the base run never
  hit a row-clear brick on its path. Fix with item 39 (the row breaks brick by brick) or by postponing brick redraws
  past a budget.

## Loops (René 2026-12-11, reworked 2026-12-21)
- The angle only changes at the paddle (and an enemy hit), so the ball could loop for ever between walls and
  indestructible bricks, or through a paddle standing still.
- First version (2026-12-11): `stuck` counted reflections since a brick last changed; after 20, every further wall /
  brick reflection turned the ball. René 2026-12-21: in levels full of indestructible bricks the ball bounces 10-20
  times per second, so after 1-2 s every bounce turned, also while no loop existed: hard to play.
- Now (`loop_turn`, `loop_reset` in `cg_game.c`; state `loop_t`, `loop_w`, `loop_i`, `loop_n`, `loop_h[]`, `pad_k`):
  - **Real loops are detected.** The v2 ball model is exact (fixed point), so a loop repeats the ball's state
    (position, velocity) exactly. A hash of it (shifts and xor) is kept for the last `CG_LOOP_RING` = 32 wall /
    brick reflections; one seen again = a loop: the ball turns once and the ring starts anew. A path that does not
    repeat (a dense level) is never turned. A rare false hash match only turns the ball once.
  - **Time fallback** (loops longer than 32 reflections, long hunts): after `LOOP_T` = 750 frames (15 s) of play
    without progress, at most one turn every `LOOP_GAP` = 50 frames (1 s).
  - **Progress** (`loop_reset`): a brick changed (destroyed, a multi-hit brick hit, a row clear; not an
    indestructible one), a paddle hit sending the ball off at another angle size than the last paddle hit (`pad_k`:
    the player aimed; a paddle standing still under a loop gives the same angle and the loop stays watched), a start.
  - **A turn:** 1..a angle steps (2.5° each), left or right at random, a = 1 growing every 4 turns since the progress
    up to `NUDGE_MAX` = 4 (10°); never at the paddle (the player's aim stays). One `rnd()` call per turn.
  - Cost on the 68000: 32 compares per wall / brick reflection, about +170 cycles per frame on average
    (`emu_compare.py`; the logic may run during the picture); BSS +132 bytes.
- Checked (scratch harness, not in the repo: 40 runs × 30,000 frames, NORMAL, levels 1-20 of stage A, cheat; half a
  player following the ball with a random offset after each paddle hit, half the same player freezing the paddle
  after a hit once a ball has flown 1000 frames):

  | | first version | + paddle reset (6d7f8e2) | loop detection + time |
  |---|---|---|---|
  | turns | 10,738 | 2,840 | 544 |
  | turns, levels 12-15 per run | 90-1,496 | 2-303 | 7-33 |
  | frames in exact loops | 513 | 88 | 176 |
  | runs ending in a loop | 0 | 0 | 0 |
  | brick changes | 9,333 | 9,494 | 9,332 |

  (A loop is now turned when it repeats, so its first round counts as loop frames.) `make test`, `emu_compare.py`
  (scripts 0-2, level 14) identical.
- The first version, 2026-12-11: 40 runs × 30,000 frames with a paddle standing still half of the time: frames in
  exact loops 66,442 -> 11,611, runs ending in a loop 4 -> 0.

## Open
- Start aim pointer colour (René 2026-12-11: not sure about the colour cycling): check later.
- Play-testing: done (René 2026-12-11: the gameplay is OK).
- Item 21: the loop nudge (below) breaks exact loops; long hunts for hard-to-reach last bricks without a loop
  remain (longest stretch without a score with the program-steered paddle: 7,004 frames, 140 s).

## Later, on top of this
- Item 21: slow hunts for the last bricks without a loop (item 2: done with the loop nudge).
- Item 11 (three balls), 40 (interpolated display on the hosts). Items 10 and 47: closed (René 2026-12-11).
