# Crack – Gameplay Improvement List

Living list of things the author (René) sees as deficiencies or improvement opportunities in the original 1986 Amiga game. Used later as the design input for the "Improved" mode of the new codebase (HTML demo -> macOS/iOS -> new Amiga 500 version).

**Status:** the faithful version is `main` (v1.0.0); items are implemented on the `v2` branch one by one.

Sections: **Priority** (next up), **High**, **Medium**, **Low**, **Disregarded** (not to be done, René's call),
**Done** (done and closed). The item numbers stay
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

(none open)

## Medium

(none open)

## Low

### 20. Level editor
- Area: Bricks/Levels, Platform
- Problem in the original: the editor "Construction" (`amiga/source/constr.s`) is a separate program and not ported.
- Improvement idea: port it (desktop first) to build and change levels; maybe share levels.

### 28. Touch settings: paddle sensitivity, left-hand mode
- Area: Platform, Paddle/Control
- Improvement idea: adjustable paddle speed for the finger (`paddleGain`), and the touch pad on the left side for left-handed players.
- Left-hand mode done (v2, 2026-12-13, with item 50): "Left-handed" in the iOS Settings app (`Settings.bundle`,
  `left_handed`): the picture at the right, the paddle pad on the left (margin + left frame; `paddleGain` from the
  pad's width, 1.6..2.4), the magnet zone over the score panel. Open: the paddle sensitivity.

## Disregarded

### 25. Haptics (iOS)
- Area: Platform, Audio
- Improvement idea: a light vibration on paddle and brick hits (and a stronger one for the explosion); can be switched off.
- DISREGARD (René 2026-12-26).

### 27. Game Center leaderboard
- Area: UI/Score, Platform
- Improvement idea: a global hall of fame in addition to the local one.
- DISREGARD (René 2026-12-25).

## Done

Done and closed items, by number, shortened 2026-12-25 (what v2 does now, the names to search for, what is still
open). The full text until then (problems, ideas, earlier tries, measurements):
`_backup/GAMEPLAY_IMPROVEMENTS_full_2026-12-25.md` and the git history; per-PR detail: the PR descriptions.

### 1. Slightly wider paddle by default
- Done (v2; no details noted).

### 2. Playfield ratio / repetitive ball moves
- Done (v2, 2026-12-11): the v2 ball model (item 8) and the loop nudge (`docs/BALL_MODEL.md`, Loops) break repeating
  paths.

### 3. Bonus falling speed
- Done (v2, PR #47, 2026-12-20): a bonus falls at half the ball's vertical speed at the hit (0.75 .. 1.7 px per
  frame, `cg_game.c begin`); two can fall at once (`CG_FALLS`; Amiga: the second coin = sprites 0 / 1). Test
  `bonus_falls_at_half_the_ball_speed`. The HTML reference keeps 2 px per frame and one bonus.

### 4. Ball shadow
- Done (v2, `feature/ball-shadow`, 2026-12-09): the ball is a bob (EHB-darkened under shadows), with a shadow 2 right
  / 2 down. `cg_render.c draw_ball_at` / `draw_ball_shadow`; Amiga `game.c` ("the ball as a bob": saves and restores
  the 6 planes under its box). 2026-12-31: the shadow falls on the picture only, never on a brick (as the bricks'
  own shadows; on a brick it looked as if the ball had entered it): `cg_render.c on_brick`; Amiga: the shadow blit
  `A & ~B | C` with B = a brick pattern of the box's two cells (`ball_pat`, built once, chosen in `ball_box`; no B
  without a brick under the box). Cost per ball: ≈ 0.3 lines below the bricks, ≈ 1 line in the brick area.

### 5. Rethink the enemies
- Done (v2, #76 + #78, 2026-12-26): redesigned instead of removed (`docs/ENEMIES_V2.md`): six new enemies with their own
  paths and sprites, a cast per difficulty (EASY only the bat as loop breaker; the shell turtle after a lost ball was removed 2026-12-28, NORMAL bat + will-o'-wisp, HARD bat
  + boulder + hawk + mason beetle; the bat as loop breaker on every difficulty), a bounce that never sends a ball down,
  hit points and points; two at once only as a pair of one narrow type; on the Amiga as sprites 2 + 3. Still open
  (`TODO.md`): the mix and the helpers judged by playing, the Amiga's logic time, stone chips on a break.

### 6. Level change: only the right side opening
- Done (v2, with item 46, 2026-12-14): the door bonus (15) opens only on the right (`gate_step` / `open_door`); only
  the cheat key Y goes back a level.

### 7. Distinct bonus sprites
- Done (v2, PR #46, 2026-12-20): the falling bonus is a turning 16 x 16 coin with its brick's symbol (item 37), a ring
  in the cycling colour 31 (`cg_fall_pic`, `CG_FALL_HALF`; `make_game.py bonus_coin`, `cg_render.c draw_bonus`;
  Amiga: sprites 4 / 5 attached). Tests `falling_bonus_shows_its_type`, `bonus_caught_where_it_touches`. The HTML
  reference keeps the old coin.

### 8. Absolute ball position from angle and speed
- Done (v2, `feature/ball-model`, 2026-12-11): position in screen pixels x 256, a fixed speed, directions from a
  velocity table (`docs/BALL_MODEL.md`). No "Classic" switch: the classic game is `main`.

### 9. Slower start speed, speed up with level
- Decided (René 2026-12-11 / 13): one fixed speed per difficulty, EASY / NORMAL 3.0, HARD 3.4 px per frame; no rise
  per level (`docs/BALL_MODEL.md`).

### 10. Low-pass filtering of paddle movement
- Closed (René 2026-12-11): not needed with the v2 paddle (sub-pixel pointer, mouse capture, item 12).

### 11. Multi-ball bonus (3 balls)
- Done (v2, #23, 2026-12-23): up to three balls; bonus 16 adds two, bonus 17 one; with more than one ball they fly at
  90 / 80 / 70 % speed (`add_balls`, `xb[]`, `brick_box`). Cheat key O: three balls. Amiga: three ball bobs (bench,
  `THREEBALL=1`).

### 12. Rethink how the paddle influences the ball
- Done (v2, PR #9 ball model, PR #14 sticky bend, 2026-12-12): the paddle mirrors the angle, bent against its movement
  (5° per px/frame, at most 30°); easier hits (+2 px at the ends, the stretch moved since the last frame); desktop /
  web capture the mouse while playing. Details: `docs/BALL_MODEL.md` (Paddle).
- Still to check: the demo / Auto paddle now bends the ball steep.

### 13. Hall of fame in the demo cycle: scroll through the list
- Done (v2, `feature/hiscore-attract`, 2026-12-13): the idle list waits 6 s at the top, scrolls 1 row per frame to the
  end, waits 4 s (`CG_HI_AUTO_*`); browse mode closes after 60 s idle (2026-12-27: 96 s, `CG_HI_IDLE`, also
  the name entry, which drops the entry, and the list after it; test `every_screen_returns_to_the_menu`); the screens fade in / out
  in 16 frames (`cg_fade_comp`); song B plays on between menu and hall of fame. Test
  `hall_of_fame_attract_scrolls_then_wipes`.

### 14. Remove battle mode
- Done (v2, PR #12 menu rework, 2026-12-12): the menu item BATTLE MODE is gone.

### 15. Remove two player mode
- Done (v2, PR #12, 2026-12-12): TWO PLAYER and the CONTROL block are gone.

### 16. Main menu: stage letter in the game font, with shadow
- Done (v2, PR #4, 2026-12-10): in the menu's own font with a shadow (item 43); since PR #12 a menu value drawn at run
  time (`art/menu_font.png`).

### 17. Main menu: hall of fame item
- Done (v2, PR #12, 2026-12-12): the menu item HISCORE.

### 18. Remove the coconut game
- Done (v2, PR #6, 2026-12-10): see item 44. Still open: the score balance without the coconut points.

### 19. New levels for stages H–O
- Done (v2, `feature/stages-a-g`, 2026-12-13): only the real stages A..G (`CG_STAGES`); `converted/` and the HTML
  reference keep all 15. New stages: still open (item 20).
- Done (v2, `feature/stages-a-e`, 2026-12-29): only A..E (René 2026-12-29). On the released disk (`Crack.adf`) F..O are all
  the one template; the 1995 folder's F (8 levels of its own, 24 = the template) and G (32 levels of its own) never
  shipped. They stay in `converted/stages/` and `amiga/data/Stages/` as material for the level rework (TODO.md).
- Done (v2, `feature/level-bot`, 2027-01-01): Stage F = the start stage (`art/stages/stage_start.json`, 16 levels with
  their own enemies per difficulty; the new stage form of `tools/assets/levels.py`), after A..E so that their levels,
  the settings and the recordings stay; the HTML reference keeps the converted F.

### 21. "Last brick" problem
- Done (v2, PR #9, 2026-12-12; reworked 2026-12-21): the loop nudge turns the ball only when its state repeats (ring
  of 32 reflections) or, as a fallback, once per second after 15 s without progress (`docs/BALL_MODEL.md`, Loops).

### 22. Power tower warning
- Done differently (v2, PR #46, 2026-12-24): the power no longer blows up the paddle; the tower shows the time left of
  a timed bonus (enlarge, door, laser; 60 s on NORMAL / HARD, item 60), with the clock's tick in the last 8 s. The
  laser heats up (`las_heat`; René 2027-01-01: full rate 10 s, then slower to 1 shot every 1.5 s, cools in 10 s:
  `cg_game.h` `CG_LASER_*`). EASY: no time limits. The demo ends after 120 s.
- v2 (`feature/power-tower`, René 2026-12-31): the tower is **empty (all grey) at rest**. A catch of a timed bonus
  fills it, a box per frame (22 frames for 60 s, the auto bonus's 30 s half), with the fill sound (ScoreSound on
  channel 3, a stroke every second box, rising pitch: `FILL_*`); no refill after a time is up (`big_end` removed). The
  level end fills it up (+5 score for 23 frames: the same 1,150 points), holds it until the fanfare ends (69 frames,
  `LEVEL_END_F`; was 115 frames of countdown), then fades; no fill sound there (the fanfare plays on all 4 channels).
  A new level and a lost life start empty (`tower_empty`; `CG_PRESTORE` keeps its 24 frames, without the refill).
  Test `power_tower_empty_at_rest`.

### 23. Continue after game over
- Done (v2, #19, 2026-12-13; 2026-12-23): on EASY and NORMAL "CONTINUE 9" counts down 10 s; a click goes on at the
  level reached with 3 lives; the score stays frozen (`g->frozen`, HUD digits in grey colour 7). `CG_CONTINUE`,
  `can_continue` / `continue_game`. Test `continue_after_game_over`.

### 24. Save and resume (iOS)
- Done (v2, PR #53, 2026-12-25): leaving the app writes the running game to `game.save` (`CgFlowSnap`: the whole state,
  guarded by version, size, layout, build and checksum); the next start shows it paused. Not the demo, the menu, the
  hall of fame or a pending name entry. Tests `snapshot_restore_is_exact`, `snapshot_mismatch_is_refused`,
  `restored_game_waits_paused`.

### 26. Game controller support
- Closed (René 2026-12-25): not to be done.

### 29. Use the black side margins (iPhone)
- Closed (René 2026-12-25): not to be done.

### 31. Music in the menu
- Done (faithful port, 2026-12-05): song B in the menu and the hall of fame; v2 PR #12: MUSIC ON / OFF. Music during
  the game: item 51.

### 32. Remove the reverse paddle bonus
- Done (v2, 2026-12-14): no reverse effect; since 2026-12-23 bonus 17 adds one ball (item 11), the second paddle is
  gone.

### 33. No black line between adjacent bricks
- Done (v2, `feature/game-screen-polish`, 2026-12-11): see item 45.

### 34. Shadow for the life icons
- Done (v2, 2026-12-11): a 2-px shadow, the icons at x 191 − 17 n, y 191; see item 45.

### 35. Shadow for "GAME PAUSED"
- Done (v2, 2026-12-11): a 1-px shadow, the text in colour 1; see item 45.

### 36. Check the ball / brick collision
- Done (v2, `feature/ball-model`, 2026-12-11): sub-steps of at most 1 px, x and y apart, the leading side tested
  against the cells (both when it spans two), walls at x 32 / 208, no random pushes (`docs/BALL_MODEL.md`).

### 37. Show the bonus type in the bonus brick
- Done (v2, PR #40, 2026-12-20): a symbol per type in `#777` on the bonus brick (`make_game.py BONUS_SYM`, tiles
  13..21); the falling coin shows the same (item 7). The HTML reference keeps the original brick.

### 38. Animate the bonus bricks
- Done (v2, PR #40, 2026-12-20): a white glint runs over one bonus brick at a time; each glints once in 10 s, at most
  one per second (`CG_GLINT_PERIOD`, `CG_GLINT_MIN`, `glint_plan`).

### 39. Row clear: animate the breaking row, with a sound
- Done (v2, PR #43, 2026-12-20): from the hit brick outwards each brick turns white, cracks and falls as rubble
  (about 57 frames, `cg_row_clear` / `row_step`, `CgRubble`); the row is gone for the game at once; the game halts
  only when it was the last row (`CG_RUB_HALT`). Pieces `CG_RUB_WIDE`; `cg_render.c draw_rubble`, Amiga
  `game/rubble.h` + `rubble.s`; bench `RUBBLE=1`.

### 40. Smooth display on the host apps: decouple the picture from the 50 Hz steps
- Done (v2, PR #16, 2026-12-12): vsync on the desktop; the game's moving parts drawn between the last two steps
  (`CgGame.prev`, `cg_render_at` / `cg_flow_frame_at`) on desktop, web and iOS. Switches `CRACK_BLEND=0`,
  `CRACK_FPS=1`, web `?blend=0`. Test `blend_ends_are_the_two_steps`. The rest: item 52 (closed).

### 41. Power tower fades with the screen
- Done (v2, `feature/tower-fade`, 2026-12-10): while fading the tower keeps its band colours (`cg_render.c fade_col`,
  Amiga `tower_fade`).

### 42. Menu 320 x 200 instead of 320 x 256
- Done (v2, `feature/menu-200`): only the top 200 rows (`CG_MENU_H`); the leave wipe 50 frames. The HTML reference
  keeps 320 x 256.

### 43. Stage letter in the menu font
- Done (v2, `feature/menu-200`, 2026-12-10): letters cut from the menu picture into `art/menu_stage_letters.png`,
  drawn into the picture (no sprite); since PR #12 drawn at run time (item 16). The HTML reference keeps the sprite.

### 44. Remove the coconut game
- Done (v2, `feature/remove-coconut`, 2026-12-10): removed with its menu switch (`custom/gfx/MenuGfx.png` without the
  text), key C and the title-bar tap, on all platforms (`cg_coconut*` gone, `CG_MENU_NO_ITEM`; Amiga: code −6.8 KB,
  disk −64 KB). Kept: the HTML reference pages and `converted/`.

### 45. Game screen: bricks without the black line, left border aligned, life icons with a shadow
- Done (v2, `feature/game-screen-polish`, 2026-12-10 / 11 / 21): bricks fill their cell (`make_game.py`, bevel
  colours 2 / 7); bricks, paddle, life icons cast a 2 / 2 shadow (`shade_cell`, `shade_around`, `shade_all`; all 16
  brick rows, `shade_low`); the left bamboo 1 px left, the picture from x 32, the top rows kept (`art/game_pic_border.png`,
  `art/game_frame.png`, `art/game_lives.png`); "GAME PAUSED" in colour 1 with a shadow; the ball shaded in colours
  0..7 (`BALLCOL`); the drops removed, the bamboos closed. The HTML reference keeps the original graphics.

### 46. Door bonus (15): show that the door is open
- Done (v2, 2026-12-14): a gate in the right bamboo opens from the middle and shows a `>` in colour 31; the paddle
  leaves once it is open; on NORMAL / HARD it closes after 60 s (item 60). `gate_step`, `open_door`, `big_step`,
  `draw_gate`. 2026-12-20: the balls are hidden while the paddle leaves (test `no_ball_while_the_paddle_leaves`).

### 47. Ball with a black outline
- Closed (René 2026-12-11): the ball stays 6 x 6 without an outline.

### 48. Aim the start
- Done (v2, `feature/ball-model`, 2026-12-11): a dotted pointer swings 50° left and right above the waiting ball, the
  click launches at its angle; auto launch after 15 s with the paddle still. Also for the magnet (hold bonus 12):
  it catches only while the button is held (cheat key M turns it on). iOS: the paddle finger is the held button
  (`crack_aiming`). Details: `docs/BALL_MODEL.md` (Paddle).
- Open: the pointer's colour (the cycling colour 31) may not be the right look.

### 49. Menu: the selected stage highlighted as the other settings
- Done (v2, PR #12, 2026-12-12): the stage letter in the value colour `$ECA`, white while the pointer is on the item.

### 50. Magnet paddle: show when it is ready to catch
- Done (v2, `feature/magnet-armed`, 2026-12-12): while armed the paddle's ends pulse (`cg_magnet_glow`,
  `make_game.py MAG_ARMED`; copper only). iOS (2026-12-13 / 21): a second finger on the "Arm Magnet" zone arms it.
  Details: `docs/BALL_MODEL.md` (Armed magnet).

### 51. Music during the game
- Closed (René 2026-12-23): not to be done.

### 52. Smooth display: the other screens, ProMotion, the occasional double refresh
- Closed (René 2026-12-25): not to be done.

### 53. Magnet hum: a sound while the magnet is active
- Closed (René 2026-12-25): not to be done.

### 54. Main menu: dither the background gradient as the hall of fame's sky
- Done (v2, 2026-12-13): rows 0..167 dithered among colours 13, 27, 28 (`art/menu_stone.png`, `make_menu.py
  gradient_events`). The HTML reference keeps the original.

### 55. Intro 2: dither the sky gradient as the hall of fame's sky
- Done (v2, 2026-12-13): the sky dithered between colours 29 and 30 (`art/intro2_pic.png`, `make_intro2.py
  sky_events`). The HTML reference keeps the original.

### 56. Fade out the menu music before the game starts
- Done (v2, 2026-12-13): the music fades with the menu's wipe towards the game and the demo
  (`cg_menu_music_volume`).

### 57. At most 5 lives
- Done (v2, 2026-12-14): at most 5 lives = 4 life icons (`SPARE_MAX`); at the limit bonus 10 still scores but adds
  nothing. The HTML reference keeps no limit.

### 58. Life icons rise in and sink out
- Done (v2, 2026-12-14): a new icon rises 9 px in 18 frames, a lost one sinks after the explosion (`CG_LIFE_F`,
  `life_move`).

### 59. Enlarge bonus never shrinks the paddle
- Done (v2, 2026-12-14): the paddle stays at the largest size (`catch_bonus`).

### 60. Time limit for the enlarged paddle
- Done (v2, 2026-12-14 / 15): on NORMAL / HARD it ends after 60 s (`BIG_BAND_F`), the power tower shows the time
  left; in the last 8 s a clock ticks faster, a strike at the end, the other effects quieter (`warn_tick`, `WARN_*`,
  `art/clock_tick.wav`). The door (item 46) and the laser (item 22) use the same timer. The auto paddle (bonus 13,
  `feature/auto-timed`, René 2026-12-30: else it could play a whole level alone) too, for **30 s on every difficulty**
  (`AUTO_F`, `auto_n` / `auto_f`): the tower starts half down, the clock ticks, then the paddle glides back under the
  pointer (`auto_end`); a click or another catch still ends it early. Test `auto_bonus_ends_after_30_s`.

### 61. The extra life keeps the active bonus
- Done (v2, 2026-12-14): bonus 10 only adds the life (`catch_bonus`).

### 62. Fewer hits for the grey bricks on EASY
- Done (v2, 2026-12-20 / 22): EASY halves the grey brick's hits, rounded up, at least 2 (`load_level`). The grey brick
  is flat, shows a growing crack on every hit (4 patterns x 7 stages, `make_game.py crack_walk`, `crack_base`,
  `CRACK_ST`) and flashes white (`cg_hit_mask`, `hit_step`). Every destroyed brick fades out in 10 frames
  (`cg_fade_mask`, `fade_step`, `CG_FADE_MAX`), except the row clear. The brown bricks shine as a wave at each start
  (`create_flash` / `flash_step`, test `shine_runs_as_a_wave`).

### 63. EASY starts with 5 lives
- Done (v2, `feature/easy-five-lives`, 2026-12-20): `SPARE_EASY`, `start_lives`; a continue still gives 3. Test
  `difficulty_settings`.

### 64. Catch area of the falling bonus
- Done (v2, PR #45, 2026-12-20): the coin against the paddle in screen pixels, 3 px tolerance at each end, from the
  first touch until below the paddle (`move_fspr` / `fall_hit`); since item 7 16 px wide. Test
  `bonus_caught_where_it_touches`. The HTML reference keeps the original.

### 65. EASY: the paddle pulls towards the ball
- Done (v2, PR #51, 2026-12-21): a ball that would miss by at most 4 px pulls the paddle 1 px per frame towards it, at
  most 4 px from the hand (`pull_step`, `PULL_AHEAD`, `PULL_MAX`, `hand_x`); the paddle's vertical reach 2 px more
  (`PAD_Y1_EASY`). Test `easy_paddle_pull`. Open: tune the numbers if needed.

### 66. A ball turned low is slowed (EASY, NORMAL)
- Done (v2, PR #51, 2026-12-21): a ball turned down by a low brick is slowed so it needs at least 24 (EASY) / 18
  (NORMAL) frames to the paddle line (`low_slow`, `SLOW_T_*`, `SLOW_MAX_*`; not after a side wall). Test
  `low_ball_slowed`. Open: tune the numbers.

### 67. Name entry: only characters the font can show, spaces instead of '.' and ','
- Done (v2, PR #20, 2026-12-23): the name takes only space, `-`, `.`, `0`-`9`, `A`-`Z` (`name_glyph`); the empty name
  is 8 spaces, Backspace writes a space. Test `hiscore_name_entry_glyphs_and_backspace`. iOS: the own keyboard
  (item 69).

### 68. A gentle restart after the pause
- Done (v2, `feature/pause-restart`, 2026-12-23): after the pause the game waits 0.5 s (only the paddle moves), then the
  balls speed up from a quarter in 0.5 s (`RESUME_F`, `WAKE_F`, `wake`). Test `resume_after_pause_is_gentle`.

### 69. iOS: a smaller keyboard for the name entry
- Done (v2, PR #56, 2026-12-25): an own QWERTY keyboard over the picture below the sign, square keys, the menu font,
  only the accepted characters (`port/ios/Crack/NameKeyboard.swift`, `crack_font_text`). Test `font_text_masks`;
  launch argument `--name-entry`.

### 70. Hall of fame: the name first, then Herby hammers it into the list
- Done (v2, PR #56, 2026-12-25): the name is typed first with a blinking cursor (`cg_hiscore_cursor`), then Herby walks
  in and hammers it into the row, a letter per stroke (`CG_HI_HAMMER_HIT`, `row_n`). Tests
  `hiscore_name_entry_saves_and_cheat`, `port/amiga/test/test_hiscore.py`.

### 71. EASY: show the brick the waiting ball would hit
- Done (v2, PR #57, 2026-12-25; numbered 55 there): while a ball waits on EASY the brick it would hit first is drawn
  darkened with a white outline (`aim_trace` with the shared `BALL_SUB_STEP` / `brick_ci`, `CgGame.mark`,
  `cg_aim_mark`; Amiga `mark_update` / `mark_paint` / `mark_clear`). Test `easy_aim_marks_the_brick_hit`; bench
  `AIM=1`. René tested it (vAmiga: a magnet hold with two other balls on EASY, no stutter).

### 72. Licence-free background pictures
- In work (v2, `feature/backgrounds`, 2026-12-26): the 8 original pictures replaced by 12 public-domain plates of
  Joseph Smit (*Extinct Monsters*, London 1897) in sepia, one per level in turn (`CG_PICS`); source, colours and how to
  move or zoom one: `art/README.md`. The originals are removed from the repository, the HTML
  reference shows the new ones too. Test
  `level_changes_without_coconut_game` (the pictures 1..12, then 1).

### 73. A gentle launch
- Done (v2, `feature/gentle-launch`, 2026-12-27): ball 1 leaving the paddle (click, auto launch, demo, magnet release)
  goes from half its speed to the full one in 0.4 s, a bit quicker than the pause's wake (item 68; the field was never
  hidden): `LAUNCH_F`, `launch_n` / `launch_w`, ball 1 only (at a magnet release the other balls keep their speed).
  Test `launch_is_gentle`.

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
