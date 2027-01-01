# Enemies in v2: concept (item 5 of GAMEPLAY_IMPROVEMENTS.md)

Status: **concept agreed** (René 2026-12-26: keep enemies, the new model; decisions in section 9). Scope: v2, **every
difficulty, each with its own cast**: helpers on EASY, friendly ones on NORMAL, challengers on HARD. Work: branch
`feature/enemies`, steps 1 and 2 of section 8 (the core with the bat, the boulder and the loop breaker; desktop, web,
iOS). Implementation notes in section 10.

**The shell turtle, the EASY helper, is removed** (René 2026-12-28, after playing it on a test set of EASY levels and a
headless count (neither kept): it saved about 1 in 9 of the missed balls, used about as many of its saves on balls the paddle had
anyway, changed the angle of balls the player was setting up, and distracted above the paddle). EASY has no enemy now
but the bat as loop breaker. No replacement: a safety net below the paddle was built and dropped the same day (René 2026-12-28: "looks
artificial"). The turtle's text
below is kept as history, marked removed.

## 1. Goal and ground rules

Goal: enemies give each difficulty its own flavour. On EASY they help, on NORMAL they are harmless targets that give
points, on HARD they make the game harder in a way a good player can learn and beat: they turn the ball off its line,
shield or rebuild bricks and reward the player who deals with them. They never decide a life on their own.

Ground rules (fairness):
1. **No life is lost because of an enemy**, directly or indirectly: the paddle passes through enemies (as v2 #46 today),
   no bombs, no shrinking paddle, no speed-up beyond the difficulty's ball speed.
2. **Deflection by physics, not by dice**: a ball reflects off an enemy's body by the contact normal, at the
   difficulty's speed. The same hit gives the same bounce; the player can learn it (today: a random direction).
3. **Never downwards** (René 2026-12-26): an enemy never sends a ball down. A ball that hits one keeps flying up, or
   is turned up (3.1).
4. **Out of the player's zone**: a friendly enemy or a challenger is solid only while its centre is above the lowest
   brick row's bottom (y 134). Below that it is a ghost (drawn half bright, no collision). Only the EASY helpers may
   come lower (they can only send a ball up, rule 3).
5. **Telegraphed**: an enemy announces itself (the gate opens, a short peek) and its special moves (a swoop, a repair)
   with a visible wind-up of at least 0.5 s.
6. **Readable**: a clear silhouette with a dark outline (as the v2 ball, item 47) that does not blend into the level
   picture.
7. **Bounded**: at most 2 enemies at once; none while the ball waits on the paddle (the aim), in the level-end
   countdown, after a lost life until the ball flies, or in the demo. A ball held by the magnet ignores them (as today).

## 2. What the enemies do today (v2)

| Aspect | Today |
|---|---|
| Appearance | HARD only. With no enemy on screen the gate in the top border opens with chance 1/512 per frame (about every 10 s), 10 frames open, then an enemy starts at the gate (x 115, y −20 .. −14) |
| Paths | 10 tables (`Bahn1..10`, 2 bytes per frame: x, y deltas). Measured: **all fly from the top to the bottom** in 1.5 .. 5.3 s (74 .. 264 frames), 2.0 .. 3.0 px per frame down, **no path turns sideways once** (x only drifts one way or stays), x 55 .. 193. Then gone |
| Types | leaf (6 frames), the letters C R A C K turning (29 frames), spear, two balls, Herby on a liane; 16 px wide hardware sprite, 3 colours. Colours 21/22 are also picture colours: the level picture changes colour while an enemy is out (until the next level) |
| Ball | pixel overlap (emulated `CLXDAT`, `enemy_hit`): **every ball gets a random upward direction** (10 .. 47.5° from vertical), the enemy is gone |
| Paddle | nothing (v2 #46; the original: +30 power, the falling bonus cleared) |

Why it does not work: an enemy is rare (one per ~15 s), short (gone in 3 s), always the same way down, and its only
effect **helps** the player: a falling ball that touches it is sent upward, a free save, even close to the paddle.
On HARD it lowers the challenge. The random direction also feels arbitrary: nothing to learn.

## 3. The new model

### 3.1 Body and bounce
- Each enemy has a **collision body**: a circle (centre, radius 5 .. 9 px) or, for the wide ones (24 .. 32 px), a capsule
  (two circles).
  Independent of the picture (as today the collision is independent of how the ball is drawn).
- Hit test per ball sub-step (the ball model's swept steps, `docs/BALL_MODEL.md`): the ball's centre within
  `radius + 4` of the body (the ball's radius 3 + 1 px; René 2026-12-28: + 3 was a bit hard to catch, `FOE_BALL_R`). Squared distances need a multiplication; cheaper and good enough: the octagon distance
  `max(|dx|, |dy|) + min(|dx|, |dy|) / 2` (shifts only, also on the Amiga).
- Bounce (rule 3, never downwards):
  - Reflect the velocity on the contact normal (the line centre → ball).
  - If the result points up: snap it to the nearest entry of the velocity table (`VEL[k]`, 2.5° steps, at most 60°
    from vertical). This is the case for a ball falling onto an enemy from above or from the side.
  - If the result would point down (a ball flying up into the enemy's underside): the ball **glances off sideways
    and keeps flying up**: its vertical direction stays up, its horizontal one goes away from the enemy's centre, the
    angle from vertical = the angle between the contact normal and straight down, at least 30° and at most 60°. A
    hit near the centre glances off at 30°, a hit near the edge at up to 60°. The ball flies past the body (the
    ignore window below), so the picture overlaps the enemy for a few frames, as a ball skimming past a stone.
  - The speed stays the difficulty's; the direction set stays the model's (no horizontal loops).
- Consequence: an enemy can no longer block a ball, only turn it away from its target. HARD's challenge comes from the
  deflection of the up-shot (the aim is spoilt), the boulder in front of the bricks, the hawk's swoop and the beetle's
  repairs, not from balls sent back down.
- After a hit the ball ignores that enemy for 8 frames (no double hits while it leaves the body).
- Each type has **hit points** (1 .. 3). A hit costs one; the hit that takes the last point **breaks** the enemy: it
  shatters into stone chips (the falling rubble, item 39) with a sound and is gone. Score (all difficulties, one hall
  of fame for all): +50 per hit, +250 instead of the +50 for the breaking hit (shown ×10 as every score: 500 / 2500).
  The EASY helpers give no points (they cannot be broken, 4.1).
- The laser hits enemies too (one hit point per shot), so the laser becomes the counter to a shield.

### 3.2 Appearance and rhythm
- The gate is the stage door: it opens with a creak, the enemy peeks for 0.5 s (half visible, ghost), then comes out.
- Rhythm instead of chance: the next enemy comes a gap after the last one left or broke, **NORMAL 55 .. 65 s, HARD
  30 .. 40 s** (René 2026-12-31; was 6 .. 11 s, an enemy was out about half of the play: too often), from the level's
  random sequence, so the tests stay deterministic. The first one comes a whole gap after the ball's launch (was 8 s),
  also after a lost ball. The loop breaker (5.1) brings the next bat forward. On HARD from level 5 of a
  stage a second one may join (at most 2); on EASY / NORMAL one at a time.
- Leaving: through the gate again or out at a side gate (the field's left / right edge at y 20 .. 40, a small door
  that opens; or simply fading out), never through the bottom.
- An enemy lives 8 .. 15 s (path length), the boulder 20 s (René 2026-12-26: hard to break in 15 s), then leaves. Points only for hits: leaving it alone costs nothing.

## 4. Enemy types (roster)

Six types, each with one job. Each difficulty has its cast; on NORMAL and HARD a stage brings in 2 or 3 of its
difficulty's types (stage A on HARD: bat + boulder; later stages more), so the stages feel different.

| Type | Difficulty | Job | Path | Hit points | Special |
|---|---|---|---|---|---|
| **Bat** | all (EASY: only as loop breaker) | the basic bumper | flutters in loops and figure eights over the bricks | 1 | the loop breaker: when the ball repeats its line, a bat flies into it (5.1) |
| ~~Shell turtle~~ (removed 2026-12-28) | EASY | the helper: a second chance | walks slowly left / right at y 160, between the bricks and the paddle | none (cannot be broken) | a falling ball that hits its shell bounces back up (rule 3: up only). Comes only after a ball was lost in this level, stays 20 s or 3 saves, then walks out at the side |
| **Will-o'-wisp** | the helper (René 2026-12-30: EASY, NORMAL only when ≤ 5 breakable bricks are left, 10 s after that; René 2026-12-31: HARD too, ≤ 2 bricks, 20 s after that; René 2027-01-01: EASY, NORMAL ≤ 3 bricks, HARD ≤ 1, each 60 s after that (it disturbed the play); stays until the level is cleared; not in the random draw). As the helper a **magnet** (René 2026-12-31, segment `MAGNET`, below); A8's wisp (HARD, path `drift`) as before | friendly: helps to finish | the helper: sits on its brick (the lowest row, the one nearest the paddle), a small circle; the drifting wisp: slow wide curves near the bricks that are left | none (unbreakable, René 2026-12-28; was 2) | a pull **towards the bricks**: a ball within 32 px turns one velocity step (2.5°) towards the nearest brick every frame (René 2026-12-28; was every 4 frames; only up-going balls, so it never turns a ball down; never a ball whose path hits a breakable brick anyway, René 2026-12-30). Shown by its halo (larger while it pulls). Stays 30 s (was 15) |
| **Boulder** (rolling stone head) | HARD | shields the bricks | patrols left / right just below the lowest brick row (above y 134) with stops; shadows the ball's shot (5.1) | 3 | shows cracks after each hit; a deflector in front of the bricks the player must break or aim around |
| **Hawk** | HARD | a sudden change of direction | hovers high, then a telegraphed swoop across the ball's line | 2 | wind-up 0.6 s (wings up, a flash), then a fast straight swoop (5 px per frame), back up |
| **Mason beetle** | HARD | pressure: undoes progress | walks along the top of the brick field to an empty cell next to bricks | 1 | builds a 1-hit brick there in 2 s (visible scaffold); hit it before it finishes and the brick is not built. At most 3 per level, only while more than 10 bricks are left (no new "last brick" trouble) |

Casts:

| Difficulty | Enemies | Feel |
|---|---|---|
| EASY | the bat only as loop breaker (the shell turtle after a lost ball until 2026-12-28); the wisp as the helper at the end of a level (2026-12-30) | no pressure, no points |
| NORMAL | bat (René 2026-12-30: the wisp no longer in the draw, it is the helper of EASY and NORMAL); the bat also as loop breaker | targets for points, the wisp helps with the last bricks |
| HARD | bat, boulder, hawk, mason beetle; the bat also as loop breaker; the wisp as the helper for the last 2 bricks (20 s, René 2026-12-31) | deflection, shields, repairs |

Notes:
- The hawk's swoop and the wisp's pull are the only effects not at the moment of contact; both are visible before they
  act and both are bound by rule 4 (no swoop and no pull below y 134).
- The mason beetle is the "harder" enemy in a nasty but fair way: it never touches the ball, it only takes time.
- (Removed 2026-12-28.) The shell turtle was the only enemy below y 134. It could not hurt (rule 3 sends every ball it
  touches up); being under the ball only now and then made it too little help, and it took balls the paddle had.
- Not proposed: bombs, paddle-shrinking, stealing bonuses, reversing the control: they punish without a chance to
  react, which is rule 1.
- Synergy with item 21 (the "last brick" loops): a bat flying into the ball's repeating line breaks the loop in a
  visible way (today the loop nudge does it invisibly); see 5.1, "Bat: loop breaker".

## 5. Paths

The old tables are 10 one-way falls, frame by frame deltas, 242 .. 552 bytes each. Proposal: **short segment lists**
evaluated at run time, so a path can loop, wait and react, in a few bytes, deterministic (all choices from the
level's `rnd()` sequence).

Segment types (each with a duration in frames):
- `MOVE x, y`: to a point, eased (slow start and stop: a smooth step table of 16 entries, no multiplication per frame).
- `ARC cx, cy, r, from, to`: a part of a circle (a 64-entry sine table), for loops and figure eights.
- `HOVER`: stay, a small bob (±2 px).
- `PATROL x0, x1`: left and right between two x, a stop at each end.
- `AIM`: the next `MOVE` goes to the ball's position now (the swoop target; the wind-up shows it before).
- `SHADOW x0, x1`: the boulder's guard (5.1).
- `JUMP n`: back to segment n (loops); `LEAVE gate`: to the top gate or a side gate, then gone.

Coordinates in screen pixels inside the field (x 32 .. 207); the path engine keeps every solid enemy above y 134 by
construction (a check in the asset tool, `make_game.py`, rejects a path that goes lower).

Examples (screen pixels):

```
Bat "figure eight"                    Boulder "guard"                   Hawk "swoop"
  gate                                  gate                              gate
   |                                     |                                 |
   v     .--.      .--.                  v                                 v   HOVER 40 (wings up)
        (  x  )  (  x  )   y 40..80     ... falls to y 120             x  ---- AIM: MOVE to the ball, 5 px/f
         '--'      '--'                 <======== SHADOW ========>     \      (straight, 0.4 s)
   ARC, ARC, ARC, ARC, JUMP 1, 12 s     x 48..190, y 120, stop 0.5 s     \___ back up, HOVER, repeat 3 x
   then LEAVE gate                      until broken (3 hits) or 20 s     then LEAVE side gate

Shell turtle (EASY, removed)          Will-o'-wisp (NORMAL)
  side gate, y 160                      gate
  ---> PATROL x 40..200 at y 160        v   ~~~ drifts in wide ARCs within 24 px below the
       0.5 px/f, a stop 1 s                 lowest bricks left, follows them as they go
       20 s or 3 saves, LEAVE side
```

Data per path: 4 .. 12 segments of 6 bytes (about 50 bytes; the old tables 5120 bytes in all). Per stage and
difficulty a list of (path, type) pairs as today (`Bahnen_tabelle2`), so a stage chooses its mix.

Speed: the bat 1.5 px per frame, the boulder 1, the hawk 1 (swoop 5), the beetle 0.75, the wisp 0.75 (the removed turtle 0.5).
On HARD from the second half of a stage + 25 %.

### 5.1 Reacting paths

The paths are scripts; a few points react to the game: the hawk's `AIM` (the ball's position at that moment), the
beetle's target (an empty cell next to bricks), the wisp's area (the bricks that are left) and the two variants
below. None follows the paddle: anything aimed at the paddle would reach the player's own zone below y 134 (rule 4).
All of them read only state the core already has, so they stay deterministic (the tests replay them exactly).

**Boulder: shadow guard** (HARD). Segment `SHADOW x0, x1`:
- The boulder takes a new target x each time a ball leaves the paddle: that ball's x at the hit, clamped to
  `x0 .. x1`. It does not follow the ball in flight, so it reacts to the paddle shot, not to the ball's line.
- It rolls towards the target at up to 0.75 px per frame (slower than the ball's sideways speed at any angle over 10°),
  speeding up and braking by 1/16 px per frame each frame (René 2026-12-26: 0 to full speed in 12 frames, it stops
  exactly at the target; a target behind it: it brakes first), and stops 0.5 s when it gets there. So a straight shot up is often turned aside (rule 3: it glances off, up), an angled
  one gets past: the player beats the guard by aiming with the paddle (the v2 angle by hit position), not by luck.
- With several balls: the target comes from the ball that left the paddle last.
- While the ball is within 24 px of it, the boulder stands still (no side swipe at a ball passing close by: every
  bounce comes from the ball moving into a resting body, easy to read).
- `SHADOW` ends: broken (3 hits) or after its time, then `LEAVE`.
- Picture: its eyes turn towards the target before it rolls (the telegraph, 8 frames) and stay turned until it arrives (René 2026-12-27).

```
 y 120   [boulder] ----->  target = ball x at the paddle hit         rolls 0.75 px/f, stop 0.5 s
                      ^
                      |  ball leaves the paddle here
 y 181        ======paddle======
```

**Bat: loop breaker** (all difficulties; on EASY the bat's only appearance). The loop detector (`loop_turn`,
`docs/BALL_MODEL.md`, Loops) already knows when the ball repeats its state. Today it turns the ball once, invisibly.
New:
- On a detected loop (or the 15 s time fallback) the core keeps the reflection points of the repeating part (the last
  ring entries' positions, up to 8) and picks the highest one above y 134 that is not at a wall (a brick reflection if
  there is one).
- A bat on screen gets a `MOVE` to a point 12 px before that reflection on the ball's way in (the ball position a few
  sub-steps earlier, kept with the ring entry), then `HOVER` there for up to 4 s. If no bat is out, one comes out of the
  gate for it (on NORMAL / HARD the normal rhythm's next enemy, brought forward; on EASY a bat of its own).
- The ball runs into the bat: a normal enemy bounce (rule 3: it goes up, turned), the loop is broken in a visible way.
  The bat then goes back to its script (on EASY: it leaves).
- Fallback: the invisible nudge stays. It waits while the bat is on its way, then acts as today if the loop still runs
  after 4 s, if the whole loop is below y 134, or if the stage has no bats (the demo).
- So with few bricks left the bat is a helper: the HARD player meets it as an obstacle, the stuck player as a rescue.

```
   bricks (indestructible)   #########           the ball loops  o -> # -> wall -> paddle -> o ...
                                 ^  reflection point (highest, a brick)
                              [bat]  hovers 12 px before it on the ball's way in, up to 4 s
   y 134 - - - - - - - - - - - - - - - - - - -
                         ======paddle======
```

## 6. Graphics

The old sprites (leaf, the turning letters, spear, balls, Herby on a liane) are small, flat and do not read as
enemies. Proposal: new sprites in the game's world (stone, jungle, the hammer and chisel of Herby Stone), drawn for
**3 colours + transparent** with one of the three a dark outline, so they read on any level picture. Hardware sprites
2 and 3 share colours 21 .. 23: a wide enemy (boulder 20 px, hawk 32 px) is the two side by side; two narrow enemies are
one each. (An attached pair would give 15 colours, but its registers 17 .. 31 are shared with the bonus sprites and
the laser shot and every level picture rewrites 16 .. 30: not usable without a palette redesign.)

René does not draw them: Claude proposes them as sprite-ready pixel art (3 colours + transparent, the sizes below) with
an enlarged preview sheet, René checks and asks for changes.

| Type | Look | Size | Frames |
|---|---|---|---|
| Bat | a cave bat, dark body, lighter wing skin, bright eyes | 16 × 12 | 4 wing beats |
| Shell turtle (removed) | a turtle from the side, a domed stone shell, the head out | 16 × 12 | 2 walk, 1 bounce (head in) |
| Will-o'-wisp | a glowing ball of light with a flickering flame tip and a dotted halo, no face (René 2026-12-26: "pure light") | 16 × 16 (the body 9 × 11) | 4 flicker; 2 with the wide halo while it pulls |
| Boulder | a round stone with a face (as the stone heads of the intro and the menu), cracks drawn on per hit | 20 × 14 (sprites 2 + 3; René 2026-12-26: 32 × 20 and 24 × 16 too large) | 4 roll + 3 crack states, each also looking left / right |
| Hawk | a bird of prey from the front, wings spread (symmetric as the bat: reads in any swoop direction, no mirrored frames), wings up for the wind-up, swept up for the swoop (an arrow) | 24 × 12 (sprites 2 + 3; René 2026-12-26: the size ok) | 2 glide, wind-up, its flash, 1 swoop |
| Mason beetle | a stag beetle with a tiny trowel; the scaffold is a brick drawn in outline that fills up | 16 × 10 | 2 walk, 2 work |

Colours: 21 .. 23. **Fix the old defect**: today the enemy's colours overwrite picture colours 21 / 22 and the level
picture changes colour while an enemy is out. The v2 level pictures (`art/game_pic*.png`, v2 reworks) should keep
21 .. 23 out of the picture, then the enemies may have their own fixed colours (one palette for all types, or one per
type set when it appears, as today). The bitmap form: `art/enemies.png` (index colours as the other art), converted by
`make_game.py`, as the coins and the paddle.

Breaking: a white flash (the stone chips of item 39, planned first, were dropped: René 2026-12-27).

Ghost (below y 134, the peek): every other row only (a cheap dither on the Amiga: the sprite data with every second
row 0; precomputed frames).

## 7. Amiga cost and risk

- Sprites: 2 and 3 (3 is unused today): one wide enemy or two narrow ones of one type (decision 8: with a wide one out,
  or a narrow one of another type, a second enemy waits; no sprite reuse lower down). Sprite 7 (unused) is no option for an enemy of its own
  colours: it shares 29 .. 31 with the laser shot and the colour cycling. No blitter, no bitplane drawing: the frame
  budget of the drawing does not change. Copper: the enemy colours when one appears (as now).
- Logic (`cg_step`, may run during the picture): per enemy the path step, per ball and sub-step the collision. The
  estimate (about 20 instructions per test, well inside the room) was far off: measured, the logic grew from 94 to 151
  lines a frame on average (section 11, where it went and what brought it down to about 110).
- The mason beetle's brick: drawn as a destroyed brick is restored, through the existing brick drawing (one brick per
  build, rare).
- Bench: an `ENEMY=1` bench (as `LASER=1`): the test levels `enemy_bench` (7.1), two bats, the boulder (wide: both
  sprites), the mason beetle (the scaffold) and the hawk always out, three balls.
- Risk: the bounce must not create loops (enemy + wall + enemy); the 8-frame ignore and the paths' movement break them.
  Test with the flow tests (a fixed seed, a ball sent at a hovering bat, the angle checked).

### 7.1 Test levels

One test level per enemy (René 2026-12-26), in `tools/assets/test_levels/` as `laser.json`, played with the
existing `CRACK_TEST_LEVEL=<name>` on every target (desktop, web, iOS, Amiga). Each level is built for its enemy's job,
so the enemy can be checked by playing and by a flow test.

New, optional fields in a level of the level JSON (`tools/assets/levels.py`; the stage files ignore them):
- `"enemies": [{"type": "boulder", "path": "shadow", "always": true}, ...]`: the enemies of this level instead of the
  stage's mix. `type` and `path` by name (the path list of the stage data). `always`: the enemy comes again at once
  (after 1 s) when it leaves or breaks, instead of the difficulty's gap, so it can be tested without waiting.
- `"difficulty": "EASY" | "NORMAL" | "HARD"`: the test level plays at this difficulty whatever the menu says (the casts
  differ per difficulty, section 4).
- `"enemies": {"NORMAL": [{"type": "bat", "path": "eight"}], "HARD": [...]}` (v2, René 2027-01-01, the start stage
  `art/stages/stage_start.json` = the game's Stage F): the level's **own cast** per difficulty instead of the difficulty's, everything
  else as with the cast: picked at random, the difficulty's gap and number at once, the helper comes; an empty list: no
  enemies (the loop breaker and the helper stay); a difficulty left out: its cast. `"first": 20`: the first enemy
  after 20 s of play (at the level start and after a lost ball), 0 = the gap (NORMAL 55 .. 65 s, longer than the first
  levels). In the block: one test entry per difficulty, flags 2 (own cast), 16 << difficulty, first << 8
  (`make_game.py` `foe_block`, `cg_game.c` `foe_entry` / `foe_own_cast`; flow test `foe_own_cast_per_difficulty`).
- Test levels and the new stage form only (the start stage, `levels.py`): the asset tool rejects these fields in the
  converted stage files; a stage file of the new form takes `"enemies"` (the dict), `"first"` and `"loop"`, not
  `"difficulty"`. A test entry's level word is stage << 8 | level: the test levels' Stage A = 0 (their level number),
  the start stage's entries (always in `enemy.bin`) Stage F = 5 (flow test `stage_f_the_start_stage`).

| Test level | Difficulty | Enemy | Layout and what to check |
|---|---|---|---|
| `enemy_bat` | HARD | bat, figure eight, always | a few brick rows high up, an open field below: the loops, the bounce (up-going ball glances off up, falling ball bounces up), 1 hit = +2500 |
| `enemy_loop` | NORMAL | bat as loop breaker (`"enemies": []`: no other enemy; `"loop": true`: the breaker due from the launch, the bat flies to the ball's next reflection, no real loop needed) | indestructible bricks that force a loop (a corridor with one breakable brick behind it): the bat flies into the loop and breaks it before the nudge acts; the same level on EASY with the bat switched off (a flow test) checks that the nudge still acts alone |
| `enemy_boulder` | HARD | boulder, shadow, always | two full rows of bricks (rows 7, 8; the boulder guards at y 124, below them): the shadow guard follows the paddle shot, angled shots get past, the crack states, the break |
| `enemy_hawk` | HARD | hawk, swoop, always | two brick rows at the top, the field empty: the wind-up (0.6 s, the flash), the swoop at the ball's position, never below y 134 |
| `enemy_beetle` | HARD | mason beetle, always | a brick field with single gaps: the walk to a gap, the scaffold, the new 1-hit brick; a hit during the 2 s stops it; no build once ≤ 10 bricks are left |
| `enemy_wisp` | NORMAL | will-o'-wisp, always | 6 bricks left in one corner: the pull towards them (only up-going balls), the halo's size |
| `helper` | NORMAL | the cast (no `"enemies"`): the bats, the wisp as the helper | 8 breakable bricks and a row of indestructible ones: the helper after the 4th brick, 10 s later, stays until the level is cleared (2026-12-30); the magnet: on the lowest brick nearest the paddle, the next when it is gone (2026-12-31) |
| `enemy_bench` | HARD | level 1 two bats (figure eight, zigzag), 2 the boulder (shadow), 3 the mason beetle, 4 the hawk, all always; then the HARD cast | Stage A's bricks (no grid; a test set as `enemies`): the `ENEMY=1` bench, the Amiga's cost with both sprites busy (two narrow or one wide), the scaffold |

**Test set `enemies`** (René 2026-12-26: all in Stage A, walked in cheat mode). `CRACK_TEST_LEVEL=enemies` makes
Stage A's first ten levels test levels, one enemy each, HARD (the set's level 1 sets it at the game start); **X** /
**Y** in cheat mode go to the next / previous level. A level of the set without `grid` keeps Stage A's bricks and
colours (`tools/assets/levels.py`, `test_levels(path)`); the entries sit last in the `FOE1` block (`make_game.py`), so a
flow test appends its own (`foe_test_set_per_level`).

| Level | Enemy | Bricks |
|---|---|---|
| A1 | bat, figure eight, always | Stage A level 1 |
| A2 | bat, zigzag, always | Stage A level 2 |
| A3 | bat, swirl, always | Stage A level 3 |
| A4 | boulder, shadow guard, always | Stage A level 4 |
| A5 | boulder, patrol (`guard`), always | Stage A level 5 |
| A6 | loop breaker only (`"enemies": []`, `"loop": true`) | the `enemy_loop` grid (the steel row forces a loop) |
| A7 | hawk, swoop, always | Stage A level 7 |
| A8 | will-o'-wisp, drift, always (on HARD here; its own test level `enemy_wisp` is NORMAL) | Stage A level 8 |
| A9 | not in the set (the turtle until 2026-12-28): the HARD cast | Stage A level 9 |
| A10 | mason beetle, build, always | Stage A level 10 |
| A11.. | the HARD cast, as in a normal game | Stage A |

Flow tests (`port/core/test/flow_test.c`) play the same levels with a fixed seed and scripted input and check the
rules: never downwards (every enemy bounce leaves the ball with an upward velocity), no hit below y 134, the same hit gives the same bounce, the ignore window, the points (+500 / +2500), the loop broken by the bat
before the nudge, no enemy during the aim or the level end. The headless tool (`ctool.sh headless --script`) dumps
frames of each for a look at the pictures.

## 8. Order of work

0. Preview pictures (Claude, `art/`, a preview sheet), René checks them.
1. Path engine (segment lists, `make_game.py` + core) with the old types' sprites, bounce + hit points + score; the
   test level fields `enemies` / `difficulty` (7.1); a flow test per rule (never downwards, no hit below y 134, a deterministic bounce, the ignore window, no enemy during the aim).
2. Bat and boulder, incl. the boulder's `SHADOW` and the bat as loop breaker on every difficulty (5.1), with their test
   levels `enemy_bat`, `enemy_loop`, `enemy_boulder` and `enemy_bench` (the `ENEMY=1` bench); play on HARD.
3. The new sprites in the game, the wide enemies on sprites 2 + 3, the colour reservation in the v2 pictures.
4. Hawk, mason beetle (HARD), will-o'-wisp (NORMAL), shell turtle (EASY, removed 2026-12-28), each with its test level; the stage mix per
   difficulty; tuning by playing.

## 9. Decisions and open questions

Decided (René 2026-12-26):
1. Enemies stay on v2, the new model (GAMEPLAY_IMPROVEMENTS item 5's "to be removed" is replaced by this concept).
2. A cast per difficulty: helpers on EASY, friendly ones on NORMAL, challengers on HARD (section 4).
3. The mason beetle only on HARD.
4. Points: +500 per hit, +2500 for the breaking hit, on every difficulty (one hall of fame).
5. An enemy never sends a ball down (rule 3, the bounce in 3.1).
6. Graphics: Claude proposes sprite-ready pictures (3 colours + transparent), René checks them.
7. The bat as loop breaker on EASY / NORMAL too.
8. Two enemies at once only as a pair of one narrow type (René 2026-12-26, for the Amiga's sprites 2 + 3 that share
   colours 21..23; on every target, the same game): next to a boulder or a hawk nothing comes, not the loop breaker
   either (the nudge acts alone).
9. No EASY helper enemy: the shell turtle is removed (René 2026-12-28, see the top; open question 1 closed).

Open:
1. ~~The EASY helper~~ (closed 2026-12-28: removed, decision 9): the shell turtle as in section 4 (after a lost ball, 20 s or 3 saves), or another idea? Built
   (René 2026-12-26, after a test run: "ok, not sure how helpful it is in the end but it's a nice effect"); to judge
   in real EASY play. Knobs if it helps too little: more saves or a longer stay, a wider line (x 44..196 now), or a
   faster walk; it should not walk under the ball on purpose (that would take the paddle's job).
2. The NORMAL wisp's pull towards the bricks: help enough, or too strong / too weak (tuning by playing)?

## 10. Implementation (steps 1 and 2, `feature/enemies`)

- Data: `tools/assets/enemies.json` (types, paths, casts per difficulty) and the pictures `art/enemy_bat.png`,
  `art/enemy_boulder.png` (the previews of section 6, frames side by side, colours 1..3 + transparent 0) →
  `make_game.py foe_block` → a block `FOE1` after the original enemies' frames in `enemy.bin` (no new asset file on any
  platform). The asset tool rejects a path whose solid part reaches y 134. A test level's `difficulty` / `enemies`
  (`tools/assets/levels.py`) go into the same block when it is built with `CRACK_TEST_LEVEL=<name>`.
- Core (`cg_game.c`, section "v2 enemies", `foe_*`): `CG_ENEMY2` 1 on every target (the Amiga since step 3, section
  11; 0 = the original's enemies, compiled out otherwise). The enemies draw their own random numbers
  (`foe_rnd`), so the game's `rnd()` sequence is unchanged. The bounce works in angles of 2.5 deg (`vec_ang`, no
  division); the collision runs in every ball sub-step (`move_ball`); the loop detector keeps the reflection points for
  the bat (`loop_turn`, `foe_loop`).
- Renderer (`cg_render.c draw_foes`): the enemies in colour indices of their own (not 21..23), so the old colour defect
  does not occur on desktop, web and iOS.
- Built so far: bat (paths `eight`, `zigzag`: 1 or 2 rounds, 9..17 s, René 2026-12-26; `swirl`), boulder (`shadow`,
  `guard`), the loop breaker (path `loop`), the hawk (path `swoop`), the will-o'-wisp (path `drift`), the mason beetle
  (path `build`); casts (René 2026-12-26): EASY only the bat as loop breaker (the shell turtle, path `walk`, removed
  2026-12-28), NORMAL bat + wisp (2026-12-30: bat; the wisp the helper of EASY / NORMAL, `enemies.json` `"helper"`), HARD bat + boulder + hawk + beetle. Test
  levels `enemy_bat`, `enemy_boulder`, `enemy_loop`, `enemy_hawk`, `enemy_wisp`, `enemy_beetle`, the test set `enemies`. Flow tests
  `foe_bounce_never_down`, `foe_hits_and_points`, `foe_loop_breaker`, `enemy_on_paddle_does_nothing`,
  `foe_test_set_per_level`, `foe_hawk_swoops_at_the_ball`, `foe_wisp_pulls_towards_the_brick`, `foe_beetle_builds_a_brick`.
- The mason beetle (type flag 32; 16 x 10, the left-facing frames mirrored): segment `BUILD frames` (twice in its
  path, then it leaves). It picks a random gap (empty, not fading out, not in a row being cleared, no ball in it, next
  to any brick, with a free cell left, right or above it to stand in: René 2026-12-28, on top of a gap closed on three
  sides it overlapped the brick above), at most 3 per level (not for a test level's listed beetle, René 2026-12-28) and
  only while more than 10 bricks are left; flies straight down to the gap's row (over the bricks, no climbing: kept,
  René 2026-12-28), walks along it to the free side of the gap (else on top of it), works for `frames` (100 = 2 s; work 1, 2), then the brick: a coloured neighbour's colour (else colour
  1), 1 hit; it waits while a ball is in the cell. A hit (1 hit point) breaks it and stops the build. A beetle comes
  only when it can build (`foe_can`: past its limit it flashed at the gate and left at once, René 2026-12-26); the cast
  then picks among the others. The scaffold is
  drawn by `cg_render.c` (`draw_scaffold`, from `CgView.foe[].bcell` / `bstage`): a dotted outline in the bricks'
  bevel colours 2 / 7, filled from the bottom in the coming brick's colour.
- Removed 2026-12-28 (type flag 16, the `WALK` segment, header words 20, 22, the test flag `"lost"` are gone; the
  `FOE1` header is 8 words): the shell turtle (type flag 16, the helper; header words 20, 22: its type and path): due after a lost ball on EASY
  (`die`), it appears 0.5 s after the launch at a side of its line (a ghost, no gate), walks `WALK x0, x1, y, stop,
  frames` (PATROL below the line, y 136..170) at 0.5 px per frame, faces its way (the left-facing frames mirrored by
  `make_game.py`). Solid below the line, only for falling balls (a rising one passes), no laser target; a save: the
  bounce (never down), the bounce pose 12 frames, a plopp, no points; its hit points (3) count the saves, then it
  walks out at the nearer side. Once per lost ball; a test level's `"lost": true` (test flag 2): from the launch and
  again 1 s after it left.
- The helper wisp's segment `MAGNET frames` (René 2026-12-31; op 11): it picks a brick, the lowest row with a breakable
  one first, in it the brick nearest the paddle's centre (of two as near the left one; no `rnd()` call), flies there
  (solid, at its speed) to 3 px right of the brick's centre and sits on it (`CgFoe.sit`): a circle of 3 px around the
  centre, a turn in 2 s; a ball passes through it to the brick. When the brick is gone (by any means) it picks the next
  at once, from the paddle's place then, and flies there; none left: the next segment. The pull aims at the brick's
  centre: a rising ball (above y 134) within 64 px turns one step towards it, every frame within 24 px, every 2nd within
  48, every 4th within 64 (`MAG_R0..2`); the angle every 4th frame and when a ball comes into reach; otherwise as the
  `WISP` pull (at most 60 deg from vertical, through vertical in one step, not a ball whose path hits a breakable brick
  anyway). No brick scan per pull (one when it picks). The path `help`: `MAGNET 30000`, `JUMP 0 255 255`. The helper's
  settings per difficulty (`enemies.json` `"helper"` `"when"`: bricks, wait; the block `FOE3`, header words 24..34):
  EASY, NORMAL 3 bricks, HARD 1, each 3000 frames (René 2027-01-01; before: 5 / 500, HARD 2 / 1000). Flow tests `foe_magnet_sits_on_its_brick`,
  `foe_magnet_pulls_stronger_when_nearer`, `foe_helper_comes_late`.
- The wisp's segment `WISP frames, below` (A8's drifting wisp, path `drift`): it flies to a spot `below` px under a brick picked at random of those left
  (not the indestructible ones; y 24..120), rests 0.8 s, picks the next; when none is left it goes on with its path.
  The pull (René 2026-12-28: every frame, was every 4th): a rising ball within 32 px (above y 134) turns one step
  towards the brick nearest to it (at most 60 deg from vertical, so it stays rising; through vertical in one step,
  -2 to 2, else a ball could not be pulled over to the other side); the nearest brick is looked for every 4th frame
  and when a ball comes into reach (`CgFoe.pkd`: the logic time as before). The wide halo shows 16 frames after a
  pull. Type flag 8. Unbreakable (`"hp": 0`: a plopp, no points, laser shots pass through), `WISP 1500` = 30 s.
- The hawk's segment `AIM wind, speed, ymax`: it hangs still for `wind` frames (the wind-up pose, the second half
  flashing every 4 frames), takes ball 1's centre then (y at most `ymax`, x inside the field), swoops there in a
  straight line at `speed` (5 px per frame; the swoop pose), flies back to where it started at its own speed (glide).
  A ball it reaches in the swoop ends it at once (back up, never through the ball) and is a hit, also one flying away
  from it (2026-12-28; that ball keeps its way, reflected it would turn back into the hawk; `CgFoe.swoop`).
  Type flags in `enemy.bin`: 1 the loop breaker, 2 crack pictures (a roller), 4 poses (5 frames: glide 1, 2, wind-up,
  flash, swoop).
- The boulder's eyes: its 7 pictures (4 roll, 3 cracks) three times in the sheet: straight, looking left, looking
  right (`"looks"`, `PATROL` and `SHADOW`). Test `foe_boulder_looks`.
- The break is a white flash; the stone chips were dropped (René 2026-12-27).

## 11. The Amiga (step 3, `feature/amiga-enemies`)

- Sprites (`port/amiga/game/game.c foe_sprites`, logic phase, into the back copper list): slot 0 on sprite 2, slot 1 on
  sprite 3, a wide enemy (boulder, hawk) on both (left and right 16 columns). The rows are copied from the `FOE1` block
  (already sprite words, at even addresses: `make_game.py` checks it, and at most 32 × 16 px) only when the picture,
  its look or its clip change; rows above the screen are cut (the gate's peek). Ghost = every other screen row empty;
  white (a hit, the break) = every pixel colour 3 with register 23 white (a second bat's colour 3 flashes with it).
  No drawing: the bitplane budget is unchanged.
- Colours 21..23 = the type's (the first enemy out; two at once are of one type), in the palette key of
  `update_colours`, faded with the screen; kept while none is out. The v2 pictures leave 21..23 free: the sepia ramp
  of `tools/convert/make_backgrounds.py` has 10 shades now (23 = 0x986 dropped; the pictures re-made from the plates).
- The mason beetle's scaffold (`scaffold_paint` / `scaffold_update`, as the aim mark of item 71): CPU writes into the
  empty cell's aligned word, once per stage, taken away by drawing the cell again. `cg_foe_look` (core) gives the look
  and the scaffold to `cg_view` and to the Amiga alike. The desktop's scaffold sat 1 px high (y 6 + 8 r, the cells
  start at 7 + 8 r); fixed.
- Code space: with the new enemies only 1.9 KB were left; the original enemy's logic (`move_f2spr`, `enemy_hit`,
  `check_coll`, its sprite buffer in `game.c`) is compiled out under `CG_ENEMY2`.
- Logic time (the cost the concept underestimated; `make amiga-bench`, HARD, three balls, and the per-function
  profile `port/amiga/test/profile_game.py --hard --balls`). Average logic 94 lines on v2, 151 with the enemies as
  built for the host. Causes and fixes (each with the same results on every target):
  - `foe_blk` found the `FOE1` block anew at every type / segment access (two 32-bit multiplications, library calls on
    the 68000), per ball sub-step: now its offset is found once (`foe_bo`, `foe_find`).
  - The collision called `foe_ball` per ball and sub-step: now a box per enemy (`foe_box`) and their union
    (`foe_union`, checked inline by `FOE_NEAR`) — no call while the ball is far from all of them.
  - The type / segment fields read through `rdu16` calls: now in place (`FT_U16`, `FS_A`).
  - Divisions: the runtime's `__divs` is a 32-step bit loop (~1000 cycles); `foe_toward` divides twice a frame, the
    mason beetle's gap search 350 times (`i % 11`, `i / 11`; a lost frame each time it was a spawn candidate), the
    wisp's brick search the same every 4th frame. Now the scans count rows and columns, and `__divs` has a fast path
    (`divu.w` when divisor and quotient fit 16 bits: at most ~140 cycles; tested against C's division in the 68000
    emulator).
  - The Amiga's sprite code: pointers instead of indices into the per-list arrays, word copies.
  Result: logic about 110 lines (bench), frames over 313 lines 0.5 % (v2 0.05 %); the `ENEMY=1` bench (enemies always
  out) 125 lines, 1.3 %. What is left is the enemies' fixed cost per frame (path step, sprites, about 3,300 cycles).
- The spawn frame (René 2026-12-26: a slight frame loss when an enemy comes out of the hole, HARD). `foe_spawn` checked
  every entry of the cast twice (counting, then picking), and for the mason beetle each check counted the bricks and
  counted the gaps (`foe_gap` per cell, `foe_ball_in` per gap and ball) over all 176 cells; the beetle's pick at its
  arrival (`foe_build_to`) scanned twice more. 68000 profile (`profile_game.py --hard --balls --frames 12000 --slow`,
  which lists the spawn frames): 137,000..427,000 cycles per spawn frame (a PAL frame has 141,800; an average one
  64,000), 11 of 12 over a frame. Now, with the same results (every count, gap and pick compared with the old code in
  a host build, headless dumps and `emu_compare.py` identical):
  - `foe_build_ok` once per spawn (`foe_can`'s `build`); the brick count stops at the 11th brick;
  - one scan `foe_gaps` (pointers, the balls turned into cell ranges once, `foe_ball_cells`), which stops at the first
    gap when the spawn only asks whether the beetle may come, and lists the gaps for the pick (one pass);
  - `foe_spawn` keeps the counting pass's results (a bit per cast entry) for the pick; `foe_pair_t` takes the type
    already looked up.
  Result: 81,000..116,000 cycles per spawn frame, none over a frame. Left: the brick count when 10 or fewer are left
  (all 176 cells, ~10,000 cycles).
