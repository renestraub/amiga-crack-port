# Enemies in v2: concept (item 5 of GAMEPLAY_IMPROVEMENTS.md)

Status: **concept agreed** (René 2026-12-26: keep enemies, the new model; decisions in section 9). Scope: v2, **every
difficulty, each with its own cast**: helpers on EASY, friendly ones on NORMAL, challengers on HARD. Work: branch
`feature/enemies`, steps 1 and 2 of section 8 (the core with the bat, the boulder and the loop breaker; desktop, web,
iOS). Implementation notes in section 10.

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
  `radius + 3` of the body. Squared distances need a multiplication; cheaper and good enough: the octagon distance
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
- Rhythm instead of chance: the next enemy comes 6 .. 12 s after the last one left or broke (from the level's random
  sequence, so the tests stay deterministic), the first one 8 s after the ball's launch. On HARD from level 5 of a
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
| **Shell turtle** | EASY | the helper: a second chance | walks slowly left / right at y 160, between the bricks and the paddle | none (cannot be broken) | a falling ball that hits its shell bounces back up (rule 3: up only). Comes only after a ball was lost in this level, stays 20 s or 3 saves, then walks out at the side |
| **Will-o'-wisp** | NORMAL | friendly: helps to finish | drifts slowly in wide curves near the bricks that are left | 2 | a weak pull **towards the bricks**: a ball within 32 px turns one velocity step (2.5°) towards the nearest brick every 4 frames (only up-going balls, so it never turns a ball down). Shown by its halo (larger while it pulls) |
| **Boulder** (rolling stone head) | HARD | shields the bricks | patrols left / right just below the lowest brick row (above y 134) with stops; shadows the ball's shot (5.1) | 3 | shows cracks after each hit; a deflector in front of the bricks the player must break or aim around |
| **Hawk** | HARD | a sudden change of direction | hovers high, then a telegraphed swoop across the ball's line | 2 | wind-up 0.6 s (wings up, a flash), then a fast straight swoop (5 px per frame), back up |
| **Mason beetle** | HARD | pressure: undoes progress | walks along the top of the brick field to an empty cell next to bricks | 1 | builds a 1-hit brick there in 2 s (visible scaffold); hit it before it finishes and the brick is not built. At most 3 per level, only while more than 10 bricks are left (no new "last brick" trouble) |

Casts:

| Difficulty | Enemies | Feel |
|---|---|---|
| EASY | the shell turtle after a lost ball; the bat only as loop breaker | help, no pressure, no points |
| NORMAL | bat, will-o'-wisp; the bat also as loop breaker | targets for points, the wisp helps with the last bricks |
| HARD | bat, boulder, hawk, mason beetle; the bat also as loop breaker | deflection, shields, repairs |

Notes:
- The hawk's swoop and the wisp's pull are the only effects not at the moment of contact; both are visible before they
  act and both are bound by rule 4 (no swoop and no pull below y 134).
- The mason beetle is the "harder" enemy in a nasty but fair way: it never touches the ball, it only takes time.
- The shell turtle is the only enemy below y 134. It cannot hurt (rule 3 sends every ball it touches up) and it does
  not take the paddle's job away: it walks, so it is under the ball only now and then.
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

Coordinates in screen pixels inside the field (x 32 .. 207); the path engine keeps every solid enemy but the shell
turtle above y 134 by construction (a check in the asset tool, `make_game.py`, rejects a path that goes lower).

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

Shell turtle (EASY)                   Will-o'-wisp (NORMAL)
  side gate, y 160                      gate
  ---> PATROL x 40..200 at y 160        v   ~~~ drifts in wide ARCs within 24 px below the
       0.5 px/f, a stop 1 s                 lowest bricks left, follows them as they go
       20 s or 3 saves, LEAVE side
```

Data per path: 4 .. 12 segments of 6 bytes (about 50 bytes; the old tables 5120 bytes in all). Per stage and
difficulty a list of (path, type) pairs as today (`Bahnen_tabelle2`), so a stage chooses its mix.

Speed: the bat 1.5 px per frame, the boulder 1, the hawk 1 (swoop 5), the beetle 0.75, the wisp 0.75, the turtle 0.5.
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
- Picture: its eyes turn towards the target before it rolls (the telegraph, 8 frames).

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
| Shell turtle | a turtle from the side, a domed stone shell, the head out | 16 × 12 | 2 walk, 1 bounce (head in) |
| Will-o'-wisp | a glowing ball of light with a flickering flame tip and a dotted halo, no face (René 2026-12-26: "pure light") | 16 × 16 (the body 9 × 11) | 4 flicker; 2 with the wide halo while it pulls |
| Boulder | a round stone with a face (as the stone heads of the intro and the menu), cracks drawn on per hit | 20 × 14 (sprites 2 + 3; René 2026-12-26: 32 × 20 and 24 × 16 too large) | 4 roll + 3 crack states |
| Hawk | a bird of prey from the front, wings spread (symmetric as the bat: reads in any swoop direction, no mirrored frames), wings up for the wind-up, swept up for the swoop (an arrow) | 24 × 12 (sprites 2 + 3; René 2026-12-26: the size ok) | 2 glide, wind-up, its flash, 1 swoop |
| Mason beetle | a stag beetle with a tiny trowel; the scaffold is a brick drawn in outline that fills up | 16 × 10 | 2 walk, 2 work |

Colours: 21 .. 23. **Fix the old defect**: today the enemy's colours overwrite picture colours 21 / 22 and the level
picture changes colour while an enemy is out. The v2 level pictures (`art/game_pic*.png`, v2 reworks) should keep
21 .. 23 out of the picture, then the enemies may have their own fixed colours (one palette for all types, or one per
type set when it appears, as today). The bitmap form: `art/enemies.png` (index colours as the other art), converted by
`make_game.py`, as the coins and the paddle.

Breaking: the stone chips of the falling rubble (item 39) in the enemy's colours: no new effect code.

Ghost (below y 134, the peek): every other row only (a cheap dither on the Amiga: the sprite data with every second
row 0; precomputed frames).

## 7. Amiga cost and risk

- Sprites: 2 and 3 (3 is unused today): one wide enemy or two narrow ones; with a wide one out, a second enemy waits
  (or reuses a sprite lower down when they never share lines). Sprite 7 (unused) is no option for an enemy of its own
  colours: it shares 29 .. 31 with the laser shot and the colour cycling. No blitter, no bitplane drawing: the frame
  budget of the drawing does not change. Copper: the enemy colours when one appears (as now).
- Logic (`cg_step`, may run during the picture): per enemy the path step (a table lookup, a few adds), per ball and
  sub-step the octagon test (3 balls × 4 sub-steps × 2 enemies = 24 tests, about 20 instructions each). Well inside
  the logic's room (`summary.txt` logic line).
- The mason beetle's brick: drawn as a destroyed brick is restored, through the existing brick drawing (one brick per
  build, rare).
- Bench: an `ENEMY=1` bench (as `LASER=1`): test level `enemy_bench` (7.1), two enemies always out (a wide and a
  narrow one, so sprites 2 and 3 are both busy), three balls.
- Risk: the bounce must not create loops (enemy + wall + enemy); the 8-frame ignore and the paths' movement break them.
  Test with the flow tests (a fixed seed, a ball sent at a hovering bat, the angle checked).

### 7.1 Test levels

One test level per enemy (René 2026-12-26), in `tools/assets/test_levels/` as `laser.json`, played with the
existing `CRACK_TEST_LEVEL=<name>` on every target (desktop, web, iOS, Amiga). Each level is built for its enemy's job,
so the enemy can be checked by playing and by a flow test.

New, optional fields in a level of the level JSON (`tools/assets/levels.py`; the stage files ignore them):
- `"enemies": [{"type": "boulder", "path": "shadow", "always": true}, ...]`: the enemies of this level instead of the
  stage's mix. `type` and `path` by name (the path list of the stage data). `always`: the enemy comes again at once
  (after 1 s) when it leaves or breaks, instead of the 6 .. 12 s rhythm, so it can be tested without waiting.
- `"difficulty": "EASY" | "NORMAL" | "HARD"`: the test level plays at this difficulty whatever the menu says (the casts
  differ per difficulty, section 4).
- Test levels only: the asset tool rejects both fields in the stage files.

| Test level | Difficulty | Enemy | Layout and what to check |
|---|---|---|---|
| `enemy_bat` | HARD | bat, figure eight, always | a few brick rows high up, an open field below: the loops, the bounce (up-going ball glances off up, falling ball bounces up), 1 hit = +2500 |
| `enemy_loop` | NORMAL | bat as loop breaker (`"enemies": []`: no other enemy; `"loop": true`: the breaker due from the launch, the bat flies to the ball's next reflection, no real loop needed) | indestructible bricks that force a loop (a corridor with one breakable brick behind it): the bat flies into the loop and breaks it before the nudge acts; the same level on EASY with the bat switched off (a flow test) checks that the nudge still acts alone |
| `enemy_boulder` | HARD | boulder, shadow, always | two full rows of bricks (rows 7, 8; the boulder guards at y 124, below them): the shadow guard follows the paddle shot, angled shots get past, the crack states, the break |
| `enemy_hawk` | HARD | hawk, swoop, always | two brick rows at the top, the field empty: the wind-up (0.6 s, the flash), the swoop at the ball's position, never below y 134 |
| `enemy_beetle` | HARD | mason beetle, always | a brick field with single gaps: the walk to a gap, the scaffold, the new 1-hit brick; a hit during the 2 s stops it; no build once ≤ 10 bricks are left |
| `enemy_wisp` | NORMAL | will-o'-wisp, always | 6 bricks left in one corner: the pull towards them (only up-going balls), the halo's size |
| `enemy_turtle` | EASY | shell turtle | a normal brick field; the level starts as after a lost ball (a test flag of the level, `"lost": 1`), so the turtle comes at once: the walk at y 160, 3 saves or 20 s, no points |
| `enemy_bench` | HARD | boulder + bat, always | as the bench's other levels (bricks everywhere, the bonus test row): the `ENEMY=1` bench, the Amiga's cost with both sprites busy |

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
| A9 | shell turtle (`"enemies": []`, `"lost": true`: due from the launch, again 1 s after it left) | Stage A level 9 |
| A10 | mason beetle, build, always | Stage A level 10 |
| A11.. | the HARD cast, as in a normal game | Stage A |

Flow tests (`port/core/test/flow_test.c`) play the same levels with a fixed seed and scripted input and check the
rules: never downwards (every enemy bounce leaves the ball with an upward velocity), no hit below y 134 (but the
turtle), the same hit gives the same bounce, the ignore window, the points (+500 / +2500), the loop broken by the bat
before the nudge, no enemy during the aim or the level end. The headless tool (`ctool.sh headless --script`) dumps
frames of each for a look at the pictures.

## 8. Order of work

0. Preview pictures (Claude, `art/`, a preview sheet), René checks them.
1. Path engine (segment lists, `make_game.py` + core) with the old types' sprites, bounce + hit points + score; the
   test level fields `enemies` / `difficulty` (7.1); a flow test per rule (never downwards, no hit below y 134 but the
   turtle, a deterministic bounce, the ignore window, no enemy during the aim).
2. Bat and boulder, incl. the boulder's `SHADOW` and the bat as loop breaker on every difficulty (5.1), with their test
   levels `enemy_bat`, `enemy_loop`, `enemy_boulder` and `enemy_bench` (the `ENEMY=1` bench); play on HARD.
3. The new sprites in the game, the wide enemies on sprites 2 + 3, the colour reservation in the v2 pictures.
4. Hawk, mason beetle (HARD), will-o'-wisp (NORMAL), shell turtle (EASY), each with its test level; the stage mix per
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

Open:
1. The EASY helper: the shell turtle as in section 4 (after a lost ball, 20 s or 3 saves), or another idea? Built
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
- Core (`cg_game.c`, section "v2 enemies", `foe_*`): `CG_ENEMY2` 1 on desktop, web and iOS; the Amiga keeps the
  original's enemies (`CG_ENEMY2` 0) until step 3 draws the new ones. The enemies draw their own random numbers
  (`foe_rnd`), so the game's `rnd()` sequence is unchanged. The bounce works in angles of 2.5 deg (`vec_ang`, no
  division); the collision runs in every ball sub-step (`move_ball`); the loop detector keeps the reflection points for
  the bat (`loop_turn`, `foe_loop`).
- Renderer (`cg_render.c draw_foes`): the enemies in colour indices of their own (not 21..23), so the old colour defect
  does not occur on desktop, web and iOS.
- Built so far: bat (paths `eight`, `zigzag`: 1 or 2 rounds, 9..17 s, René 2026-12-26; `swirl`), boulder (`shadow`,
  `guard`), the loop breaker (path `loop`), the hawk (path `swoop`), the will-o'-wisp (path `drift`), the shell turtle
  (path `walk`), the mason beetle (path `build`); casts (René 2026-12-26): EASY the turtle after a lost ball (the bat
  as loop breaker), NORMAL bat + wisp, HARD bat + boulder + hawk + beetle. Test
  levels `enemy_bat`, `enemy_boulder`, `enemy_loop`, `enemy_hawk`, `enemy_wisp`, `enemy_turtle`, `enemy_beetle`, the test set `enemies`. Flow tests
  `foe_bounce_never_down`, `foe_hits_and_points`, `foe_loop_breaker`, `enemy_on_paddle_does_nothing`,
  `foe_test_set_per_level`, `foe_hawk_swoops_at_the_ball`, `foe_wisp_pulls_towards_the_brick`, `foe_turtle_saves_falling_balls`, `foe_beetle_builds_a_brick`.
- The mason beetle (type flag 32; 16 x 10, the left-facing frames mirrored): segment `BUILD frames` (twice in its
  path, then it leaves). It picks a random gap (empty, not fading out, not in a row being cleared, no ball in it, next
  to any brick), at most 3 per level and only while more than 10 bricks are left; flies straight down to the gap's
  row (simplified for the test run: over the bricks, no climbing), walks along it to the free side of the gap (else
  on top of it), works for `frames` (100 = 2 s; work 1, 2), then the brick: a coloured neighbour's colour (else colour
  1), 1 hit; it waits while a ball is in the cell. A hit (1 hit point) breaks it and stops the build. A beetle comes
  only when it can build (`foe_can`: past its limit it flashed at the gate and left at once, René 2026-12-26); the cast
  then picks among the others. The scaffold is
  drawn by `cg_render.c` (`draw_scaffold`, from `CgView.foe[].bcell` / `bstage`): a dotted outline in the bricks'
  bevel colours 2 / 7, filled from the bottom in the coming brick's colour.
- The shell turtle (type flag 16, the helper; header words 20, 22: its type and path): due after a lost ball on EASY
  (`die`), it appears 0.5 s after the launch at a side of its line (a ghost, no gate), walks `WALK x0, x1, y, stop,
  frames` (PATROL below the line, y 136..170) at 0.5 px per frame, faces its way (the left-facing frames mirrored by
  `make_game.py`). Solid below the line, only for falling balls (a rising one passes), no laser target; a save: the
  bounce (never down), the bounce pose 12 frames, a plopp, no points; its hit points (3) count the saves, then it
  walks out at the nearer side. Once per lost ball; a test level's `"lost": true` (test flag 2): from the launch and
  again 1 s after it left.
- The wisp's segment `WISP frames, below`: it flies to a spot `below` px under a brick picked at random of those left
  (not the indestructible ones; y 24..120), rests 0.8 s, picks the next; when none is left it goes on with its path.
  The pull every 4 frames: a rising ball within 32 px (above y 134) turns one step towards the brick nearest to it
  (at most 60 deg from vertical, so it stays rising); the wide halo shows 16 frames after a pull. Type flag 8.
- The hawk's segment `AIM wind, speed, ymax`: it hangs still for `wind` frames (the wind-up pose, the second half
  flashing every 4 frames), takes ball 1's centre then (y at most `ymax`, x inside the field), swoops there in a
  straight line at `speed` (5 px per frame; the swoop pose), flies back to where it started at its own speed (glide).
  Type flags in `enemy.bin`: 1 the loop breaker, 2 crack pictures (a roller), 4 poses (5 frames: glide 1, 2, wind-up,
  flash, swoop).
- Not yet: the break's stone chips (a white flash instead), the boulder's eyes as its telegraph, the Amiga (sprites 2 + 3), `enemy_bench`.
