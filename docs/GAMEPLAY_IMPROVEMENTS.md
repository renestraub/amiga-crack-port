# Crack – Gameplay Improvement List

Living list of things the author (René) sees as deficiencies or improvement opportunities in the original 1986 Amiga game. Used later as the design input for the "Improved" mode of the new codebase (HTML demo -> macOS/iOS -> new Amiga 500 version).

**Status:** the faithful version is `main` (v1.0.0); items are implemented on the `v2` branch one by one.

Sections: **Priority** (next up), **High**, **Medium**, **Low**, **Done** (done and closed). The item numbers stay
fixed (other docs and commits refer to them); within a section the items are in number order. René decides the
section; move an item by moving its block.

## How to use this list
- Add items as they come up (new ones to Low unless René says otherwise); don't filter yet.
- Each item: short title, what is wrong/missing, idea for improvement (optional), area.
- Done items move to Done with a "Done (v2, branch / PR, date)" line.
- The classic game is `main` (no "Classic" switch on `v2`, René 2026-12-11).
- Areas: Ball/Physics, Paddle/Control, Bricks/Levels, Power-ups, Bonus (Coconut game), Intro/Presentation, Audio, UI/Score, Difficulty, Platform (touch/mouse/keyboard), Amiga constraints.
- Amiga constraint flag: mark items that may be costly on a stock A500 (CPU/chip RAM/sprites).
- "Analysis" lines are to be filled in once the source code has been analysed.

## Priority

Empty: René picks the next item (`HANDOFF.md`, "Exact next step"). Finished work: the Done section below, the
`TODO.md` done log and the PR descriptions.

## High

### 5. Rethink the enemies
- Area: Bricks/Levels, Difficulty
- Problem in the original: the enemies add no real benefit to the gameplay.
- Improvement idea: redesign completely or remove; decide after analysing what they currently do. René (later on
  v2): to be removed; the loop nudge (item 21) no longer needs them.
- Amiga cost/risk: depends on the redesign.
- Analysis: (todo) document current enemy types, movement, collision and effects.
- v2 (René 2026-12-13): enemies only on difficulty HARD (EASY / NORMAL have none; `cg_game.c do_loch`).
- v2 (René 2026-12-23): the demo always runs on NORMAL, whatever the menu's DIFFICULTY (`cg_init`), so it shows no
  enemies.
- v2 (René 2026-12-24, #46): an enemy on the paddle does nothing (was: +30 power, the falling bonus cleared); a ball
  hitting one still turns and the enemy is gone (`check_coll`). Maybe removed completely later (`TODO.md`).

## Medium

(none open)

## Low

### 20. Level editor
- Area: Bricks/Levels, Platform
- Problem in the original: the editor "Construction" (`amiga/source/constr.s`) is a separate program and not ported.
- Improvement idea: port it (desktop first) to build and change levels; maybe share levels.

### 25. Haptics (iOS)
- Area: Platform, Audio
- Improvement idea: a light vibration on paddle and brick hits (and a stronger one for the explosion); can be switched off.

### 27. Game Center leaderboard
- Area: UI/Score, Platform
- Improvement idea: a global hall of fame in addition to the local one.

### 28. Touch settings: paddle sensitivity, left-hand mode
- Area: Platform, Paddle/Control
- Improvement idea: adjustable paddle speed for the finger (`paddleGain`), and the touch pad on the left side for left-handed players.
- Left-hand mode done (v2, 2026-12-13, with item 50): "Left-handed" in the iOS Settings app (`Settings.bundle`,
  `left_handed`): the picture at the right, the paddle pad on the left (margin + left frame; `paddleGain` from the
  pad's width, 1.6..2.4), the magnet zone over the score panel. Open: the paddle sensitivity.

## Done

Done and closed items, by number.

### 1. Slightly wider paddle by default
- Area: Paddle/Control
- Problem in the original: default paddle feels too narrow.
- Improvement idea: increase default width a little; keep wide/narrow bonuses relative to it.
- Amiga cost/risk: low (sprite/bob width, hit-test constants).
- Analysis: (todo) find paddle width constants and how bonuses change them.

### 2. Playfield ratio / repetitive ball moves
- Area: Ball/Physics, Bricks/Levels
- Problem in the original: the ball tends to repeat the same movement patterns. Suspected cause: playfield size/ratio in combination with the discrete ball steps.
- Improvement idea: check playfield dimensions versus the set of possible ball directions; with continuous angles and small paddle-based variation, repeating loops should disappear.
- Amiga cost/risk: low.
- Analysis: (todo) check playfield size, step tables and whether the ball path can fall into closed loops.
- Done (v2, René 2026-12-11): the v2 ball model (item 8: 25 angles, the paddle's bend) and the loop nudge
  (`docs/BALL_MODEL.md`, Loops) break repeating paths.

### 3. Bonus falling speed
- Area: Power-ups
- Problem in the original: bonuses fall at the same speed as the ball, which makes them very hard to catch when the ball is falling too.
- Improvement idea: make bonus fall speed independent of ball speed (slower, constant). René (2026-11-26): the fall must differ from the ball's movement so that a bonus can actually be caught without losing the ball.
- Amiga cost/risk: low.
- Analysis: `MoveFSpr` (game.s) moves the bonus sprite a constant 2 px per frame (vstart +2); the ball moves dy = 1..4 (5 after a paddle-speed rule) px per frame. The bonus starts at the brick the ball just hit, so it often reaches the paddle line around the time the ball comes down again. Ideas: slower fall (1 px/frame or sub-pixel), or a short hold before it falls, so the ball and the bonus arrive at different times.
- Done (v2, PR #47, René 2026-12-20): a bonus falls at half the vertical speed the ball has at the
  hit (`cg_game.c begin`, 1/64 px; 0.75 .. 1.7 px per frame), unchanged during the fall. Hit from below, ball and coin start
  down together: the ball is played first, the coin arrives when the ball is about at the brick's height again. Not so
  when the brick is hit from above, or when the ball's angle changes a lot at the paddle. Two bonuses can fall at once
  (`CG_FALLS`, before: a second bonus brick gave nothing), a third is lost. Amiga: the second coin = sprites 0 / 1, also an
  attached pair. Rejected (René): a coin that waits above the paddle for the ball (hard to understand), a second coin
  that falls later (the hit must show at once). Test `bonus_falls_at_half_the_ball_speed`. The HTML reference keeps 2 px
  per frame and one bonus.

### 4. Ball shadow
- Area: Presentation
- Problem in the original: ball has no shadow, hard to judge its position against the background.
- Improvement idea: add a shadow under/behind the ball.
- Amiga cost/risk: medium (extra bob or sprite for the shadow; may need dedicated sprite channel on A500).
- Done (v2, branch `feature/ball-shadow`, René 2026-12-09): the ball is a bob instead of hardware sprite 0/1 (a sprite is not affected by Extra Half Brite): it lies in the playfield, darker under brick and paddle shadows, and casts a shadow 2 right / 2 down (the paddle's 3 / 3 was too far for the small ball), behind the ball and the paddles. C core: `cg_render.c` (`draw_ball_at`, `draw_ball_shadow`). Amiga: `port/amiga/game/game.c` ("the ball as a bob": one display buffer, each ball saves the 6 planes under its 9 x 2-word box and puts them back first thing next frame; the paddle blit clears plane 6 under the paddle). Enemy, laser shot and falling bonus stay sprites in front of the ball for now (enemies to be removed, bonus to become a bob: René). Two balls: two bobs. Timing (2026-12-10, after optimising the drawing and a double copper list): drawing median 72 raster lines with two balls, 90 with a dummy third ball (limit 112; HANDOFF.md, CLAUDE.md "Amiga frame budget"); a bonus bob or more bobs need interleaved bitplanes / double buffering.
- Priority: done

### 6. Level change: only the right side opening
- Area: Bricks/Levels, Power-ups
- Problem in the original: the level-change bonus opens an exit, and the player continues forward even when the paddle leaves through the left opening.
- Improvement idea (decided by René): open only the right side port, so the player can't accidentally go back a level.
- Amiga cost/risk: low.
- Analysis: (todo) find exit handling code for left and right openings and how the level-change bonus opens them.
- Done (v2, with item 46, René 2026-12-14): the door bonus (15) opens only on the right (next level), the left
  opening is dropped (`cg_game.c`: the paddle leaves only through the right door, `gate_step` / `open_door`). Only the
  cheat key Y still goes back a level.
- Priority: done

### 7. Distinct bonus sprites
- Area: Power-ups, Presentation
- Problem in the original: the player can't tell which bonus is falling and therefore which one he gets.
- Improvement idea: give every bonus type its own graphics (symbol and/or colour).
- Amiga cost/risk: medium (more graphics in chip RAM, still small).
- Dependency: item 37 (show the type already in the brick): done, its symbols (`make_game.py BONUS_SYM`) can be used here.
- Done (v2, PR #46, René 2026-12-20): the falling bonus is a round 16 x 16 coin with the symbol of
  its brick (item 37), exactly over the brick at the start: light face (colour 17, the same in every level), dark outline
  and symbol (colour 30), a thin ring in the cycling colour 31. It turns evenly all the time, half a turn in 40 frames
  (`CG_FALL_HALF`), starting with the face; the symbol narrows with the coin (`cg_game.c cg_fall_pic`: 5 widths per type,
  the 3 narrowest shared). Tried before (René): a rectangular tile with a cycling rim, a face held for 40 frames with a
  quick turn. `make_game.py bonus_coin` -> `bonus_coin.json` and section 12 of `gfx.bin`; `cg_render.c draw_bonus`.
  Amiga: 6 KB of pictures (the track and next-picture buffers moved up 8 KB, `memmap.h`); the free sprites 4 / 5 as an attached pair (colours 29..31 of the old coin's sprite 7 have no light one); it now
  lies in front of the laser shot. The catch area (item 64) is 16 px wide, as the coin's face, also during the turn. Tests
  `falling_bonus_shows_its_type`, `bonus_caught_where_it_touches`. The HTML reference keeps the old coin.

### 8. Absolute ball position from angle and speed
- Area: Ball/Physics
- Problem in the original: ball moves in discrete steps per vblank (n pixels left/right, up/down), so speed depends on the angle; at "higher" angles the ball is faster.
- Improvement idea: store ball position as fixed-point (or float in ports), compute each frame position += speed * (cos, sin) of the angle, round to pixel for drawing. Constant speed for all angles.
- Amiga cost/risk: low to medium (fixed-point math, sin/cos table lookup; no float needed).
- Analysis: dx is always ±1 (2 px per frame), dy 1..5: about 5 directions, 2.2 to 5.4 px per frame (`ball_physics.md`).
- Done (v2, branch `feature/ball-model`, 2026-12-11): `docs/BALL_MODEL.md`. Position in screen pixels × 256, one fixed speed (3.0 px per frame, René: a bit slower than the original's typical 3.6), 49 directions from a velocity table (−60°..+60° from vertical); reflections negate a component. No "Classic" switch: the classic game is `main` (René 2026-12-11).
- Priority: done

### 9. Slower start speed, speed up with level
- Area: Ball/Physics, Difficulty
- Problem in the original: ball speed is too high at the start.
- Improvement idea: start slower and increase gradually with level number.
- Amiga cost/risk: low.
- Decision (René 2026-12-11, with item 8): one fixed speed, 3.0 px per frame (the original's typical 3.6); no rise per level for now; later, if the fixed speed feels too easy. v2 difficulties (René 2026-12-13): EASY and NORMAL 3.0, HARD 3.4 px per frame (`docs/BALL_MODEL.md`).

### 10. Low-pass filtering of paddle movement
- Area: Paddle/Control
- Problem in the original: paddle position precision is limited by raw input.
- Improvement idea: slight low-pass filter (e.g. exponential smoothing) of the input to get higher effective position precision. Check latency trade-off; keep it small.
- Amiga cost/risk: low (a few fixed-point operations per frame); input device on Amiga is mouse counters.
- Closed (René 2026-12-11): not needed; the paddle feel is fine with the v2 changes (sub-pixel pointer, mouse
  capture, easier paddle hits, 1 frame less delay on the Amiga; item 12). No filter added.

### 11. Multi-ball bonus (3 balls)
- Area: Power-ups
- Problem in the original: no multi-ball bonus.
- Improvement idea: bonus that splits into 3 balls.
- Amiga cost/risk: medium (three balls to draw, test and shadow; the ball loop must be efficient).
- Dependency: item 8 (ball movement) should be done first, item 4 (shadows) multiplies the drawing cost.
- Done (v2, #23, René 2026-12-23): up to three balls. Bonus 16 adds two balls (was one second
  ball), bonus 17 one (was the second paddle, item 32), both only up to three in all (a catch with three in play only
  scores). New balls start at ball 1, upward, fanned out (the first to the other side). Catching another bonus keeps
  the balls (the original: ball 2 was gone); a lost ball is gone, the last one costs a life. With more than one ball
  they are slower and come down apart (René 2026-12-23: three were hard to keep): 90, 80 and 70 % of the speed (ball 1
  slows to 90 %, a new ball gets the fastest free one; `add_balls`, `sbase` / `xb[].base` as the floor of the ball's
  `slow`); the last ball left gets its full speed back. Symbols: 16 three balls, 17 two balls. Cheat key O: three
  balls. Core: balls 2 and 3 in `xb[]` (`xballs`), moved by swapping into ball 1; the collision tests only inside the
  box around the remaining bricks (`brick_box`). Amiga: three ball bobs (the BALL3 dummy is gone; the bench and
  `THREEBALL=1` play with three real balls). Bench (HARD, three balls ~75 % of the frames): drawing 99 % 103 lines; logic
  avg 119 lines, 0.8 % of the frames over 313 (left: several brick hits at once with a row clear, `TODO.md`).
  #27 (2026-12-23, `FRAMES=3000`): the HUD's hall-of-fame place no longer searched from place 1 at every score change
  (`position_up`): frames lost 17 -> 14 of ~2,200 (0.6 %), whole frame 95 % 256 -> 248 lines; drawing with three balls
  99 % 103, max 122 lines (1 frame over 112). Left in the slow frames: brick / ball drawing and `move_ball` (`TODO.md`).
- Priority: done

### 12. Rethink how the paddle influences the ball
- Area: Paddle/Control, Ball/Physics
- Problem in the original: the paddle's effect on the ball's angle (and maybe speed) is not satisfactory.
- Improvement idea: define a new reflection model, e.g. angle depends on hit position along the paddle, optionally plus paddle velocity; keep a minimum vertical component so the ball never becomes (nearly) horizontal.
- Amiga cost/risk: low (table based).
- Dependency: item 8; also related to item 2.
- Analysis: `ball_physics.md` "Paddle": only the two edge positions set dx; the paddle speed changes dy.
- v2 (branch `feature/ball-model`, 2026-12-11): first the hit position alone picked the angle (centre straight up, ends 60°); René: too different from the original, the in / out mirroring was missing. Now the paddle mirrors the angle wherever the ball hits, bent by the paddle's movement with less effect than the original (René): 2.5° per px/frame of the paddle's speed over the last 4 frames, at most 20° (`docs/BALL_MODEL.md`). René 2026-12-12 (after comparing both with a test key): bent against the paddle's movement ("sticky": with the ball = steeper, against = flatter), stronger: 5° per px/frame, at most 30°.
- Easier to hit (René 2026-12-11, vAmiga: short moves too short or overshooting): the paddle hit counts any touch
  plus 2 px at both ends, over the stretch the paddle moved since the last frame; the Amiga draws the paddle at
  the mouse read just before the drawing (1 frame less delay). Details: `docs/BALL_MODEL.md` (Paddle).
- Desktop (René 2026-12-11: the mouse could leave the window and the paddle stopped): the mouse is captured while a game is played (SDL relative mode; not in the demo, not while paused), the paddle follows the mouse movement as on the Amiga (`port/desktop/main.c`). Web: the same with pointer lock
  (`port/web/app/index.html`); the browser locks only on a click (the launch click, or a hint "click to capture the
  mouse") and frees the mouse on Escape; not on touch devices.
- Done (v2, PR #9 ball model and PR #14 sticky bend, René 2026-12-12).
- Still to check: the demo / Auto paddle bent the ball flat; with the sticky bend it bends it steep.

### 13. Hall of fame in the demo cycle: scroll through the list
- Area: UI/Score, Intro/Presentation
- Problem in the original: the idle hall of fame (shown in turns with the demo when the menu is idle) is a static list from the top; only the first entries are ever seen.
- Improvement idea: scroll slowly from the highest entry towards the lower ones while it is shown (e.g. a fixed number of pixels per frame, a short pause at the top, then back to the menu after the end or the time limit).
- Amiga cost/risk: low (the list window already scrolls in browse mode).
- Analysis: idle display = `hiscore/index.html?attract=1` / Rust `hiscore::Mode::Attract` (closes after 15 s); browse mode scrolls with `ListcNT`.
- Done (v2, branch `feature/hiscore-attract`, René 2026-12-13): the idle hall of fame waits 6 s at the top
  (`CG_HI_AUTO_TOP` 300 frames; René: longer), scrolls 1 text row per frame (`CG_HI_AUTO_SPEED`; 2 was too fast) down to the end
  of the list (`CG_HI_AUTO_END` 1164, as far as browse and the End key go), waits 4 s (`CG_HI_AUTO_BOTTOM`) and closes
  (1664 frames, about 33 s; the original: 750 at the top); the mouse does not scroll it, any key or button still ends
  it. Browse mode (HISCORE in the menu) and the name entry never scroll by themselves. A left click (iOS: a tap, not
  the one that stops a flick) closes the list as Esc does (not while Herby walks in or the name is typed). Browse closes by itself after 60 s without
  input (`CG_HI_BROWSE_IDLE`; keys, scrolling and buttons start the 60 s again), then the menu. Every close fades the screen to black
  (16 frames, `cg_fade_comp`: every 4-bit colour component falls by 1 per frame; until 2026-12-18 the menu's DelScrLine wipe, 4 rows per frame) and the opening fades it in
  from black (`appear`, 16 frames, every component rises by 1 per frame until it is its value; the logic runs meanwhile; Amiga `hiscore.c`: the copper's colours scaled from
  `MEM_H_COPB`, the whole picture drawn at once). The main menu and intro 2 fade the same way (16 frames in and out: every 4-bit colour component rises / falls by 1 per frame, `cg_fade_comp`, so the
  dithered gradients keep their dither longer than a proportional scaling would). The
  HTML reference keeps the original. Headless `--attract`;
  test `hall_of_fame_attract_scrolls_then_wipes`. Desktop: the mouse is captured (SDL relative mode) while the list
  scrolls by hand (`cg_flow_hiscore_scrolls`: browse, the list after a name entry), up / down without the window's edge.
  Music (René 2026-12-13): song B plays on from the menu into the hall of fame and back (no stop / restart, no
  FadeSound; into a game or the demo it still stops; after a game the hall of fame starts it). Amiga: while the OS
  loads the next screen (and unpacks it) an exec vertical blank server ticks the music (`music_irq.s music_vbl_on`),
  and `hw.c` leaves the audio DMA, interrupts and requests alone when it hands the machine over and back.

### 14. Remove battle mode
- Area: UI/Score, Platform
- Problem in the original: two players on one screen with a shared ball (both paddles anywhere, laser on the fire button, enemy bombs); hard to offer on a phone, and the ports never implemented it (the menu item starts the one-player game).
- Improvement idea: drop the mode and the menu item BATTLE MODE.
- Dependency: item 15 (same menu block); the battle-only code (`Sp5`, bombs `fspr3`, `BattleTime`, `LaserCnt`) is not needed in the new codebase.
- Done (v2, PR #12 menu rework, 2026-12-12): the menu item BATTLE MODE is gone.

### 15. Remove two player mode
- Area: UI/Score, Platform
- Problem in the original: TWO PLAYER = two paddles on a split field (left / right half), shared ball, score and lives; not implemented in the ports.
- Improvement idea: drop the mode, the menu item TWO PLAYER and the PLAYER TWO: MOUSE / JOYSTICK option.
- Dependency: item 14; frees menu lines for item 17.
- Done (v2, PR #12 menu rework, 2026-12-12): TWO PLAYER and the CONTROL block are gone.

### 16. Main menu: stage letter in the game font, with shadow
- Area: UI/Score, Intro/Presentation
- Problem in the original: the stage letter is a hardware sprite (glyph doubled in x and y, one colour) that does not match the rest of the screen.
- Improvement idea: draw the letter with the game font (`font.bin`, as in the HUD) and a shadow.
- Done (v2, 2026-12-10, PR #4): in the menu's own italic font instead of the game font (René's choice), with a
  shadow, centred after "STAGE:"; the letters in `art/menu_stage_letters.png`. Details: item 43. Since PR #12 the
  letter is a menu value drawn at run time in `art/menu_font.png` (the sheet is gone).

### 17. Main menu: hall of fame item
- Area: UI/Score, Platform
- Problem in the original: the hall of fame is only reachable with Space (or H in the ports, or the idle cycle); on touch devices there is no visible way.
- Improvement idea: a menu item HALL OF FAME (e.g. in the place of a removed item, see 14/15).
- Done (v2, PR #12 menu rework, 2026-12-12): the menu item HISCORE.

### 18. Remove the coconut game
- Area: Bonus (Coconut game), UI/Score
- Problem in the original: the coconut game interrupts the main game every 3rd level change.
- Improvement idea: drop it, with the menu option COCONUT-GAME ON/OFF (and the test key C / title bar tap of the ports).
- Dependency: it is a source of points (25 steps x +5 per nut); check the score balance without it (and the extra lives from `shiptable`).
- Done (v2, 2026-12-10, PR #6): removed on all platforms with the menu switch, key C and the title-bar tap. Details:
  item 44. Still open: the score balance without the coconut points (see the dependency above).

### 19. New levels for stages H–O
- Area: Bricks/Levels
- Problem in the original: the menu offers stages A–O, but on the disk H–O are byte-identical copies of a Stage A template; only A–G are real stages.
- Improvement idea: design new stages H–O (32 levels each), or offer only the real stages.
- Done (v2, René 2026-12-13, branch `feature/stages-a-g`): only the real stages. The menu offers STAGE A..G
  (`CG_STAGES`, `cg_game.h`), the iOS picker too, `--stage` / `?stage=` above G give G; the C builds and the Amiga disk
  no longer carry H–O (`GD_STAGE_MAP` removed). `converted/` and the HTML reference keep all 15. New stages: still open.
- Dependency: item 20 (an editor makes it easier).

### 21. "Last brick" problem
- Area: Ball/Physics, Difficulty
- Problem in the original: the last few bricks can take very long when the ball repeats the same path.
- Improvement idea: after N seconds without a brick hit, nudge the ball (small change of angle or position).
- Dependency: related to items 2, 8 and 12.
- v2 (René 2026-12-11: the ball got stuck in loops, especially in levels with indestructible bricks; only an enemy
  hit broke them, and the enemies may go): loop nudge, see `docs/BALL_MODEL.md` (Loops). It breaks exact loops.
  Reworked 2026-12-21 (René: in levels full of indestructible bricks it turned every bounce after 1-2 s): an aimed
  paddle hit is progress; a turn only when the ball's state repeats (a real loop, ring of 32 reflections) or, as a
  fallback, at most once per second after 15 s without progress. Turns in 40 test runs 10,738 → 544.
- Done (v2, PR #9 ball model; René 2026-12-12: the slow hunts for the last bricks without a loop are fine with the
  ball model and the sticky bend of PR #14).

### 22. Power tower warning
- Area: UI/Score
- Problem in the original: the paddle explodes when the power tower is used up, without warning.
- Improvement idea: the tower blinks and/or a sound plays when only a few bands are left.
- Done differently (v2, PR #46, René 2026-12-24): no warning needed, the power no longer blows up the paddle. The
  tower shows only the time left of a timed bonus (enlarge, door, laser on NORMAL / HARD, 60 s each; item 60): the
  clock ticks in the last 8 s (the lit boxes blink, the other effects quieter), the gong when the bonus reverts. An
  enemy on the paddle does nothing (the original: +30 power), a caught bonus no longer halves the power. The laser
  heats up (`las_heat`, not shown): from 180 slower fire, overheated at 230 it fires on at the slowest rate until its
  time is up. EASY: no time limits, no heat, the tower stays full. The level change's countdown stays (from an empty
  tower: always the same score, 1,160 points). The demo ends after 120 s.

### 23. Continue after game over
- Area: Difficulty, UI/Score
- Problem in the original: game over always starts again at level 1.
- Improvement idea: offer to continue at the level reached, with the score reset (like arcade machines).
- Done (v2, #19, René 2026-12-13): on EASY and NORMAL only (not HARD, not the demo / cheat).
  After the last life and the 0.5 s game over, "CONTINUE 9" / "CLICK" in the field counts down 9..0 (10 s); a click
  goes on at the level reached, its bricks as they are, with 3 lives (until 2026-12-23 with score 0; now the score is
  frozen, see below; power tower restore + flash as after a lost life); no click (or Esc): the game ends as before, its score to the hall of fame. Core phase `CG_CONTINUE`
  (`cg_game.c can_continue / continue_game`); text: `cg_render.c print_text`, Amiga `game.c draw_continue` (via the
  generalised `draw_text` of the pause text, redrawn once a second). Test `continue_after_game_over`.
- v2 (René 2026-12-23): the score is no longer reset by a continue: it stays and grows no more (`g->frozen`,
  `add_score`; no extra lives from the score thresholds, bonus 10 still adds one), so continuing or declining takes
  the same score to the hall of fame (one hall of fame for all difficulties). Its place and the points to the next
  place follow the score, so they stay too. The HUD draws these three fields' digits
  in colour 7 ($777 in every level, no copper change) instead of colour 31: `cg_render.c hud_num`, Amiga `game.c
  font_digits` (planes 0..2 only). Not by the copper: colour 31 on the score's lines also colours the falling coins'
  ring and the laser shot.

### 24. Save and resume (iOS)
- Area: Platform
- Problem in the ports: if iOS ends the app in the background, the running game is lost.
- Improvement idea: save the game state when the app is left and offer to resume at the next start.
- Done (v2, branch `feature/ios-save-resume`, 2026-12-25; René: an exact snapshot, straight into the paused game):
  when the app is left (`willResignActive` after the auto pause, again at `didEnterBackground`) a running game is
  written to `game.save` (Application Support): the whole game state as raw bytes (`CgFlowSnap`, `cg_flow.h`; the
  pointers set again after loading), guarded by a format version, the size, a layout fingerprint, the app's
  version / build / executable date and a checksum; another build's save is refused and deleted silently. At the next
  start the intros are skipped and the game shows at once, paused (a level change or explosion runs on into the pause
  box; at the continue prompt the countdown starts again at 9); a tap continues. The file is deleted once the game
  runs on, when it ends and outside the game (menu, new game). Saved: the game screen in play, at a (re)start, an
  explosion, a level change, the game over's wait and the continue prompt; not the demo, the end's fade, the intros,
  the menu or the hall of fame (a pending name entry is not saved). Sound: the game plays no music; a song still
  playing is stopped, effects start fresh. Desktop / web: not done (no need: they are not ended in the background).
  Tests: `ios_bridge_test.c` `snapshot_restore_is_exact` (NORMAL and HARD with cheat keys, three balls, magnet,
  laser, a save in the level change's slide; restored into a flow on the menu; 2,000 frames compared picture by
  picture, then the state byte by byte), `snapshot_mismatch_is_refused`, `restored_game_waits_paused`.

### 26. Game controller support
- Area: Platform, Paddle/Control
- Improvement idea: Xbox / PlayStation / MFi controllers (GameController framework on iOS/macOS, gilrs or similar on the desktop), in the spirit of the Amiga joystick.
- Closed (René 2026-12-25): not to be done.

### 29. Use the black side margins (iPhone)
- Area: UI/Score, Platform
- Problem in the ports: on a wide phone screen the margins beside the picture are mostly empty.
- Improvement idea: show the current bonus or a bonus legend there.
- Dependency: item 7 (distinct bonus sprites).
- Closed (René 2026-12-25): not to be done.

### 31. Music in the menu
- Area: Audio
- Problem in the ports: the original plays the intro 2 songs in the menu; not ported yet (open item, faithful port).
- Improvement idea: port it; optionally also music during the game (the original has none).
- Done (faithful port, 2026-12-05): song B of the intro 2 player in the menu and the hall of fame, on all platforms
  (`cg_flow.c`; Amiga `menu.c` / `hiscore.c`). v2 (PR #12): the menu's MUSIC ON / OFF. Music during the game: item 51.

### 32. Remove the reverse paddle bonus
- Area: Power-ups, Paddle/Control
- Problem in the original: bonus 17 reverses the paddle movement (the mouse works the wrong way round) when MousX is odd at the catch; with the other half of the coin flip it gives a second, mirrored paddle (`BONUS_STATUS.md`).
- Improvement idea: remove the reverse effect. Decide what bonus 17 does instead: always the second paddle, or a new bonus (e.g. item 11, multi-ball).
- Dependency: items 7 and 11.
- Done (v2, branch `feature/no-reverse-paddle`, René 2026-12-14): the reverse effect is removed; bonus 17 always gives the second paddle. The level files are unchanged (81 bricks of type 17 in stages A–G).
- v2 (René 2026-12-23: the second paddle confused more than it helped): bonus 17 adds one ball instead, up to three (item 11); the second paddle is removed.
- Priority: done

### 33. No black line between adjacent bricks
- Area: Bricks/Levels, Intro/Presentation
- Problem in the original: neighbouring bricks are separated by a black vertical line, so a row looks like single tiles instead of a wall.
- Improvement idea: draw the bricks without the gap (change the brick graphics, or draw them overlapping by one pixel).
- Analysis: (todo) check whether the line is part of the brick tiles (Back sheet, `DrawBlock`) or the background between the 16 px cells.
- Done (v2, branch `feature/game-screen-polish`, 2026-12-11): the line is colour 0 in column 0 of every brick tile, copied by `DrawBlock`; bricks widened. Details: item 45.
- Priority: done

### 34. Shadow for the life icons
- Area: UI/Score, Intro/Presentation
- Problem in the original: the small paddles showing the remaining lives (`MakeLives`, bottom right of the playfield) have no shadow, unlike the paddle and the bricks.
- Improvement idea: add the same half-bright shadow as the paddle (EHB plane, offset down/right).
- Done (v2, branch `feature/game-screen-polish`, 2026-12-11): 2-pixel drop shadow, icons moved to x 191 − 17 n, y 191. Details: item 45.
- Priority: done

### 35. Shadow for "GAME PAUSED"
- Area: UI/Score, Intro/Presentation
- Problem in the original: the pause text (colour 31, `Printtext`) has no shadow and can be hard to read on the background picture.
- Improvement idea: draw a shadow (half-bright or black, 1 px down/right) under the text.
- Done (v2, branch `feature/game-screen-polish`, 2026-12-11): 1-pixel shadow, text in colour 1 instead of the cycling 31. Details: item 45.
- Priority: done

### 36. Check the ball / brick collision
- Area: Ball/Physics
- Problem in the original: some brick hits and reflections look "unnatural".
- Analysis so far (`ball_physics.md`, "Known flaws"): only two probe points per frame and probe 2 is skipped when probe 1 hits (corner hits, tunnelling at dy=4); x advances even when probe 1 hit; a destroyed brick adds one extra y step; random +-1 pushes after a hit; columns 11-12 alias into the next row; coarse x steps (2 px per unit).
- Improvement idea: collect concrete cases (screenshots / seeds + frames in the headless HTML), then a new collision model: sweep the ball path, find the first brick edge hit, reflect on that edge (corner = both), no random pushes.
- Dependency: items 2, 8, 12, 21.
- Done (v2, branch `feature/ball-model`, 2026-12-11): sub-steps of at most 1 px, x and y moved apart, the leading side tested against the brick cells (both cells when it spans two, René), walls at the field edges x 32 / 208 (René; the original turned 6 / 4 px inside), no random pushes (`docs/BALL_MODEL.md`).
- Priority: done

### 37. Show the bonus type in the bonus brick
- Area: Power-ups, Bricks/Levels
- Problem in the original: all bonus bricks (types 9..17) look the same (Back brick 9 with a small cycling bar), so the player can't aim for a wanted bonus or avoid an unwanted one.
- Improvement idea: mark the type on the brick, e.g. a small symbol or letter, or a colour per type for the bar; the same symbol as the falling bonus (item 7).
- Analysis: `DrawBlock` draws every type > 8 as brick 9; the bar is colour 31 (copper colour cycling).
- Dependency: item 7.
- Done (v2, PR #40, René 2026-12-20): a symbol per type in `#777` on the light brick (black was too
  much contrast): laser = two shots, life = heart, enlarge = double arrow, magnet = horseshoe, auto = A, row clear = burst, door =
  arrow into a doorway, two balls, second paddle = two bars (v2 2026-12-23, item 11: 16 three balls, 17 two balls, the same
  round 4 x 4 ball). `make_game.py BONUS_SYM` -> tiles 13..21; no cycling colour any more.
  The falling bonus shows the same symbol (item 7). The HTML reference keeps the original brick.

### 38. Animate the bonus bricks
- Area: Power-ups, Bricks/Levels, Intro/Presentation
- Problem in the original: bonus bricks are static (only the small bar in colour 31 cycles with the copper colours), so they barely stand out from the normal bricks.
- Improvement idea: animate them somehow, e.g. a slow shimmer or glint running over the brick, a pulsing symbol, or a few frames of a turning sign.
- Dependency: items 7 and 37 (the animation could show the bonus type).
- Done (v2, PR #40, René 2026-12-20): a white glint runs over one bonus brick at a time (12 frames).
  Every brick glints once in 10 s (`CG_GLINT_PERIOD`), the bricks spread evenly, at most one glint per second (`CG_GLINT_MIN`: with
  more than 10 bricks the round takes longer). When bricks go, the next one in the list takes the turn of a missing one, no brick
  waits longer than its 10 s (plus the 1 s between two glints), and the rest spreads evenly again (`glint_plan`). The clock runs
  only during the play. First version (one glint per second): too often for one brick. Not while paused; it waits a frame when another brick changes. Amiga: 5 blits, 8 lines per step.

### 39. Row clear: animate the breaking row, with a sound
- Area: Power-ups, Bricks/Levels, Audio
- Problem in the original: hitting a row-clear brick (type 14, not a falling bonus) removes the whole row at once (all bricks except indestructible type 8, +10 points each); no animation, only the normal brick sound.
- Improvement idea: the row breaks slowly, brick by brick from the hit brick outwards (crack, crumble, fall), with a matching breaking sound (a rumble, or a sequence of brick sounds).
- Analysis: `checkBlock2` / `CheckBlock2` of game.s (type 14 clears `ZSpeicher` row `row*11`); the brick hit animation frames (`DrawFlash`) could be reused.
- Amiga: also fixes the two-ball drawing spike (the row clear redraws up to 11 bricks in one frame, the only frames
  over the 112-line budget in the bench; HANDOFF.md).
- Chosen look (René 2026-12-20, mock-up): falling rubble. From the hit brick outwards each brick turns white, cracks and breaks into
  pieces that fall behind standing bricks, balls and paddle. First version with the game halted; René: ball and paddle move on.
- Built in (v2, PR #43, 2026-12-20). Core: `cg_game.c cg_row_clear` / `row_step` (`CgRubble`, `cg_game.h`), about
  57 frames. For the game the row is gone at the hit: score as before (+15), balls and shots pass; its cells stay in `z` as a neutral
  brick (type 1) until they break. The indestructible brick stays. No `rnd()` calls. Only if the row is the last of the level the game
  halts until the end of the effect (`CG_RUB_HALT`), so that no ball is lost in a finished level. A ball lost meanwhile: the rubble falls on.
  A second row-clear brick during the effect: its row vanishes at once. Sound: the brick sound, lower with the distance (period 180 + 16 per
  brick), channels 0 and 1 in turn.
- Pieces (`CG_RUB_WIDE`, René 2026-12-20): desktop, web, iOS 4 of 8 x 4 pixels per brick, each moving every 2nd frame; Amiga 2 of 16 x 4, every
  3rd frame (4 small ones with the game running: up to 188 lines of drawing).
- Drawing: `cg_render.c draw_rubble`; Amiga `game/rubble.h` + `rubble.s` (the CPU copies words; work arrays at `MEM_G_RUB`, `$7E000` since 2026-12-21). Bench
  (`RUBBLE=1 make amiga-bench`, two balls, every 500 frames a full row): mostly 85 to 109 of 112 lines at the slowest, single frames over
  (up to 151: together with a brick hit or HUD update). Normal bench against `7978cd7`: average 66.1 -> 66.3 lines with two balls, over 112
  0.04 % -> 0.06 %, max 241.8 -> 135.8 (the old one-frame row clear), longest whole frame 302 -> 301. Checked: the screen after the effect against
  the picture (no word left over), `flow_test.c` with both kinds of pieces (`-DCG_RUB_WIDE=1`).
- Priority: done

### 40. Smooth display on the host apps: decouple the picture from the 50 Hz steps
- Area: Platform
- Problem in the original / ports: the game steps at 50 Hz (PAL vblank). The desktop app (`port/desktop/main.c`) steps on a 20 ms timer and shows each new frame without waiting for the display's refresh (60 / 120 Hz on Macs), so frames reach the screen at uneven intervals: the moving ball judders (René 2026-12-09, noticed with the ball shadow; worse when the app runs as a background process, timer throttling by macOS). iOS and the web app show 50 Hz steps on 60 / 120 Hz screens too.
- Improvement idea: present in step with the display (vsync), keep the game logic at a fixed step; with item 8 (ball position as fixed point from angle and speed) the ball (and paddle) can be drawn at the position interpolated between two steps, so the motion is smooth at any refresh rate. The Amiga version stays at 50 Hz.
- Amiga cost/risk: none (host apps only).
- Dependency: item 8.
- Done (v2, PR #16, 2026-12-12): desktop presents with vsync (SDL Metal renderer; measured: 60 presents and 50 steps
  per second on a 60 Hz display, gaps 16.9–17.1 ms). The core keeps the step before's snapshot (`CgGame.prev`, host
  builds only) and `cg_render_at` / `cg_flow_frame_at` draw the balls, falling bonus, laser shot, enemy and slide-out
  in between (a = time since the last step / 20 ms); the paddle and a ball waiting on it at the newest input (no added
  delay); no blending across jumps (more than 8 px per step, phase or level change). Desktop (every refresh), web
  (every animation frame), iOS (every display frame in the game). Switches: `CRACK_BLEND=0`, `CRACK_FPS=1`, web
  `?blend=0` (`docs/BUILD.md`). Test: `flow_test` `blend_ends_are_the_two_steps`. The rest (other screens,
  ProMotion, the occasional double refresh): item 52 (closed, not to be done).

### 41. Power tower fades with the screen
- Area: UI/Score
- Problem in the original: while the screen fades (level change, game over: `fade_n`), the copper's per-line colour changes all show the plain colour of their register (copperl2), so the whole power tower takes colour 5 of the level picture — green — and fades from there instead of from its bands (René 2026-12-10).
- Improvement: while fading, the tower keeps its band colours (`pw_col`: grey when used up, green..red otherwise), each faded like the palette (every component − f). The other per-line colours (colour cycling, level colours) keep the original behaviour.
- Amiga cost/risk: none for the drawing (24 copper slots written in the logic phase, only while fading).
- Done (v2, branch `feature/tower-fade`, 2026-12-10): `cg_render.c` (`fade_col`, tower events applied while fading), Amiga `game.c` (`tower_fade` in `update_colours`). Checked: headless level change (grey tower darkens to black and back), Amiga bench snapshots old vs new (green → grey in the same fade frames).

### 42. Menu 320 x 200 instead of 320 x 256
- Area: UI/Platform
- Problem in the original: the menu is a full PAL screen (320 x 256), the other screens (game, hall of fame) 320 x 200; the apps scale each screen to fit, so on iOS and in wide windows the menu is shown smaller and with a less suitable aspect ratio, and the picture size changes between menu and game. The rows below 200 only show the ground.
- Improvement (René 2026-12-10): show only the top 200 rows. Preview: the stone with all items, the logo and the characters end above row 200.
- Done (v2, branch `feature/menu-200`): `CG_MENU_H` 200 (`cg_menu.h`); the leave wipe (DelScrLine) over the 200 rows, 50 frames instead of 64 (same speed per row); the name entry test area moved to the bottom right corner (x >= 288, y >= 184; was the ground at y >= 212; since 2026-12-24 a click on the top left Herby instead, x 14..59, y 2..73); `cg_flow.c` frame size; Amiga `menu.c`: display window lines $2c..$f3, copper colour events below row 200 dropped, colour 0 black from line $f4 (the border), frame work at line 245. The menu picture data stays 320 x 256 (only the top rows are shown). The HTML reference page `port/web/menu/` keeps 320 x 256.
- Amiga cost/risk: none.

### 43. Stage letter in the menu font
- Area: UI
- Problem in the original: the stage letter after "STAGE:" is hardware sprite 4 with the game's 8 x 10 font, doubled in x and y, in one colour — it does not match the menu's italic lettering (René 2026-12-10).
- Improvement (René 2026-12-10, option 1 of three: cut from the picture): the letters A..O in the menu's own font, cut from the words of the menu picture (`MenuGfx`) as their connected pieces of text pixels (A B D E M O from BATTLE MODE, C COCONUT, F OFF, G the STAGE column, I EDITOR, J K JOYSTICK, L PLAYER, N ONE); H, in no word, from two I stems and a crossbar. Centred in a fixed box (the width of M) 2 px after the colon, on the rows of "GE:", colour 27 (highlighted with the STAGE item), black shadow 1-2 px right, partly one row up (as the picture's text).
- Done (v2, branch `feature/menu-200`): the letters cut once (2026-12-10) into the hand-editable sheet `art/menu_stage_letters.png` (`art/README.md`); `tools/assets/make_menu.py` (`stage_letters` packs the sheet: section 4 of `menu.bin`, `stage.bin` for the Amiga block; `tools/assets/original.sha256` updated), `cg_menu.h` (`CG_MENU_STAGE_*`), `cg_menu_render.c` (drawn on the picture; the sprite code removed), Amiga `menu.c` (drawn into the picture by the CPU from a saved copy of the box, `MEM_M_LETTER`; no sprites any more; the menu copper list moved to $4D800 for the larger block). The HTML reference page keeps the sprite.
- Amiga cost/risk: none (330 bytes of the menu's free memory, the block about 1 KB larger).

### 44. Remove the coconut game
- Area: Bonus (Coconut game)
- Decision (René 2026-12-10): remove the coconut game completely (the bonus game every 3rd level change, its menu switch).
- Done (v2, branch `feature/remove-coconut`, 2026-12-10):
  - The menu picture without "COCONUT-GAME: ON / OFF" (`custom/gfx/MenuGfx.png`: the text and its shadow filled with stone texture synthesised from the picture's own stone, about 2,600 pixels).
  - C core: `cg_coconut.c/.h`, `cg_coconut_render.c/.h` removed; `cg_game` without `CG_COCONUT` / `CG_CCNBONUS`, `LGameCnt` and the bonus count (`CgOptions.coconut` / `.lgame` gone); `cg_menu` without item 5 (the switch; its number stays unused: `CG_MENU_NO_ITEM`, the arrow keys pass over it, its rows select nothing), the title-bar click and key C; `cg_flow` without the coconut screen (`CG_START_COCONUT`, `CG_FS_COCONUT` gone).
  - Desktop, web, iOS: no coconut screen, no `--start coconut`; the built-in asset ids without the coconut block (WAVs 22..29, music 30); iOS `CoconutPad` removed.
  - Amiga: `coconut.c`, the bonus screen and the coconut block on the disk removed (code −6.8 KB, BSS −2 KB, disk −64 KB); the menu's mouse zone 5 (the switch) is STAGE too.
  - Kept: the HTML reference pages (`port/web/coconut`, the reference flow), the coconut assets for them (`make_coconut.py`), and `converted/`.

### 45. Game screen: bricks without the black line, left border aligned, life icons with a shadow
- Area: Graphics (game screen)
- Problem in the original: a 1-pixel black vertical line between neighbouring bricks, none between the rows. Cause: every 16 × 8 brick cell of the Back sheet (tiles 0..9 at y 0, and the 14 hit-animation frames) has colour 0 in column 0; `DrawBlock` copies the whole cell with the blitter (minterm `$9F0`, D = A, 5 planes, no mask), so the column shows as colour 0 = black. The brick itself is 15 × 8 with a bevel (light colour 1 top / left, dark 6 bottom / right). The life icons had no shadow.
- Done (v2, branch `feature/game-screen-polish`, 2026-12-10, René):
  - Bricks: `make_game.py` drops column 0 of every tile and hit frame and repeats column 8 (`bricks.json`, `gfx.bin` sections 6 / 7), so the brick fills its cell and the bevels of neighbours meet (dark 6 | light 1), as between the rows. ShadowAll unchanged.
  - Life icons: a drop shadow 2 pixels down right on the EHB shadow bit (1 pixel was hardly visible, René); icon + shadow are 17 × 9, so the icons moved to x 191 − 17 n, y 191 (original 192 − 16 n, 192): the right-most shadow ends at x 207, the left-most icon starts at x 123 (`lives.json`: colour, mask, shadow in a 32 × 9 cell; `gfx.bin` section 10). Core: `cg_render.c` MakeLives; Amiga: `draw_lives` restores and clears plane 6 of rows 191..199, words 7..12, then draws each row shifted by x & 15 through a long (only when the lives change; the balls' boxes save and restore all 6 planes).
  - Left border: with the bricks filling x 32..47, the left bamboo moves 1 pixel left, so its black gap to the field is x 31 (as the right one's is x 208) and the picture starts at x 32. The original picture starts at x 33 (BackPic column 16 is the black gap), and CopyPic's `and.b #%10011111` blanked columns 17, 18 (x 33, 34) on every row: 3 black columns in the original game. v2: BackPic columns 9..16 (bamboo, its node rings bulging to columns 10 and 16, the gap) 1 left, the picture extended by its first column, no `and.b`; the frame's rows 0..5 (the bamboo's top end and the crossing with the top bar) 1 left as well. The v2 pictures and frame are artwork since 2026-12-11 (René: originals of v2, not regenerated): `art/game_pic1..8.png`, `art/game_frame.png` (made once by the generator code of this item, `art/README.md`); `make_game.py` checks them and writes `BackPic1-8_index_v2.png`, `frame_index_v2.png` (C core `gfx.bin` sections 0 / 1, Amiga `make_gamedata.py`).
  - Shadows (René 2026-12-11: the bricks stood out too far): bricks and paddle cast their shadow 2 pixels down right, as the balls and the life icons (original: bricks 4 / 4 by ShadowAll, paddle 3 / 3 from the Back sheet). `cg_render.c` computes both from the shapes (brick cells shifted, not on bricks, not right of x 207, brick rows 0..13 as ShadowAll (René 2026-12-21: all 16 rows, see below); paddle mask shifted without the paddle itself); the ShadowAll emulation and the sheet shadow are no longer used there. Amiga (`game.c`): `shadow_pass` (ShadowAll's fixed word masks) replaced by `shade_cell` (an empty cell's 8 plane-6 words from its upper-left, upper and left neighbours: rows 0..1 `$C000` / `$3FFF`, rows 2..7 `$C000`), `shade_around` after a cell changed between empty and brick (the cell and the 3 its shadow falls on), `shade_all` at a level start or a full redraw (plane 6 cleared by blitter, then a pointer loop writes only the cells with shadow bits); paddle shadow data made from the mask for 2 (`make_gamedata.py pad_shadow`), drawn 2 lines below the paddle. Bench (`BASE=HEAD`): bricks section 1.2 → 1.0 lines on average, frames over 112 lines 1.05 % → 0.10 % (the old Shadow passes on brick hits cost more).
  - Low rows (René 2026-12-21: in a level with bricks very low the shadow was missing): brick rows 14 and 15 cast a shadow too (the original's ShadowAll and the first v2 version only rows 0..13; about a third of all levels have bricks there, e.g. stage A 7, 13, 21, 22, 30, 32). `cg_render.c`: all 16 rows. Amiga (`game.c`): `CASTS` for all rows; row 15's shadow lies below the brick area (y 135..136, no cell there): `shade_low(c)` from `shade_around` for row-15 cells, and the strip in `shade_all` (`clear6` to y 137). Bench (`BASE=HEAD`, stage A level 1, no low bricks): unchanged; in the low rows a change costs at most two 2-word writes more.
  - Life icons (René 2026-12-11): the black pixel (colour 0) at the top of the icon's right cap removed; the icon is now the hand-editable `art/game_lives.png` (`art/README.md`; the original `icon.json` for the HTML reference unchanged).
  - Brick bevel (René 2026-12-11: the white edge and the bottom / right edge too bright): top / left edge colour 1 `$FFF` → 2 `$DDD`, bottom / right edge 6 `$C97` → 7 `$777` (`make_game.py bevel`, tiles and hit frames; colours 0..7 are the same in every level palette, the flash's white inside the brick stays). No drawing cost. Considered: the half-bright brick colour as the dark edge (EHB), nicer on orange, but it needs plane 6 under every brick on the Amiga.
  - "GAME PAUSED" (René 2026-12-11): colour 1 (`$FFF` in every level palette, not changed by the copper; the original ORs 31, which `ColorCycle1` cycles on lines 2..156, hard to read) with a drop shadow 1 pixel down right on the EHB shadow bit, plane 6 cleared under the text (`cg_render.c print_text`, `TEXT_COL`, `TEXT_SH`; Amiga `draw_pause`: plane 0 set, planes 1..4 cleared under the text, only on pause / resume; resume restores rows 150..160 and clears their plane 6). Headless: `--pause F`.
  - Top edge (René 2026-12-11): CopyPic also cleared picture rows 1, 2 (y 7, 8), so 3 black rows lay under the top bamboo; v2 keeps the picture's rows 1, 2 (they hold picture, only the top bar's node ring outlines are black), leaving row 0 (y 6) as the 1-pixel gap of the sides.
  - Ball colours (René 2026-12-11: the ball was hard to see on the pictures): the 6 x 6 ball shaded with light from the top left (white highlight, greys, a `$777` rim and black at the bottom right) in colours 0..7, which are the same in every level and not touched by the copper; before: the sprite colours 17 / 18 (`$BBC` / `$99A`, mid-greys). Same shape, so collisions and cost are unchanged. Core `cg_render.c BALLCOL`, Amiga `game.c BALLCOL` (`ball_build` makes the 5 planes). Considered: a black outline (item 47).
  - Drops removed, bamboos closed (René 2026-12-11): the two animated drops (`MakeBlitz`) falling through openings in the left and right bamboo at y 175..190 are gone; the openings are closed in the pictures (`art/game_pic1..8.png`: left a node at y 175 in the bamboo's 27-row rhythm, right a plain segment; BackPic4 had 2 stray pixels in the right gap). Core: no drop blits (`gfx.bin` section 8 unused); Amiga: `draw_drops` and the `GD_DROP` block removed (bench: 2 balls median drawing 57.8 lines, 99 % 69.1, nothing over 112). The game logic still counts `lcnt` / `cur_d0`. The door bonus (15) showed "door open" only by freezing the drops; solved by the gate of item 46.
  - The HTML reference keeps the original tiles, icon, pictures and frame (`frame_data.json`, `flash.json`, `icon.json`, `BackPic1-8_index.png`, `frame_index.png` unchanged).

### 46. Door bonus (15): show that the door is open
- Area: Graphics / bonus (game screen)
- Problem: bonus 15 (`level` / `g->door`) lets the paddle leave the field at the left (previous level) or right (next level) side. In the original the only sign was that the side drops froze (`cur_d0 = 0`); since item 45 removed the drops and closed the bamboo openings, an open door has no visual cue at all.
- Done (v2, René 2026-12-14): the door is only on the right (next level); the left one is dropped. A gate in the
  right bamboo opens from the middle (rows 178..191, one row each way every 2 frames, a node on each cut end) and then
  shows a `>` in the cycling colour 31. The paddle leaves only once it is fully open. Other bonus catches keep the door
  open; a lost life closes it (twice as fast), and a level change resets it. On NORMAL and HARD it also closes after
  60 s, counted and shown by the power tower as the enlarged paddle's time (item 60; catching 15 again restarts it;
  with both running the tower shows the door's, which ends first). EASY: no limit. Cheat key Y (previous level)
  changes the level without a slide. Code: `gate_step`, `open_door`, `big_step` (`cg_game.c`), `draw_gate`
  (`cg_render.c`, Amiga `game.c`).
- Done (v2, René 2026-12-20): the balls are hidden while the paddle leaves through the door (`CG_SLIDE`); before, they
  hung frozen in the field. Drawing only (`cg_render.c compose`, Amiga `update_display`). Test
  `no_ball_while_the_paddle_leaves`.
- Amiga cost (bench with the gate forced to cycle): a step, opening or closing, about 6 to 9 raster lines (2 balls:
  99 % of the drawing 98.8 lines in that stress run, limit 112).

### 47. Ball with a black outline
- Area: Graphics (ball)
- Problem: the ball is small (6 x 6); even shaded in fixed colours (item 45) it can be lost on busy pictures.
- Improvement idea (René 2026-12-11: for the gameplay improvements): the shaded ball plus a 1-pixel black outline, 8 x 8; in the mock-up (2026-12-11) by far the best visible on every picture. Comes together with the gameplay work, since the drawn ball would be 1 pixel larger all round than the ball the logic moves (it would seem to bounce a pixel early at walls, bricks and paddle): either accept, or adapt the collision limits / a bigger ball.
- Amiga cost/risk: low to medium. The bob grows from 7 to 8 image rows (box 9 -> 10 rows with the shadow) and 1 column on each side (`BALL_LSH`, the box may need a third word more often); bench before / after.
- Closed (René 2026-12-11, after the gameplay work): the ball stays 6 x 6 without an outline.

### 48. Aim the start
- Area: Gameplay (ball start)
- Problem (beta tester, 2026-12-11): the ball always leaves the paddle in the same direction (32.5° right of
  vertical), so some levels are hard to start.
- Improvement (René 2026-12-11: option B, auto launch option 2, of: paddle movement bends the launch / swinging aim
  pointer / hold-and-drag aiming / random start angle): a dotted pointer above the waiting ball swings between 50°
  left and right; the click launches at its angle. The auto launch (15 s since 2026-12-24, was 5 s) counts only while the paddle stands still.
  Details: `docs/BALL_MODEL.md` (Paddle). Not the demo / Auto paddle. Also for a ball held by the hold (magnet)
  bonus (René 2026-12-11): the pointer starts at the angle it would leave at; the magnet catches only while the
  button is held at the paddle (else the ball bounces), the next click launches; while the bonus is on, the
  paddle's ends are blue (left) and red (right). Test: in cheat mode (C) the key M turns
  the hold bonus on (all ports and the Amiga). Touch (iOS, René 2026-12-21): while a ball waits, the paddle finger
  is the held button: touching freezes the aim, the paddle still follows the finger, lifting launches
  (`crack_aiming`, `GameView.swift`); before, a tap was press + release at once, so the aim never stopped.
- Amiga cost/risk: none in the drawing (sprite 6, written in the logic phase).
- Status: done (2026-12-11), on `feature/ball-model`.
- Open (René 2026-12-11): check the pointer's colour later: the colour cycling (colour 31) may not be the right
  look; alternatives would need a free sprite colour (17..19 / 25..27 are picture colours).

### 49. Menu: the selected stage highlighted as the other settings
- Area: UI (main menu)
- Problem: the settings show their chosen value highlighted (MOUSE / JOYSTICK: the chosen one in `MENUCOLOR2`
  $ECA, the other in `MENUCOLOR` $965; `over()` in `cg_menu_render.c`). The stage letter after "STAGE:" is drawn
  in colour 27 (`CG_MENU_STAGE_COL`), which follows the STAGE item's bar (bright only while the pointer is on that
  item), so the chosen stage does not stand out as a selected setting does.
- Improvement idea (René 2026-12-11): show the stage letter always highlighted, the same as the chosen value of
  the other settings (e.g. `MENUCOLOR2`, keeping the shadow).
- Amiga cost/risk: low. Amiga `menu.c` draws the letter into the picture; it needs a colour register that stays
  $ECA (one not changed by the copper per line), or the copper sets the letter's register on its rows.
- Done (v2, PR #12 menu rework, 2026-12-12): the stage letter is a menu value in the value colour `$ECA` (slot 29),
  as DIFFICULTY, MUSIC and EFFECTS; white while the pointer is on the item.

### 50. Magnet paddle: show when it is ready to catch
- Area: Graphics / bonus (hold bonus 12)
- Problem: the magnet catches only while the left mouse button is held (item 48); the paddle shows that the bonus is
  on (blue / red ends) but not whether it is armed right now.
- Improvement idea (René 2026-12-11, note for later): while the button is held (the magnet would catch), show the
  paddle's ends differently: brighter or darker blue / red, or colour-cycled.
- Amiga cost/risk: none to low. The ends use colours 9..12, set by copper events at the paddle's top row
  (`magnet.json`, Amiga `ev_val` slots): a second value set (or a cycle) written into those 4 slots when the button
  state changes, no extra drawing; the software renderer the same in its event loop. Touch: the finger counts as
  held, so it would always show armed there.
- Done (v2, 2026-12-12, `feature/magnet-armed`): while armed the ends pulse between plain and a bright set
  (René: pulse rather than a steady brighter set; `cg_magnet_glow`, `make_game.py MAG_ARMED`); C renderer and Amiga
  copper, no drawing cost. Details: `docs/BALL_MODEL.md`
  (Armed magnet).
- Touch (René 2026-12-13): the "finger counts as held" above was wrong (the paddle finger never holds the button, so
  the magnet practically never caught on iOS). Now a second finger arms it: while the bonus is on, a magnet zone
  with the label "Arm Magnet" fades in on the side opposite the paddle pad (right-handed: the left margin and left
  frame; left-handed: over the score panel); a finger resting there holds the button, a tap there is a click. iPad
  (René 2026-12-21): pad and zone drawn over the full-size picture, same places. Left-handed switch in the Settings app (item 28).

### 51. Music during the game
- Area: Audio
- Problem in the original: the game plays no music (only the intros, the menu and the hall of fame have it).
- Improvement idea: music during the game, switchable (the menu's MUSIC setting).
- Amiga cost/risk: medium (the music player's CPU time per frame on top of the game's logic and drawing; Paula
  channels shared with the sound effects).
- From item 31 (split off 2026-12-12).
- Closed (René 2026-12-23): not to be done.

### 52. Smooth display: the other screens, ProMotion, the occasional double refresh
- Area: Platform
- Problem in the ports: item 40 smooths the game screen only. The intros, the menu and the hall of fame (its
  scroll, the idle list) still change at 50 Hz steps on a 60 / 120 Hz display. The iPhone stays at 60 Hz (ProMotion
  needs `CADisableMinimumFrameDurationOnPhone` in Info.plist, at some battery cost). On the desktop every 5–8 s one
  present waits two refreshes inside SDL2's Metal renderer / macOS (measured with `CRACK_FPS=1`).
- Improvement idea: the same blending for the moving parts of the other screens (their renderers keep the step
  before's state, as `CgGame.prev`); the Info.plist key if 120 Hz is worth the battery; for the double refresh: check
  window in front vs. behind, fullscreen, or SDL3.
- Amiga cost/risk: none (host apps only).
- From item 40 (split off 2026-12-12).
- Closed (René 2026-12-25): not to be done.

### 53. Magnet hum: a sound while the magnet is active
- Area: Audio, Power-ups (hold bonus 12)
- Problem: the magnet (item 50) is shown only by the paddle's ends; nothing is heard.
- Improvement idea (René 2026-12-13): a quiet electric "humming" loop while the magnet is active. To decide: while
  the bonus is on, or only while it is armed (button held, `cg_magnet_glow` > 0; perhaps louder / higher while
  armed, the pulse's rhythm in the volume). Off with EFFECTS OFF, in the pause and outside play.
- Hosts: a looped sample in the core's mixer (`cg_mixer`: a channel that loops, started / stopped by the core like
  the other sound events); the sample new in `art/` or made by a generator (a low saw / square tone with a slight
  wobble).
- Amiga: if space permits. A short looped 8-bit sample (a few hundred bytes: one Paula period loop) in the sound bank
  (`make_gamedata.py sound_bank`, chip memory; the game screen has ~124 KB free, code + data ~10 KB below `$24000`)
  and one Paula channel looping it (`hw.c`; the effects then share three channels while it hums). Check the channel
  use of the effects first.
- Amiga cost/risk: low (no drawing; one channel, a small sample).
- Closed (René 2026-12-25): not to be done.

### 54. Main menu: dither the background gradient as the hall of fame's sky
- Area: Intro/Presentation, Platform
- Problem: the menu's background gradient (colour 13, a copper gradient, 4 bits per channel) showed steps of several
  lines.
- Done (v2, 2026-12-13): rows 0..167 dithered among colours 13, 27, 28 (8 x 8 Bayer, baked into
  `art/menu_stone.png`), their values per line from a smooth ramp through the original's steps (`make_menu.py
  gradient_events`, C form and Amiga; the HTML reference keeps the original). Copper only; the menu list uses about
  460 of its 520 words.
- Priority: done

### 55. Intro 2: dither the sky gradient as the hall of fame's sky
- Area: Intro/Presentation, Platform
- Problem: intro 2's sky (colour 29) is a copper gradient in blue only, in steps of mostly 16 lines.
- Done (v2, 2026-12-13): the same blue ramp, per line dithered between colours 29 and 30 (8 x 8 Bayer, baked into
  `art/intro2_pic.png`; `make_intro2.py sky_events`; the gradient moved from code into the data, C renderer and Amiga
  copper; the HTML reference keeps the original). The effect is small: the trees break the sky into small patches.
- Priority: done

### 56. Fade out the menu music before the game starts
- Area: Sound/Music
- Problem: the menu music (song B) stopped at once when the menu leads into the game or the demo (after the menu's
  DelScrLine wipe: `cg_flow.c` S_MENU sends CG_FM_STOP; Amiga `menu.c` `music_stop` after the loop). Into the hall of
  fame it plays on (v2, 2026-12-13).
- Done (v2, 2026-12-13): the music fades out with the menu's wipe (50 frames, master volume $80 -> 0:
  `cg_menu_music_volume`, used by `cg_flow.c` and the Amiga `menu.c`), then stops; only towards the game and the demo.
- Priority: done

### 57. At most 5 lives
- Area: Difficulty
- Problem in the original: no limit on the lives (bonus 10, score thresholds); the icon row shows at most 5, so more
  spare lives are invisible.
- Done (v2, René 2026-12-14): at most 5 lives = 4 spare ones = 4 life icons (`SPARE_MAX`, `cg_game.c`). At the limit
  bonus 10 is still caught (it scores as usual; see item 61) but adds nothing; a score threshold passed
  at the limit is used up. The HTML reference keeps no limit.
- Priority: done

### 58. Life icons rise in and sink out
- Area: Graphics
- Problem in the original: the life icons just appear and vanish.
- Done (v2, René 2026-12-14): a new icon rises from below the screen edge, 9 pixels in 18 frames; a lost life's icon
  (the left-most) sinks the same way, after the explosion (`CG_LIFE_F`, `life_move` in `cg_game.c`; drawn by
  `cg_render.c` and the Amiga `draw_lives`). Frozen while the game is paused. No move with the cheat (no life lost)
  or at game over (no spare icon left).
- Priority: done

### 59. Enlarge bonus never shrinks the paddle
- Area: Bonus
- Problem in the original: bonus 11 caught at the largest paddle size shrinks it back to normal.
- Done (v2, René 2026-12-14): the paddle stays at the largest size (`catch_bonus`, `cg_game.c`). The catch still clears
  the active bonus and scores as usual. The HTML reference keeps the original behaviour.
- Priority: done

### 60. Time limit for the enlarged paddle
- Area: Bonus, Difficulty
- Problem in the original: the enlarged paddle lasts until the next bonus catch, lost ball or level change.
- Done (v2, René 2026-12-14): on NORMAL and HARD it ends after 60 s (to be tuned: `BIG_BAND_F`, `cg_game.c`); EASY is
  unchanged. Meanwhile the power tower shows the time left instead of the power (a step every 2.7 s; the bottom two boxes share a
  colour and turn grey together at the moment the paddle shrinks, shown for 0.5 s: `BIG_END_F`); afterwards the
  tower comes back full, the bands one per frame (no jump; the same at the catch and at a level change; until #46 the
  power was shown again). Since #46 (item 22) the laser has the same 60 s timer. Only frames with the ball in play count (not the pause or the start wait).
  Catching bonus 11 again restarts the 60 s.
- Warning (v2, 2026-12-15): in the last 8 s of this time (and of the door's, item 46) a grandfather clock's tick-tock
  (`art/clock_tick.wav`, channel 3), the pause shrinking from 0.5 s to 0.18 s (25 ticks) and the pitch rising by a
  third and a boom (a clock strike, 0.9 s) when the time is up; the other effects get quieter with every tick (gain 256 down to 136; on the Amiga a volume per channel); the
  boxes still lit blink off (grey) for 6 frames with each tick (`warn_tick`, `WARN_*` in `cg_game.c`).
- Priority: done

### 61. The extra life keeps the active bonus
- Area: Bonus
- Problem in the original: catching the extra life ends the active bonus, as every catch does.
- Done (v2, René 2026-12-14): bonus 10 only adds the life; the enlarged paddle (and its time), laser, hold, auto, door
  and the other balls stay (`catch_bonus`, `cg_game.c`; since 2026-12-23 every catch keeps the balls, item 11). The HTML reference keeps the original behaviour.
- Priority: done

### 62. Fewer hits for the grey bricks on EASY
- Area: Difficulty
- Problem in the original: a grey brick (type 7) takes 2..8 hits on every level (stages / levels: 2 hits 2349 bricks,
  3: 1981, 4: 257, 5: 209, 6: 261, 7: 32, 8: 865; the most are the 8-hit walls of levels 30..32 of stages N / O).
- Improvement (René 2026-12-20): on EASY the hits are halved, rounded up, at least 2 (2, 3, 4 -> 2; 5, 6 -> 3; 7, 8 -> 4);
  NORMAL / HARD keep the original counts.
- Done (v2, branch `feature/easy-fewer-hits`): `cg_game.c load_level` rewrites the hit counter (cell bits 5..7, 0 = 8) when
  the level is loaded; no change to `brick_hit`, the drawing or the number of `rnd()` calls. The Amiga needs nothing else.
- Cracks (v2, branch `feature/brick-cracks`, René 2026-12-20): the grey brick shows the damage it has taken: intact (tile 7) until
  the first hit, then small crack (tile 10) while hits taken < hits left, large crack (11), and nearly broken (12) with 1 hit left;
  so a 2-hit brick goes intact -> nearly broken, an 8-hit brick through all of them. Tiles 10..12 = tile 7 plus a growing crack in
  colour 7 (`make_game.py CRACK`, 13 brick tiles). Core: `brick_hit` keeps the hits taken (`z[190 + cell]`) and the stage
  (`z[366 + cell]`, both unused z area), `cg_crack_tile[stage]`; `cg_view` passes the stage to `cg_render.c`; Amiga `game.c brick_cell`
  uses the same table (one tile blit, drawing cost unchanged). The white shine (flash) is gone on the grey brick, at the level start and on a hit
  (`create_flash`, `brick_hit`: only the indestructible type 8 still shines; René 2026-12-20). Checked headless (G 17, NORMAL): fresh bricks intact, hit ones cracked.
  The brown bricks shine once at each game / level start (#16) and after a lost life (`FlashAll`); v2 (René 2026-12-23: on
  the Amiga only 1..2 rows of level A 15's 33 showed, the rest was drawn too late) as a wave: one brick more per frame in
  row order, at most 8 at a time (`create_flash` / `flash_step`, `fl` 160 + d = waiting d frames; the `FlashAll` phase no
  longer clears the flashes after 8 frames, the wave goes on while the ball waits). Test `shine_runs_as_a_wave`.
- Fade out (v2, branch `feature/brick-fade`, René 2026-12-20): a destroyed grey brick (only that one; the row-clear type 14 and the other
  bricks vanish at once) dissolves over 10 frames: tile 12 with a random pixel order (5 nested levels, `cg_fade_mask[5][8]`: one word per
  row, a fixed shuffle of the 128 pixels; each brick reads the rows shifted by its cell number, so bricks differ; René 2026-12-20: the
  4 x 4 Bayer pattern looked too regular) that removes more pixels every 2 frames, until the picture shows through. For the game the cell is empty at once (`z = 0`); the counter
  `z[542 + cell]` (`CG_FADE_F`, `fade_step`) only drives the drawing (shadows stay until the end). Core `cg_render.c build_layer`
  (`CgView.fade`), Amiga `game.c draw_cell` (tt 33..37): one blit per plane (mask, tile, picture) since PR #39, 10 raster lines a cell
  (23 with the CPU before, two at once broke the 112-line limit). Checked headless (G 17) and in vAmiga (René 2026-12-20).
- Fade out for all bricks (v2, #42, 2026-12-20): every destroyed brick fades with its own tile (bonus bricks
  with their symbol; tile in `z[366 + cell]`); only the row-clear type 14 and its row still vanish at once (11 cells x 10 lines would take
  the whole drawing time). `fade_step` runs at the end of the step over a list of the fading cells (`fade_c`, at most `CG_FADE_MAX` 8, one
  more vanishes at once); a redraw waits for a step in which no other brick changed: one per frame at most, never on top of a hit, so
  a fade can take a little longer than 10 frames. Bench (HARD, two balls) against `7b2ebe4`: drawing average 65.2 -> 66.1 lines, 99 %
  95.0 -> 95.1, max 236.8 -> 241.8, over 112 0.13 % -> 0.04 %; longest whole frame 310 -> 302. Checked headless, not yet in vAmiga.
- Priority: done
- Flat (v2, PR #40, René 2026-12-20): the grey brick is flat as the regular bricks (no raised trapezoid), face `#AAB` (colour 14: the copper
  changes it only below the bricks, from picture line 172), cracks unchanged (`make_game.py GREY`).
- A crack step and a flash on every hit (v2, branch `feature/grey-brick-hits`, René 2026-12-22): with 3 stages a 7-hit brick showed
  no change on most hits, and every brick had the same crack. Now 4 crack patterns x 7 growing stages (tiles 22..49 after the bonus
  symbols, `make_game.py crack_walk`: rays from a point of impact to the face's edge plus two late branches, from a fixed seed; 50 brick
  tiles). The pattern goes by the cell and the level (`crack_base`: column + 2 row + level, & 3, so neighbours differ; no `rnd()`), the
  stage by the share of the hits taken (`CRACK_ST[all][taken]` = round(taken * 7 / (all - 1)): the last stage at 1 hit left, up to
  8 hits a new stage on every hit). `z[366 + cell]` now holds the grey brick's tile itself (7 while intact, set by `load_level`); a
  destroyed one fades as the last stage of its pattern. Every hit that leaves the brick flashes white: 3 steps of 2 frames (face all
  white, half, a quarter; `cg_hit_mask`, `fkeep[cell]` = the step), drawn as the bonus glint (`cg_render.c`, Amiga `draw_cell`: 5 blits
  with the mask); `hit_step` at the end of the step (list `hit_c`, at most `CG_HIT_MAX` 8) waits, as the fade, for a step without
  another brick change. Amiga: the fade's codes moved to 65..69 (the crack tiles take 22..49), `drawn_k` 16 bits (tile * 8 + shift),
  game block 145,492 bytes (to $53854, $54000 = the track buffer). Tiles 10..12 stay for the rubble's crack. Checked: `make test`,
  `emu_compare` identical (scripts 0 / 2, levels 1, 7, 32), headless A 32 (four patterns side by side, a flash caught). Bench against
  HEAD (BENCH reaches levels with grey bricks): two balls average 62.7 -> 62.9, 99 % 88.8 -> 89.4, max 111.3 -> 115.0 (2 frames
  over 112, 0.02 %); the bricks section is unchanged in those frames, the extra lines are in "lives, HUD" (other HUD digits; the
  same frames 3 later, as the larger block loads longer). Not yet checked in vAmiga.

### 63. EASY starts with 5 lives
- Area: Difficulty
- Problem in the original: every game starts with 3 lives.
- Done (v2, branch `feature/easy-five-lives`, René 2026-12-20): on EASY a game starts with 5 lives in total = 4 spare ones = 4 life icons (`SPARE_EASY`,
  `start_lives` in `cg_game.c`); NORMAL / HARD keep 3, the demo its single one. 5 is also the limit (item 57), so on EASY
  bonus 10 and the score thresholds add a life only after one was lost. Continue (item 23) still gives 3 lives.
  Test `difficulty_settings`.
- Priority: done

### 64. Catch area of the falling bonus
- Area: Power-ups
- Problem in the original: a bonus that visibly touched the paddle was often not caught: the check was off-centre (up
  to 10 px of overlap at the right end missed) and counted only the last 6 frames, well after the first touch. Enlarge
  with the second paddle and two balls with two in play fell through the paddle.
- Done (v2, PR #45, 2026-12-20): `cg_game.c move_fspr` / `fall_hit`: the 13 px wide picture
  against the paddle in screen pixels, 3 px tolerance at each end, from the first touch until it is below the paddle,
  including the paddle's movement in the frame. Every catch counts; one without a use only scores. Test
  `bonus_caught_where_it_touches`. The HTML reference keeps the original check. Open: play it. Related: items 3, 7.

### 65. EASY: the paddle pulls towards the ball
- Area: Difficulty
- Problem: on EASY a ball that misses the paddle by a few pixels is lost as on the other difficulties.
- Improvement (René 2026-12-21): not a wider hit box, but a small visible pull of the paddle towards the ball, plus
  2 px more of the vertical window.
- Done (v2, PR #51, 2026-12-21): `cg_game.c pull_step` (before the step takes the paddle): a ball
  falling towards the paddle line within `PULL_AHEAD` = 6 frames (its landing worked out, side walls mirrored) that
  would miss the paddle by at most `PULL_MAX` = 4 px beyond the 2 px reach of its ends moves the paddle 1 px per
  frame towards it, at most 4 px from the hand; with no ball coming it goes back 1 px every 2nd frame. Several balls:
  the one landing first; off in the demo and with the auto paddle. `hand_x` = the
  hand's position, `mous_x` = hand + `pull` (so drawing, laser, bonus catch, enemy, Amiga `pad_now` see the pulled
  paddle); `mhist` / `dist` keep the hand's, so the pull never bends the ball. Vertical: `PAD_Y1_EASY` = 183 (NORMAL /
  HARD 181). No `rnd()` calls; NORMAL / HARD unchanged. Test `easy_paddle_pull`. Logic only, no drawing cost on the
  Amiga (6 bytes more BSS: $7BED4 of $7BF00). Played (René 2026-12-21, 3 levels): looks fine, the pull is not
  noticed, as intended. Open: tune the four numbers if needed.
- Priority: done

### 66. A ball turned low is slowed (EASY, NORMAL)
- Area: Ball / Difficulty
- Problem: a ball falling from a low brick (the lowest row ends at y 134, the paddle line is y 178) reaches the
  paddle in about 15 frames (0.3 s) when steep: very little time to move the paddle.
- Improvement (René 2026-12-21): slow the ball when it turns at a low position, to give a little more time; EASY
  most, NORMAL a mild version, HARD not.
- Done (v2, PR #51, with item 65): `cg_game.c low_slow`, called after every reflection off
  a brick (`bounced`) that leaves the ball moving down: it is slowed so that it needs at least `SLOW_T_*`
  frames to the paddle line, by at most `SLOW_MAX_*` eighths of a sub-step per frame: EASY 24 frames, at most 2 px per
  frame (8 of 24 eighths); NORMAL 18 frames, at most 2.5 px (4 of 24). A flat ball or one turned high up is not
  slowed. Not after a side wall (René 2026-12-21: a ball coming down along the wall is easy to catch, the paddle
  stops at the wall; a slowing from a brick before stays). Speed = fewer sub-steps per frame (`move_ball`: `(ball_sub * 8 − slow) / 8`, the eighths carried over in
  `sacc`): the velocity table, angles and the swept collision stay the same. Flying up it gets its speed back, 1 eighth
  per frame (EASY: 8 frames). Per ball (`slow`, `sacc`, `b2slow`, `b2acc`, swapped with the ball); the paddle pull
  (item 65) predicts with it; the falling bonus keeps the full speed. No `rnd()` calls, no division (the slowing grows
  one eighth at a time). Test `low_ball_slowed` (steep, from the lowest row: EASY 22 frames, NORMAL 18, HARD 14; the side wall at that height 15). Logic only;
  BSS $7BED8 of $7BF00. Open: play it, tune the four numbers.
- Priority: done

### 67. Name entry: only characters the font can show, spaces instead of '.' and ','
- Area: Hall of fame
- Problem in the original: `CodeTabelle` accepts `?` (also from `/`) and `=`, but `font.bin` has no glyph for them:
  they are typed as blanks. The empty name is `........`, and the dots not typed over stay in the saved name
  (`RENE....`). Backspace writes `,` over the cleared place.
- Done (v2, PR #20, René 2026-12-23): `cg_hiscore.c name_key` takes only space, `-`, `.`, `0`-`9`, `A`-`Z`
  (`name_glyph`); any other key does nothing, Herby does not chisel. `name_char` (`cg_flow.c`, `headless.c`) and the
  Amiga `CODES` table no longer give `?` / `=`. The empty name and the new list row are 8 spaces; Backspace writes a
  space. The HTML reference and `main` keep the original. Test `hiscore_name_entry_glyphs_and_backspace`. The
  `GetKey` debounce is not ported (a polling side effect; `TODO.md` decisions).
- iOS (v2, branch `feature/ios-name-keyboard`): the system keyboard still offered `?`, `=` and the other characters the
  core ignores; the game's own name keyboard (item 69) has only the accepted ones, so the flaw is gone there too.
- Priority: done

### 68. A gentle restart after the pause
- Area: UI/Score, Paddle/Control
- Problem: the pause box (item 23, #19) covers the middle of the field; when the game continues, the balls (hidden by
  the box a moment ago) fly on at once, and the player has to find them first.
- Done (v2, branch `feature/pause-restart`, René 2026-12-23): back from the pause box the game stands still for 0.5 s
  (`RESUME_F` = 25 frames; only the paddle moves: balls, falling bonuses, enemies, timers and the power tower wait),
  then the balls go from a quarter of their speed to the full one in another 0.5 s (`WAKE_F`; `wake` = the slowing in
  eighths of the frame's sub-steps every ball has at least, `move_ball`). A ball held on the paddle (magnet) must
  follow it: then only the speed-up. No blinking (René). The core does it, so every target behaves the same. Test
  `resume_after_pause_is_gentle`.
- Priority: done

### 69. iOS: a smaller keyboard for the name entry
- Area: Hall of fame, iOS
- Problem: the system keyboard cannot be made smaller; on a landscape iPhone it covers about half of the screen,
  Herby and the list included, and it offers characters the name cannot hold.
- Done (v2, branch `feature/ios-name-keyboard`, René 2026-11-26 / 2026-12-25): `port/ios/Crack/NameKeyboard.swift`,
  QWERTY in four rows and a bottom row (`1`-`0`, `Q`-`P`, `A`-`L`, `Z`-`M` + Backspace, `-` `.` SPACE ENTER),
  only the characters `name_glyph` takes. Placed in the picture (picture pixels, the same spot on every screen):
  from below the sign (y 57) to the bottom (y 198), square keys, centred (x 23..297); about 53 x 53 points per key on
  an iPhone 17. A box with a frame (black, the menu's value colour, black) dims the picture behind and between the
  keys. Game style: the labels in the menu font with its outline and shadow (`crack_font_text` in
  `port/ios/CrackCore`, from the built-in menu data, so no extra asset), the menu's label colour, white while pressed,
  scaled by whole device pixels. The ENTER key stands out: the list's orange, a light border, a white arrow and
  ENTER. The keyboard may cover the list: the name is typed before Herby comes (item 70). A first version as a band
  along the bottom (rows of 17 points) was too small to type on (René's try on the iPhone). A key goes when its finger
  lifts (it may slide to another key), Backspace at once and repeating while held. Not the text field's `inputView`
  (iOS puts its light keyboard backdrop behind every input view): the hidden field gets an empty input view and the
  game view shows the keyboard while the field has the focus; keys take the field's way to the core (`onText`), a
  hardware keyboard works as before. Test `font_text_masks` (`ios_bridge_test.c`); launch argument `--name-entry`
  opens the name entry from the menu.
- Priority: done

### 70. Hall of fame: the name first, then Herby hammers it into the list
- Area: Hall of fame (all platforms)
- Problem in the original: Herby walks in first and chisels while the name is typed; the typed name shows on the sign
  and is copied into the new row live. With the iOS keyboard over the picture he would be hidden while typing.
- Done (v2, branch `feature/ios-name-keyboard`, René 2026-12-25): `cg_hiscore.c` phases NAME (first, no Herby; the
  name entry starts when the fade in is complete), then WALK (after Enter), HAMMER, WAIT, JUMP, LIST. While the name
  is typed a cursor blinks under the sign's next cell (`cg_hiscore_cursor`, 16 frames on / off; a bar in rows 8..9 of
  the cell, plane 3 as the letters; none when the sign is full). After Enter Herby walks in to his place (x 244, as in
  the original), hammers the name into the row, one letter per stroke: a letter appears when his picture changes to
  the strike picture 18 (`CG_HI_HAMMER_HIT`; `row_n` letters of the sign copied into the row), the hammering at 2
  frames per picture (the original's chisel: 4); then the original's wait (51 frames) and jump. An empty name: no
  hammering. He stands in front of the row, so a short name shows fully when he jumps away (René tried Herby
  stepping along the row one letter per stroke: dropped, 2026-12-25). Drawing: `cg_hiscore_render.c` and the Amiga
  (`hiscore.c`: the sign redrawn when the name or the cursor changes; the row blit (n + 2) / 2 words with a mask).
  Tests: `hiscore_name_entry_saves_and_cheat` (flow_test: order, cursor, one letter per stroke, empty name);
  `port/amiga/test/test_hiscore.py` (68000 build: phases, row, cursor).
- Priority: done

### 71. EASY: show the brick the waiting ball would hit
- Area: Gameplay (ball start, hold bonus 12), Difficulty
- Problem: with the swinging aim pointer (item 48) it is hard to tell which brick a launch will reach, especially
  after wall bounces.
- Improvement idea (René 2026-12-24): on EASY only, while a ball waits for release (level start, life start, held by
  the magnet), mark the brick it would hit if released at the pointer's current angle; the mark follows the swing.
- Decisions (René 2026-12-25): the trace follows the exact ball path. The mark: first a blinking 1-px outline in
  colour 31 (sprites on the Amiga); after trying it: the cycling colour disturbs, so the brick is drawn instead
  (more freedom than a sprite), darkened with a white outline (chosen from nine previews), steady (no blinking).
- Done (v2, PR #57 `feature/easy-aim-mark`, 2026-12-25; numbered 55 there, renumbered: 55 is intro 2's sky): `cg_game.c aim_trace` (from `ready_step`, EASY, while the
  pointer swings) moves a copy of ball 1 with `BALL_SUB_STEP`, the sub-step code `move_ball` now uses too (one source
  for both: walls, the swept brick collision, the brick box), the bricks found by `brick_ci` (also `brick_hit`'s
  test); nothing changes, no `rnd()` call. Result in `CgGame.mark[2]` (cells; two when the ball's side enters two
  bricks at once, both are hit); none when the ball comes back to the paddle line first, when the loop breaker could
  turn it at a wall (its state in the ring, or the time fallback near) or after 1024 sub-steps. An indestructible
  brick counts (it is what the ball reaches). Where nothing can happen for the next 32 / 8 sub-steps (walls, paddle
  line and the brick box out of reach, or the cells passed empty) the trace takes them at once; the result is kept
  while ball, angle and bricks stay the same (start wait, paddle still: a new trace every 2nd frame, with the swing).
  `cg_aim_mark` (and `CgView.mark`): the cells while the pointer shows. Drawing: the brick's inside darkened (the
  halfbrite bit) and its edge pixels (16 x 8, at x 32 + 16 c, y 7 + 8 r) white, colour 1 (the same in every level,
  no copper change): `cg_render.c` (before the balls); Amiga `game.c mark_update` after the bricks: `mark_paint`
  writes the cell's words with the CPU (8 rows x 6 planes, the words aligned), `mark_clear` draws the brick anew
  (`brick_cell` + `shade_cell`); when `brick_cell` redraws the cell under the mark (a glint, a hit flash, another
  ball) the mark is drawn on it again. Test `easy_aim_marks_the_brick_hit` (3,420 launches: every angle, 5 paddle places, 6 levels, thinned-out
  fields, magnet holds; the launched ball moved one sub-step per frame: the marked bricks are those of the first hit,
  none wrong). NORMAL / HARD and the game itself unchanged (make test, emu_compare, 69,696 headless reference pictures:
  only EASY pictures differ, only on the marked bricks; the state lines all identical).
- Amiga cost of the trace (logic), during a wait on EASY: 68000 (`emu_compare.py --steps --script 3 / 4 --difficulty 0`,
  paddle sweeping, no cache hits) cg_step median about +15,000..19,000 cycles (35..42 lines), max about +60,000 (130
  lines); bench `AIM=1` (EASY) against `AIM=2` (NORMAL), the same wait: logic average 101.7 against 53.6 lines, max
  219 against 133, whole frame max 274, no frame lost. HARD bench (`BASE=origin/v2`): logic average 94.1 against 94.0 lines, 20 frames lost each (the game path differs by one catch-up step: noise).
- Amiga drawing (bench `AIM=1`, the mark moving with the swing): drawing median 50 lines, max 83 (limit 112), whole
  frame max 253, no frame lost. René tested it (vAmiga, three-ball disk: a magnet hold with two other
  balls flying on EASY, no stutter).
- Priority: done

## Open questions
- Item 5: remove the enemies entirely, or redesign them (e.g. as optional obstacles/targets)? (René: to be removed,
  later on v2.)

## Template
### N. Title
- Area:
- Problem in the original:
- Improvement idea:
- Amiga cost/risk:
- Analysis:
