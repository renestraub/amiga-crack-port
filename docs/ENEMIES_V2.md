# Enemies in v2: concept (item 5 of GAMEPLAY_IMPROVEMENTS.md)

Status: **proposal**, nothing implemented (2026-12-26). Branch: none yet. Scope: v2, difficulty HARD only (as today).
René decides; open questions at the end.

## 1. Goal and ground rules

Goal: make HARD harder in a way a good player can learn and beat: enemies change the ball's path, protect or repair
bricks and reward the player who deals with them. They never decide a life on their own.

Ground rules (fairness):
1. **No life is lost because of an enemy**, directly or indirectly: the paddle passes through enemies (as v2 #46 today),
   no bombs, no shrinking paddle, no speed-up beyond the difficulty's ball speed.
2. **Deflection by physics, not by dice**: a ball reflects off an enemy's body by the contact normal, at the
   difficulty's speed. The same hit gives the same bounce; the player can learn it (today: a random direction).
3. **Never less time than a brick gives**: an enemy is solid only while its centre is above the lowest brick row's
   bottom (y 134). Below that it is a ghost (drawn half bright, no collision). A brick in row 15 already turns the ball
   47 px above the paddle (14 frames at HARD's 3.4 px per frame); an enemy can do nothing worse.
4. **Telegraphed**: an enemy announces itself (the gate opens, a short peek) and its special moves (a swoop, a repair)
   with a visible wind-up of at least 0.5 s.
5. **Readable**: a clear silhouette with a dark outline (as the v2 ball, item 47) that does not blend into the level
   picture.
6. **Bounded**: at most 2 enemies at once; none while the ball waits on the paddle (the aim), in the level-end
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
effect **helps** the player: a falling ball that touches it is sent upward, a free save. On HARD it lowers the
challenge. The random direction also feels arbitrary: nothing to learn.

## 3. The new model

### 3.1 Body and bounce
- Each enemy has a **collision body**: a circle (centre, radius 5 .. 9 px) or, for the wide ones (32 px), a capsule
  (two circles).
  Independent of the picture (as today the collision is independent of how the ball is drawn).
- Hit test per ball sub-step (the ball model's swept steps, `docs/BALL_MODEL.md`): the ball's centre within
  `radius + 3` of the body. Squared distances need a multiplication; cheaper and good enough: the octagon distance
  `max(|dx|, |dy|) + min(|dx|, |dy|) / 2` (shifts only, also on the Amiga).
- Bounce: reflect the velocity on the contact normal (the line centre → ball), then snap to the nearest entry of the
  velocity table (`VEL[k]`, 2.5° steps, at most 60° from vertical). So the direction set stays the model's (no
  horizontal loops), the speed stays the difficulty's. A bounce that would point down is allowed (that is the
  challenge), within rule 3.
- After a hit the ball ignores that enemy for 8 frames (no double hits while it leaves the body).
- Each type has **hit points** (1 .. 3). A hit costs one; at 0 the enemy breaks (stone chips as the falling rubble,
  item 39, and a sound). Score: +50 per hit, +250 for breaking one (shown ×10 as every score: 500 / 2500).
- The laser hits enemies too (one hit point per shot), so the laser becomes the counter to a shield.

### 3.2 Appearance and rhythm
- The gate is the stage door: it opens with a creak, the enemy peeks for 0.5 s (half visible, ghost), then comes out.
- Rhythm instead of chance: the next enemy comes 6 .. 12 s after the last one left or broke (from the level's random
  sequence, so the tests stay deterministic), the first one 8 s after the ball's launch. From level 5 of a stage a
  second one may join (at most 2).
- Leaving: through the gate again or out at a side gate (the field's left / right edge at y 20 .. 40, a small door
  that opens; or simply fading out), never through the bottom.
- An enemy lives 8 .. 15 s (path length), then leaves. Points only for hits: leaving it alone costs nothing.

## 4. Enemy types (roster)

Five types, each with one job. A stage brings in 2 or 3 of them (stage A: bat + boulder; later stages more), so
the stages feel different.

| Type | Job | Path | Hit points | Special |
|---|---|---|---|---|
| **Bat** | the basic bumper | flutters in loops and figure eights over the bricks | 1 | the loop breaker: when the ball repeats its line, a bat flies into it (5.1) |
| **Boulder** (rolling stone head) | protects the bricks | patrols left / right just below the lowest brick row (only above y 134) with stops; on HARD it shadows the ball (5.1) | 3 | shows cracks after each hit; a shield the player must break or play around |
| **Hawk** | a sudden change of direction | hovers high, then a telegraphed swoop across the ball's line | 2 | wind-up 0.6 s (wings up, a flash), then a fast straight swoop (5 px per frame), back up |
| **Mason beetle** | pressure: undoes progress | walks along the top of the brick field to an empty cell next to bricks | 1 | builds a 1-hit brick there in 2 s (visible scaffold); hit it before it finishes and the brick is not built. At most 3 per level, only while more than 10 bricks are left (no new "last brick" trouble) |
| **Will-o'-wisp** | bends the line | drifts slowly in wide curves | 2 | a weak pull: a ball within 32 px turns one velocity step (2.5°) towards it every 4 frames. Shown by its halo (larger while it pulls) so the pull is visible |

Notes:
- The hawk's swoop and the wisp's pull are the only effects not at the moment of contact; both are visible before they
  act and both are bound by rule 3 (no swoop and no pull below y 134).
- The mason beetle is the "harder" enemy in a nasty but fair way: it never touches the ball, it only takes time.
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
         '--'      '--'                 <======== PATROL ========>     \      (straight, 0.4 s)
   ARC, ARC, ARC, ARC, JUMP 1, 12 s     x 48..190, y 120, stop 1 s       \___ back up, HOVER, repeat 3 x
   then LEAVE gate                      until broken (3 hits) or 15 s     then LEAVE side gate
```

Data per path: 4 .. 12 segments of 6 bytes (about 50 bytes; the old tables 5120 bytes in all). Per stage a list of
(path, type) pairs as today (`Bahnen_tabelle2`), so a stage chooses its mix.

Speed: the bat 1.5 px per frame, the boulder 1, the hawk 1 (swoop 5), the beetle 0.75, the wisp 0.75. From the second
half of a stage + 25 %.

### 5.1 Reacting paths

The paths are scripts; three points react to the game: the hawk's `AIM` (the ball's position at that moment), the
beetle's target (an empty cell next to bricks) and the two variants below. None follows the paddle: anything aimed at
the paddle would reach the player's own zone below y 134 (rule 3). Both variants read only state the core already has,
so they stay deterministic (the tests replay them exactly).

**Boulder: shadow guard** (HARD; on EASY / NORMAL it patrols as above). Segment `SHADOW x0, x1`:
- The boulder takes a new target x each time a ball leaves the paddle: that ball's x at the hit, clamped to
  `x0 .. x1`. It does not follow the ball in flight, so it reacts to the paddle shot, not to the ball's line.
- It rolls towards the target at 0.75 px per frame (slower than the ball's sideways speed at any angle over 10°) and
  stops 0.5 s when it gets there. So a straight shot up is blocked often, an angled one gets past: the player beats the
  guard by aiming with the paddle (the v2 angle by hit position), not by luck.
- With several balls: the target comes from the ball that left the paddle last.
- While the ball is within 24 px of it, the boulder stands still (no side swipe at a ball passing close by: every
  bounce comes from the ball moving into a resting body, easy to read).
- `SHADOW` ends like `PATROL`: broken (3 hits) or after its time, then `LEAVE`.
- Picture: its eyes turn towards the target before it rolls (the telegraph, 8 frames).

```
 y 120   [boulder] ----->  target = ball x at the paddle hit         rolls 0.75 px/f, stop 0.5 s
                      ^
                      |  ball leaves the paddle here
 y 181        ======paddle======
```

**Bat: loop breaker.** The loop detector (`loop_turn`, `docs/BALL_MODEL.md`, Loops) already knows when the ball
repeats its state. Today it turns the ball once, invisibly. New:
- On a detected loop (or the 15 s time fallback) the core keeps the reflection points of the repeating part (the last
  ring entries' positions, up to 8) and picks the highest one above y 134 that is not at a wall (a brick reflection if
  there is one).
- A bat on screen gets a `MOVE` to a point 12 px before that reflection on the ball's way in (the ball position a few
  sub-steps earlier, kept with the ring entry), then `HOVER` there for up to 4 s. If no bat is out, one comes out of the
  gate for it (the normal rhythm's next enemy, brought forward). HARD only, as all enemies; on EASY / NORMAL the nudge
  breaks the loop as today (question 7).
- The ball runs into the bat: a normal enemy bounce, the loop is broken in a visible way. The bat then goes back to its
  script.
- Fallback: the invisible nudge stays. It waits while the bat is on its way, then acts as today if the loop still runs
  after 4 s, if the whole loop is below y 134, or if the level has no bats (stages without them, the demo).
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
2 and 3 share colours 21 .. 23: a wide enemy (boulder, hawk) is the two side by side (32 px); two narrow enemies are
one each. (An attached pair would give 15 colours, but its registers 17 .. 31 are shared with the bonus sprites and
the laser shot and every level picture rewrites 16 .. 30: not usable without a palette redesign.)

| Type | Look | Size | Frames |
|---|---|---|---|
| Bat | a cave bat, dark body, lighter wing skin, bright eyes | 16 × 12 | 4 wing beats |
| Boulder | a round stone with a face (as the stone heads of the intro and the menu), cracks drawn on per hit | 32 × 20 (sprites 2 + 3) | 4 roll + 3 crack states |
| Hawk | a bird of prey from the side, wings up for the wind-up | 32 × 14 (sprites 2 + 3) | 2 glide, 2 wind-up, 1 swoop |
| Mason beetle | a stag beetle with a tiny trowel; the scaffold is a brick drawn in outline that fills up | 16 × 10 | 2 walk, 2 work |
| Will-o'-wisp | a glowing ball of light with a halo | 16 × 16 | 4 flicker; the pull shown by the halo's size |

Colours: 21 .. 23. **Fix the old defect**: today the enemy's colours overwrite picture colours 21 / 22 and the level
picture changes colour while an enemy is out. The v2 level pictures (`art/game_pic*.png`, v2 reworks) should keep
21 .. 23 out of the picture, then the enemies may have their own fixed colours (one palette for all types, or one per
type set when it appears, as today). The bitmap form for the artists: `art/enemies.png` (index colours as the other
art), converted by `make_game.py`, as the coins and the paddle.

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
- Bench: an `ENEMY=1` bench (as `LASER=1`): two enemies always out, three balls.
- Risk: the bounce must not create loops (enemy + wall + enemy); the 8-frame ignore and the paths' movement break them.
  Test with the flow tests (a fixed seed, a ball sent at a hovering bat, the angle checked).

## 8. Order of work (if René agrees)

1. Path engine (segment lists, `make_game.py` + core) with the old types' sprites, bounce + hit points + score; a
   flow test per rule (no hit below y 134, a deterministic bounce, the ignore window, no enemy during the aim).
2. Bat and boulder with placeholder pictures, incl. the boulder's `SHADOW` and the bat as loop breaker (5.1; a flow
   test: a looping test level is broken by the bat before the nudge acts); play on HARD.
3. New sprites (art), the wide enemies on sprites 2 + 3, the colour reservation in the v2 pictures.
4. Hawk, mason beetle, wisp; the stage mix; tuning by playing.

## 9. Open questions for René

1. Keep enemies at all on v2? (GAMEPLAY_IMPROVEMENTS item 5 says "to be removed"; this concept is the alternative.)
2. Which of the five types? The bat and the boulder alone already give HARD a new task (a shield and a bumper).
3. The mason beetle (restores bricks): fair enough, or too annoying?
4. Points for enemies (+500 per hit / +2500 per break): yes, and also on HARD's hall of fame?
5. May an enemy bounce a ball downwards at all (within rule 3), or only sideways and up?
6. Graphics: who draws them (René, in `art/`), and keep 16 px sprites or allow larger blitter enemies (cost on the
   Amiga's drawing budget)?
7. The bat as loop breaker on EASY / NORMAL too (there as a helper only: one bat when a loop is detected, no other
   enemies)? Today these levels break loops with the invisible nudge alone.
