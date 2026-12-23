# Ball physics of Crack (game.s: movespr2, CheckBlock, checkball, checkspry)

**v2:** this is the original model, kept on `main`; the v2 branch replaces it with `docs/BALL_MODEL.md`.

Decoded from the 1995 source (`amiga/source/game.s`: `MoveSpr` ~1100, `CheckBlock` 6089, `checkball` 5921). Faithful, including the flaws. Ported into `port/web/game/game_demo.html` (`ballStep`, `checkBlock`, `checkBall`).

## Units and variables
- Ball = hardware sprite 0 (`spr1`: +0 pointer to sprite data, +4 x, +5 y, +6 dx, +7 dy, all signed bytes). `spr2` = second ball (twoball bonus), same code.
- **x** is the sprite HSTART byte = **2 screen pixels per unit**: screen x = 2*x - 124 (x=78 is playfield x=32). **y** is the VSTART byte = 1 px per unit: screen y = y - 44. Ball is 6x6 (`ballb`,`ballh`), sprite data 7 rows.
- dx (`6(A1)`), dy (`7(A1)`) are added to x and y once per frame (`MoveSpr` runs in `MainInt`; with the `slow` bonus every 2nd frame). dx and dy are small integers, dy up to 4. Start values `spr1`: x=0,y=0,dx=1,dy=1 (the launch is set elsewhere, `Bahn` tables are for the enemy path, not the ball).
- Playfield: x 79..159 (ball bounces on the walls), top y<=53, ball lost at y>250. Bricks: 11 columns x 16 rows, **column = (x-78)>>3, row = (y-50)>>3** (8 units = 16 px wide, 8 px high), cell address `ZSpeicher+14 + col + row*11` (`ZSpeicher` = level data, 190 bytes: 14 header bytes + 176 bricks; `HtoZ`).
- Variables `x`,`y` (words) hold the new position while moving; `changed` = a block was hit in this step; `ch` = quadrant 1..4; `smash` = ball goes through bricks (bonus); `dist` = MousX(old) - MousX(new) of the last frame (paddle speed, >0 = paddle moved left).

## One step (`movespr2`), by direction
The quadrant is chosen from the signs: dy<0 and dx>=0 -> 1 (up-right); dy>=0 and dx>=0 -> 2 (down-right); dy>=0 and dx<0 -> 3 (down-left); dy<0 and dx<0 -> 4 (up-left). (dx=0 counts as "right", dy=0 as "down".)

```
y += dy                         (new y; x,y written to the variables x,y)
probe 1 at (x+3, y)   quadrant 1,4 (moving up)      -> top centre
          (x+3, y+6)  quadrant 2,3 (moving down)    -> bottom centre
   CheckBlock may negate dy                         (uses the old x)
x += dx
if not changed:
probe 2 at (x+6, y+3) quadrant 1,2 (moving right)  -> right middle, uses the new x
          (x  , y+3)  quadrant 3,4 (moving left)   -> left middle
   CheckBlock may negate dx
```
Everything else follows in `testit`:
1. **Random push after a hit** (only if x<=160 and `changed`; `Rnd` = hardware noise, here: Math.random): q1: 50% x+=1; q2: if x>=79, 50% y-=1; q3: if x<=150, 50% x+=1; q4: if y<=180, 50% y+=1.
2. **Walls**: x<=79 and dx<0 -> dx=-dx; x>=159 and dx>=0 -> dx=-dx; dy<0 and y<=53 -> dy=-dy (sound each).
3. Store x,y (also into the sprite), `checkspry`: y>250 -> ball lost (`exploding` or the second ball takes over).
4. `checkball` (paddle), see below.
5. If `changed`: y+1 once more (stored and sprite).

## CheckBlock (the core)
Input: probe point (px,py) bytes, direction value d4 (dy for probe 1, dx for probe 2). Output: d4 possibly negated, `changed`, d0 = raw byte.
```
if px <= 78: return                       # left of the field: no check
col=(px-78)>>3; row=((py-50)&0xFF)>>3     # byte subtraction: py<50 wraps (row up to 31)
if col==13: col=11                        # flaw: 11,12 wrap into the next row
cell = ZSpeicher[14 + col + row*11];  sicher = cell;  t = cell & 31
changed = 0
t == 0               : nothing
t == 8               : indestructible -> notdel
t <= 6               : destroyed
t == 14              : +10 points; all bricks of this ROW except type 8 are cleared (DrawBlock each), then like destroyed
9 <= t <= 17 (not 14): bonus brick: begin() (a falling bonus `bonus=t` starts at x=col*8+81,y=row*8+50 unless one is already falling), then destroyed
t == 7               : multi-hit: cell -= 32; if cell == 7 -> destroyed else notdel
t >= 18              : destroyed
destroyed: cell=0; score+=5; DrawBlock erase; if !smash: d4=-d4; changed=1; sound; y+=1
notdel   : flash: Flashlist[row*11+col] = (t&15)==8 ? 149 : 1; d4=-d4; changed=1; sound2
```
(`x4`,`y4` = col, row*11 are kept for the flash list.) A brick destroyed with `smash` active is removed without reflection.

## Paddle (`checkball`, only if dy>=0 and 219<=y<=222)
```
p  = (MousX>>1) + 74           # paddle left in ball units (x), paddle width w = tabelle2[size] = 19,18,17,16,15,15
if x < p or x > p+w: miss      # (second paddle test uses MousX2 = MousX in single player, so it changes nothing)
if x == p: dx = -1             # exact edge hits force a direction
if x == p+w: dx = +1
y = 217                        # ball is put on top of the paddle
if hold (sticky bonus): Kept2=1, waitb=1   (ball sticks, launch later); no direction change
else
  d = dist                     # paddle speed of this frame
  if d == 0: nothing
  if d > 0 (paddle moved left):  dy += 1; if dy <= 4: dy = 3        # flaw: 1..3 -> 3, 4 -> 5
  if d < 0 (paddle moved right): if dx > 0: dy -= 1, if 0 -> 1
                                 if dx < 0: dy += 1; if dy <= 4: dy = 3
  dy = -dy                      # always: bounce upward
```
The angle (dx) is only changed on the paddle edges; the paddle speed changes the vertical speed.

## Known flaws (to keep for the faithful port, flag for later)
- Only two probe points per frame; if probe 1 hits, probe 2 is skipped (corner hits, tunnelling at dy=4).
- x is advanced even when probe 1 hit; destroyed bricks add one more y step; random +-1 pushes use hardware noise.
- Bricks are tested only for x>78 and with a byte subtraction on y (rows above the field wrap); columns 11-12 alias to the next row; `lsr` on word registers.
- Paddle speed rules turn dy 1..3 into 3 and 4 into 5, i.e. the vertical speed can only grow when the paddle moves left.
- A 6 px ball moves 2 px per x unit, so horizontal steps are coarse.

## Former open points (all read and ported by 2026-12-23)
- Launch of the ball (`WaitStart`, `waitb`, `Kept2`, start direction): see "Additions found while porting" below.
- `Flash` / `Flashlist` / `CreateFlash`: `CreateFlash` marks the grey bricks (type 7, frames from 1) and the
  indestructible ones (type 8, frames from 149); `Flash` (every frame in `Haupt`) advances them and ends at 9 / 157.
  Its `not Flashcnt` / `tst` gate never closes: `Flashcnt` starts at 1 (`dc.w 1`), so it alternates 1 / `$FFFE`, never
  0. `FlashAll` (in `WaitStart`: game start, level start, lost life; 8 x `Flash`) has the same gate, so it always runs;
  why René saw no flash at a level start in the original is still unexplained (the port follows the observation: after a
  lost life only). v2: only type 8 flashes, at each game / level start and after a lost life.
- `smash` and `slow`: never set in `game.s` (only tested, `CheckBlock` 6165 / `MoveSpr` 1103, and cleared by
  `ClearBonus`): unused features; the port keeps the tests (v2 uses `slow` for its own slowing, `low_slow`).
- `twoball`, the bonus effects (`bonus` 9..17), laser: `docs/BONUS_STATUS.md`.
- `CheckColl` / enemies: `docs/game_analysis.md`, "Enemies".
- `Battle` mode: not ported (v2: the menu item is gone, PR #12; `docs/GAMEPLAY_IMPROVEMENTS.md` item 14).

## Additions found while porting
- `add d3,x` adds the *unsigned* byte: for dx=-1 the word x becomes x+255, so for left-moving balls (quadrants 3,4) the word compare `cmp #160,d1` in `testit` always skips the random pushes; only quadrants 1 and 2 get them. Byte operations (walls, store) are unaffected.
- `CheckBlock` returns early (without clearing `changed`) if the probe x <= 78, so `changed` can keep an old value.
- A destroyed brick moves the ball 1 px down (`addq #1,y`) plus the common +1 at the end of the step.
- `WaitStart`: MousX=0, ball x = (MousX>>1)+82, y=218, dx=1, dy=-3; the ball follows the paddle until a button is pressed; launch when the button is released; auto launch after 251 frames; drops (`MakeBlitz`) are not animated meanwhile.
