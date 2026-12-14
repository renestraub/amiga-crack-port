# Bonus status (2026-11-17; supersedes the bonus lists in PROJECT_STATE.md)

Falling bonuses (brick types 9..17, sprite 7 `fspr1`, catch -> `catchBonus()` in `port/web/game/game_demo.html`; every catch first runs `clearBonus()`: smash, hold, level, laser, auto, twoball, twoschl, revers off, extend=-1, PowerSoll halved, +10 score, SoundOn7).

| type | effect | state |
|---|---|---|
| 9 | laser (paddle graphic 5, hold button/Enter = shots, `laserStep`) | ported 2026-11-15 |
| 10 | extra life (`lives++`, no cap) | ported 2026-11-17 |
| 11 | enlarge paddle (no effect while the second paddle is active) | ported |
| 12 | hold (ball sticks to the paddle on every hit until a button press + release; ball y=217 while held; lasts until the next ClearBonus: any bonus catch, lost ball, level change) | ported 2026-11-17 |
| 13 | auto (paddle follows the ball until a mouse button is pressed) | ported 2026-11-15 |
| 14 | clears the brick row (not a falling bonus) | ported |
| 15 | door to the previous/next level (+ original slide-out animation) | ported |
| 16 | two balls | ported 2026-11-17 |
| 17 | reverse mouse OR second mirrored paddle (coin flip by MousX bit 0); v2: always the second paddle (item 32) | ported 2026-11-17 |

Hold details (game.s `treffer` -> `Kept2=1, waitb=1` -> `WaitBall`): the ball keeps its bounced velocity, jumps to paddle left + 8 like at level start, waits up to 250 frames; a button already held when the ball is caught ends the wait at once. WaitBall blocks the main loop, so while a ball is held the falling bonus, drops, power tower and enemies stand still (checked in the source 2026-11-17, René accepted: MoveFSpr is only called from the main loop, line 253). Template: `held` flag (ball y stays as set by the paddle hit), `pressed=btn` in `checkBall`. Not ported: `alter` (a bonus caught in the same frame as the hold start ends the wait at once).

Two balls (game.s `starttwo`, `moveto`, `checkspry`): ball 2 = sprite2/spr2, same graphic and colours as ball 1. Catch: ClearBonus, ball 2 starts at ball 1 with dx = -dx1 and dy = shake_table[Rnd&7].dy (-1..-3). Both balls run the same code every frame (ball 1 first; template: `moveBall(n)`, ball 2 with swapped variables `swapBalls`), ball 2 does not move while a ball is held (Kept2), in hold only ball 1 follows the paddle. A lost ball (y>250) with two balls just disappears (no life lost; if it was ball 1, ball 2 takes over as ball 1). Any ClearBonus (other bonus caught, lost last ball, level change) removes ball 2 at once. Catching bonus 16 while ball 2 exists has no effect and the bonus keeps falling (PowerSoll is still halved each frame in the catch window, as in the source). Auto follows ball 1 only. Both balls collide with enemies (`CheckColl`, ported 2026-11-26).

Bonus 17 (game.s ~3077-3095, MouseHandler 5726/5796, DrawSchlaeger, checkball, MoveFSpr): ClearBonus, then `revers=1`; if MousX is even at the catch -> `twoschl=1, revers=0`, i.e. a coin flip. **Reverse (MousX odd)**: the mouse counter is negated. Relative mode: movement negated; absolute mode (port default): the pointer position is mirrored (paddle = 148 - position), the paddle jumps to the mirrored place at the catch and back under the pointer when ClearBonus ends it (deviation: the original has no absolute mode). **Second paddle (MousX even)**: MousX2 = tabelle3 - MousX, clamped to 1..tabelle[schl], same size/graphic/shadow as paddle 1 (`pad2()`, drawn in `compose`); the ball bounces off either paddle, the second one never changes the angle (dist2 stays 0 in the one-player game); bonuses are caught by either paddle. Deviation: the original indexes tabelle3 with schl>>1 as a BYTE offset (odd address = address error on a 68000 for sizes 2 and 3 while the paddle grows back to size 4); the port uses 150/150/152/152/152/152. Laser/hold etc. are cleared by the 17 catch as usual; the first mouse event is not needed for the jump.

Test brick (patch in `tools/assets/make_game.py`, marked TEST René 2026-11-17): Stage A level 1, lowest row 5, column 5 = 17 (reverse / second paddle) only; which of the two you get depends on MousX parity at the catch. The earlier test bricks (9 laser, 10 life, 11 enlarge, 12 hold, 13 auto, 15 door, 16 two balls) are no longer in the patch; change the patch to test them again. The ADF stage file is untouched; remove the patch when the real Stage A is wanted.
Verified headless 2026-11-17 (life, hold, two balls, 17: odd -> reverse with mirrored pointer mapping and reset by another bonus, even -> second paddle drawn, ball bounce on paddle 2, bonus caught by paddle 2, bonus 11 without effect). Not compared with vAmiga.
Details: see `docs/TODO.md` entries of 2026-11-14/15/17 and the "Falling bonuses" section of `docs/PROJECT_STATE.md` (that section predates 9, 10, 12, 13, 16 and 17; this table is current). All eleven falling bonuses of the original (9-17) are now ported; open: compare with vAmiga, enemies.

The Rust port (`port/rust/crack-core`) implements all of these, pixel-identical to the HTML port in the tested scenes (see `RUST_PORT.md`).


## Rust vs HTML check of all bonuses (2026-11-18)
Test patch (off by default since 2026-11-21, generate with `CRACK_TEST_BONUS=all`): Stage A level 1, row 5, columns 1..9 = types 9..17 (`tools/assets/make_game.py`; `CRACK_TEST_BONUS="5:T"` for a single brick). Scripted catch runs (`port/rust/tools/compare_game.py --script catch|catch-even`: the paddle follows the ball, moves under a visible falling bonus while the ball is high or the bonus is about to be caught, click every 300 frames), Rust headless vs HTML page, frame by frame:
- each type alone (brick at column 5, seed 1, caught at frame ~645), from the start to 1500 frames after the catch, every 3rd frame: 0 differing pixels for 9, 10, 11, 12, 13, 14 (row clear), 15, 16, 17 (reverse) and 17 with `catch-even` (second paddle).
- effects checked in the Rust state after the catch: 9 laser on + paddle graphic 5, shots on the clicks (PowerSoll +5); 10 lives 2 -> 3; 11 size 4 -> 1 -> 0; 12 hold until the click; 13 auto until the click; 15 door -> paddle at the edge -> slide-out -> level 2; 16 second ball until one is lost (no life lost); 17 MousX odd -> reverse, even -> second mirrored paddle (seen in the dump).
- the full row (all nine bricks), seeds 1 (`catch`) and 5 (`catch-even`), every 5th frame to 12000 (several catches in a row, level change): 0 differing pixels.
Notes: only one bonus falls at a time, so in the full row the bricks hit while another bonus falls give nothing (as in the original). After a lost ball `falling` stays set (Explosion only resets the sprite position; it is cleared by a catch, by falling out below line 240 or by a level change), so the next bonus can only drop after the invisible one has fallen out - same in game.s, the HTML and the Rust port. Fixed on the way: the Rust `pointer()` stored the pointer position during Auto (bonus 13), the HTML ignores the mouse completely then (it is used for the next ball start).
