# Crack – Gameplay Improvement List

Living list of things the author (René) sees as deficiencies or improvement opportunities in the original 1986 Amiga game. Used later as the design input for the "Improved" mode of the new codebase (HTML demo -> macOS/iOS -> new Amiga 500 version).

**Status: ideas only. Nothing on this list is to be implemented now.** The current work is analysing and faithfully re-creating the original; these items are for a later phase.

## How to use this list
- Add items as they come up; don't filter yet.
- Each item: short title, what is wrong/missing, idea for improvement (optional), area, and priority later.
- The original behaviour stays available as "Classic" mode; improvements are options on top.
- Areas: Ball/Physics, Paddle/Control, Bricks/Levels, Power-ups, Bonus (Coconut game), Intro/Presentation, Audio, UI/Score, Difficulty, Platform (touch/mouse/keyboard), Amiga constraints.
- Amiga constraint flag: mark items that may be costly on a stock A500 (CPU/chip RAM/sprites).
- "Analysis" lines are to be filled in once the source code has been analysed.

## Items

### 1. Slightly wider paddle by default
- Area: Paddle/Control
- Problem in the original: default paddle feels too narrow.
- Improvement idea: increase default width a little; keep wide/narrow bonuses relative to it.
- Amiga cost/risk: low (sprite/bob width, hit-test constants).
- Analysis: (todo) find paddle width constants and how bonuses change them.
- Priority: (later)

### 2. Playfield ratio / repetitive ball moves
- Area: Ball/Physics, Bricks/Levels
- Problem in the original: the ball tends to repeat the same movement patterns. Suspected cause: playfield size/ratio in combination with the discrete ball steps.
- Improvement idea: check playfield dimensions versus the set of possible ball directions; with continuous angles and small paddle-based variation, repeating loops should disappear.
- Amiga cost/risk: low.
- Analysis: (todo) check playfield size, step tables and whether the ball path can fall into closed loops.
- Priority: (later)

### 3. Bonus falling speed
- Area: Power-ups
- Problem in the original: bonuses fall at the same speed as the ball, which makes them very hard to catch when the ball is falling too.
- Improvement idea: make bonus fall speed independent of ball speed (slower, constant). René (2026-11-26): the fall must differ from the ball's movement so that a bonus can actually be caught without losing the ball.
- Amiga cost/risk: low.
- Analysis: `MoveFSpr` (game.s) moves the bonus sprite a constant 2 px per frame (vstart +2); the ball moves dy = 1..4 (5 after a paddle-speed rule) px per frame. The bonus starts at the brick the ball just hit, so it often reaches the paddle line around the time the ball comes down again. Ideas: slower fall (1 px/frame or sub-pixel), or a short hold before it falls, so the ball and the bonus arrive at different times.
- Priority: (later)

### 4. Ball shadow
- Area: Presentation
- Problem in the original: ball has no shadow, hard to judge its position against the background.
- Improvement idea: add a shadow under/behind the ball.
- Amiga cost/risk: medium (extra bob or sprite for the shadow; may need dedicated sprite channel on A500).
- Done (v2, branch `feature/ball-shadow`, René 2026-12-09): the ball is a bob instead of hardware sprite 0/1 (a sprite is not affected by Extra Half Brite): it lies in the playfield, darker under brick and paddle shadows, and casts a shadow 2 right / 2 down (the paddle's 3 / 3 was too far for the small ball), behind the ball and the paddles. C core: `cg_render.c` (`draw_ball_at`, `draw_ball_shadow`). Amiga: `port/amiga/game/game.c` ("the ball as a bob": one display buffer, each ball saves the 6 planes under its 9 x 2-word box and puts them back first thing next frame; the paddle blit clears plane 6 under the paddle). Enemy, laser shot and falling bonus stay sprites in front of the ball for now (enemies to be removed, bonus to become a bob: René). Two balls: two bobs. Timing (2026-12-10, after optimising the drawing and a double copper list): drawing median 72 raster lines with two balls, 90 with a dummy third ball (limit 112; HANDOFF.md, CLAUDE.md "Amiga frame budget"); a bonus bob or more bobs need interleaved bitplanes / double buffering.
- Priority: done

### 5. Rethink the enemies
- Area: Bricks/Levels, Difficulty
- Problem in the original: the enemies add no real benefit to the gameplay.
- Improvement idea: redesign completely or remove; decide after analysing what they currently do.
- Amiga cost/risk: depends on the redesign.
- Analysis: (todo) document current enemy types, movement, collision and effects.
- Priority: (later)

### 6. Level change: only the right side opening
- Area: Bricks/Levels, Power-ups
- Problem in the original: the level-change bonus opens an exit, and the player continues forward even when the paddle leaves through the left opening.
- Improvement idea (decided by René): open only the right side port, so the player can't accidentally go back a level.
- Amiga cost/risk: low.
- Analysis: (todo) find exit handling code for left and right openings and how the level-change bonus opens them.
- Priority: (later)

### 7. Distinct bonus sprites
- Area: Power-ups, Presentation
- Problem in the original: the player can't tell which bonus is falling and therefore which one he gets.
- Improvement idea: give every bonus type its own graphics (symbol and/or colour).
- Amiga cost/risk: medium (more graphics in chip RAM, still small).
- Dependency: item 37 (show the type already in the brick).
- Priority: (later)

### 8. Absolute ball position from angle and speed
- Area: Ball/Physics
- Problem in the original: ball moves in discrete steps per vblank (n pixels left/right, up/down), so speed depends on the angle; at "higher" angles the ball is faster.
- Improvement idea: store ball position as fixed-point (or float in ports), compute each frame position += speed * (cos, sin) of the angle, round to pixel for drawing. Constant speed for all angles.
- Amiga cost/risk: low to medium (fixed-point math, sin/cos table lookup; no float needed).
- Analysis: (todo) document the original step tables and effective speed per angle for the "Classic" mode.
- Priority: (later)

### 9. Slower start speed, speed up with level
- Area: Ball/Physics, Difficulty
- Problem in the original: ball speed is too high at the start.
- Improvement idea: start slower and increase gradually with level number.
- Amiga cost/risk: low.
- Priority: (later)

### 10. Low-pass filtering of paddle movement
- Area: Paddle/Control
- Problem in the original: paddle position precision is limited by raw input.
- Improvement idea: slight low-pass filter (e.g. exponential smoothing) of the input to get higher effective position precision. Check latency trade-off; keep it small.
- Amiga cost/risk: low (a few fixed-point operations per frame); input device on Amiga is mouse counters.
- Priority: (later)

### 11. Multi-ball bonus (3 balls)
- Area: Power-ups
- Problem in the original: no multi-ball bonus.
- Improvement idea: bonus that splits into 3 balls.
- Amiga cost/risk: medium (three balls to draw, test and shadow; the ball loop must be efficient).
- Dependency: item 8 (ball movement) should be done first, item 4 (shadows) multiplies the drawing cost.
- Priority: (later)

### 12. Rethink how the paddle influences the ball
- Area: Paddle/Control, Ball/Physics
- Problem in the original: the paddle's effect on the ball's angle (and maybe speed) is not satisfactory.
- Improvement idea: define a new reflection model, e.g. angle depends on hit position along the paddle, optionally plus paddle velocity; keep a minimum vertical component so the ball never becomes (nearly) horizontal.
- Amiga cost/risk: low (table based).
- Dependency: item 8; also related to item 2.
- Analysis: (todo) document how the original computes the bounce.
- Priority: (later)

### 13. Hall of fame in the demo cycle: scroll through the list
- Area: UI/Score, Intro/Presentation
- Problem in the original: the idle hall of fame (shown in turns with the demo when the menu is idle) is a static list from the top; only the first entries are ever seen.
- Improvement idea: scroll slowly from the highest entry towards the lower ones while it is shown (e.g. a fixed number of pixels per frame, a short pause at the top, then back to the menu after the end or the time limit).
- Amiga cost/risk: low (the list window already scrolls in browse mode).
- Analysis: idle display = `hiscore/index.html?attract=1` / Rust `hiscore::Mode::Attract` (closes after 15 s); browse mode scrolls with `ListcNT`.
- Priority: (later)

### 14. Remove battle mode
- Area: UI/Score, Platform
- Problem in the original: two players on one screen with a shared ball (both paddles anywhere, laser on the fire button, enemy bombs); hard to offer on a phone, and the ports never implemented it (the menu item starts the one-player game).
- Improvement idea: drop the mode and the menu item BATTLE MODE.
- Dependency: item 15 (same menu block); the battle-only code (`Sp5`, bombs `fspr3`, `BattleTime`, `LaserCnt`) is not needed in the new codebase.
- Priority: (later)

### 15. Remove two player mode
- Area: UI/Score, Platform
- Problem in the original: TWO PLAYER = two paddles on a split field (left / right half), shared ball, score and lives; not implemented in the ports.
- Improvement idea: drop the mode, the menu item TWO PLAYER and the PLAYER TWO: MOUSE / JOYSTICK option.
- Dependency: item 14; frees menu lines for item 17.
- Priority: (later)

### 16. Main menu: stage letter in the game font, with shadow
- Area: UI/Score, Intro/Presentation
- Problem in the original: the stage letter is a hardware sprite (glyph doubled in x and y, one colour) that does not match the rest of the screen.
- Improvement idea: draw the letter with the game font (`font.bin`, as in the HUD) and a shadow.
- Done (v2, 2026-12-10, PR #4): in the menu's own italic font instead of the game font (René's choice), with a
  shadow, centred after "STAGE:"; the letters in `art/menu_stage_letters.png`. Details: item 43.

### 17. Main menu: hall of fame item
- Area: UI/Score, Platform
- Problem in the original: the hall of fame is only reachable with Space (or H in the ports, or the idle cycle); on touch devices there is no visible way.
- Improvement idea: a menu item HALL OF FAME (e.g. in the place of a removed item, see 14/15).
- Priority: (later)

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
- Dependency: item 20 (an editor makes it easier).
- Priority: (later)

### 20. Level editor
- Area: Bricks/Levels, Platform
- Problem in the original: the editor "Construction" (`amiga/source/constr.s`) is a separate program and not ported.
- Improvement idea: port it (desktop first) to build and change levels; maybe share levels.
- Priority: (later)

### 21. "Last brick" problem
- Area: Ball/Physics, Difficulty
- Problem in the original: the last few bricks can take very long when the ball repeats the same path.
- Improvement idea: after N seconds without a brick hit, nudge the ball (small change of angle or position).
- Dependency: related to items 2, 8 and 12.
- Priority: (later)

### 22. Power tower warning
- Area: UI/Score
- Problem in the original: the paddle explodes when the power tower is used up, without warning.
- Improvement idea: the tower blinks and/or a sound plays when only a few bands are left.
- Priority: (later)

### 23. Continue after game over
- Area: Difficulty, UI/Score
- Problem in the original: game over always starts again at level 1.
- Improvement idea: offer to continue at the level reached, with the score reset (like arcade machines).
- Priority: (later)

### 24. Save and resume (iOS)
- Area: Platform
- Problem in the ports: if iOS ends the app in the background, the running game is lost.
- Improvement idea: save the game state when the app is left and offer to resume at the next start.
- Priority: (later)

### 25. Haptics (iOS)
- Area: Platform, Audio
- Improvement idea: a light vibration on paddle and brick hits (and a stronger one for the explosion); can be switched off.
- Priority: (later)

### 26. Game controller support
- Area: Platform, Paddle/Control
- Improvement idea: Xbox / PlayStation / MFi controllers (GameController framework on iOS/macOS, gilrs or similar on the desktop), in the spirit of the Amiga joystick.
- Priority: (later)

### 27. Game Center leaderboard
- Area: UI/Score, Platform
- Improvement idea: a global hall of fame in addition to the local one.
- Priority: (later)

### 28. Touch settings: paddle sensitivity, left-hand mode
- Area: Platform, Paddle/Control
- Improvement idea: adjustable paddle speed for the finger (`paddleGain`), and the touch pad on the left side for left-handed players.
- Priority: (later)

### 29. Use the black side margins (iPhone)
- Area: UI/Score, Platform
- Problem in the ports: on a wide phone screen the margins beside the picture are mostly empty.
- Improvement idea: show the current bonus or a bonus legend there.
- Dependency: item 7 (distinct bonus sprites).
- Priority: (later)

### 30. Optional CRT look
- Area: Intro/Presentation
- Improvement idea: scanlines / slight blur as an option, for the feel of a 1986 monitor.
- Demo (2026-11-26, René: thumbs up, keep for later; the demo code was removed again): a page with the HTML game and a WebGL CRT shader on top (scanlines with a Gaussian beam per source line, RGB grille, glow, curvature, vignette; sliders and presets). Cost: GPU well under 1 % at 3 Mpx / 50 Hz, CPU about 0.05 ms per frame. The native apps draw on the CPU (softbuffer on the desktop, a CGImage in a CALayer on iOS), so there it needs a GPU path (wgpu / Metal); per pixel on the CPU it would cost one to two cores.
- Priority: (later)

### 31. Music in the menu
- Area: Audio
- Problem in the ports: the original plays the intro 2 songs in the menu; not ported yet (open item in `TODO.md`, faithful port).
- Improvement idea: port it; optionally also music during the game (the original has none).
- Done (faithful port, 2026-12-05): song B of the intro 2 player in the menu and the hall of fame, on all platforms
  (`cg_flow.c`; Amiga `menu.c` / `hiscore.c`). Still open (v2 idea): music during the game.
- Priority: (later, for the game music)

### 32. Remove the reverse paddle bonus
- Area: Power-ups, Paddle/Control
- Problem in the original: bonus 17 reverses the paddle movement (the mouse works the wrong way round) when MousX is odd at the catch; with the other half of the coin flip it gives a second, mirrored paddle (`BONUS_STATUS.md`).
- Improvement idea: remove the reverse effect. Decide what bonus 17 does instead: always the second paddle, or a new bonus (e.g. item 11, multi-ball).
- Dependency: items 7 and 11.
- Priority: (later)

### 33. No black line between adjacent bricks
- Area: Bricks/Levels, Intro/Presentation
- Problem in the original: neighbouring bricks are separated by a black vertical line, so a row looks like single tiles instead of a wall.
- Improvement idea: draw the bricks without the gap (change the brick graphics, or draw them overlapping by one pixel).
- Analysis: (todo) check whether the line is part of the brick tiles (Back sheet, `DrawBlock`) or the background between the 16 px cells.
- Priority: (later)

### 34. Shadow for the life icons
- Area: UI/Score, Intro/Presentation
- Problem in the original: the small paddles showing the remaining lives (`MakeLives`, bottom right of the playfield) have no shadow, unlike the paddle and the bricks.
- Improvement idea: add the same half-bright shadow as the paddle (EHB plane, offset down/right).
- Priority: (later)

### 35. Shadow for "GAME PAUSED"
- Area: UI/Score, Intro/Presentation
- Problem in the original: the pause text (colour 31, `Printtext`) has no shadow and can be hard to read on the background picture.
- Improvement idea: draw a shadow (half-bright or black, 1 px down/right) under the text.
- Priority: (later)

### 36. Check the ball / brick collision
- Area: Ball/Physics
- Problem in the original: some brick hits and reflections look "unnatural".
- Analysis so far (`ball_physics.md`, "Known flaws"): only two probe points per frame and probe 2 is skipped when probe 1 hits (corner hits, tunnelling at dy=4); x advances even when probe 1 hit; a destroyed brick adds one extra y step; random +-1 pushes after a hit; columns 11-12 alias into the next row; coarse x steps (2 px per unit).
- Improvement idea: collect concrete cases (screenshots / seeds + frames in the headless HTML), then a new collision model: sweep the ball path, find the first brick edge hit, reflect on that edge (corner = both), no random pushes.
- Dependency: items 2, 8, 12, 21.
- Priority: (later)

### 37. Show the bonus type in the bonus brick
- Area: Power-ups, Bricks/Levels
- Problem in the original: all bonus bricks (types 9..17) look the same (Back brick 9 with a small cycling bar), so the player can't aim for a wanted bonus or avoid an unwanted one.
- Improvement idea: mark the type on the brick, e.g. a small symbol or letter, or a colour per type for the bar; the same symbol as the falling bonus (item 7).
- Analysis: `DrawBlock` draws every type > 8 as brick 9; the bar is colour 31 (copper colour cycling).
- Dependency: item 7.
- Priority: (later)

### 38. Animate the bonus bricks
- Area: Power-ups, Bricks/Levels, Intro/Presentation
- Problem in the original: bonus bricks are static (only the small bar in colour 31 cycles with the copper colours), so they barely stand out from the normal bricks.
- Improvement idea: animate them somehow, e.g. a slow shimmer or glint running over the brick, a pulsing symbol, or a few frames of a turning sign.
- Dependency: items 7 and 37 (the animation could show the bonus type).
- Priority: (later)

### 39. Row clear: animate the breaking row, with a sound
- Area: Power-ups, Bricks/Levels, Audio
- Problem in the original: hitting a row-clear brick (type 14, not a falling bonus) removes the whole row at once (all bricks except indestructible type 8, +10 points each); no animation, only the normal brick sound.
- Improvement idea: the row breaks slowly, brick by brick from the hit brick outwards (crack, crumble, fall), with a matching breaking sound (a rumble, or a sequence of brick sounds).
- Analysis: `checkBlock2` / `CheckBlock2` of game.s (type 14 clears `ZSpeicher` row `row*11`); the brick hit animation frames (`DrawFlash`) could be reused.
- Priority: (later)

### 40. Smooth display on the host apps: decouple the picture from the 50 Hz steps
- Area: Platform
- Problem in the original / ports: the game steps at 50 Hz (PAL vblank). The desktop app (`port/desktop/main.c`) steps on a 20 ms timer and shows each new frame without waiting for the display's refresh (60 / 120 Hz on Macs), so frames reach the screen at uneven intervals: the moving ball judders (René 2026-12-09, noticed with the ball shadow; worse when the app runs as a background process, timer throttling by macOS). iOS and the web app show 50 Hz steps on 60 / 120 Hz screens too.
- Improvement idea: present in step with the display (vsync), keep the game logic at a fixed step; with item 8 (ball position as fixed point from angle and speed) the ball (and paddle) can be drawn at the position interpolated between two steps, so the motion is smooth at any refresh rate. The Amiga version stays at 50 Hz.
- Amiga cost/risk: none (host apps only).
- Dependency: item 8.
- Priority: (later)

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
- Done (v2, branch `feature/menu-200`): `CG_MENU_H` 200 (`cg_menu.h`); the leave wipe (DelScrLine) over the 200 rows, 50 frames instead of 64 (same speed per row); the name entry test area moved to the bottom right corner (x >= 288, y >= 184; was the ground at y >= 212); `cg_flow.c` frame size; Amiga `menu.c`: display window lines $2c..$f3, copper colour events below row 200 dropped, colour 0 black from line $f4 (the border), frame work at line 245. The menu picture data stays 320 x 256 (only the top rows are shown). The HTML reference page `port/web/menu/` keeps 320 x 256.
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
  - Kept: the HTML reference pages (`port/web/coconut`, the reference flow), the coconut assets for them (`make_coconut.py`), `converted/` and the analysis docs (`docs/COCONUT_GAME.md`).

## Open questions
- Item 5: remove the enemies entirely, or redesign them (e.g. as optional obstacles/targets)?

## Template
### N. Title
- Area:
- Problem in the original:
- Improvement idea:
- Amiga cost/risk:
- Analysis:
- Priority: (later)
