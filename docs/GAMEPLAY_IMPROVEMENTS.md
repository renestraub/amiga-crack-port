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
- Improvement idea: make bonus fall speed independent of ball speed (slower, constant).
- Amiga cost/risk: low.
- Analysis: (todo) find bonus movement code.
- Priority: (later)

### 4. Ball shadow
- Area: Presentation
- Problem in the original: ball has no shadow, hard to judge its position against the background.
- Improvement idea: add a shadow under/behind the ball.
- Amiga cost/risk: medium (extra bob or sprite for the shadow; may need dedicated sprite channel on A500).
- Priority: (later)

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
