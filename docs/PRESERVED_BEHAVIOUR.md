# Preserved original behaviour (do not break on `main`; change on `v2` only deliberately)

Moved from `CLAUDE.md` (2026-12-30), which keeps the short form.

- Fixed 50 Hz steps (PAL vblank): one `cg_step` per frame, all timings in frames; scores stored /10 (HUD shows 7
  digits with a trailing 0).
- Ball and sprites in hardware-sprite coordinates: screen x = 2·h − 129, y = v − 44; ball state are 8-bit values
  (wrap, signed direction bytes `s8`/`neg8`). Walls: reverse at bx ≤ 79 / ≥ 159, top at by ≤ 53; lost at by > 250;
  random push after a brick hit (`move_ball`). v2: replaced by the ball model of `docs/BALL_MODEL.md` (ball in
  screen pixels × `CG_FIX`, fixed speed per difficulty, velocity table, swept collision, paddle angle by hit position; a launched ball starts at half speed, full after
  0.4 s, `launch_w`; a paddle hit from ball top y 177, `PAD_Y0`: the original's 219 = 178 let a ball end frames 1 px
  inside the paddle, René 2026-12-31); enemy,
  falling bonus and laser shot keep the sprite coordinates.
- Randomness: the original reads CIA-A TOD (`Rnd`, `$BFE801`); the core uses a seeded LCG per screen
  (`seed*1664525+1013904223 >> 24`). The **number and order of `rnd()` calls** define behaviour and the tests.
- Pointer in 1/256 px (`CG_FIX`); Amiga: 2 mouse counts = 1 paddle pixel. Menu selects by absolute pointer position
  (deliberate deviation, René 2026-11-14).
- Division on the Amiga: `runtime.s __divs` is one `divu.w` (~270 cycles with the call and checks) when the divisor and
  quotient fit 16 bits, else a 32-step loop (~1,000). Per-frame code with operands known to fit uses `cg_divu16` (one
  inline `divu.w`, the reason the operands fit stated); none in the drawing; measure logic changes with
  `emu_compare.py --steps` (not the bench: another build plays another game). The tower's `div10` went with the v2 tower (empty at rest, 2026-12-31).
  Core state 16-bit where possible.
- Display semantics: colour index bit 32 = EHB shadow plane (bricks `ShadowAll`, paddle shadow 3 right / 3 down; v2: both
  2 / 2 as balls and life icons);
  copper per-line colours: power tower = colour 5, level colours 8–13, colour cycling (`ColorCycle1`) on 31 (HUD
  digits, the coins' ring, the laser shot; v2: the aim pointer (sprite 6); after a continue the frozen score, place and
  points in fixed grey colour 7; v2 item 71: on EASY the brick the waiting ball would hit is drawn darkened with a
  white outline, fixed colours: halfbrite + colour 1), enemy
  colours 21/22 (v2: the new enemies' colours 21..23 on sprites 2 + 3, the v2 pictures leave them free; colours 9–12 = the magnet paddle's blue / red from the paddle's top row, y 181; they pulse while the
  magnet is armed, `cg_magnet_glow`; the laser's orange ends with a muzzle flash, `cg_laser_flash`); each level picture sets colours 0–7 and 16–30 (incl. sprite / ball colours 17–19; v2:
  the ball bob uses the fixed colours 0–7, `BALLCOL`).
- Ball–enemy collision = emulated `CLXDAT` bit 9 in software (`enemy_hit`, frame just shown) — independent of how the
  ball is drawn.
- Level change: fanfare + power-tower countdown (+2 power / +1 score per frame until > 230; v2, René 2026-12-31: the
  tower fills up a box per frame, +5 score for 23 frames, held until the fanfare ends, 69 frames), 16-frame Dunk fade,
  coconut game every 3rd level change (`LGameCnt`) when the menu switch is on (v2: removed, René 2026-12-10;
  the HTML reference keeps it); `FlashAll` only after a lost life
  (observed; v2: only the brown bricks, which also shine once at each game / level start, René 2026-12-23; v2: as a wave, one
  brick more per frame, at most 8 at a time); brick flash counter never skips.
- Kept quirks: font glyph '3' looks like '>'; backspace in the name entry writes ',' (v2: a space;
  keys without a font glyph, e.g. '?' '=', are ignored). The name entry's copy of the
  sign into the new list row also drew the board's edges as yellow bars (v2: only the name is copied). Hall of fame
  order: Herby walks in, the name is typed while he chisels (v2, item 70: the name first with a blinking cursor, then
  Herby walks in and hammers it into the row a letter per stroke, René 2026-12-25).
- Deliberate data choices: Stage A = shipped ADF; frame = `Gfx/Rahmen` (the released one; the 1995 folder's = `Rahmen.1995`, unused); enemy colours 21/22 = shipped values;
  hall-of-fame names ` CRACK  `; `CCNGfx` = 1995 folder. 1995 debug leftovers (`Cheat=-1`, `Score=20000`) are NOT
  ported.
